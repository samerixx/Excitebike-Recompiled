#pragma once

#include <cstdint>
#include <string>
#include <vector>

class Recompiler {
public:
    static std::string translate(
        const std::vector<std::uint8_t>& code,
        std::uint16_t origin,
        std::uint16_t entry,
        const std::string& function_name = "run_recompiled",
        const std::vector<std::uint16_t>& additional_entries = {},
        bool single_step = false);
};
