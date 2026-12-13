#include "recompiler/cpu.h"
#include "recompiler/recompiler.h"

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

void run_recompiled(Cpu& cpu);
void run_branch_recompiled(Cpu& cpu);
void run_game_subroutine(Cpu& cpu);

namespace {

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void test_generated_code_executes_arithmetic_and_branch()
{
    Cpu cpu;
    run_recompiled(cpu);

    require(cpu.a == 0x80, "ADC result should wrap to $80");
    require(cpu.read(0x0200) == 0x80, "taken BVS path should store $80");
    require(cpu.get_flag(Cpu::NegativeFlag), "ADC should set the negative flag");
    require(cpu.get_flag(Cpu::OverflowFlag), "ADC should set the overflow flag");
    require(!cpu.get_flag(Cpu::ZeroFlag), "non-zero ADC result should clear zero");
    require(!cpu.get_flag(Cpu::CarryFlag), "sum below $100 should clear carry");
    require(cpu.halted && cpu.pc == 0xC00C, "RTS should stop at the following address");
}

void test_unsupported_opcode_is_reported()
{
    bool rejected = false;
    try {
        Recompiler::translate({0x02}, 0x8000, 0x8000);
    } catch (const std::runtime_error& error) {
        rejected = std::string(error.what()).find("unsupported 6502 opcode") != std::string::npos;
    }
    require(rejected, "unsupported opcodes must fail with a clear error");
}

void test_conditional_branch_and_jump_paths()
{
    Cpu not_taken;
    not_taken.a = 0x55;
    not_taken.set_flag(Cpu::ZeroFlag, true);
    run_branch_recompiled(not_taken);
    require(not_taken.read(0x0200) == 0x11, "BNE fallthrough should execute the first path");

    Cpu taken;
    taken.a = 0x55;
    run_branch_recompiled(taken);
    require(taken.read(0x0200) == 0x22, "BNE taken path should follow the branch target");
    require(taken.halted, "branch fixture should return");
}

void test_actual_excitevike_subroutine_translation()
{
    Cpu cpu;
    cpu.write(0x0010, 0xFF);
    run_game_subroutine(cpu);

    require(cpu.a == 0x7F, "sub_C32F should mask the PPU control shadow");
    require(cpu.read(0x2000) == 0x7F, "sub_C32F should write the masked value to $2000");
    require(cpu.read(0x0010) == 0x7F, "sub_C32F should update the RAM shadow");
    require(!cpu.get_flag(Cpu::NegativeFlag) && !cpu.get_flag(Cpu::ZeroFlag),
        "sub_C32F should set NZ flags from the masked result");
}

void test_out_of_block_branch_is_reported()
{
    bool rejected = false;
    try {
        Recompiler::translate({0xD0, 0x7F, 0x60}, 0x8000, 0x8000);
    } catch (const std::runtime_error& error) {
        rejected = std::string(error.what()).find("outside the decoded block") != std::string::npos;
    }
    require(rejected, "control flow outside the decoded block must be rejected");
}

void test_backward_branch_target_is_signed()
{
    const auto source = Recompiler::translate(
        {0xA9, 0x00, 0xD0, 0xFC, 0x60},
        0x8000,
        0x8000);
    require(
        source.find("cpu.pc = 0x8000;\n        goto L8000;") != std::string::npos,
        "negative branch displacement should target the earlier instruction");
}

} // namespace

int main()
{
    try {
        test_generated_code_executes_arithmetic_and_branch();
        test_conditional_branch_and_jump_paths();
        test_actual_excitevike_subroutine_translation();
        test_unsupported_opcode_is_reported();
        test_out_of_block_branch_is_reported();
        test_backward_branch_target_is_signed();
    } catch (const std::exception& error) {
        std::cerr << "recompiler_tests: " << error.what() << '\n';
        return 1;
    }

    std::cout << "All recompiler tests passed.\n";
    return 0;
}
