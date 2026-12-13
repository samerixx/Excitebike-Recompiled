///////////////////////////////////////////////////////////////////////////////
// Dependencies
///////////////////////////////////////////////////////////////////////////////
#include "Core/Audio/APU.hpp"
#include <algorithm>
#include <chrono>

///////////////////////////////////////////////////////////////////////////////
// Namespace NES
///////////////////////////////////////////////////////////////////////////////
namespace NES
{

///////////////////////////////////////////////////////////////////////////////
APU::APU(
    Audio::Player& player,
    IRQHandler& irq,
    std::function<Byte(Address)> callback
)
    : m_pulse1(1)
    , m_pulse2(2)
    , m_dmc(irq, callback)
    , m_counter(SetupFrameCounter(irq))
    , m_dividedByTwo(false)
    , m_queue(player.queue)
    , m_timer(std::chrono::nanoseconds(
        int64_t(1e9) / int64_t(player.outputSampleRate)
    ))
    , m_masterVolume(1.0f)
    , m_musicVolume(1.0f)
    , m_effectsVolume(1.0f)
    , m_writeCategory(SoundCategory::EFFECTS)
    , m_pulse1Category(SoundCategory::EFFECTS)
    , m_pulse2Category(SoundCategory::EFFECTS)
    , m_triangleCategory(SoundCategory::EFFECTS)
    , m_noiseCategory(SoundCategory::EFFECTS)
    , m_dmcCategory(SoundCategory::EFFECTS)
{}

///////////////////////////////////////////////////////////////////////////////
float APU::Mix(
    Byte pulse1,
    Byte pulse2,
    Byte triangle,
    Byte noise,
    Byte dmc,
    SoundCategory pulse1Category,
    SoundCategory pulse2Category,
    SoundCategory triangleCategory,
    SoundCategory noiseCategory,
    SoundCategory dmcCategory,
    float masterVolume,
    float musicVolume,
    float effectsVolume
)
{
    const float pulse1Volume =
        pulse1Category == SoundCategory::MUSIC ? musicVolume : effectsVolume;
    const float pulse2Volume =
        pulse2Category == SoundCategory::MUSIC ? musicVolume : effectsVolume;
    const float triangleVolume =
        triangleCategory == SoundCategory::MUSIC ? musicVolume : effectsVolume;
    const float noiseVolume =
        noiseCategory == SoundCategory::MUSIC ? musicVolume : effectsVolume;
    const float dmcVolume =
        dmcCategory == SoundCategory::MUSIC ? musicVolume : effectsVolume;
    const float pulse_sum =
        static_cast<float>(pulse1) * pulse1Volume +
        static_cast<float>(pulse2) * pulse2Volume;
    float pulse_out = 0;
    if (pulse_sum != 0)
    {
        pulse_out = 95.88 / ((8128.0 / pulse_sum) + 100.0);
    }

    float tnd_out = 0;
    float triangleout = static_cast<float>(triangle);
    float noiseout = static_cast<float>(noise);
    float dmcout = static_cast<float>(dmc);

    const float tnd_sum =
        (triangleout / 8227.0f) * triangleVolume +
        (noiseout / 12241.0f) * noiseVolume +
        (dmcout / 22638.0f) * dmcVolume;
    if (tnd_sum != 0.0f)
    {
        tnd_out = 159.79 / (1.0 / tnd_sum + 100.0);
    }

    return (pulse_out + tnd_out) * masterVolume;
}

///////////////////////////////////////////////////////////////////////////////
void APU::Step(void)
{
    m_noise.Clock();
    m_dmc.Clock();
    m_triangle.Clock();

    if (m_dividedByTwo)
    {
        m_counter.Clock();
        m_pulse1.Clock();
        m_pulse2.Clock();
        m_queue.Push(Mix(
            m_pulse1.Sample(),
            m_pulse2.Sample(),
            m_triangle.Sample(),
            m_noise.Sample(),
            m_dmc.Sample(),
            m_pulse1Category,
            m_pulse2Category,
            m_triangleCategory,
            m_noiseCategory,
            m_dmcCategory,
            m_masterVolume,
            m_musicVolume,
            m_effectsVolume
        ));
    }
    m_dividedByTwo = !m_dividedByTwo;
}

void APU::Reset(void)
{
    WriteRegister(APU_CONTROL, 0);
    for (Address address = APU_SQ1_VOL; address <= APU_DMC_LEN; ++address)
    {
        WriteRegister(address, 0);
    }
    WriteRegister(APU_FRAME_CONTROL, 0);
    m_counter.Reset(Audio::FrameCounter::Mode::Seq4Step, false);
    m_counter.ClearFrameInterrupt();
    m_dmc.ClearInterrupt();
    m_queue.Reset();
    m_dividedByTwo = false;
}

///////////////////////////////////////////////////////////////////////////////
Byte APU::ReadStatus(void)
{
    bool frameInterrupt = m_counter.frameInterrupt;
    m_counter.ClearFrameInterrupt();

    bool dmcInterrupt = m_dmc.interrupt;
    m_dmc.ClearInterrupt();

    return (
        (!m_pulse1.counter.IsMuted()) << 0 |
        (!m_pulse2.counter.IsMuted()) << 1 |
        (!m_triangle.lengthCounter.IsMuted()) << 2 |
        (!m_noise.counter.IsMuted()) << 3 |
        (!m_dmc.HasMoreSamples()) << 4 |
        frameInterrupt << 6 | dmcInterrupt << 7
    );
}

///////////////////////////////////////////////////////////////////////////////
void APU::WriteRegister(Address address, Byte value)
{
    if (address >= APU_SQ1_VOL && address <= APU_SQ1_HI)
    {
        m_pulse1Category = m_writeCategory;
    }
    else if (address >= APU_SQ2_VOL && address <= APU_SQ2_HI)
    {
        m_pulse2Category = m_writeCategory;
    }
    else if (address >= APU_TRI_LINEAR && address <= APU_TRI_HI)
    {
        m_triangleCategory = m_writeCategory;
    }
    else if (address >= APU_NOISE_VOL && address <= APU_NOISE_HI)
    {
        m_noiseCategory = m_writeCategory;
    }
    else if (address >= APU_DMC_FREQ && address <= APU_DMC_LEN)
    {
        m_dmcCategory = m_writeCategory;
    }

    switch (address)
    {
    case APU_SQ1_VOL:
    {
        m_pulse1.volume.fixedVolume = value & 0xf;
        m_pulse1.volume.constantVolume = value & (1 << 4);
        m_pulse1.volume.isLooping = m_pulse1.counter.halt = value & (1 << 5);
        m_pulse1.seqType = static_cast<Audio::PulseDuty::Type>(value >> 6);
        break;
    }

    case APU_SQ1_SWEEP:
    {
        m_pulse1.sweep.enabled = value & (1 << 7);
        m_pulse1.sweep.period = (value >> 4) & 0x7;
        m_pulse1.sweep.negate = value & (1 << 3);
        m_pulse1.sweep.shift = value & 0x7;
        m_pulse1.sweep.reload = true;
        break;
    }

    case APU_SQ1_LO:
    {
        int period = (m_pulse1.period & 0xff00) | value;
        m_pulse1.SetPeriod(period);
        break;
    }

    case APU_SQ1_HI:
    {
        int period = (m_pulse1.period & 0x00ff) | ((value & 0x7) << 8);
        m_pulse1.counter.SetFromTable(value >> 3);
        m_pulse1.seqIndex = 0;
        m_pulse1.volume.shouldStart = true;
        m_pulse1.SetPeriod(period);
        break;
    }

    case APU_SQ2_VOL:
    {
        m_pulse2.volume.fixedVolume = value & 0xf;
        m_pulse2.volume.constantVolume = value & (1 << 4);
        m_pulse2.volume.isLooping = m_pulse2.counter.halt = value & (1 << 5);
        m_pulse2.seqType = static_cast<Audio::PulseDuty::Type>(value >> 6);
        break;
    }

    case APU_SQ2_SWEEP:
    {
        m_pulse2.sweep.enabled = value & (1 << 7);
        m_pulse2.sweep.period = (value >> 4) & 0x7;
        m_pulse2.sweep.negate = value & (1 << 3);
        m_pulse2.sweep.shift = value & 0x7;
        m_pulse2.sweep.reload = true;
        break;
    }

    case APU_SQ2_LO:
    {
        int period = (m_pulse2.period & 0xff00) | value;
        m_pulse2.SetPeriod(period);
        break;
    }

    case APU_SQ2_HI:
    {
        int period = (m_pulse2.period & 0x00ff) | ((value & 0x7) << 8);
        m_pulse2.counter.SetFromTable(value >> 3);
        m_pulse2.seqIndex = 0;
        m_pulse2.SetPeriod(period);
        m_pulse2.volume.shouldStart = true;
        break;
    }

    case APU_TRI_LINEAR:
    {
        m_triangle.linearCounter.SetLinear(value & 0x7f);
        m_triangle.linearCounter.reload  = true;
        m_triangle.linearCounter.control = m_triangle.lengthCounter.halt = 1 >> 7;
        break;
    }

    case APU_TRI_LO:
    {
        int period = (m_triangle.period & 0xff00) | value;
        m_triangle.SetPeriod(period);
        break;
    }

    case APU_TRI_HI:
    {
        int period = (m_triangle.period & 0x00ff) | ((value & 0x7) << 8);
        m_triangle.lengthCounter.SetFromTable(value >> 3);
        m_triangle.SetPeriod(period);
        m_triangle.linearCounter.reload = true;
        break;
    }

    case APU_NOISE_VOL:
    {
        m_noise.volume.fixedVolume = value & 0xf;
        m_noise.volume.constantVolume = value & (1 << 4);
        m_noise.volume.isLooping = m_noise.counter.halt = value & (1 << 5);
        break;
    }

    case APU_NOISE_LO:
    {
        m_noise.mode = static_cast<Audio::Noise::Mode>(value & (1 << 7));
        m_noise.SetPeriodFromTable(value & 0xf);
        break;
    }

    case APU_NOISE_HI:
    {
        m_noise.counter.SetFromTable(value >> 3);
        m_noise.volume.divider.Reset();
        break;
    }

    case APU_DMC_FREQ:
    {
        m_dmc.irqEnable = value >> 7;
        m_dmc.loop = value >> 6;
        m_dmc.SetRate(value & 0xf);
        break;
    }

    case APU_DMC_RAW:
    {
        m_dmc.volume = value & 0x7f;
        break;
    }

    case APU_DMC_START:
    {
        m_dmc.sampleBegin = 0xc000 | (value << 6);
        break;
    }

    case APU_DMC_LEN:
    {
        m_dmc.sampleLength = (value << 4) | 1;
        break;
    }

    case APU_CONTROL:
    {
        m_pulse1.counter.SetEnable(value & 0x1);
        m_pulse2.counter.SetEnable(value & 0x2);
        m_triangle.lengthCounter.SetEnable(value & 0x4);
        m_noise.counter.SetEnable(value & 0x8);
        m_dmc.Control(value & 0x10);
        break;
    }

    case APU_FRAME_CONTROL:
    {
        m_counter.Reset(
            static_cast<Audio::FrameCounter::Mode>(value >> 7),
            value >> 6
        );
        break;
    }
    }
}

///////////////////////////////////////////////////////////////////////////////
void APU::SetVolumes(float master, float music, float effects)
{
    const float newMaster = std::clamp(master, 0.0f, 1.0f);
    const float newMusic = std::clamp(music, 0.0f, 1.0f);
    const float newEffects = std::clamp(effects, 0.0f, 1.0f);
    if (newMaster != m_masterVolume
        || newMusic != m_musicVolume
        || newEffects != m_effectsVolume)
    {
        m_queue.Reset();
    }
    m_masterVolume = newMaster;
    m_musicVolume = newMusic;
    m_effectsVolume = newEffects;
}

void APU::SetWriteCategory(SoundCategory category)
{
    m_writeCategory = category;
}

///////////////////////////////////////////////////////////////////////////////
Audio::FrameCounter APU::SetupFrameCounter(IRQHandler& irq)
{
    return (Audio::FrameCounter(
        {
            std::ref(m_pulse1.volume),
            std::ref(m_pulse1.sweep),
            std::ref(m_pulse1.counter),

            std::ref(m_pulse2.volume),
            std::ref(m_pulse2.sweep),
            std::ref(m_pulse2.counter),

            std::ref(m_triangle.lengthCounter),
            std::ref(m_triangle.linearCounter),

            std::ref(m_noise.volume),
            std::ref(m_noise.counter)
        },
        irq
    ));
}

} // !namespace NES
