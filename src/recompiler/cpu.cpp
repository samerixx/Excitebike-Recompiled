#include "recompiler/cpu.h"

#include <utility>

void Cpu::reset(std::uint16_t reset_address)
{
    a = 0;
    x = 0;
    y = 0;
    sp = 0xFD;
    status = static_cast<std::uint8_t>(UnusedFlag | InterruptDisableFlag);
    pc = reset_address;
    instruction_address = reset_address;
    native_call_depth = 0;
    cycles = 0;
    skip_cycles = 0;
    halted = false;
    pending_nmi = false;
    pending_irq = false;
}

bool Cpu::get_flag(std::uint8_t flag) const
{
    return (status & flag) != 0;
}

void Cpu::set_flag(std::uint8_t flag, bool enabled)
{
    if (enabled) {
        status = static_cast<std::uint8_t>(status | flag);
    } else {
        status = static_cast<std::uint8_t>(status & ~flag);
    }
}

void Cpu::set_nz(std::uint8_t value)
{
    set_flag(ZeroFlag, value == 0);
    set_flag(NegativeFlag, (value & NegativeFlag) != 0);
}

void Cpu::set_bus(
    std::function<std::uint8_t(std::uint16_t)> read_handler,
    std::function<void(std::uint16_t, std::uint8_t)> write_handler)
{
    this->read_handler = std::move(read_handler);
    this->write_handler = std::move(write_handler);
}

std::uint8_t Cpu::read(std::uint16_t address) const
{
    if (read_handler) {
        return read_handler(address);
    }
    return memory[address];
}

std::uint16_t Cpu::read_zero_page_word(std::uint8_t address) const
{
    const auto low = read(address);
    const auto high = read(static_cast<std::uint8_t>(address + 1));
    return static_cast<std::uint16_t>(
        low | (static_cast<std::uint16_t>(high) << 8));
}

void Cpu::write(std::uint16_t address, std::uint8_t value)
{
    if (write_handler) {
        write_handler(address, value);
        return;
    }
    memory[address] = value;
}

void Cpu::push_stack(std::uint8_t value)
{
    write(static_cast<std::uint16_t>(0x0100 | sp), value);
    sp = static_cast<std::uint8_t>(sp - 1);
}

std::uint8_t Cpu::pull_stack()
{
    sp = static_cast<std::uint8_t>(sp + 1);
    return read(static_cast<std::uint16_t>(0x0100 | sp));
}

void Cpu::jsr(std::uint16_t target, std::uint16_t return_address)
{
    push_stack(static_cast<std::uint8_t>(return_address >> 8));
    push_stack(static_cast<std::uint8_t>(return_address));
    pc = target;
    ++native_call_depth;
}

std::uint16_t Cpu::rts()
{
    const auto low = pull_stack();
    const auto high = pull_stack();
    if (native_call_depth > 0) {
        --native_call_depth;
    }
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(high) << 8) | low) + 1;
}

void Cpu::return_from_subroutine(bool carry)
{
    pc = rts();
    set_flag(CarryFlag, carry);
}

std::uint16_t Cpu::rti()
{
    pull_status();
    const auto low = pull_stack();
    const auto high = pull_stack();
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(high) << 8) | low);
}

void Cpu::request_nmi()
{
    pending_nmi = true;
}

void Cpu::set_irq_line(bool pending)
{
    pending_irq = pending;
}

void Cpu::service_nmi()
{
    push_stack(static_cast<std::uint8_t>(pc >> 8));
    push_stack(static_cast<std::uint8_t>(pc));
    push_stack(static_cast<std::uint8_t>((status | UnusedFlag) & ~BreakFlag));
    set_flag(InterruptDisableFlag, true);
    pc = static_cast<std::uint16_t>(read(0xFFFA)
        | (static_cast<std::uint16_t>(read(0xFFFB)) << 8));
    pending_nmi = false;
    skip_cycles += 7;
}

