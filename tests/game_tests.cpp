#include "game/race.h"
#include "game/track.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void test_track_file_and_share_code_roundtrip()
{
    auto track = game::make_default_track();
    track.name = "Harbor Run 2";
    track.sections[5].elevation = -2;
    track.sections[5].obstacle = game::Obstacle::Water;

    const auto text = game::serialize_track(track);
    const auto restored = game::deserialize_track(text);
    require(restored.name == track.name, "track name should survive file serialization");
    require(restored.sections.size() == track.sections.size(), "section count should survive file serialization");
    require(restored.sections[5].elevation == -2, "section height should survive file serialization");
    require(restored.sections[5].obstacle == game::Obstacle::Water, "obstacle should survive file serialization");

    const auto pasted = game::parse_share_code(game::make_share_code(track));
    require(pasted.name == track.name && pasted.sections[5].obstacle == game::Obstacle::Water,
        "share code should round-trip a complete track");

    std::string windows_text;
    for (const char character : text) {
        if (character == '\n') {
            windows_text.push_back('\r');
        }
        windows_text.push_back(character);
    }
    require(game::deserialize_track(windows_text).name == track.name,
        "Windows line endings should preserve a shared track file");
}

void test_track_checksum_and_validation()
{
    auto text = game::serialize_track(game::make_default_track());
    const auto name_start = text.find("NAME ");
    text[name_start + 5] = text[name_start + 5] == 'X' ? 'Y' : 'X';

    bool checksum_rejected = false;
    try {
        game::deserialize_track(text);
    } catch (const std::runtime_error&) {
        checksum_rejected = true;
    }
    require(checksum_rejected, "modified track data should fail its checksum");

    bool name_rejected = false;
    try {
        auto invalid = game::make_default_track();
        invalid.name = "../invalid";
        game::serialize_track(invalid);
    } catch (const std::runtime_error&) {
        name_rejected = true;
    }
    require(name_rejected, "unsafe track names should be rejected");
}

void test_file_save_and_load()
{
    const auto path = std::filesystem::current_path() / "roundtrip-test.ebtrack";
    try {
        auto track = game::make_default_track();
        track.name = "Saved Track";
        game::save_track_file(path, track);
        track.sections[7].obstacle = game::Obstacle::None;
        game::save_track_file(path, track);
        const auto loaded = game::load_track_file(path);
        require(loaded.name == track.name, "saved file should reload its track name");
        require(loaded.sections[7].obstacle == game::Obstacle::None,
            "saving over an existing file should atomically update section content");
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        throw;
    }
    std::filesystem::remove(path);
}

void test_editor_section_limits()
{
    auto track = game::make_default_track();
    const auto original_size = track.sections.size();
    game::insert_section(track, 4);
    require(track.sections.size() == original_size + 1, "editor should insert a track section");
    game::remove_section(track, 4);
    require(track.sections.size() == original_size, "editor should remove a track section");

    bool minimum_rejected = false;
    try {
        while (track.sections.size() > 16) {
            game::remove_section(track, track.sections.size() - 1);
        }
        game::remove_section(track, 0);
    } catch (const std::runtime_error&) {
        minimum_rejected = true;
    }
    require(minimum_rejected, "editor should preserve the minimum track length");

    track.sections.resize(64);
    bool maximum_rejected = false;
    try {
        game::insert_section(track, track.sections.size());
    } catch (const std::runtime_error&) {
        maximum_rejected = true;
    }
    require(maximum_rejected, "editor should preserve the maximum track length");
}

void test_race_acceleration_and_obstacles()
{
    auto track = game::make_default_track();
    for (auto& section : track.sections) {
        section.obstacle = game::Obstacle::None;
    }

    game::RaceState race;
    const game::RaceControls accelerate{true, false, false, false};
    for (int frame = 0; frame < 20; ++frame) {
        game::advance_race(race, track, accelerate);
    }
    require(race.speed > 0 && race.distance > 0, "accelerating should move the bike forward");

    track.sections[1].obstacle = game::Obstacle::Water;
    race.distance = 95;
    race.speed = 4;
    race.last_section = 0;
    game::advance_race(race, track, {});
    require(race.crash_frames > 0 && race.speed == 0, "water should crash a rider who does not jump");

    race = {};
    race.distance = 95;
    race.speed = 4;
    race.last_section = 0;
    race.jump_frames = 10;
    game::advance_race(race, track, {});
    require(race.crash_frames == 0, "a jump should clear the water obstacle safely");

    track.sections[1].obstacle = game::Obstacle::Ramp;
    race = {};
    race.distance = 95;
    race.speed = 4;
    race.last_section = 0;
    game::advance_race(race, track, {});
    require(race.jump_frames > 0, "a ramp should launch the bike");
}

void test_race_finish_and_reset()
{
    auto track = game::make_default_track();
    game::RaceState race;
    race.distance = track.sections.size() * game::kSectionWidth - 0.1;
    race.speed = 1;
    race.last_section = static_cast<int>(track.sections.size()) - 1;
    game::advance_race(race, track, {});
    require(race.finished, "crossing the final section should finish the race");

    game::reset_race(race);
    require(!race.finished && race.distance == 0 && race.speed == 0,
        "reset should return the race to its initial state");
}

} // namespace

int main()
{
    try {
        test_track_file_and_share_code_roundtrip();
        test_track_checksum_and_validation();
        test_file_save_and_load();
        test_editor_section_limits();
        test_race_acceleration_and_obstacles();
        test_race_finish_and_reset();
    } catch (const std::exception& error) {
        std::cerr << "game_tests: " << error.what() << '\n';
        return 1;
    }

    std::cout << "All game tests passed.\n";
    return 0;
}
