#include "nes_track_file.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

nes_track_file::GameRecord sample_game_record()
{
    nes_track_file::GameRecord record{};
    record[1] = 0x17;
    record[2] = 0x01;
    record[3] = 0x00;
    record[4] = 0x01;
    for (std::size_t index = 5; index < record.size(); ++index) {
        record[index] = static_cast<std::uint8_t>(index * 3);
    }
    return record;
}

nes_track_file::CourseData sample_course_data()
{
    nes_track_file::CourseData course{};
    for (std::size_t index = 0; index < course.size(); ++index) {
        course[index] = static_cast<std::uint8_t>(index * 7);
    }
    return course;
}

void write_legacy_file(
    const std::filesystem::path& path,
    const nes_track_file::GameRecord& record)
{
    std::vector<std::uint8_t> contents = {
        'E', 'B', 'N', 'E', 'S', 'T', 'R', 'K'
    };
    contents.insert(contents.end(), record.begin(), record.end());

    std::uint32_t hash = 2166136261U;
    for (const auto byte : contents) {
        hash ^= byte;
        hash *= 16777619U;
    }
    for (unsigned shift = 0; shift < 32; shift += 8) {
        contents.push_back(static_cast<std::uint8_t>(hash >> shift));
    }

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(
        reinterpret_cast<const char*>(contents.data()),
        static_cast<std::streamsize>(contents.size()));
    if (!output) {
        throw std::runtime_error("could not write legacy test file");
    }
}

void test_file_round_trip()
{
    const auto path = std::filesystem::current_path() / "native-track-test.ebtrack";
    try {
        const auto original_record = sample_game_record();
        const auto original_course = sample_course_data();
        nes_track_file::save(path, original_record, original_course);
        const auto loaded = nes_track_file::load(path);
        require(loaded.game_record == original_record, "game record should round-trip exactly");
        require(loaded.course_data == original_course, "course layout should round-trip exactly");
        require(loaded.has_course_data, "new files should include course layout data");
        require(
            std::filesystem::file_size(path) ==
                8 + nes_track_file::kTrackDataSize +
                    nes_track_file::kCourseDataSize + 4,
            "new file should contain the complete course layout");

        std::array<std::uint8_t, 0x800> memory{};
        nes_track_file::restore_to_memory(
            loaded,
            [&memory](std::uint16_t address, std::uint8_t value) {
                memory[address] = value;
            });
        for (std::size_t index = 0; index < original_record.size(); ++index) {
            require(
                memory[0x0060 + index] == original_record[index],
                "game record should be restored to its original RAM buffer");
        }
        for (std::size_t index = 0; index < 3; ++index) {
            require(
                memory[0x05A0 + index] == original_record[5 + index],
                "saved design attributes should be restored to game RAM");
        }
        for (std::size_t index = 0; index < 4; ++index) {
            require(
                memory[0x05C3 + index] == original_record[8 + index],
                "saved course settings should be restored to game RAM");
        }
        for (std::size_t index = 0; index < original_course.size(); ++index) {
            require(
                memory[0x05E0 + index] == original_course[index] &&
                    memory[0x06E0 + index] == original_course[index],
                "course layout should be restored to both game buffers");
        }
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        throw;
    }
    std::filesystem::remove(path);
}

void test_legacy_record_file_is_recognized()
{
    const auto path = std::filesystem::current_path() / "native-track-legacy-test.ebtrack";
    try {
        const auto original_record = sample_game_record();
        write_legacy_file(path, original_record);
        const auto loaded = nes_track_file::load(path);
        require(loaded.game_record == original_record, "legacy record should still load");
        require(!loaded.has_course_data, "legacy files must be identified as missing course data");
        std::array<std::uint8_t, 0x800> memory{};
        memory[0x05E0] = 0xA5;
        nes_track_file::restore_to_memory(
            loaded,
            [&memory](std::uint16_t address, std::uint8_t value) {
                memory[address] = value;
            });
        require(
            memory[0x05E0] == 0xA5,
            "legacy records must not overwrite an unavailable course layout");
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        throw;
    }
    std::filesystem::remove(path);
}

void test_corrupt_file_rejected()
{
    const auto path = std::filesystem::current_path() / "native-track-corrupt-test.ebtrack";
    try {
        nes_track_file::save(path, sample_game_record(), sample_course_data());
        std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
        file.seekp(12);
        const char changed = '\x7F';
        file.write(&changed, 1);
        file.close();

        bool rejected = false;
        try {
            (void)nes_track_file::load(path);
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        require(rejected, "corrupt track data should fail its checksum");
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        throw;
    }
    std::filesystem::remove(path);
}

void test_invalid_game_record_rejected()
{
    const auto path = std::filesystem::current_path() / "native-track-invalid-test.ebtrack";
    auto invalid_record = sample_game_record();
    invalid_record[1] = 0;

    bool rejected = false;
    try {
        nes_track_file::save(path, invalid_record, sample_course_data());
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    require(rejected, "records without the game's signature should be rejected");
    require(!std::filesystem::exists(path), "invalid records should not create a track file");
}

} // namespace

int main()
{
    try {
        test_file_round_trip();
        test_legacy_record_file_is_recognized();
        test_corrupt_file_rejected();
        test_invalid_game_record_rejected();
    } catch (const std::exception& error) {
        std::cerr << "nes_track_file_tests: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Native track file tests passed.\n";
    return 0;
}
