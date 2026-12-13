#include "recompiler/recompiler.h"
#include "recompiler/cpu.h"
#include "Core/Processor/OpCodes.hpp"

#include <algorithm>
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
    LdaZeroPageX,
    LdaAbsolute,
    LdaAbsoluteX,
    LdaAbsoluteY,
    LdaIndirectX,
    LdaIndirectY,
    LdxImmediate,
    LdxZeroPage,
    LdxZeroPageY,
    LdxAbsolute,
    LdxAbsoluteY,
    LdyImmediate,
    LdyZeroPage,
    LdyZeroPageX,
    LdyAbsolute,
    LdyAbsoluteX,
    AluMemory,
    CompareMemory,
    ReadModifyWrite,
    BitMemory,
    AdcImmediate,
    AndImmediate,
    OraImmediate,
    EorImmediate,
    SbcImmediate,
    CmpImmediate,
    StaAbsolute,
    StaAbsoluteX,
    StaAbsoluteY,
    StaZeroPage,
    StaZeroPageX,
    StaIndirectX,
    StaIndirectY,
    StxAbsolute,
    StxZeroPage,
    StxZeroPageY,
    StyAbsolute,
    StyZeroPage,
    StyZeroPageX,
    Tax,
    Txa,
    Tay,
    Tya,
    Txs,
    Pha,
    Pla,
    Php,
    Plp,
    Inx,
    Iny,
    Dex,
    Dey,
    Clc,
    Sec,
    Cli,
    Sei,
    Clv,
    Cld,
    Sed,
    Nop,
    Branch,
    Jump,
    IndirectJump,
    Call,
    Return,
    ReturnInterrupt,
};

enum class AddressingMode {
    Implied,
    Accumulator,
    Immediate,
    ZeroPage,
    ZeroPageX,
    ZeroPageY,
    Absolute,
    AbsoluteX,
    AbsoluteY,
    IndirectX,
    IndirectY,
    IndirectAbsolute,
};

struct Opcode {
    Operation operation;
    std::uint8_t length;
    std::uint8_t flag;
    bool branch_when_set;
    AddressingMode mode = AddressingMode::Implied;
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
    AddressingMode mode;
    std::uint8_t cycles;
    bool next_is_decoded = false;
};

std::string hex_value(std::uint16_t value, int width);

