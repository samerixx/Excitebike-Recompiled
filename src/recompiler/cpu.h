#pragma once

#include <array>
#include <cstdint>
#include <functional>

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
    std::uint16_t instruction_address = 0;
    std::uint32_t native_call_depth = 0;
    std::uint64_t cycles = 0;
    int skip_cycles = 0;
    bool halted = false;
    bool pending_nmi = false;
    bool pending_irq = false;
    std::array<std::uint8_t, 0x10000> memory{};
    std::function<std::uint8_t(std::uint16_t)> read_handler;
    std::function<void(std::uint16_t, std::uint8_t)> write_handler;
    std::function<bool(std::uint16_t)> instruction_hook;

    void reset(std::uint16_t reset_address);
    bool get_flag(std::uint8_t flag) const;
    void set_flag(std::uint8_t flag, bool enabled);
    void set_nz(std::uint8_t value);
    void set_bus(
        std::function<std::uint8_t(std::uint16_t)> read,
        std::function<void(std::uint16_t, std::uint8_t)> write);
    std::uint8_t read(std::uint16_t address) const;
    std::uint16_t read_zero_page_word(std::uint8_t address) const;
    void write(std::uint16_t address, std::uint8_t value);
    void push_stack(std::uint8_t value);
    std::uint8_t pull_stack();
    void jsr(std::uint16_t target, std::uint16_t return_address);
    std::uint16_t rts();
    std::uint16_t rti();
    void return_from_subroutine(bool carry);
    void request_nmi();
    void set_irq_line(bool pending);
    void service_nmi();
    void service_irq();
    void add_page_cross_cycle(std::uint16_t base, std::uint16_t address);
    void pull_status();
    void bit(std::uint8_t value);
    void shift_left(std::uint8_t& value);
    void shift_right(std::uint8_t& value);
    void rotate_left(std::uint8_t& value);
    void rotate_right(std::uint8_t& value);
    void increment(std::uint8_t& value);
    void decrement(std::uint8_t& value);
    std::uint16_t indirect_jump(std::uint16_t pointer) const;
    void adc(std::uint8_t value);
    void sbc(std::uint8_t value);
    void compare(std::uint8_t lhs, std::uint8_t rhs);
};
