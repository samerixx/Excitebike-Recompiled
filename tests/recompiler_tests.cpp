#include "recompiler/cpu.h"
#include "recompiler/recompiler.h"

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

void run_recompiled(Cpu& cpu);
void run_single_step_recompiled(Cpu& cpu);
void run_branch_recompiled(Cpu& cpu);
void run_game_subroutine(Cpu& cpu);
void run_indexed_recompiled(Cpu& cpu);
void run_indirect_recompiled(Cpu& cpu);
void run_alu_recompiled(Cpu& cpu);
void run_register_recompiled(Cpu& cpu);
void run_calls_recompiled(Cpu& cpu);
void run_alu_memory_recompiled(Cpu& cpu);
void run_extended_ops_recompiled(Cpu& cpu);
void run_indirect_jump_recompiled(Cpu& cpu);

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
    std::uint16_t write_instruction = 0;
    cpu.set_bus(
        [&cpu](std::uint16_t address) { return cpu.memory[address]; },
        [&cpu, &write_instruction](std::uint16_t address, std::uint8_t value) {
            write_instruction = cpu.instruction_address;
            cpu.memory[address] = value;
        });
    run_recompiled(cpu);

    require(cpu.a == 0x80, "ADC result should wrap to $80");
    require(cpu.read(0x0200) == 0x80, "taken BVS path should store $80");
    require(cpu.get_flag(Cpu::NegativeFlag), "ADC should set the negative flag");
    require(cpu.get_flag(Cpu::OverflowFlag), "ADC should set the overflow flag");
    require(!cpu.get_flag(Cpu::ZeroFlag), "non-zero ADC result should clear zero");
    require(!cpu.get_flag(Cpu::CarryFlag), "sum below $100 should clear carry");
    require(write_instruction == 0xC008,
        "generated memory writes should retain their source instruction address");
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

void test_single_step_recompiler_preserves_cpu_cycles_and_state()
{
    Cpu cpu;
    cpu.reset(0xC000);

    for (int cycle = 0; cycle < 11; ++cycle) {
        run_single_step_recompiled(cpu);
    }

    require(cpu.cycles == 11, "native stepper should count each CPU cycle");
    require(cpu.a == 0x80, "native stepper should execute the taken overflow path");
    require(cpu.read(0x0200) == 0x80, "native stepper should run bus writes");
    require(cpu.pc == 0xC00B, "native stepper should retain the next instruction address");
    require(cpu.skip_cycles == 1, "native stepper should preserve remaining instruction cycles");
}