Opcode describe(std::uint8_t opcode)
{
    switch (opcode) {
    case 0xA9: return {Operation::LdaImmediate, 2, 0, false};
    case 0xA5: return {Operation::LdaZeroPage, 2, 0, false};
    case 0xB5: return {Operation::LdaZeroPageX, 2, 0, false};
    case 0xAD: return {Operation::LdaAbsolute, 3, 0, false};
    case 0xBD: return {Operation::LdaAbsoluteX, 3, 0, false};
    case 0xB9: return {Operation::LdaAbsoluteY, 3, 0, false};
    case 0xA1: return {Operation::LdaIndirectX, 2, 0, false};
    case 0xB1: return {Operation::LdaIndirectY, 2, 0, false};
    case 0xA2: return {Operation::LdxImmediate, 2, 0, false};
    case 0xA6: return {Operation::LdxZeroPage, 2, 0, false};
    case 0xB6: return {Operation::LdxZeroPageY, 2, 0, false};
    case 0xAE: return {Operation::LdxAbsolute, 3, 0, false};
    case 0xBE: return {Operation::LdxAbsoluteY, 3, 0, false};
    case 0xA0: return {Operation::LdyImmediate, 2, 0, false};
    case 0xA4: return {Operation::LdyZeroPage, 2, 0, false};
    case 0xB4: return {Operation::LdyZeroPageX, 2, 0, false};
    case 0xAC: return {Operation::LdyAbsolute, 3, 0, false};
    case 0xBC: return {Operation::LdyAbsoluteX, 3, 0, false};
    case 0x69: return {Operation::AdcImmediate, 2, 0, false};
    case 0x29: return {Operation::AndImmediate, 2, 0, false};
    case 0x09: return {Operation::OraImmediate, 2, 0, false};
    case 0x49: return {Operation::EorImmediate, 2, 0, false};
    case 0xE9: return {Operation::SbcImmediate, 2, 0, false};
    case 0xC9: return {Operation::CmpImmediate, 2, 0, false};
    case 0x65: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPage};
    case 0x75: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPageX};
    case 0x6D: return {Operation::AluMemory, 3, 0, false, AddressingMode::Absolute};
    case 0x7D: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteX};
    case 0x79: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteY};
    case 0x61: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectX};
    case 0x71: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectY};
    case 0x25: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPage};
    case 0x35: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPageX};
    case 0x2D: return {Operation::AluMemory, 3, 0, false, AddressingMode::Absolute};
    case 0x3D: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteX};
    case 0x39: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteY};
    case 0x21: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectX};
    case 0x31: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectY};
    case 0x05: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPage};
    case 0x15: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPageX};
    case 0x0D: return {Operation::AluMemory, 3, 0, false, AddressingMode::Absolute};
    case 0x1D: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteX};
    case 0x19: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteY};
    case 0x01: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectX};
    case 0x11: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectY};
    case 0x45: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPage};
    case 0x55: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPageX};
    case 0x4D: return {Operation::AluMemory, 3, 0, false, AddressingMode::Absolute};
    case 0x5D: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteX};
    case 0x59: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteY};
    case 0x41: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectX};
    case 0x51: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectY};
    case 0xE5: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPage};
    case 0xF5: return {Operation::AluMemory, 2, 0, false, AddressingMode::ZeroPageX};
    case 0xED: return {Operation::AluMemory, 3, 0, false, AddressingMode::Absolute};
    case 0xFD: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteX};
    case 0xF9: return {Operation::AluMemory, 3, 0, false, AddressingMode::AbsoluteY};
    case 0xE1: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectX};
    case 0xF1: return {Operation::AluMemory, 2, 0, false, AddressingMode::IndirectY};
    case 0xC5: return {Operation::CompareMemory, 2, 0, false, AddressingMode::ZeroPage};
    case 0xD5: return {Operation::CompareMemory, 2, 0, false, AddressingMode::ZeroPageX};
    case 0xCD: return {Operation::CompareMemory, 3, 0, false, AddressingMode::Absolute};
    case 0xDD: return {Operation::CompareMemory, 3, 0, false, AddressingMode::AbsoluteX};
    case 0xD9: return {Operation::CompareMemory, 3, 0, false, AddressingMode::AbsoluteY};
    case 0xC1: return {Operation::CompareMemory, 2, 0, false, AddressingMode::IndirectX};
    case 0xD1: return {Operation::CompareMemory, 2, 0, false, AddressingMode::IndirectY};
    case 0xE0: return {Operation::CompareMemory, 2, 0, false, AddressingMode::Immediate};
    case 0xE4: return {Operation::CompareMemory, 2, 0, false, AddressingMode::ZeroPage};
    case 0xEC: return {Operation::CompareMemory, 3, 0, false, AddressingMode::Absolute};
    case 0xC0: return {Operation::CompareMemory, 2, 0, false, AddressingMode::Immediate};
    case 0xC4: return {Operation::CompareMemory, 2, 0, false, AddressingMode::ZeroPage};
    case 0xCC: return {Operation::CompareMemory, 3, 0, false, AddressingMode::Absolute};
    case 0x0A: return {Operation::ReadModifyWrite, 1, 0, false, AddressingMode::Accumulator};
    case 0x06: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPage};
    case 0x16: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPageX};
    case 0x0E: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::Absolute};
    case 0x1E: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::AbsoluteX};
    case 0x4A: return {Operation::ReadModifyWrite, 1, 0, false, AddressingMode::Accumulator};
    case 0x46: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPage};
    case 0x56: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPageX};
    case 0x4E: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::Absolute};
    case 0x5E: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::AbsoluteX};
    case 0x2A: return {Operation::ReadModifyWrite, 1, 0, false, AddressingMode::Accumulator};
    case 0x26: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPage};
    case 0x36: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPageX};
    case 0x2E: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::Absolute};
    case 0x3E: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::AbsoluteX};
    case 0x6A: return {Operation::ReadModifyWrite, 1, 0, false, AddressingMode::Accumulator};
    case 0x66: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPage};
    case 0x76: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPageX};
    case 0x6E: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::Absolute};
    case 0x7E: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::AbsoluteX};
    case 0xE6: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPage};
    case 0xF6: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPageX};
    case 0xEE: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::Absolute};
    case 0xFE: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::AbsoluteX};
    case 0xC6: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPage};
    case 0xD6: return {Operation::ReadModifyWrite, 2, 0, false, AddressingMode::ZeroPageX};
    case 0xCE: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::Absolute};
    case 0xDE: return {Operation::ReadModifyWrite, 3, 0, false, AddressingMode::AbsoluteX};
    case 0x24: return {Operation::BitMemory, 2, 0, false, AddressingMode::ZeroPage};
    case 0x2C: return {Operation::BitMemory, 3, 0, false, AddressingMode::Absolute};
    case 0x8D: return {Operation::StaAbsolute, 3, 0, false};
    case 0x9D: return {Operation::StaAbsoluteX, 3, 0, false};
    case 0x99: return {Operation::StaAbsoluteY, 3, 0, false};
    case 0x85: return {Operation::StaZeroPage, 2, 0, false};
    case 0x95: return {Operation::StaZeroPageX, 2, 0, false};
    case 0x81: return {Operation::StaIndirectX, 2, 0, false};
    case 0x91: return {Operation::StaIndirectY, 2, 0, false};
    case 0x8E: return {Operation::StxAbsolute, 3, 0, false};
    case 0x86: return {Operation::StxZeroPage, 2, 0, false};
    case 0x96: return {Operation::StxZeroPageY, 2, 0, false};
    case 0x8C: return {Operation::StyAbsolute, 3, 0, false};
    case 0x84: return {Operation::StyZeroPage, 2, 0, false};
    case 0x94: return {Operation::StyZeroPageX, 2, 0, false};
    case 0xAA: return {Operation::Tax, 1, 0, false};
    case 0x8A: return {Operation::Txa, 1, 0, false};
    case 0xA8: return {Operation::Tay, 1, 0, false};
    case 0x98: return {Operation::Tya, 1, 0, false};
    case 0x9A: return {Operation::Txs, 1, 0, false};
    case 0x48: return {Operation::Pha, 1, 0, false};
    case 0x68: return {Operation::Pla, 1, 0, false};
    case 0x08: return {Operation::Php, 1, 0, false};
    case 0x28: return {Operation::Plp, 1, 0, false};
    case 0xE8: return {Operation::Inx, 1, 0, false};
    case 0xCA: return {Operation::Dex, 1, 0, false};
    case 0xC8: return {Operation::Iny, 1, 0, false};
    case 0x88: return {Operation::Dey, 1, 0, false};
    case 0x18: return {Operation::Clc, 1, 0, false};
    case 0x38: return {Operation::Sec, 1, 0, false};
    case 0x58: return {Operation::Cli, 1, 0, false};
    case 0x78: return {Operation::Sei, 1, 0, false};
    case 0xB8: return {Operation::Clv, 1, 0, false};
    case 0xD8: return {Operation::Cld, 1, 0, false};
    case 0xF8: return {Operation::Sed, 1, 0, false};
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
    case 0x6C: return {Operation::IndirectJump, 3, 0, false, AddressingMode::IndirectAbsolute};
    case 0x20: return {Operation::Call, 3, 0, false};
    case 0x60: return {Operation::Return, 1, 0, false};
    case 0x40: return {Operation::ReturnInterrupt, 1, 0, false};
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

