///////////////////////////////////////////////////////////////////////////////
// Dependencies
///////////////////////////////////////////////////////////////////////////////
#include "Core/Emulator.hpp"
#include <functional>
#include <algorithm>
#include <iostream>

void run_excitebike_recompiled(Cpu& cpu);

///////////////////////////////////////////////////////////////////////////////
// Namespace NES
///////////////////////////////////////////////////////////////////////////////
namespace NES
{

namespace
{

SoundCategory audio_category_for_instruction(std::uint16_t address)
{
    return address >= 0xF844 && address <= 0xFDD2
        ? SoundCategory::EFFECTS
        : SoundCategory::MUSIC;
}

}

///////////////////////////////////////////////////////////////////////////////
Emulator::Emulator(const Path& romPath, bool enableAudio)
    : m_cartridge(romPath)
    , m_cpu(m_mbus)
    , m_player(static_cast<int>(
        1.0 / std::chrono::duration_cast<
            std::chrono::duration<double>
        >(std::chrono::nanoseconds(1118)).count()
    ))
    , m_ppu(m_pbus)
    , m_apu(
        m_player,
        m_cpu.CreateIRQHandler(),
        std::bind(&Emulator::DMCDMACallback, this, std::placeholders::_1)
    )
    , m_mbus(
        m_ppu, m_apu, m_ctrl1, m_ctrl2,
        std::bind(&Emulator::OAMDMACallback, this, std::placeholders::_1)
    )
    , m_lastWakeUp(std::chrono::high_resolution_clock::now())
    , m_elapsedTime(m_lastWakeUp - m_lastWakeUp)
    , m_paused(false)
{
    m_nativeCpu.set_bus(
        [this](std::uint16_t address)
        {
            return m_mbus.Read(address);
        },
        [this](std::uint16_t address, std::uint8_t value)
        {
            if (address >= 0x4000 && address <= 0x4013)
            {
                m_apu.SetWriteCategory(
                    audio_category_for_instruction(m_nativeCpu.instruction_address));
            }
            m_mbus.Write(address, value);
        }
    );
    m_cpu.SetIRQStateCallback([this](bool pending)
    {
        m_nativeCpu.set_irq_line(pending);
    });

    m_mapper = NES::Mapper::CreateMapper(
        m_cartridge.GetMapper(), m_cartridge, m_cpu.CreateIRQHandler(),
        [&](void)
        {
            m_pbus.UpdateMirroring();
        }
    );

    if (!m_mapper)
    {
        throw std::runtime_error("Failed to create mapper!");
    }

    if (!m_pbus.SetMapper(m_mapper) || !m_mbus.SetMapper(m_mapper))
    {
        throw std::runtime_error("Failed to set mapper!");
    }

    m_ppu.SetVBlankCallback([&]()
    {
        m_nativeCpu.request_nmi();
    });

    m_cpu.Reset();
    m_nativeCpu.reset(static_cast<std::uint16_t>(
        m_mbus.Read(0xFFFC)
        | (static_cast<std::uint16_t>(m_mbus.Read(0xFFFD)) << 8)));
    m_ppu.Reset();

    if (enableAudio)
    {
        m_player.Start();
    }
}

///////////////////////////////////////////////////////////////////////////////
Emulator::~Emulator() = default;

///////////////////////////////////////////////////////////////////////////////
void Emulator::TogglePause(void)
{
    m_paused = !m_paused;
    m_lastWakeUp = std::chrono::high_resolution_clock::now();
    m_elapsedTime = Duration::zero();
}

void Emulator::Reset(void)
{
    m_mbus.Reset();
    m_pbus.Reset();
    m_apu.Reset();
    m_ppu.Reset();
    m_cpu.Reset();
    m_nativeCpu.reset(static_cast<std::uint16_t>(
        m_mbus.Read(0xFFFC)
        | (static_cast<std::uint16_t>(m_mbus.Read(0xFFFD)) << 8)));
    m_lastWakeUp = std::chrono::high_resolution_clock::now();
    m_elapsedTime = Duration::zero();
}

void Emulator::RestartRace(void)
{
    // Re-enter the ROM's race setup state instead of resetting to the title screen.
    m_mbus.Write(0x03B1, 0);
    m_mbus.Write(0x03B2, 0);
    m_mbus.Write(0x0030, 0);
    m_mbus.Write(0x0034, 0);
    m_mbus.Write(0x0040, 0);
    m_mbus.Write(0x0041, 2);
    m_mbus.Write(0x0044, 6);
    m_mbus.Write(0x004F, 0);
    m_mbus.Write(0x0052, 0);
    m_ctrl1.SetButtonStates(0);
    m_lastWakeUp = std::chrono::high_resolution_clock::now();
    m_elapsedTime = Duration::zero();
}

///////////////////////////////////////////////////////////////////////////////
bool Emulator::IsPaused(void) const
{
    return (m_paused);
}

bool Emulator::IsGamePaused(void)
{
    return m_mbus.Read(0x03B1) != 0;
}

///////////////////////////////////////////////////////////////////////////////
void Emulator::SkipOneCycle(void)
{
    RunFrame();
}

///////////////////////////////////////////////////////////////////////////////
void Emulator::RunFrame(void)
{
    for (int i = 0; i < 29781; i++)
    {
        m_ppu.Step();
        m_ppu.Step();
        m_ppu.Step();

        run_excitebike_recompiled(m_nativeCpu);

        m_apu.Step();
    }
}

///////////////////////////////////////////////////////////////////////////////
void Emulator::SetController1State(Byte buttons)
{
    m_ctrl1.SetButtonStates(buttons);
}

void Emulator::SetInstructionHook(std::function<bool(Emulator&, Address)> hook)
{
    m_instructionHook = hook;
    m_nativeCpu.instruction_hook = [this](std::uint16_t address)
    {
        return m_instructionHook
            && m_instructionHook(*this, static_cast<Address>(address));
    };
}

Byte Emulator::ReadCpuMemory(Address address)
{
    return m_mbus.Read(address);
}

void Emulator::WriteCpuMemory(Address address, Byte value)
{
    m_mbus.Write(address, value);
}

void Emulator::ReturnFromSubroutine(bool carry)
{
    m_nativeCpu.return_from_subroutine(carry);
}

void Emulator::SetAudioVolumes(float master, float music, float effects)
{
    m_apu.SetVolumes(master, music, effects);
}

void Emulator::SetWidescreen(bool enabled)
{
    m_ppu.SetWidescreen(enabled);
}

void Emulator::SetPauseMenuSelection(int selection)
{
    m_ppu.SetPauseMenuSelection(selection);
}

///////////////////////////////////////////////////////////////////////////////
void Emulator::Update(void)
{
    if (m_paused)
    {
        return;
    }

    const auto now = std::chrono::high_resolution_clock::now();
    m_elapsedTime += now - m_lastWakeUp;
    m_lastWakeUp = now;

    while (m_elapsedTime > std::chrono::nanoseconds(559))
    {
        m_ppu.Step();
        m_ppu.Step();
        m_ppu.Step();

        run_excitebike_recompiled(m_nativeCpu);

        m_apu.Step();

        m_elapsedTime -= std::chrono::nanoseconds(559);
    }
}

///////////////////////////////////////////////////////////////////////////////
const NES::Byte* Emulator::GetScreenData(void) const
{
    return (m_ppu.GetScreen().data());
}

///////////////////////////////////////////////////////////////////////////////
Byte Emulator::DMCDMACallback(Address address)
{
    m_cpu.SkipDMCDMACycles();
    m_nativeCpu.skip_cycles += 3;
    return (m_pbus.Read(address));
}

///////////////////////////////////////////////////////////////////////////////
void Emulator::OAMDMACallback(Byte page)
{
    m_cpu.SkipOAMDMACycles();
    m_nativeCpu.skip_cycles += 513 + static_cast<int>(m_nativeCpu.cycles & 1);
    auto pagePtr = m_mbus.GetPagePtr(page);
    if (pagePtr != nullptr)
    {
        m_ppu.DoDMA(pagePtr);
    }
}

} // !namespace NES
