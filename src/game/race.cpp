#include "game/race.h"

#include <algorithm>
#include <cmath>

namespace game {

void reset_race(RaceState& state)
{
    state = RaceState{};
}

void advance_race(RaceState& state, const Track& track, const RaceControls& controls)
{
    if (state.finished || track.sections.empty()) {
        return;
    }

    if (state.crash_frames > 0) {
        --state.crash_frames;
        state.speed = 0;
        if (state.crash_frames == 0) {
            state.speed = 1.5;
        }
        return;
    }

    if (controls.jump_pressed && state.jump_frames == 0) {
        state.jump_frames = 22;
    }

    if (state.jump_frames > 0) {
        --state.jump_frames;
    }

    if (controls.brake) {
        state.speed -= 0.16;
        state.heat = std::max(0, state.heat - 2);
    } else if (controls.turbo && !state.overheated) {
        state.speed += 0.13;
        state.heat = std::min(100, state.heat + 2);
    } else if (controls.accelerate) {
        state.speed += 0.07;
        state.heat = std::max(0, state.heat - 1);
    } else {
        state.speed -= 0.025;
        state.heat = std::max(0, state.heat - 1);
    }

    if (state.heat >= 100) {
        state.overheated = true;
    } else if (state.heat <= 35) {
        state.overheated = false;
    }
    state.speed = std::clamp(state.speed, 0.0, 10.0);
    const auto previous_section = state.last_section;
    state.distance += state.speed;
    const auto current_section = static_cast<int>(state.distance / kSectionWidth);

    if (current_section >= static_cast<int>(track.sections.size())) {
        state.finished = true;
        state.speed = 0;
        return;
    }

    if (current_section != previous_section && current_section >= 0) {
        const auto obstacle = track.sections[static_cast<std::size_t>(current_section)].obstacle;
        if (obstacle == Obstacle::Ramp) {
            state.jump_frames = std::max(state.jump_frames, 18);
        } else if (obstacle == Obstacle::Bump && state.jump_frames == 0) {
            state.speed *= 0.55;
        } else if (obstacle == Obstacle::Water && state.jump_frames == 0) {
            state.speed = 0;
            state.crash_frames = 36;
        }
        state.last_section = current_section;
    }
}

} // namespace game