std::string address_expression(const Instruction& instruction)
{
    switch (instruction.mode) {
    case AddressingMode::ZeroPage:
        return hex_value(instruction.operand, 2);
    case AddressingMode::ZeroPageX:
        return "static_cast<std::uint8_t>("
            + hex_value(instruction.operand, 2) + " + cpu.x)";
    case AddressingMode::ZeroPageY:
        return "static_cast<std::uint8_t>("
            + hex_value(instruction.operand, 2) + " + cpu.y)";
    case AddressingMode::Absolute:
        return hex_value(instruction.absolute_operand, 4);
    case AddressingMode::AbsoluteX:
        return "static_cast<std::uint16_t>("
            + hex_value(instruction.absolute_operand, 4) + " + cpu.x)";
    case AddressingMode::AbsoluteY:
        return "static_cast<std::uint16_t>("
            + hex_value(instruction.absolute_operand, 4) + " + cpu.y)";
    case AddressingMode::IndirectX:
        return "cpu.read_zero_page_word(static_cast<std::uint8_t>("
            + hex_value(instruction.operand, 2) + " + cpu.x))";
    case AddressingMode::IndirectY:
        return "static_cast<std::uint16_t>(cpu.read_zero_page_word("
            + hex_value(instruction.operand, 2) + ") + cpu.y)";
    default:
        throw std::runtime_error("instruction has no effective memory address");
    }
}