void Cpu::service_irq()
{
    push_stack(static_cast<std::uint8_t>(pc >> 8));
    push_stack(static_cast<std::uint8_t>(pc));
    push_stack(static_cast<std::uint8_t>((status | UnusedFlag) & ~BreakFlag));
    set_flag(InterruptDisableFlag, true);
    pc = static_cast<std::uint16_t>(read(0xFFFE)
        | (static_cast<std::uint16_t>(read(0xFFFF)) << 8));
    skip_cycles += 7;
}

void Cpu::add_page_cross_cycle(std::uint16_t base, std::uint16_t address)
{
    if ((base & 0xFF00) != (address & 0xFF00)) {
        ++skip_cycles;
    }
}

void Cpu::pull_status()
{
    status = static_cast<std::uint8_t>(
        (pull_stack() | UnusedFlag) & ~BreakFlag);
}

void Cpu::bit(std::uint8_t value)
{
    set_flag(ZeroFlag, (a & value) == 0);
    set_flag(NegativeFlag, (value & NegativeFlag) != 0);
    set_flag(OverflowFlag, (value & OverflowFlag) != 0);
}

void Cpu::shift_left(std::uint8_t& value)
{
    set_flag(CarryFlag, (value & NegativeFlag) != 0);
    value = static_cast<std::uint8_t>(value << 1);
    set_nz(value);
}

void Cpu::shift_right(std::uint8_t& value)
{
    set_flag(CarryFlag, (value & CarryFlag) != 0);
    value = static_cast<std::uint8_t>(value >> 1);
    set_nz(value);
}

void Cpu::rotate_left(std::uint8_t& value)
{
    const auto carry = get_flag(CarryFlag) ? 1U : 0U;
    set_flag(CarryFlag, (value & NegativeFlag) != 0);
    value = static_cast<std::uint8_t>((value << 1) | carry);
    set_nz(value);
}

void Cpu::rotate_right(std::uint8_t& value)
{
    const auto carry = get_flag(CarryFlag) ? 0x80U : 0U;
    set_flag(CarryFlag, (value & CarryFlag) != 0);
    value = static_cast<std::uint8_t>((value >> 1) | carry);
    set_nz(value);
}

void Cpu::increment(std::uint8_t& value)
{
    value = static_cast<std::uint8_t>(value + 1);
    set_nz(value);
}

void Cpu::decrement(std::uint8_t& value)
{
    value = static_cast<std::uint8_t>(value - 1);
    set_nz(value);
}

std::uint16_t Cpu::indirect_jump(std::uint16_t pointer) const
{
    const auto low = read(pointer);
    const auto high_address = static_cast<std::uint16_t>(
        (pointer & 0xFF00) | static_cast<std::uint8_t>(pointer + 1));
    const auto high = read(high_address);
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(high) << 8) | low);
}

void Cpu::adc(std::uint8_t value)
{
    const auto old_a = a;
    const auto carry = get_flag(CarryFlag) ? 1U : 0U;
    const auto sum = static_cast<unsigned>(old_a) + value + carry;
    const auto result = static_cast<std::uint8_t>(sum);

    set_flag(CarryFlag, sum > 0xFFU);
    set_flag(OverflowFlag, ((~(old_a ^ value) & (old_a ^ result)) & NegativeFlag) != 0);
    a = result;
    set_nz(a);
}

void Cpu::sbc(std::uint8_t value)
{
    const auto old_a = a;
    const auto borrow = get_flag(CarryFlag) ? 0 : 1;
    const auto difference =
        static_cast<int>(old_a) - static_cast<int>(value) - borrow;
    const auto result = static_cast<std::uint8_t>(difference);

    set_flag(CarryFlag, difference >= 0);
    set_flag(
        OverflowFlag,
        (((old_a ^ value) & (old_a ^ result)) & NegativeFlag) != 0);
    a = result;
    set_nz(a);
}

void Cpu::compare(std::uint8_t lhs, std::uint8_t rhs)
{
    const auto result = static_cast<std::uint8_t>(lhs - rhs);
    set_flag(CarryFlag, lhs >= rhs);
    set_nz(result);
}
