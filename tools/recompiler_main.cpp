#include "recompiler/recompiler.h"

#include <cstdint>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::uint16_t parse_address(const std::string& value, const std::string& option)
{
    std::size_t parsed = 0;
    const auto address = std::stoul(value, &parsed, 0);
    if (parsed != value.size() || address > 0xFFFFUL) {
        throw std::runtime_error(option + " must be a 16-bit address");
    }
    return static_cast<std::uint16_t>(address);
}

std::vector<std::uint8_t> read_hex_bytes(const std::string& path)
{
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open input file: " + path);
    }

    std::vector<std::uint8_t> bytes;
    std::string token;
    while (input >> token) {
        if (!token.empty() && token[0] == '#') {
            std::string rest;
            std::getline(input, rest);
            continue;
        }

        std::size_t parsed = 0;
        const auto value = std::stoul(token, &parsed, 16);
        if (parsed != token.size() || value > 0xFFUL) {
            throw std::runtime_error("invalid byte in input: " + token);
        }
        bytes.push_back(static_cast<std::uint8_t>(value));
    }
    if (!input.eof()) {
        throw std::runtime_error("failed while reading input file: " + path);
    }
    return bytes;
}

struct RomProgram {
    std::vector<std::uint8_t> bytes;
    std::uint16_t origin;
    std::uint16_t entry;
};

RomProgram read_ines_rom(const std::string& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open ROM: " + path);
    }

    const std::vector<std::uint8_t> file(
        std::istreambuf_iterator<char>(input), {});
    if (file.size() < 16 || file[0] != 'N' || file[1] != 'E'
        || file[2] != 'S' || file[3] != 0x1A) {
        throw std::runtime_error("invalid iNES ROM header: " + path);
    }
    const auto mapper = static_cast<std::uint8_t>(
        (file[6] >> 4) | (file[7] & 0xF0));
    if (mapper != 0) {
        throw std::runtime_error("static ROM loading currently supports mapper 0 only");
    }

    const std::size_t program_size =
        static_cast<std::size_t>(file[4]) * 16 * 1024;
    if (program_size != 16 * 1024 && program_size != 32 * 1024) {
        throw std::runtime_error("mapper 0 ROM must contain 16KB or 32KB of PRG data");
    }
    const std::size_t trainer_size = (file[6] & 0x04) != 0 ? 512 : 0;
    const std::size_t program_offset = 16 + trainer_size;
    if (program_offset + program_size > file.size()) {
        throw std::runtime_error("ROM is truncated before its PRG data ends");
    }

    std::vector<std::uint8_t> program(
        file.begin() + static_cast<std::ptrdiff_t>(program_offset),
        file.begin() + static_cast<std::ptrdiff_t>(program_offset + program_size));
    const std::uint16_t origin =
        program_size == 16 * 1024 ? 0xC000 : 0x8000;
    const auto entry = static_cast<std::uint16_t>(
        program[program_size - 4]
        | (static_cast<std::uint16_t>(program[program_size - 3]) << 8));
    if (entry < origin) {
        throw std::runtime_error("ROM reset vector is outside its PRG address range");
    }
    return {std::move(program), origin, entry};
}

std::vector<std::uint16_t> read_code_entries(const std::string& path)
{
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot open code map: " + path);
    }

    std::vector<std::uint16_t> entries;
    std::string line;
    while (std::getline(input, line)) {
        const auto bank = line.find("00:");
        if (bank == std::string::npos || bank + 8 > line.size()
            || line[bank + 7] != ':') {
            continue;
        }

        int byte_count = 0;
        bool found_mnemonic = false;
        std::istringstream tokens(line.substr(bank + 8));
        std::string token;
        while (tokens >> token) {
            if (token.size() == 3
                && std::isupper(static_cast<unsigned char>(token[0]))
                && std::isupper(static_cast<unsigned char>(token[1]))
                && std::isupper(static_cast<unsigned char>(token[2]))) {
                found_mnemonic = byte_count > 0;
                break;
            }
            if (token.size() == 2
                && std::isxdigit(static_cast<unsigned char>(token[0]))
                && std::isxdigit(static_cast<unsigned char>(token[1]))) {
                ++byte_count;
                continue;
            }
            break;
        }
        if (!found_mnemonic) {
            continue;
        }
        entries.push_back(static_cast<std::uint16_t>(
            std::stoul(line.substr(bank + 3, 4), nullptr, 16)));
    }
    if (!input.eof()) {
        throw std::runtime_error("failed while reading code map: " + path);
    }
    if (entries.empty()) {
        throw std::runtime_error("code map contains no instructions: " + path);
    }

    std::sort(entries.begin(), entries.end());
    entries.erase(std::unique(entries.begin(), entries.end()), entries.end());
    return entries;
}

} // namespace

int main(int argc, char** argv)
{
    std::string input_path;
    std::string rom_path;
    std::string output_path;
    std::string origin_text;
    std::string entry_text;
    std::string seed_asm_path;
    std::string function_name = "run_recompiled";
    bool single_step = false;

    try {
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--single-step") {
                single_step = true;
                continue;
            }
            if (i + 1 >= argc) {
                throw std::runtime_error("missing value for " + option);
            }
            const std::string value = argv[++i];
            if (option == "--input") {
                input_path = value;
            } else if (option == "--rom") {
                rom_path = value;
            } else if (option == "--output") {
                output_path = value;
            } else if (option == "--origin") {
                origin_text = value;
            } else if (option == "--entry") {
                entry_text = value;
            } else if (option == "--seed-asm") {
                seed_asm_path = value;
            } else if (option == "--function") {
                function_name = value;
            } else {
                throw std::runtime_error("unknown option: " + option);
            }
        }
        if (output_path.empty()
            || (rom_path.empty()
                && (input_path.empty() || origin_text.empty() || entry_text.empty()))
            || (!rom_path.empty() && !input_path.empty())) {
            throw std::runtime_error(
                "usage: nes_recompiler (--input bytes.hex --origin ADDRESS --entry ADDRESS "
                "| --rom game.nes) --output file.cpp [--seed-asm disassembly.asm]");
        }

        std::vector<std::uint8_t> bytes;
        std::uint16_t origin = 0;
        std::uint16_t entry = 0;
        if (rom_path.empty()) {
            bytes = read_hex_bytes(input_path);
            origin = parse_address(origin_text, "--origin");
            entry = parse_address(entry_text, "--entry");
        } else {
            auto rom = read_ines_rom(rom_path);
            bytes = std::move(rom.bytes);
            origin = rom.origin;
            entry = rom.entry;
        }
        const auto additional_entries = seed_asm_path.empty()
            ? std::vector<std::uint16_t>{}
            : read_code_entries(seed_asm_path);
        const auto source = Recompiler::translate(
            bytes,
            origin,
            entry,
            function_name,
            additional_entries,
            single_step);
        std::ofstream output(output_path, std::ios::trunc);
        if (!output) {
            throw std::runtime_error("cannot open output file: " + output_path);
        }
        output << source;
        if (!output) {
            throw std::runtime_error("failed while writing output file: " + output_path);
        }
    } catch (const std::exception& error) {
        std::cerr << "nes_recompiler: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