std::string operand_expression(const Instruction& instruction)
{
    if (instruction.mode == AddressingMode::Immediate) {
        return hex_value(instruction.operand, 2);
    }
    return "cpu.read(" + address_expression(instruction) + ")";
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
    std::uint16_t entry,
    const std::vector<std::uint16_t>& additional_entries)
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

    std::map<std::uint16_t, Instruction> decoded;
    std::map<std::uint16_t, bool> known_entries;
    for (const auto address : additional_entries) {
        known_entries.emplace(address, true);
    }
    known_entries.emplace(entry, true);
    const bool restrict_to_known_entries = !additional_entries.empty();
    std::vector<std::uint16_t> pending{entry};
    pending.insert(pending.end(), additional_entries.begin(), additional_entries.end());
    const auto enqueue = [&](std::uint16_t address, bool required, std::uint16_t source) {
        if (restrict_to_known_entries
            && known_entries.find(address) == known_entries.end()) {
            if (required) {
                throw std::runtime_error(
                    "control-flow target " + hex_value(address, 4)
                    + " from " + hex_value(source, 4) + " is not marked as code");
            }
            return;
        }
        pending.push_back(address);
    };
    while (!pending.empty()) {
        const auto address = pending.back();
        pending.pop_back();
        if (decoded.find(address) != decoded.end()) {
            continue;
        }
        if (address < origin
            || static_cast<std::uint32_t>(address)
                >= static_cast<std::uint32_t>(origin) + code.size()) {
            throw std::runtime_error(
                "control-flow target " + hex_value(address, 4)
                + " is outside the provided code");
        }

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
            description.mode,
            static_cast<std::uint8_t>(NES::OperationCycles[opcode]),
        };
        if (instruction.cycles == 0) {
            throw std::runtime_error(
                "opcode has no supported cycle count at " + hex_value(address, 4));
        }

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
        } else if (description.operation == Operation::Jump
            || description.operation == Operation::Call) {
            instruction.branch_target = instruction.absolute_operand;
        }

        decoded.emplace(address, instruction);

        switch (description.operation) {
        case Operation::Branch:
            enqueue(instruction.next_address, false, instruction.address);
            enqueue(instruction.branch_target, true, instruction.address);
            break;
        case Operation::Jump:
            enqueue(instruction.branch_target, true, instruction.address);
            break;
        case Operation::Call:
            enqueue(instruction.next_address, false, instruction.address);
            enqueue(instruction.branch_target, true, instruction.address);
            break;
        case Operation::Return:
        case Operation::ReturnInterrupt:
        case Operation::IndirectJump:
            break;
        default:
            enqueue(instruction.next_address, false, instruction.address);
            break;
        }
    }

    std::vector<Instruction> instructions;
    instructions.reserve(decoded.size());
    std::map<std::uint16_t, bool> instruction_addresses;
    std::map<std::uint16_t, std::uint16_t> occupied_bytes;
    for (const auto& [address, instruction] : decoded) {
        for (std::uint8_t offset = 0; offset < describe(instruction.opcode).length; ++offset) {
            const auto byte_address = static_cast<std::uint16_t>(address + offset);
            const auto inserted = occupied_bytes.emplace(byte_address, address);
            if (!inserted.second && inserted.first->second != address) {
                throw std::runtime_error(
                    "control flow enters the middle of an instruction at "
                    + hex_value(byte_address, 4));
            }
        }
        instruction_addresses.emplace(address, true);
        instructions.push_back(instruction);
    }
    for (const auto& instruction : instructions) {
        if ((instruction.operation == Operation::Branch
                || instruction.operation == Operation::Jump
                || instruction.operation == Operation::Call)
            && instruction_addresses.find(instruction.branch_target) == instruction_addresses.end()) {
            throw std::runtime_error(
                "control-flow target " + hex_value(instruction.branch_target, 4)
                + " was not decoded");
        }
    }
    for (auto& instruction : instructions) {
        instruction.next_is_decoded =
            instruction_addresses.find(instruction.next_address)
            != instruction_addresses.end();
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

void emit_instruction(
    std::ostringstream& output,
    const Instruction& instruction,
    bool single_step)
{
    output << label(instruction.address) << ":\n";
    output << "    cpu.instruction_address = "
           << hex_value(instruction.address, 4) << ";\n";
    if (single_step) {
        const bool page_crossing_read =
            instruction.operation == Operation::LdaAbsoluteX
            || instruction.operation == Operation::LdaAbsoluteY
            || instruction.operation == Operation::LdxAbsoluteY
            || instruction.operation == Operation::LdyAbsoluteX
            || instruction.operation == Operation::AluMemory
            || instruction.operation == Operation::CompareMemory;
        if (page_crossing_read
            && (instruction.mode == AddressingMode::AbsoluteX
                || instruction.mode == AddressingMode::AbsoluteY
                || instruction.mode == AddressingMode::IndirectY)) {
            const auto index = instruction.mode == AddressingMode::AbsoluteX
                ? "cpu.x" : "cpu.y";
            const auto base = instruction.mode == AddressingMode::IndirectY
                ? "cpu.read_zero_page_word(" + hex_value(instruction.operand, 2) + ")"
                : hex_value(instruction.absolute_operand, 4);
            output << "    cpu.add_page_cross_cycle(" << base
                   << ", static_cast<std::uint16_t>(" << base << " + " << index << "));\n";
        }
    }
    switch (instruction.operation) {
    case Operation::LdaImmediate:
        output << "    cpu.a = " << hex_value(instruction.operand, 2) << ";\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdaZeroPage:
        output << "    cpu.a = cpu.read(" << hex_value(instruction.operand, 4) << ");\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdaZeroPageX:
        output << "    cpu.a = cpu.read(static_cast<std::uint8_t>("
               << hex_value(instruction.operand, 2) << " + cpu.x));\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdaAbsolute:
        output << "    cpu.a = cpu.read("
               << hex_value(instruction.absolute_operand, 4) << ");\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdaAbsoluteX:
        output << "    cpu.a = cpu.read(static_cast<std::uint16_t>("
               << hex_value(instruction.absolute_operand, 4) << " + cpu.x));\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdaAbsoluteY:
        output << "    cpu.a = cpu.read(static_cast<std::uint16_t>("
               << hex_value(instruction.absolute_operand, 4) << " + cpu.y));\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdaIndirectX:
        output << "    cpu.a = cpu.read(cpu.read_zero_page_word(static_cast<std::uint8_t>("
               << hex_value(instruction.operand, 2) << " + cpu.x)));\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdaIndirectY:
        output << "    cpu.a = cpu.read(static_cast<std::uint16_t>(cpu.read_zero_page_word("
               << hex_value(instruction.operand, 2) << ") + cpu.y));\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::LdxImmediate:
        output << "    cpu.x = " << hex_value(instruction.operand, 2) << ";\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::LdxZeroPage:
        output << "    cpu.x = cpu.read(" << hex_value(instruction.operand, 2) << ");\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::LdxZeroPageY:
        output << "    cpu.x = cpu.read(static_cast<std::uint8_t>("
               << hex_value(instruction.operand, 2) << " + cpu.y));\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::LdxAbsolute:
        output << "    cpu.x = cpu.read("
               << hex_value(instruction.absolute_operand, 4) << ");\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::LdxAbsoluteY:
        output << "    cpu.x = cpu.read(static_cast<std::uint16_t>("
               << hex_value(instruction.absolute_operand, 4) << " + cpu.y));\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::LdyImmediate:
        output << "    cpu.y = " << hex_value(instruction.operand, 2) << ";\n"
               << "    cpu.set_nz(cpu.y);\n";
        break;
    case Operation::LdyZeroPage:
        output << "    cpu.y = cpu.read(" << hex_value(instruction.operand, 2) << ");\n"
               << "    cpu.set_nz(cpu.y);\n";
        break;
    case Operation::LdyZeroPageX:
        output << "    cpu.y = cpu.read(static_cast<std::uint8_t>("
               << hex_value(instruction.operand, 2) << " + cpu.x));\n"
               << "    cpu.set_nz(cpu.y);\n";
        break;
    case Operation::LdyAbsolute:
        output << "    cpu.y = cpu.read("
               << hex_value(instruction.absolute_operand, 4) << ");\n"
               << "    cpu.set_nz(cpu.y);\n";
        break;
    case Operation::LdyAbsoluteX:
        output << "    cpu.y = cpu.read(static_cast<std::uint16_t>("
               << hex_value(instruction.absolute_operand, 4) << " + cpu.x));\n"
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
    case Operation::OraImmediate:
        output << "    cpu.a = static_cast<std::uint8_t>(cpu.a | "
               << hex_value(instruction.operand, 2) << ");\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::EorImmediate:
        output << "    cpu.a = static_cast<std::uint8_t>(cpu.a ^ "
               << hex_value(instruction.operand, 2) << ");\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::SbcImmediate:
        output << "    cpu.sbc(" << hex_value(instruction.operand, 2) << ");\n";
        break;
    case Operation::CmpImmediate:
        output << "    cpu.compare(cpu.a, " << hex_value(instruction.operand, 2) << ");\n";
        break;
    case Operation::AluMemory: {
        const auto operand = operand_expression(instruction);
        switch (instruction.opcode) {
        case 0x65: case 0x75: case 0x6D: case 0x7D: case 0x79: case 0x61: case 0x71:
            output << "    cpu.adc(" << operand << ");\n";
            break;
        case 0x25: case 0x35: case 0x2D: case 0x3D: case 0x39: case 0x21: case 0x31:
            output << "    cpu.a = static_cast<std::uint8_t>(cpu.a & "
                   << operand << ");\n"
                   << "    cpu.set_nz(cpu.a);\n";
            break;
        case 0x05: case 0x15: case 0x0D: case 0x1D: case 0x19: case 0x01: case 0x11:
            output << "    cpu.a = static_cast<std::uint8_t>(cpu.a | "
                   << operand << ");\n"
                   << "    cpu.set_nz(cpu.a);\n";
            break;
        case 0x45: case 0x55: case 0x4D: case 0x5D: case 0x59: case 0x41: case 0x51:
            output << "    cpu.a = static_cast<std::uint8_t>(cpu.a ^ "
                   << operand << ");\n"
                   << "    cpu.set_nz(cpu.a);\n";
            break;
        case 0xE5: case 0xF5: case 0xED: case 0xFD: case 0xF9: case 0xE1: case 0xF1:
            output << "    cpu.sbc(" << operand << ");\n";
            break;
        default:
            throw std::runtime_error("invalid memory ALU opcode");
        }
        break;
    }
    case Operation::CompareMemory: {
        const auto operand = operand_expression(instruction);
        if (instruction.opcode == 0xE0 || instruction.opcode == 0xE4
            || instruction.opcode == 0xEC) {
            output << "    cpu.compare(cpu.x, " << operand << ");\n";
        } else if (instruction.opcode == 0xC0 || instruction.opcode == 0xC4
            || instruction.opcode == 0xCC) {
            output << "    cpu.compare(cpu.y, " << operand << ");\n";
        } else {
            output << "    cpu.compare(cpu.a, " << operand << ");\n";
        }
        break;
    }
    case Operation::ReadModifyWrite: {
        std::string method;
        switch (instruction.opcode) {
        case 0x0A: case 0x06: case 0x16: case 0x0E: case 0x1E:
            method = "shift_left";
            break;
        case 0x4A: case 0x46: case 0x56: case 0x4E: case 0x5E:
            method = "shift_right";
            break;
        case 0x2A: case 0x26: case 0x36: case 0x2E: case 0x3E:
            method = "rotate_left";
            break;
        case 0x6A: case 0x66: case 0x76: case 0x6E: case 0x7E:
            method = "rotate_right";
            break;
        case 0xE6: case 0xF6: case 0xEE: case 0xFE:
            method = "increment";
            break;
        case 0xC6: case 0xD6: case 0xCE: case 0xDE:
            method = "decrement";
            break;
        default:
            throw std::runtime_error("invalid read-modify-write opcode");
        }
        if (instruction.mode == AddressingMode::Accumulator) {
            output << "    cpu." << method << "(cpu.a);\n";
        } else {
            output << "    {\n"
                   << "        const std::uint16_t address = "
                   << address_expression(instruction) << ";\n"
                   << "        std::uint8_t value = cpu.read(address);\n"
                   << "        cpu." << method << "(value);\n"
                   << "        cpu.write(address, value);\n"
                   << "    }\n";
        }
        break;
    }
    case Operation::BitMemory:
        output << "    cpu.bit(" << operand_expression(instruction) << ");\n";
        break;
    case Operation::StaAbsolute:
        output << "    cpu.write(" << hex_value(instruction.absolute_operand, 4) << ", cpu.a);\n";
        break;
    case Operation::StaAbsoluteX:
        output << "    cpu.write(static_cast<std::uint16_t>("
               << hex_value(instruction.absolute_operand, 4)
               << " + cpu.x), cpu.a);\n";
        break;
    case Operation::StaAbsoluteY:
        output << "    cpu.write(static_cast<std::uint16_t>("
               << hex_value(instruction.absolute_operand, 4)
               << " + cpu.y), cpu.a);\n";
        break;
    case Operation::StaZeroPage:
        output << "    cpu.write(" << hex_value(instruction.operand, 4) << ", cpu.a);\n";
        break;
    case Operation::StaZeroPageX:
        output << "    cpu.write(static_cast<std::uint8_t>("
               << hex_value(instruction.operand, 2) << " + cpu.x), cpu.a);\n";
        break;
    case Operation::StaIndirectX:
        output << "    cpu.write(cpu.read_zero_page_word(static_cast<std::uint8_t>("
               << hex_value(instruction.operand, 2) << " + cpu.x)), cpu.a);\n";
        break;
    case Operation::StaIndirectY:
        output << "    cpu.write(static_cast<std::uint16_t>(cpu.read_zero_page_word("
               << hex_value(instruction.operand, 2) << ") + cpu.y), cpu.a);\n";
        break;
    case Operation::StxAbsolute:
        output << "    cpu.write(" << hex_value(instruction.absolute_operand, 4) << ", cpu.x);\n";
        break;
    case Operation::StxZeroPage:
        output << "    cpu.write(" << hex_value(instruction.operand, 2) << ", cpu.x);\n";
        break;
    case Operation::StxZeroPageY:
        output << "    cpu.write(static_cast<std::uint8_t>("
               << hex_value(instruction.operand, 2) << " + cpu.y), cpu.x);\n";
        break;
    case Operation::StyAbsolute:
        output << "    cpu.write(" << hex_value(instruction.absolute_operand, 4) << ", cpu.y);\n";
        break;
    case Operation::StyZeroPage:
        output << "    cpu.write(" << hex_value(instruction.operand, 2) << ", cpu.y);\n";
        break;
    case Operation::StyZeroPageX:
        output << "    cpu.write(static_cast<std::uint8_t>("
               << hex_value(instruction.operand, 2) << " + cpu.x), cpu.y);\n";
        break;
    case Operation::Tax:
        output << "    cpu.x = cpu.a;\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::Txa:
        output << "    cpu.a = cpu.x;\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::Tay:
        output << "    cpu.y = cpu.a;\n"
               << "    cpu.set_nz(cpu.y);\n";
        break;
    case Operation::Tya:
        output << "    cpu.a = cpu.y;\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::Txs:
        output << "    cpu.sp = cpu.x;\n";
        break;
    case Operation::Pha:
        output << "    cpu.push_stack(cpu.a);\n";
        break;
    case Operation::Pla:
        output << "    cpu.a = cpu.pull_stack();\n"
               << "    cpu.set_nz(cpu.a);\n";
        break;
    case Operation::Php:
        output << "    cpu.push_stack(static_cast<std::uint8_t>(cpu.status | Cpu::BreakFlag | Cpu::UnusedFlag));\n";
        break;
    case Operation::Plp:
        output << "    cpu.pull_status();\n";
        break;
    case Operation::Inx:
        output << "    cpu.x = static_cast<std::uint8_t>(cpu.x + 1);\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::Iny:
        output << "    cpu.y = static_cast<std::uint8_t>(cpu.y + 1);\n"
               << "    cpu.set_nz(cpu.y);\n";
        break;
    case Operation::Dex:
        output << "    cpu.x = static_cast<std::uint8_t>(cpu.x - 1);\n"
               << "    cpu.set_nz(cpu.x);\n";
        break;
    case Operation::Dey:
        output << "    cpu.y = static_cast<std::uint8_t>(cpu.y - 1);\n"
               << "    cpu.set_nz(cpu.y);\n";
        break;
    case Operation::Clc:
        output << "    cpu.set_flag(Cpu::CarryFlag, false);\n";
        break;
    case Operation::Sec:
        output << "    cpu.set_flag(Cpu::CarryFlag, true);\n";
        break;
    case Operation::Cli:
        output << "    cpu.set_flag(Cpu::InterruptDisableFlag, false);\n";
        break;
    case Operation::Sei:
        output << "    cpu.set_flag(Cpu::InterruptDisableFlag, true);\n";
        break;
    case Operation::Clv:
        output << "    cpu.set_flag(Cpu::OverflowFlag, false);\n";
        break;
    case Operation::Cld:
        output << "    cpu.set_flag(Cpu::DecimalFlag, false);\n";
        break;
    case Operation::Sed:
        output << "    cpu.set_flag(Cpu::DecimalFlag, true);\n";
        break;
    case Operation::Nop:
        break;
    case Operation::Branch: {
        output << "    if (cpu.get_flag(" << static_cast<unsigned>(instruction.flag) << ")"
               << (instruction.branch_when_set ? "" : " == false") << ") {\n"
               << "        cpu.pc = " << hex_value(instruction.branch_target, 4) << ";\n";
        if (single_step) {
            output << "        cpu.skip_cycles += " << static_cast<unsigned>(instruction.cycles + 1)
                   << ";\n"
                   << "        cpu.add_page_cross_cycle("
                   << hex_value(instruction.next_address, 4) << ", "
                   << hex_value(instruction.branch_target, 4) << ");\n"
                   << "        return;\n";
        } else {
            output << "        goto " << label(instruction.branch_target) << ";\n";
        }
        output << "    }\n";
        if (single_step) {
            output << "    cpu.pc = " << hex_value(instruction.next_address, 4) << ";\n"
                   << "    cpu.skip_cycles += " << static_cast<unsigned>(instruction.cycles)
                   << ";\n"
                   << "    return;\n";
            return;
        }
        output << "    cpu.pc = " << hex_value(instruction.next_address, 4) << ";\n";
        if (instruction.next_is_decoded) {
            output << "    goto " << label(instruction.next_address) << ";\n";
        } else {
            output << "    return;\n";
        }
        return;
    }
    case Operation::Jump:
        output << "    cpu.pc = " << hex_value(instruction.branch_target, 4) << ";\n";
        if (single_step) {
            output << "    cpu.skip_cycles += " << static_cast<unsigned>(instruction.cycles)
                   << ";\n"
                   << "    return;\n";
        } else {
            output << "    goto " << label(instruction.branch_target) << ";\n";
        }
        return;
    case Operation::IndirectJump:
        output << "    cpu.pc = cpu.indirect_jump("
               << hex_value(instruction.absolute_operand, 4) << ");\n";
        if (single_step) {
            output << "    cpu.skip_cycles += " << static_cast<unsigned>(instruction.cycles)
                   << ";\n"
                   << "    return;\n";
        } else {
            output << "    goto __recompiler_pc_dispatch;\n";
        }
        return;
    case Operation::Call:
        output << "    cpu.jsr("
               << hex_value(instruction.branch_target, 4) << ", "
               << hex_value(static_cast<std::uint16_t>(instruction.next_address - 1), 4)
               << ");\n";
        if (single_step) {
            output << "    cpu.skip_cycles += " << static_cast<unsigned>(instruction.cycles)
                   << ";\n"
                   << "    return;\n";
        } else {
            output << "    goto " << label(instruction.branch_target) << ";\n";
        }
        return;
    case Operation::Return:
        if (single_step) {
            output << "    cpu.pc = cpu.rts();\n"
                   << "    cpu.skip_cycles += " << static_cast<unsigned>(instruction.cycles)
                   << ";\n"
                   << "    return;\n";
            return;
        }
        output << "    if (cpu.native_call_depth == 0) {\n"
               << "        cpu.pc = " << hex_value(instruction.next_address, 4) << ";\n"
               << "        cpu.halted = true;\n"
               << "        return;\n"
               << "    }\n"
               << "    cpu.pc = cpu.rts();\n"
               << "    goto __recompiler_pc_dispatch;\n";
        return;
    case Operation::ReturnInterrupt:
        output << "    cpu.pc = cpu.rti();\n"
               << (single_step
                       ? "    cpu.skip_cycles += "
                           + std::to_string(static_cast<unsigned>(instruction.cycles))
                           + ";\n    return;\n"
                       : "    goto __recompiler_pc_dispatch;\n");
        return;
    }

    output << "    cpu.pc = " << hex_value(instruction.next_address, 4) << ";\n";
    if (single_step) {
        output << "    cpu.skip_cycles += " << static_cast<unsigned>(instruction.cycles)
               << ";\n"
               << "    return;\n";
        return;
    }
    if (instruction.next_is_decoded) {
        output << "    goto " << label(instruction.next_address) << ";\n";
    } else {
        output << "    return;\n";
    }
}

} // namespace

