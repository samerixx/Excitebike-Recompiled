#include "Core/Audio/APU.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

}

int main()
{
    try {
        const auto music = NES::APU::Mix(
            40, 0, 0, 0, 0,
            NES::SoundCategory::MUSIC, NES::SoundCategory::MUSIC,
            NES::SoundCategory::MUSIC, NES::SoundCategory::MUSIC,
            NES::SoundCategory::MUSIC,
            1.0f, 1.0f, 0.0f);
        const auto effects = NES::APU::Mix(
            40, 40, 40, 20, 20,
            NES::SoundCategory::EFFECTS, NES::SoundCategory::EFFECTS,
            NES::SoundCategory::EFFECTS, NES::SoundCategory::EFFECTS,
            NES::SoundCategory::EFFECTS,
            1.0f, 0.0f, 1.0f);
        const auto muted_effects =
            NES::APU::Mix(
                40, 40, 40, 20, 20,
                NES::SoundCategory::EFFECTS, NES::SoundCategory::EFFECTS,
                NES::SoundCategory::EFFECTS, NES::SoundCategory::EFFECTS,
                NES::SoundCategory::EFFECTS,
                1.0f, 0.0f, 0.0f);
        const auto muted_master = NES::APU::Mix(
            40, 40, 40, 20, 20,
            NES::SoundCategory::MUSIC, NES::SoundCategory::EFFECTS,
            NES::SoundCategory::MUSIC, NES::SoundCategory::EFFECTS,
            NES::SoundCategory::MUSIC,
            0.0f, 1.0f, 1.0f);
        const auto pulse1_muted_as_effect =
            NES::APU::Mix(
                40, 0, 0, 0, 0,
                NES::SoundCategory::EFFECTS, NES::SoundCategory::MUSIC,
                NES::SoundCategory::MUSIC, NES::SoundCategory::MUSIC,
                NES::SoundCategory::MUSIC,
                1.0f, 0.0f, 0.0f);

        require(music > 0.0f, "music slider should preserve the music channel");
        require(effects > 0.0f, "effects slider should enable effects channels");
        require(std::abs(muted_effects) < 0.000001f,
            "effects slider at zero should silence engine and sound effects");
        require(std::abs(muted_master) < 0.000001f,
            "master slider at zero should silence all channels");
        require(std::abs(pulse1_muted_as_effect) < 0.000001f,
            "effects written to pulse 1 should use the effects slider");
    } catch (const std::exception& error) {
        std::cerr << "audio_mix_tests: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
