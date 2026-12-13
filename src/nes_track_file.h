#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>

namespace nes_track_file {

constexpr std::size_t kTrackDataSize = 64;
constexpr std::size_t kCourseDataSize = 256;
using GameRecord = std::array<std::uint8_t, kTrackDataSize>;
using CourseData = std::array<std::uint8_t, kCourseDataSize>;

struct TrackFile {
    GameRecord game_record{};
    CourseData course_data{};
    bool has_course_data = false;
};

void save(
    const std::filesystem::path& path,
    const GameRecord& game_record,
    const CourseData& course_data);
TrackFile load(const std::filesystem::path& path);
void restore_to_memory(
    const TrackFile& track,
    const std::function<void(std::uint16_t, std::uint8_t)>& write_memory);

} // namespace nes_track_file
