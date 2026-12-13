#include "recompiler/recompiler.h"
#include "recompiler/cpu.h"

#include <iomanip>
#include <map>
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

enum class Operation {
    LdaImmediate,
    LdaZeroPage,
    LdxImmediate,
    LdyImmediate,
    AdcImmediate,
    AndImmediate,
    CmpImmediate,
    StaAbsolute,
    StaZeroPage,
    StxAbsolute,
    StyAbsolute,
    Tax,
    Txa,
    Inx,
    Dex,
    Clc,
    Sec,
    Nop,
    Branch,
    Jump,
    Return,
};

struct Opcode {
    Operation operation;
    std::uint8_t length;
    std::uint8_t flag;
    bool branch_when_set;
};

struct Instruction {
    std::uint16_t address;
    std::uint8_t opcode;
    std::uint8_t operand;
    std::uint16_t absolute_operand;
    std::uint16_t next_address;
    Operation operation;
    std::uint8_t flag;
    bool branch_when_set;
    std::uint16_t branch_target;
};

std::string hex_value(std::uint16_t value, int width);

Opcode describe(std::uint8_t opcode)
{
    switch (opcode) {
    case 0xA9: return {Operation::LdaImmediate, 2, 0, false};
    case 0xA5: return {Operation::LdaZeroPage, 2, 0, false};
    case 0xA2: return {Operation::LdxImmediate, 2, 0, false};
    case 0xA0: return {Operation::LdyImmediate, 2, 0, false};
    case 0x69: return {Operation::AdcImmediate, 2, 0, false};
    case 0x29: return {Operation::AndImmediate, 2, 0, false};
    case 0xC9: return {Operation::CmpImmediate, 2, 0, false};
    case 0x8D: return {Operation::StaAbsolute, 3, 0, false};
    case 0x85: return {Operation::StaZeroPage, 2, 0, false};
    case 0x8E: return {Operation::StxAbsolute, 3, 0, false};
    case 0x8C: return {Operation::StyAbsolute, 3, 0, false};
    case 0xAA: return {Operation::Tax, 1, 0, false};
    case 0x8A: return {Operation::Txa, 1, 0, false};
    case 0xE8: return {Operation::Inx, 1, 0, false};
    case 0xCA: return {Operation::Dex, 1, 0, false};
    case 0x18: return {Operation::Clc, 1, 0, false};
    case 0x38: return {Operation::Sec, 1, 0, false};
    case 0xEA: return {Operation::Nop, 1, 0, false};
    case 0x10: return {Operation::Branch, 2, Cpu::NegativeFlag, false};
    case 0x30: return {Operation::Branch, 2, Cpu::NegativeFlag, true};
    case 0x50: return {Operation::Branch, 2, Cpu::OverflowFlag, false};
    case 0x70: return {Operation::Branch, 2, Cpu::OverflowFlag, true};
    case 0x90: return {Operation::Branch, 2, Cpu::CarryFlag, false};
    case 0xB0: return {Operation::Branch, 2, Cpu::CarryFlag, true};
    case 0xD0: return {Operation::Branch, 2, Cpu::ZeroFlag, false};
    case 0xF0: return {Operation::Branch, 2, Cpu::ZeroFlag, true};
    case 0x4C: return {Operation::Jump, 3, 0, false};
    case 0x60: return {Operation::Return, 1, 0, false};
    default:
        throw std::runtime_error("unsupported 6502 opcode " + hex_value(opcode, 2));
    }
}

std::string hex_value(std::uint16_t value, int width)
{
    std::ostringstream output;
    output << "0x" << std::uppercase << std::hex << std::setw(width)
           << std::setfill('0') << value;
    return output.str();
}

std::string label(std::uint16_t address)
{
    return "L" + hex_value(address, 4).substr(2);
}

