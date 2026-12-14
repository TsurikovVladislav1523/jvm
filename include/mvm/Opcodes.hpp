/**
 * @file Opcodes.hpp
 * @brief Система команд (ISA) виртуальной машины.
 *
 * Архитектура — стековая: операнды инструкций берутся с вершины стека
 * операндов текущего кадра, результат кладётся обратно на стек.
 * Каждая инструкция кодируется одним байтом кода операции, за которым
 * следует не более одного непосредственного операнда (little-endian).
 *
 * Полный перечень инструкций с описанием — в docs/ISA.md.
 * Таблица ниже — единственный источник истины: из неё строятся enum Op,
 * ассемблер, дизассемблер, загрузчик-валидатор и трассировщик.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mvm {

/**
 * @brief Тип непосредственного операнда инструкции.
 */
enum class Operand : uint8_t {
    None,    ///< Операнда нет.
    Imm64,   ///< Знаковое 64-битное целое (8 байт).
    Str,     ///< Индекс в пуле строк (4 байта).
    Local,   ///< Номер локальной переменной (2 байта).
    Global,  ///< Номер глобальной переменной (2 байта).
    Target,  ///< Адрес перехода внутри функции (4 байта).
    Func,    ///< Номер функции (4 байта).
    Class,   ///< Номер класса (4 байта).
    Field,   ///< Номер класса (4 байта) + номер поля (2 байта).
    Method,  ///< Номер класса (4 байта) + слот vtable (2 байта).
};

/// Размер операнда в байтах.
constexpr std::size_t operand_size(Operand k) {
    switch (k) {
        case Operand::None: return 0;
        case Operand::Imm64: return 8;
        case Operand::Local:
        case Operand::Global: return 2;
        case Operand::Str:
        case Operand::Target:
        case Operand::Func:
        case Operand::Class: return 4;
        case Operand::Field:
        case Operand::Method: return 6;
    }
    return 0;
}

// clang-format off
/**
 * @brief X-макрос со списком всех инструкций: имя, код, тип операнда.
 */
#define MVM_OPCODES(X)                    \
    /* --- стек и константы --- */        \
    X(NOP,          0x00, None)           \
    X(PUSH_INT,     0x01, Imm64)          \
    X(PUSH_STR,     0x02, Str)            \
    X(PUSH_NULL,    0x03, None)           \
    X(POP,          0x04, None)           \
    X(DUP,          0x05, None)           \
    X(SWAP,         0x06, None)           \
    /* --- переменные --- */              \
    X(LOAD_LOCAL,   0x10, Local)          \
    X(STORE_LOCAL,  0x11, Local)          \
    X(LOAD_GLOBAL,  0x12, Global)         \
    X(STORE_GLOBAL, 0x13, Global)         \
    /* --- арифметика и логика --- */     \
    X(ADD,          0x20, None)           \
    X(SUB,          0x21, None)           \
    X(MUL,          0x22, None)           \
    X(DIV,          0x23, None)           \
    X(MOD,          0x24, None)           \
    X(NEG,          0x25, None)           \
    X(AND,          0x26, None)           \
    X(OR,           0x27, None)           \
    X(XOR,          0x28, None)           \
    X(NOT,          0x29, None)           \
    /* --- сравнения --- */               \
    X(CMP_EQ,       0x30, None)           \
    X(CMP_NE,       0x31, None)           \
    X(CMP_LT,       0x32, None)           \
    X(CMP_LE,       0x33, None)           \
    X(CMP_GT,       0x34, None)           \
    X(CMP_GE,       0x35, None)           \
    /* --- переходы --- */                \
    X(JMP,          0x40, Target)         \
    X(JMP_IF_FALSE, 0x41, Target)         \
    X(JMP_IF_TRUE,  0x42, Target)         \
    /* --- функции --- */                 \
    X(CALL,         0x50, Func)           \
    X(RET,          0x51, None)           \
    X(INVOKE_VIRTUAL, 0x52, Method)       \
    /* --- объекты --- */                 \
    X(NEW_OBJ,      0x60, Class)          \
    X(GET_FIELD,    0x61, Field)          \
    X(SET_FIELD,    0x62, Field)          \
    X(INSTANCEOF,   0x63, Class)          \
    /* --- массивы (куча) --- */          \
    X(NEW_ARRAY,    0x68, None)           \
    X(ARRAY_LOAD,   0x69, None)           \
    X(ARRAY_STORE,  0x6A, None)           \
    X(ARRAY_LEN,    0x6B, None)           \
    /* --- исключения --- */              \
    X(THROW,        0x70, None)           \
    /* --- ввод-вывод --- */              \
    X(PRINT,        0x80, None)           \
    X(WRITE,        0x81, None)           \
    X(READ_INT,     0x82, None)           \
    /* --- служебные --- */               \
    X(GC,           0x90, None)           \
    X(HALT,         0xFF, None)
// clang-format on

/// Код операции.
enum class Op : uint8_t {
#define MVM_X(name, code, kind) name = code,
    MVM_OPCODES(MVM_X)
#undef MVM_X
};

/// Описание инструкции в таблице ISA.
struct OpInfo {
    Op op;                  ///< Код операции.
    std::string_view name;  ///< Мнемоника для ассемблера.
    Operand operand;        ///< Тип операнда.
};

/// Описание инструкции по коду; std::nullopt, если такого кода нет.
std::optional<OpInfo> op_info(uint8_t code);

/// Описание инструкции по мнемонике; std::nullopt, если такой нет.
std::optional<OpInfo> op_info_by_name(std::string_view name);

/// Полная длина инструкции в байтах (код + операнд).
inline std::size_t instruction_size(const OpInfo& info) { return 1 + operand_size(info.operand); }

}  // namespace mvm