void test_single_step_recompiler_services_nmi_and_irq()
{
    Cpu nmi;
    nmi.reset(0xC000);
    nmi.write(0xFFFA, 0x00);
    nmi.write(0xFFFB, 0xC0);
    nmi.request_nmi();
    run_single_step_recompiled(nmi);

    require(nmi.pc == 0xC000, "native stepper should load the NMI vector");
    require(!nmi.pending_nmi && nmi.skip_cycles == 7,
        "NMI should clear its pending state and consume seven cycles");
    require(nmi.read(0x01FD) == 0xC0 && nmi.read(0x01FC) == 0x00,
        "NMI should push the interrupted program counter");

    Cpu irq;
    irq.reset(0xC000);
    irq.set_flag(Cpu::InterruptDisableFlag, false);
    irq.write(0xFFFE, 0x00);
    irq.write(0xFFFF, 0xC0);
    irq.set_irq_line(true);
    run_single_step_recompiled(irq);

    require(irq.pc == 0xC000, "native stepper should load the IRQ vector");
    require(irq.get_flag(Cpu::InterruptDisableFlag) && irq.skip_cycles == 7,
        "IRQ should set interrupt-disable and consume seven cycles");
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

void test_generated_indexed_memory_operations()
{
    Cpu cpu;
    std::array<std::uint8_t, 0x10000> bus_memory{};
    cpu.set_bus(
        [&bus_memory](std::uint16_t address) { return bus_memory[address]; },
        [&bus_memory](std::uint16_t address, std::uint8_t value) {
            bus_memory[address] = value;
        });
    run_indexed_recompiled(cpu);

    require(cpu.a == 0x42, "LDA zero-page,X should load the indexed byte");
    require(cpu.read(0x0300) == 0x42, "STA absolute,X should store at the indexed address");
    require(cpu.read(0x0010) == 0x42, "STA zero-page should preserve the loaded value");
    require(cpu.halted, "indexed-memory fixture should return");
}

void test_generated_indirect_memory_operations()
{
    Cpu cpu;
    cpu.write(0x1301, 0x5A);
    run_indirect_recompiled(cpu);

    require(cpu.a == 0x5A, "LDA indirect,Y should load from the indexed pointer");
    require(cpu.read(0x0100) == 0x66, "STA indirect,X should wrap its pointer in zero page");
    require(cpu.read(0x1301) == 0x5A, "STA indirect,Y should store at pointer plus Y");
    require(cpu.read(0x0030) == 0x66, "STX zero-page should store the index register");
    require(cpu.read(0x0086) == 0x55, "STY zero-page,X should use the indexed destination");
}

void test_zero_page_word_wraps()
{
    Cpu cpu;
    cpu.write(0x00FF, 0x34);
    cpu.write(0x0000, 0x12);
    require(
        cpu.read_zero_page_word(0xFF) == 0x1234,
        "zero-page pointer high byte should wrap from $FF to $00");
}

void test_generated_alu_operations()
{
    Cpu cpu;
    run_alu_recompiled(cpu);

    require(cpu.a == 0x11, "SBC, EOR, ORA, AND, and ADC should compose correctly");
    require(!cpu.get_flag(Cpu::CarryFlag), "final ADC should clear carry");
    require(!cpu.get_flag(Cpu::OverflowFlag), "final ADC should not set overflow");
    require(!cpu.get_flag(Cpu::NegativeFlag), "final result should be non-negative");
    require(!cpu.get_flag(Cpu::ZeroFlag), "final result should be non-zero");
}

void test_sbc_borrow_and_overflow_flags()
{
    Cpu borrow;
    borrow.a = 0x00;
    borrow.set_flag(Cpu::CarryFlag, true);
    borrow.sbc(0x01);
    require(borrow.a == 0xFF, "SBC should wrap a borrow to $FF");
    require(!borrow.get_flag(Cpu::CarryFlag), "SBC should clear carry on borrow");
    require(borrow.get_flag(Cpu::NegativeFlag), "negative SBC result should set N");

    Cpu overflow;
    overflow.a = 0x80;
    overflow.set_flag(Cpu::CarryFlag, true);
    overflow.sbc(0x01);
    require(overflow.a == 0x7F, "SBC overflow case should produce $7F");
    require(overflow.get_flag(Cpu::CarryFlag), "SBC without borrow should set carry");
    require(overflow.get_flag(Cpu::OverflowFlag), "SBC signed overflow should set V");
}

void test_generated_register_addressing_modes()
{
    Cpu cpu;
    cpu.write(0x0040, 0x44);
    cpu.write(0x0044, 0x66);
    cpu.write(0x2000, 0x11);
    cpu.write(0x2101, 0x77);
    cpu.write(0x0050, 0x22);
    cpu.write(0x0021, 0x33);
    cpu.write(0x2200, 0x44);
    cpu.write(0x2277, 0x55);
    cpu.write(0x2355, 0x66);
    run_register_recompiled(cpu);

    require(cpu.x == 0x77, "LDX zero-page, indexed, and absolute modes should work");
    require(cpu.y == 0x55, "LDY zero-page and absolute indexed modes should work");
    require(cpu.a == 0x66, "LDA absolute,Y should load from the indexed address");
    require(cpu.read(0x3154) == 0x66, "STA absolute,Y should store at the indexed address");
    require(cpu.read(0x00A7) == 0x66, "STA zero-page,X should use the index register");
    require(cpu.read(0x0085) == 0x77, "STX zero-page,Y should use the index register");
    require(cpu.read(0x0031) == 0x55, "STY zero-page should store the Y register");
    require(cpu.read(0x3200) == 0x55, "STY absolute should store the Y register");
}

void test_generated_subroutine_calls()
{
    Cpu cpu;
    run_calls_recompiled(cpu);

    require(cpu.a == 0x42, "JSR target should execute before returning to its caller");
    require(cpu.read(0x0200) == 0x42, "caller should resume after the subroutine returns");
    require(cpu.sp == 0xFD, "nested RTS should restore the stack pointer");
    require(cpu.native_call_depth == 0, "native call depth should return to zero");
    require(cpu.halted && cpu.pc == 0xC007, "top-level RTS should stop after the caller");
}

void test_memory_alu_addressing_modes()
{
    Cpu cpu;
    cpu.write(0x0010, 0x01);
    cpu.write(0x0011, 0x02);
    cpu.write(0x2000, 0x03);
    cpu.write(0x2100, 0x04);
    cpu.write(0x2101, 0x05);
    cpu.write(0x0021, 0x00);
    cpu.write(0x0022, 0x22);
    cpu.write(0x0030, 0x00);
    cpu.write(0x0031, 0x22);
    cpu.write(0x2200, 0x06);
    cpu.write(0x2201, 0x07);
    run_alu_memory_recompiled(cpu);

    require(cpu.a == 0x1C, "ADC should read all supported memory addressing modes");
    require(cpu.halted, "memory ALU fixture should return");
}

void test_extended_arithmetic_stack_and_bit_operations()
{
    Cpu cpu;
    cpu.write(0x0010, 0x01);
    cpu.write(0x0011, 0x7F);
    cpu.write(0x0012, 0x02);
    cpu.write(0x0013, 0x03);
    cpu.write(0x0014, 0x40);
    cpu.write(0x0015, 0x02);
    cpu.write(0x0016, 0xFF);
    cpu.write(0x0017, 0x00);
    cpu.write(0x0018, 0xC0);
    run_extended_ops_recompiled(cpu);

    require(cpu.a == 0x40, "memory ALU, shifts, and stack operations should preserve results");
    require(cpu.x == 0x01 && cpu.y == 0x02, "CMP-family operations should preserve registers");
    require(cpu.read(0x0016) == 0x00 && cpu.read(0x0017) == 0xFF,
        "INC and DEC should wrap memory values and write them back");
    require(!cpu.get_flag(Cpu::ZeroFlag) && !cpu.get_flag(Cpu::NegativeFlag),
        "PLA should restore N and Z from the pulled accumulator");
    require(cpu.get_flag(Cpu::OverflowFlag), "BIT should copy operand bit 6 into V");
    require(cpu.sp == 0xFD, "push and pull operations should balance the stack");
    require(cpu.halted, "extended operation fixture should return");
}

void test_generated_indirect_jump_dispatch()
{
    Cpu cpu;
    run_indirect_jump_recompiled(cpu);

    require(cpu.a == 0x42, "indirect JMP should dispatch to the runtime target");
    require(cpu.halted && cpu.pc == 0xC013,
        "indirect JMP target should return through the generated dispatch table");
}

void test_indirect_jump_page_wrap_bug()
{
    Cpu cpu;
    cpu.write(0x12FF, 0x34);
    cpu.write(0x1200, 0x56);
    cpu.write(0x1300, 0x78);
    require(cpu.indirect_jump(0x12FF) == 0x5634,
        "indirect JMP should wrap its high-byte read within the same page");
}

void test_out_of_block_branch_is_reported()
{
    bool rejected = false;
    try {
        Recompiler::translate({0xD0, 0x7F, 0x60}, 0x8000, 0x8000);
    } catch (const std::runtime_error& error) {
        rejected = std::string(error.what()).find("outside the provided code") != std::string::npos;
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
        test_generated_indexed_memory_operations();
        test_generated_indirect_memory_operations();
        test_zero_page_word_wraps();
        test_generated_alu_operations();
        test_sbc_borrow_and_overflow_flags();
        test_generated_register_addressing_modes();
        test_generated_subroutine_calls();
        test_memory_alu_addressing_modes();
        test_extended_arithmetic_stack_and_bit_operations();
        test_generated_indirect_jump_dispatch();
        test_indirect_jump_page_wrap_bug();
        test_unsupported_opcode_is_reported();
        test_single_step_recompiler_preserves_cpu_cycles_and_state();
        test_single_step_recompiler_services_nmi_and_irq();
        test_out_of_block_branch_is_reported();
        test_backward_branch_target_is_signed();
    } catch (const std::exception& error) {
        std::cerr << "recompiler_tests: " << error.what() << '\n';
        return 1;
    }

    std::cout << "All recompiler tests passed.\n";
    return 0;
}
