#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <variant>

enum class OpCode : uint8_t {
    NOP = 0x00,
    PUSH_INT,       // PUSH_INT <int64_t>
    LOAD_LOCAL,     // LOAD_LOCAL <uint16_t idx>
    STORE_LOCAL,    // STORE_LOCAL <uint16_t idx>
    ADD, SUB, MUL, DIV,
    CMP_EQ, CMP_LT,
    JMP,            // JMP <uint32_t target_pc>
    JMP_IF_FALSE,   // JMP_IF_FALSE <uint32_t target_pc>
    CALL,           // CALL <uint32_t func_id, uint8_t arg_count>
    INVOKE_VIRTUAL, // INVOKE_VIRTUAL <uint16_t vtable_idx, uint8_t arg_count>
    RET,
    NEW_OBJ,        // NEW_OBJ <uint32_t class_id>
    GET_FIELD,      // GET_FIELD <uint16_t field_idx>
    SET_FIELD,      // SET_FIELD <uint16_t field_idx>
    THROW,
    PRINT,
    HALT = 0xFF
};

struct GcObject;
struct Function;


using Value = std::variant<std::nullptr_t, int64_t, GcObject*>;

struct ClassMetadata {
    uint32_t id = 0;
    std::string name;
    uint32_t parent_id = 0;
    uint16_t field_count = 0;
    std::vector<const Function*> vtable;
};