std::uint8_t read_byte(const std::vector<std::uint8_t>& code, std::uint16_t origin, std::uint16_t address)
{
    const auto offset = static_cast<std::uint32_t>(address) - origin;
    if (offset >= code.size()) {
        throw std::runtime_error("instruction extends beyond provided code");
    }
    return code[offset];
}

std::uint16_t read_word(const std::vector<std::uint8_t>& code, std::uint16_t origin, std::uint16_t address)
{
    const auto low = read_byte(code, origin, address);
    const auto high = read_byte(code, origin, static_cast<std::uint16_t>(address + 1));
    return static_cast<std::uint16_t>(low | (static_cast<std::uint16_t>(high) << 8));
}

std::vector<Instruction> decode(
    const std::vector<std::uint8_t>& code,
    std::uint16_t origin,
    std::uint16_t entry)
{
    if (code.empty()) {
        throw std::runtime_error("input code is empty");
    }
    if (static_cast<std::uint32_t>(origin) + code.size() > 0x10000U) {
        throw std::runtime_error("input code crosses the 16-bit address space");
    }
    if (entry < origin || static_cast<std::uint32_t>(entry) >= static_cast<std::uint32_t>(origin) + code.size()) {
        throw std::runtime_error("entry address is outside the input code");
    }

    std::vector<Instruction> instructions;
    auto address = entry;
    bool terminated = false;

    while (!terminated) {
        const auto opcode = read_byte(code, origin, address);
        const auto description = describe(opcode);
        const auto next_address = static_cast<std::uint32_t>(address) + description.length;
        if (next_address > 0x10000U) {
            throw std::runtime_error("instruction crosses the 16-bit address space");
        }

        Instruction instruction{
            address,
            opcode,
            0,
            0,
            static_cast<std::uint16_t>(next_address),
            description.operation,
            description.flag,
            description.branch_when_set,
            0,
        };

        if (description.length == 2) {
            instruction.operand = read_byte(code, origin, static_cast<std::uint16_t>(address + 1));
        } else if (description.length == 3) {
            instruction.absolute_operand = read_word(code, origin, static_cast<std::uint16_t>(address + 1));
        }
        if (description.operation == Operation::Branch) {
            const auto displacement = instruction.operand < 0x80
                ? static_cast<int>(instruction.operand)
                : static_cast<int>(instruction.operand) - 0x100;
            instruction.branch_target = static_cast<std::uint16_t>(
                static_cast<int>(instruction.next_address) + displacement);
        } else if (description.operation == Operation::Jump) {
            instruction.branch_target = instruction.absolute_operand;
        }

        instructions.push_back(instruction);
        address = instruction.next_address;
        terminated = description.operation == Operation::Return;
    }

    std::map<std::uint16_t, bool> instruction_addresses;
    for (const auto& instruction : instructions) {
        instruction_addresses.emplace(instruction.address, true);
    }
    for (const auto& instruction : instructions) {
        if ((instruction.operation == Operation::Branch || instruction.operation == Operation::Jump)
            && instruction_addresses.find(instruction.branch_target) == instruction_addresses.end()) {
            throw std::runtime_error(
                "control-flow target " + hex_value(instruction.branch_target, 4)
                + " is outside the decoded block");
        }
    }

    return instructions;
}

void validate_function_name(const std::string& function_name)
{
    if (function_name.empty()
        || !(std::isalpha(static_cast<unsigned char>(function_name.front()))
            || function_name.front() == '_')) {
        throw std::runtime_error("function name must be a C++ identifier");
    }
    for (const auto character : function_name) {
        if (!(std::isalnum(static_cast<unsigned char>(character)) || character == '_')) {
            throw std::runtime_error("function name must be a C++ identifier");
        }
    }
}

