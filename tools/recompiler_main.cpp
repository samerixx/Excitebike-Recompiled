#include "recompiler/recompiler.h"

#include <cstdint>
#include <fstream>
#include <iostream>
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

} // namespace

int main(int argc, char** argv)
{
    std::string input_path;
    std::string output_path;
    std::string origin_text;
    std::string entry_text;
    std::string function_name = "run_recompiled";

    try {
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            if (i + 1 >= argc) {
                throw std::runtime_error("missing value for " + option);
            }
            const std::string value = argv[++i];
            if (option == "--input") {
                input_path = value;
            } else if (option == "--output") {
                output_path = value;
            } else if (option == "--origin") {
                origin_text = value;
            } else if (option == "--entry") {
                entry_text = value;
            } else if (option == "--function") {
                function_name = value;
            } else {
                throw std::runtime_error("unknown option: " + option);
            }
        }
        if (input_path.empty() || output_path.empty() || origin_text.empty() || entry_text.empty()) {
            throw std::runtime_error(
                "usage: nes_recompiler --input bytes.hex --origin ADDRESS --entry ADDRESS --output file.cpp");
        }

        const auto bytes = read_hex_bytes(input_path);
        const auto source = Recompiler::translate(
            bytes,
            parse_address(origin_text, "--origin"),
            parse_address(entry_text, "--entry"),
            function_name);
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
