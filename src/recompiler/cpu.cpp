#include "recompiler/cpu.h"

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

std::uint8_t Cpu::read(std::uint16_t address) const
{
    return memory[address];
}

void Cpu::write(std::uint16_t address, std::uint8_t value)
{
    memory[address] = value;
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

void Cpu::compare(std::uint8_t lhs, std::uint8_t rhs)
{
    const auto result = static_cast<std::uint8_t>(lhs - rhs);
    set_flag(CarryFlag, lhs >= rhs);
    set_nz(result);
}
