#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace game {

enum class Obstacle : std::uint8_t {
    None = 0,
    Bump = 1,
    Ramp = 2,
    Water = 3,
};

struct Section {
    std::int8_t elevation = 0;
    Obstacle obstacle = Obstacle::None;
};

struct Track {
    std::string name = "CUSTOM TRACK";
    std::vector<Section> sections = std::vector<Section>(32);
};

Track make_default_track();
bool is_valid_track_name(const std::string& name);
void validate_track(const Track& track);
void insert_section(Track& track, std::size_t index);
void remove_section(Track& track, std::size_t index);
std::string serialize_track(const Track& track);
Track deserialize_track(const std::string& text);
std::string make_share_code(const Track& track);
Track parse_share_code(const std::string& code);
void save_track_file(const std::filesystem::path& path, const Track& track);
Track load_track_file(const std::filesystem::path& path);

} // namespace game