void emit_instruction(std::ostringstream& output, const Instruction& instruction)
{
    output << label(instruction.address) << ":\n";
    switch (instruction.operation) {
    case Operation::LdaImmediate:
        output << "    cpu.a = " << hex_value(instruction.operand, 2) << ";\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdaZeroPage:
        output << "    cpu.a = cpu.read(" << hex_value(instruction.operand, 4) << ");\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdxImmediate:
        output << "    cpu.x = " << hex_value(instruction.operand, 2) << ";\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::LdyImmediate:
        output << "    cpu.y = " << hex_value(instruction.operand, 2) << ";\n"
               << "    cpu.set_nz(cpu.y);\n";
        break;
    case Operation::AdcImmediate:
        output << "    cpu.adc(" << hex_value(instruction.operand, 2) << ");\n";
        break;
    case Operation::AndImmediate:
        output << "    cpu.a = static_cast<std::uint8_t>(cpu.a & "
               << hex_value(instruction.operand, 2) << ");\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::CmpImmediate:
        output << "    cpu.compare(cpu.a, " << hex_value(instruction.operand, 2) << ");\n";
        break;
    case Operation::StaAbsolute:
        output << "    cpu.write(" << hex_value(instruction.absolute_operand, 4) << ", cpu.a);\n";
        break;
    case Operation::StaZeroPage:
        output << "    cpu.write(" << hex_value(instruction.operand, 4) << ", cpu.a);\n";
        break;
    case Operation::StxAbsolute:
        output << "    cpu.write(" << hex_value(instruction.absolute_operand, 4) << ", cpu.x);\n";
        break;
    case Operation::StyAbsolute:
        output << "    cpu.write(" << hex_value(instruction.absolute_operand, 4) << ", cpu.y);\n";
        break;
    case Operation::Tax:
        output << "    cpu.x = cpu.a;\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::Txa:
        output << "    cpu.a = cpu.x;\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::Inx:
        output << "    cpu.x = static_cast<std::uint8_t>(cpu.x + 1);\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::Dex:
        output << "    cpu.x = static_cast<std::uint8_t>(cpu.x - 1);\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::Clc:
        output << "    cpu.set_flag(Cpu::CarryFlag, false);\n";
        break;
    case Operation::Sec:
        output << "    cpu.set_flag(Cpu::CarryFlag, true);\n";
        break;
    case Operation::Nop:
        break;
    case Operation::Branch: {
        output << "    if (cpu.get_flag(" << static_cast<unsigned>(instruction.flag) << ")"
               << (instruction.branch_when_set ? "" : " == false") << ") {\n"
               << "        cpu.pc = " << hex_value(instruction.branch_target, 4) << ";\n"
               << "        goto " << label(instruction.branch_target) << ";\n"
               << "    }\n";
        output << "    cpu.pc = " << hex_value(instruction.next_address, 4) << ";\n"
               << "    goto " << label(instruction.next_address) << ";\n";
        return;
    }
    case Operation::Jump:
        output << "    cpu.pc = " << hex_value(instruction.branch_target, 4) << ";\n"
               << "    goto " << label(instruction.branch_target) << ";\n";
        return;
    case Operation::Return:
        output << "    cpu.pc = " << hex_value(instruction.next_address, 4) << ";\n"
               << "    cpu.halted = true;\n"
               << "    return;\n";
        return;
    }

    output << "    cpu.pc = " << hex_value(instruction.next_address, 4) << ";\n"
           << "    goto " << label(instruction.next_address) << ";\n";
}

} // namespace

std::string Recompiler::translate(
    const std::vector<std::uint8_t>& code,
    std::uint16_t origin,
    std::uint16_t entry,
    const std::string& function_name)
{
    validate_function_name(function_name);
    const auto instructions = decode(code, origin, entry);
    std::ostringstream output;
    output << "#include \"recompiler/cpu.h\"\n\n"
           << "void " << function_name << "(Cpu& cpu)\n"
           << "{\n"
           << "    cpu.halted = false;\n"
           << "    cpu.pc = " << hex_value(entry, 4) << ";\n"
           << "    goto " << label(entry) << ";\n";
    for (const auto& instruction : instructions) {
        emit_instruction(output, instruction);
    }
    output << "}\n";
    return output.str();
}
