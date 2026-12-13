#include "nes_track_file.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace nes_track_file {
namespace {

constexpr std::array<std::uint8_t, 8> kMagic = {
    'E', 'B', 'N', 'E', 'S', 'T', 'R', 'K'
};
constexpr std::uint32_t kFnvOffset = 2166136261U;
constexpr std::uint32_t kFnvPrime = 16777619U;
constexpr std::size_t kHeaderSize = kMagic.size();
constexpr std::size_t kChecksumSize = sizeof(std::uint32_t);
constexpr std::size_t kLegacyFileSize = kHeaderSize + kTrackDataSize + kChecksumSize;
constexpr std::size_t kFileSize =
    kHeaderSize + kTrackDataSize + kCourseDataSize + kChecksumSize;

std::uint32_t checksum(const std::uint8_t* data, std::size_t size)
{
    auto hash = kFnvOffset;
    for (std::size_t index = 0; index < size; ++index) {
        hash ^= data[index];
        hash *= kFnvPrime;
    }
    return hash;
}

void validate_game_track(const GameRecord& track)
{
    constexpr GameRecord::value_type signature[] = {0x17, 0x01, 0x00, 0x01};
    constexpr std::size_t signature_offset = 1;
    for (std::size_t index = 0; index < std::size(signature); ++index) {
        if (track[signature_offset + index] != signature[index]) {
            throw std::runtime_error("file is not a valid Excitebike Design track");
        }
    }
}

std::vector<std::uint8_t> encode(
    const GameRecord& game_record,
    const CourseData& course_data)
{
    validate_game_track(game_record);
    std::vector<std::uint8_t> file;
    file.reserve(kFileSize);
    file.insert(file.end(), kMagic.begin(), kMagic.end());
    file.insert(file.end(), game_record.begin(), game_record.end());
    file.insert(file.end(), course_data.begin(), course_data.end());
    const auto hash = checksum(file.data(), file.size());
    for (unsigned shift = 0; shift < 32; shift += 8) {
        file.push_back(static_cast<std::uint8_t>(hash >> shift));
    }
    return file;
}

} // namespace

void save(
    const std::filesystem::path& path,
    const GameRecord& game_record,
    const CourseData& course_data)
{
    if (path.empty()) {
        throw std::runtime_error("track file path is empty");
    }

    const auto contents = encode(game_record, course_data);
    auto temporary = path;
    temporary += L".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            throw std::runtime_error("cannot create track file");
        }
        output.write(
            reinterpret_cast<const char*>(contents.data()),
            static_cast<std::streamsize>(contents.size()));
        output.close();
        if (!output) {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw std::runtime_error("failed to write track file");
        }
    }

#ifdef _WIN32
    if (!MoveFileExW(
            temporary.c_str(),
            path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const auto error = GetLastError();
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw std::runtime_error(
            "cannot replace track file (Windows error " + std::to_string(error) + ")");
    }
#else
    if (std::rename(temporary.string().c_str(), path.string().c_str()) != 0) {
        const auto error = errno;
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw std::system_error(error, std::generic_category(), "cannot replace track file");
    }
#endif
}

TrackFile load(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open track file");
    }

    std::vector<std::uint8_t> contents(
        (std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());
    if (input.bad()) {
        throw std::runtime_error("failed while reading track file");
    }
    if (contents.size() != kLegacyFileSize && contents.size() != kFileSize) {
        throw std::runtime_error("track file has an invalid size");
    }
    if (!std::equal(kMagic.begin(), kMagic.end(), contents.begin())) {
        throw std::runtime_error("unsupported Excitebike track file");
    }

    const auto payload_end = contents.size() - kChecksumSize;
    const auto expected_checksum =
        static_cast<std::uint32_t>(contents[payload_end]) |
        (static_cast<std::uint32_t>(contents[payload_end + 1]) << 8) |
        (static_cast<std::uint32_t>(contents[payload_end + 2]) << 16) |
        (static_cast<std::uint32_t>(contents[payload_end + 3]) << 24);
    if (checksum(contents.data(), payload_end) != expected_checksum) {
        throw std::runtime_error("track file checksum does not match");
    }

    TrackFile track{};
    std::copy(
        contents.begin() + static_cast<std::ptrdiff_t>(kHeaderSize),
        contents.begin() + static_cast<std::ptrdiff_t>(kHeaderSize + kTrackDataSize),
        track.game_record.begin());
    validate_game_track(track.game_record);
    if (contents.size() == kFileSize) {
        std::copy(
            contents.begin() + static_cast<std::ptrdiff_t>(kHeaderSize + kTrackDataSize),
            contents.begin() + static_cast<std::ptrdiff_t>(payload_end),
            track.course_data.begin());
        track.has_course_data = true;
    }
    return track;
}

void restore_to_memory(
    const TrackFile& track,
    const std::function<void(std::uint16_t, std::uint8_t)>& write_memory)
{
    for (std::size_t index = 0; index < track.game_record.size(); ++index) {
        write_memory(
            static_cast<std::uint16_t>(0x0060 + index),
            track.game_record[index]);
    }
    for (std::size_t index = 0; index < 3; ++index) {
        write_memory(
            static_cast<std::uint16_t>(0x05A0 + index),
            track.game_record[5 + index]);
    }
    for (std::size_t index = 0; index < 4; ++index) {
        write_memory(
            static_cast<std::uint16_t>(0x05C3 + index),
            track.game_record[8 + index]);
    }
    if (track.has_course_data) {
        for (std::size_t index = 0; index < track.course_data.size(); ++index) {
            const auto address = static_cast<std::uint16_t>(index);
            write_memory(static_cast<std::uint16_t>(0x05E0 + address), track.course_data[index]);
            write_memory(static_cast<std::uint16_t>(0x06E0 + address), track.course_data[index]);
        }
    }
}

} // namespace nes_track_file
