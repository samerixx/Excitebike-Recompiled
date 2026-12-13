#include "game/track.h"

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace game {
namespace {

constexpr std::size_t kMinimumSections = 16;
constexpr std::size_t kMaximumSections = 64;
constexpr std::size_t kMaximumFileSize = 4096;
constexpr std::uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

std::uint64_t hash_text(const std::string& text)
{
    auto hash = kFnvOffset;
    for (const unsigned char character : text) {
        hash ^= character;
        hash *= kFnvPrime;
    }
    return hash;
}

std::string checksum_text(std::uint64_t checksum)
{
    std::ostringstream output;
    output << std::uppercase << std::hex << std::setw(16) << std::setfill('0') << checksum;
    return output.str();
}

std::string normalize_newlines(const std::string& text)
{
    std::string normalized;
    normalized.reserve(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] == '\r') {
            if (index + 1 < text.size() && text[index + 1] == '\n') {
                ++index;
            }
            normalized.push_back('\n');
        } else {
            normalized.push_back(text[index]);
        }
    }
    return normalized;
}

int parse_integer(const std::string& text, const std::string& field)
{
    std::size_t parsed = 0;
    int value = 0;
    try {
        value = std::stoi(text, &parsed, 10);
    } catch (const std::exception&) {
        throw std::runtime_error("invalid " + field);
    }
    if (parsed != text.size()) {
        throw std::runtime_error("invalid " + field);
    }
    return value;
}

std::string hex_encode(const std::string& text)
{
    static constexpr char digits[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(text.size() * 2);
    for (const unsigned char character : text) {
        encoded.push_back(digits[character >> 4]);
        encoded.push_back(digits[character & 0x0F]);
    }
    return encoded;
}

unsigned char hex_nibble(char character)
{
    if (character >= '0' && character <= '9') {
        return static_cast<unsigned char>(character - '0');
    }
    character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
    if (character >= 'A' && character <= 'F') {
        return static_cast<unsigned char>(character - 'A' + 10);
    }
    throw std::runtime_error("share code contains non-hexadecimal data");
}

std::string hex_decode(const std::string& encoded)
{
    if (encoded.empty() || (encoded.size() % 2) != 0 || encoded.size() > kMaximumFileSize * 2) {
        throw std::runtime_error("share code has an invalid length");
    }

    std::string decoded;
    decoded.reserve(encoded.size() / 2);
    for (std::size_t index = 0; index < encoded.size(); index += 2) {
        const auto high = hex_nibble(encoded[index]);
        const auto low = hex_nibble(encoded[index + 1]);
        decoded.push_back(static_cast<char>((high << 4) | low));
    }
    return decoded;
}

} // namespace

Track make_default_track()
{
    Track track;
    for (std::size_t index = 0; index < track.sections.size(); ++index) {
        track.sections[index].elevation =
            static_cast<std::int8_t>(static_cast<int>(index / 5) % 3 - 1);
    }
    track.sections[3].obstacle = Obstacle::Bump;
    track.sections[7].obstacle = Obstacle::Ramp;
    track.sections[12].obstacle = Obstacle::Water;
    track.sections[18].obstacle = Obstacle::Bump;
    track.sections[23].obstacle = Obstacle::Ramp;
    track.sections[28].obstacle = Obstacle::Water;
    return track;
}

bool is_valid_track_name(const std::string& name)
{
    if (name.empty() || name.size() > 32 || name.front() == ' ' || name.back() == ' ') {
        return false;
    }
    for (const unsigned char character : name) {
        if (!(std::isalnum(character) || character == ' ' || character == '-' || character == '_')) {
            return false;
        }
    }
    return true;
}

void validate_track(const Track& track)
{
    if (!is_valid_track_name(track.name)) {
        throw std::runtime_error("track name must be 1-32 letters, digits, spaces, hyphens, or underscores");
    }
    if (track.sections.size() < kMinimumSections || track.sections.size() > kMaximumSections) {
        throw std::runtime_error("track must contain between 16 and 64 sections");
    }
    for (const auto& section : track.sections) {
        if (section.elevation < -2 || section.elevation > 2) {
            throw std::runtime_error("track elevation is outside the supported range");
        }
        if (static_cast<unsigned>(section.obstacle) > static_cast<unsigned>(Obstacle::Water)) {
            throw std::runtime_error("track contains an unknown obstacle type");
        }
    }
}

void insert_section(Track& track, std::size_t index)
{
    validate_track(track);
    if (track.sections.size() >= kMaximumSections || index > track.sections.size()) {
        throw std::runtime_error("cannot add a section at this position");
    }
    Section inserted;
    if (!track.sections.empty()) {
        inserted = track.sections[index < track.sections.size() ? index : index - 1];
    }
    track.sections.insert(track.sections.begin() + static_cast<std::ptrdiff_t>(index), inserted);
}

