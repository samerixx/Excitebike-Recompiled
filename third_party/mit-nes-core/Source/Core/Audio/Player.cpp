///////////////////////////////////////////////////////////////////////////////
// Dependencies
///////////////////////////////////////////////////////////////////////////////
#define MINIAUDIO_IMPLEMENTATION
#include "Core/Audio/Player.hpp"
#include <algorithm>
#include <chrono>

///////////////////////////////////////////////////////////////////////////////
// Namespace NES::Audio
///////////////////////////////////////////////////////////////////////////////
namespace NES::Audio
{

///////////////////////////////////////////////////////////////////////////////
Player::Player(int inputRate)
    : inputSampleRate(inputRate)
    , queue(std::max(inputRate / 4, 1))
    , m_data({queue, &m_resampler, {}, false, 1})
    , m_initialized(false)
{}

///////////////////////////////////////////////////////////////////////////////
Player::~Player()
{
    if (m_initialized)
    {
        ma_device_uninit(&m_device);
        ma_resampler_uninit(&m_resampler, nullptr);
    }
}

///////////////////////////////////////////////////////////////////////////////
bool Player::Start(void)
{
    ma_resampler_config resamplerConfig = ma_resampler_config_init(
        ma_format_f32,
        1,
        inputSampleRate,
        outputSampleRate,
        ma_resample_algorithm_linear
    );

    if (ma_resampler_init(&resamplerConfig, nullptr, &m_resampler) != MA_SUCCESS)
    {
        return (false);
    }

    m_config = ma_device_config_init(ma_device_type_playback);
    m_config.playback.format = ma_format_f32;
    m_config.playback.channels = 1;
    m_config.sampleRate = outputSampleRate;
    m_config.dataCallback = DataCallback;
    m_config.pUserData = &m_data;
    m_config.periodSizeInMilliseconds = std::chrono::milliseconds(20).count();

    if (ma_device_init(nullptr, &m_config, &m_device) != MA_SUCCESS)
    {
        ma_resampler_uninit(&m_resampler, nullptr);
        return (false);
    }

    if (ma_device_start(&m_device) != MA_SUCCESS)
    {
        ma_device_uninit(&m_device);
        ma_resampler_uninit(&m_resampler, nullptr);
        return (false);
    }

    m_initialized = true;
    return (true);
}

///////////////////////////////////////////////////////////////////////////////
void Player::Mute(void)
{
    m_data.mute = true;
}

///////////////////////////////////////////////////////////////////////////////
void Player::DataCallback(
    ma_device* device,
    void* output,
    const void*,
    Uint32 outputFrameCount
)
{
    if (output == nullptr)
    {
        return;
    }

    std::fill_n(static_cast<float*>(output), outputFrameCount, 0.0f);
    if (device->pUserData == nullptr)
    {
        return;
    }

    CallbackData& data = *static_cast<CallbackData*>(device->pUserData);

    if (data.mute)
    {
        return;
    }
    if (data.remainingRounds > 0)
    {
        data.remainingRounds--;
        return;
    }

    ma_uint64 presamples = 0;
    ma_result result = ma_resampler_get_required_input_frame_count(
        data.resampler, outputFrameCount, &presamples
    );

    if (result != MA_SUCCESS)
    {
        presamples =
            outputFrameCount *
            data.resampler->sampleRateIn /
            data.resampler->sampleRateOut;
    }

    data.frames.resize(presamples);
    std::fill(data.frames.begin(), data.frames.end(), 0.0f);
    data.buffer.Pop(data.frames.data(), presamples);

    ma_uint64 count = outputFrameCount;

    ma_resampler_process_pcm_frames(
        data.resampler,
        reinterpret_cast<void*>(data.frames.data()),
        &presamples,
        output,
        &count
    );
}

} // !namespace NES::Audio