std::string Recompiler::translate(
    const std::vector<std::uint8_t>& code,
    std::uint16_t origin,
    std::uint16_t entry,
    const std::string& function_name,
    const std::vector<std::uint16_t>& additional_entries,
    bool single_step)
{
    validate_function_name(function_name);
    const auto instructions = decode(code, origin, entry, additional_entries);
    std::ostringstream output;
    output << "#include \"recompiler/cpu.h\"\n\n"
           << "void " << function_name << "(Cpu& cpu)\n"
           << "{\n";
    if (single_step) {
        output << "    ++cpu.cycles;\n"
               << "    if (cpu.halted) return;\n"
               << "    if (cpu.skip_cycles-- > 1) return;\n"
               << "    cpu.skip_cycles = 0;\n"
               << "    if (cpu.pending_nmi) { cpu.service_nmi(); return; }\n"
               << "    if (cpu.pending_irq && !cpu.get_flag(Cpu::InterruptDisableFlag)) {\n"
               << "        cpu.service_irq();\n"
               << "        return;\n"
               << "    }\n"
               << "    if (cpu.instruction_hook && cpu.instruction_hook(cpu.pc)) return;\n"
               << "    cpu.halted = false;\n"
               << "    goto __recompiler_pc_dispatch;\n";
    } else {
        output << "    cpu.halted = false;\n"
               << "    cpu.native_call_depth = 0;\n"
               << "    cpu.pc = " << hex_value(entry, 4) << ";\n"
               << "    goto " << label(entry) << ";\n";
    }
    for (const auto& instruction : instructions) {
        emit_instruction(output, instruction, single_step);
    }
    if (single_step
        || std::any_of(instructions.begin(), instructions.end(), [](const auto& instruction) {
            return instruction.operation == Operation::Return
                || instruction.operation == Operation::ReturnInterrupt
                || instruction.operation == Operation::IndirectJump;
        })) {
        output << "__recompiler_pc_dispatch:\n"
               << "    switch (cpu.pc) {\n";
        for (const auto& instruction : instructions) {
            output << "    case " << hex_value(instruction.address, 4)
                   << ": goto " << label(instruction.address) << ";\n";
        }
        output << "    default:\n"
               << "        cpu.halted = true;\n"
               << "        return;\n"
               << "    }\n";
    }
    output << "}\n";
    return output.str();
}
