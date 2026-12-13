#pragma once

#include "game/track.h"

namespace game {

struct RaceControls {
    bool accelerate = false;
    bool brake = false;
    bool turbo = false;
    bool jump_pressed = false;
};

struct RaceState {
    double speed = 0;
    double distance = 0;
    int heat = 0;
    int jump_frames = 0;
    int crash_frames = 0;
    int last_section = -1;
    bool overheated = false;
    bool finished = false;
};

constexpr double kSectionWidth = 96.0;
void reset_race(RaceState& state);
void advance_race(RaceState& state, const Track& track, const RaceControls& controls);

} // namespace game