void remove_section(Track& track, std::size_t index)
{
    validate_track(track);
    if (track.sections.size() <= kMinimumSections || index >= track.sections.size()) {
        throw std::runtime_error("cannot remove this section");
    }
    track.sections.erase(track.sections.begin() + static_cast<std::ptrdiff_t>(index));
}

std::string serialize_track(const Track& track)
{
    validate_track(track);
    std::ostringstream payload;
    payload << "EBTRACK/1\n"
            << "NAME " << track.name << '\n'
            << "COUNT " << track.sections.size() << '\n';
    for (const auto& section : track.sections) {
        payload << static_cast<int>(section.elevation) << ' '
                << static_cast<unsigned>(section.obstacle) << '\n';
    }

    const auto body = payload.str();
    return body + "CHECKSUM " + checksum_text(hash_text(body)) + '\n';
}

Track deserialize_track(const std::string& text)
{
    if (text.size() > kMaximumFileSize) {
        throw std::runtime_error("track file is too large");
    }
    const auto normalized = normalize_newlines(text);
    const auto checksum_start = normalized.rfind("CHECKSUM ");
    if (checksum_start == std::string::npos || checksum_start == 0
        || normalized.back() != '\n' || normalized.size() - checksum_start != 26) {
        throw std::runtime_error("track file is incomplete");
    }

    const auto body = normalized.substr(0, checksum_start);
    const auto expected_checksum = normalized.substr(checksum_start + 9, 16);
    std::uint64_t parsed_checksum = 0;
    try {
        std::size_t parsed = 0;
        parsed_checksum = std::stoull(expected_checksum, &parsed, 16);
        if (parsed != expected_checksum.size()) {
            throw std::runtime_error("invalid checksum");
        }
    } catch (const std::exception&) {
        throw std::runtime_error("track checksum is invalid");
    }
    if (hash_text(body) != parsed_checksum) {
        throw std::runtime_error("track checksum does not match");
    }

    std::istringstream input(body);
    std::string line;
    if (!std::getline(input, line) || line != "EBTRACK/1") {
        throw std::runtime_error("unsupported track file version");
    }
    if (!std::getline(input, line) || line.compare(0, 5, "NAME ") != 0) {
        throw std::runtime_error("track file has no name");
    }

    Track track;
    track.name = line.substr(5);
    if (!std::getline(input, line) || line.compare(0, 6, "COUNT ") != 0) {
        throw std::runtime_error("track file has no section count");
    }
    const auto count = parse_integer(line.substr(6), "section count");
    if (count < static_cast<int>(kMinimumSections) || count > static_cast<int>(kMaximumSections)) {
        throw std::runtime_error("track section count is outside the supported range");
    }

    track.sections.clear();
    track.sections.reserve(static_cast<std::size_t>(count));
    for (int index = 0; index < count; ++index) {
        if (!std::getline(input, line)) {
            throw std::runtime_error("track file ends before all sections are read");
        }
        std::istringstream values(line);
        int elevation = 0;
        int obstacle = 0;
        std::string extra;
        if (!(values >> elevation >> obstacle) || (values >> extra)) {
            throw std::runtime_error("track section line is malformed");
        }
        if (elevation < -2 || elevation > 2 || obstacle < 0 || obstacle > 3) {
            throw std::runtime_error("track section value is outside the supported range");
        }
        track.sections.push_back(
            {static_cast<std::int8_t>(elevation), static_cast<Obstacle>(obstacle)});
    }
    if (std::getline(input, line)) {
        throw std::runtime_error("track file contains unexpected data");
    }
    validate_track(track);
    return track;
}

std::string make_share_code(const Track& track)
{
    return "EB1:" + hex_encode(serialize_track(track));
}

Track parse_share_code(const std::string& code)
{
    constexpr char prefix[] = "EB1:";
    if (code.compare(0, sizeof(prefix) - 1, prefix) != 0) {
        throw std::runtime_error("share code must start with EB1:");
    }
    return deserialize_track(hex_decode(code.substr(sizeof(prefix) - 1)));
}

void save_track_file(const std::filesystem::path& path, const Track& track)
{
    if (path.empty()) {
        throw std::runtime_error("track file path is empty");
    }
    const auto contents = serialize_track(track);
    const auto parent = path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }

    auto temporary = path;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            throw std::runtime_error("cannot create temporary track file");
        }
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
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
        throw std::runtime_error("cannot replace track file (Windows error "
            + std::to_string(error) + ")");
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

Track load_track_file(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open track file: " + path.string());
    }

    std::string contents;
    char buffer[512];
    while (input) {
        input.read(buffer, sizeof(buffer));
        contents.append(buffer, static_cast<std::size_t>(input.gcount()));
        if (contents.size() > kMaximumFileSize) {
            throw std::runtime_error("track file is too large");
        }
    }
    if (!input.eof()) {
        throw std::runtime_error("failed while reading track file");
    }
    return deserialize_track(contents);
}

} // namespace game
