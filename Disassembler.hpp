
#pragma once
#include "Runtime.hpp"
#include <array>
#include <bit>
#include <format>
#include <print>
#include <span>

class Disassembler {
public:
    static void disassemble_program(const Program& prog) {
        std::println("=== DISASSEMBLY START ===");
        
        for (const auto& [id, cls] : prog.classes) {
            std::print(".class {} {} (id={})", cls.name, cls.field_count, cls.id);
            if (cls.parent_id != 0 && prog.classes.contains(cls.parent_id)) {
                std::print(" extends {}", prog.classes.at(cls.parent_id).name);
            }
            std::println("");

            if (!cls.vtable.empty()) {
                std::print("  .vtable:");
                for (size_t i = 0; i < cls.vtable.size(); ++i) {
                    std::print(" [{}]={}", i, cls.vtable[i]->name);
                }
                std::println("");
            }
        }

        for (const auto& [id, func] : prog.functions) {
            std::println("\n.func {} (id={}, locals={})", func.name, func.id, func.locals_count);
            for (const auto& ex : func.exception_table) {
                std::string catch_name = (ex.catch_class_id == 0) 
                    ? "ANY" 
                    : (prog.classes.contains(ex.catch_class_id) ? prog.classes.at(ex.catch_class_id).name : "Unknown");
                std::println("  .catch [0x{:04X}..0x{:04X}] -> 0x{:04X} ({})", 
                    ex.start_pc, ex.end_pc, ex.handler_pc, catch_name);
            }
            disassemble_code(func.code, prog);
        }
        std::println("=== DISASSEMBLY END ===\n");
    }

    static std::string format_instruction(std::span<const uint8_t> code, size_t& pc, const Program& prog) {
        const size_t offset = pc;
        const auto op = static_cast<OpCode>(code[pc++]);

        switch (op) {
            case OpCode::NOP:          return std::format("0x{:04X}: NOP", offset);
            case OpCode::ADD:          return std::format("0x{:04X}: ADD", offset);
            case OpCode::SUB:          return std::format("0x{:04X}: SUB", offset);
            case OpCode::MUL:          return std::format("0x{:04X}: MUL", offset);
            case OpCode::DIV:          return std::format("0x{:04X}: DIV", offset);
            case OpCode::CMP_EQ:       return std::format("0x{:04X}: CMP_EQ", offset);
            case OpCode::CMP_LT:       return std::format("0x{:04X}: CMP_LT", offset);
            case OpCode::RET:          return std::format("0x{:04X}: RET", offset);
            case OpCode::THROW:        return std::format("0x{:04X}: THROW", offset);
            case OpCode::PRINT:        return std::format("0x{:04X}: PRINT", offset);
            case OpCode::HALT:         return std::format("0x{:04X}: HALT", offset);

            case OpCode::PUSH_INT: {
                const auto val = read<int64_t>(code, pc);
                return std::format("0x{:04X}: PUSH_INT {}", offset, val);
            }
            case OpCode::LOAD_LOCAL: {
                const auto idx = read<uint16_t>(code, pc);
                return std::format("0x{:04X}: LOAD_LOCAL {}", offset, idx);
            }
            case OpCode::STORE_LOCAL: {
                const auto idx = read<uint16_t>(code, pc);
                return std::format("0x{:04X}: STORE_LOCAL {}", offset, idx);
            }
            case OpCode::JMP: {
                const auto target = read<uint32_t>(code, pc);
                return std::format("0x{:04X}: JMP 0x{:04X}", offset, target);
            }
            case OpCode::JMP_IF_FALSE: {
                const auto target = read<uint32_t>(code, pc);
                return std::format("0x{:04X}: JMP_IF_FALSE 0x{:04X}", offset, target);
            }
            case OpCode::NEW_OBJ: {
                const auto cls_id = read<uint32_t>(code, pc);
                const std::string name = prog.classes.contains(cls_id) ? prog.classes.at(cls_id).name : "?";
                return std::format("0x{:04X}: NEW_OBJ {} (id={})", offset, name, cls_id);
            }
            case OpCode::GET_FIELD: {
                const auto idx = read<uint16_t>(code, pc);
                return std::format("0x{:04X}: GET_FIELD {}", offset, idx);
            }
            case OpCode::SET_FIELD: {
                const auto idx = read<uint16_t>(code, pc);
                return std::format("0x{:04X}: SET_FIELD {}", offset, idx);
            }
            case OpCode::CALL: {
                const auto fn_id = read<uint32_t>(code, pc);
                const auto argc = read<uint8_t>(code, pc);
                const std::string name = prog.functions.contains(fn_id) ? prog.functions.at(fn_id).name : "?";
                return std::format("0x{:04X}: CALL {} argc={}", offset, name, argc);
            }
            case OpCode::INVOKE_VIRTUAL: {
                const auto v_idx = read<uint16_t>(code, pc);
                const auto argc = read<uint8_t>(code, pc);
                return std::format("0x{:04X}: INVOKE_VIRTUAL slot={} argc={}", offset, v_idx, argc);
            }
            default:
                return std::format("0x{:04X}: <UNKNOWN 0x{:02X}>", offset, static_cast<uint8_t>(op));
        }
    }

private:
    static void disassemble_code(std::span<const uint8_t> code, const Program& prog) {
        size_t pc = 0;
        while (pc < code.size()) {
            std::println("  {}", format_instruction(code, pc, prog));
        }
    }

    template <typename T>
        requires std::is_trivially_copyable_v<T>
    static T read(std::span<const uint8_t> code, size_t& pc) {
        std::array<uint8_t, sizeof(T)> buf{};
        std::ranges::copy_n(code.begin() + pc, sizeof(T), buf.begin());
        pc += sizeof(T);
        return std::bit_cast<T>(buf);
    }
};