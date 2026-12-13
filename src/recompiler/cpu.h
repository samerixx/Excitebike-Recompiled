#pragma once

#include <array>
#include <cstdint>

struct Cpu {
    static constexpr std::uint8_t CarryFlag = 0x01;
    static constexpr std::uint8_t ZeroFlag = 0x02;
    static constexpr std::uint8_t InterruptDisableFlag = 0x04;
    static constexpr std::uint8_t DecimalFlag = 0x08;
    static constexpr std::uint8_t BreakFlag = 0x10;
    static constexpr std::uint8_t UnusedFlag = 0x20;
    static constexpr std::uint8_t OverflowFlag = 0x40;
    static constexpr std::uint8_t NegativeFlag = 0x80;

    std::uint8_t a = 0;
    std::uint8_t x = 0;
    std::uint8_t y = 0;
    std::uint8_t sp = 0xFD;
    std::uint8_t status = UnusedFlag;
    std::uint16_t pc = 0;
    bool halted = false;
    std::array<std::uint8_t, 0x10000> memory{};

    bool get_flag(std::uint8_t flag) const;
    void set_flag(std::uint8_t flag, bool enabled);
    void set_nz(std::uint8_t value);
    std::uint8_t read(std::uint16_t address) const;
    void write(std::uint16_t address, std::uint8_t value);
    void adc(std::uint8_t value);
    void compare(std::uint8_t lhs, std::uint8_t rhs);
};
