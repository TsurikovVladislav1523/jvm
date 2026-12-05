/**
 * @file VM.hpp
 * @brief Интерпретатор байткода.
 *
 * Виртуальная машина исполняет mvm::Program. Состояние ВМ:
 *  - стек операндов (общий для всех кадров, у кадра есть «дно» stack_base);
 *  - стек локальных переменных (у кадра есть locals_base);
 *  - стек вызовов (кадры mvm::VM::Frame) — явный, рекурсия программы
 *    не использует рекурсию C++ и ограничена только max_call_depth;
 *  - глобальные переменные.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

#include "mvm/Errors.hpp"
#include "mvm/Program.hpp"
#include "mvm/Value.hpp"

namespace mvm {

/// Настройки запуска ВМ (задаются ключами командной строки).
struct VmOptions {
    bool trace = false;                      ///< Печатать каждую инструкцию (--trace).
    std::size_t max_stack = 1u << 20;        ///< Предельный размер стека операндов (значений).
    std::size_t max_call_depth = 10000;      ///< Предельная глубина стека вызовов (--max-depth).
};

/// Интерпретатор байткода.
class VM {
public:
    /**
     * @param program программа (должна жить дольше ВМ);
     * @param options настройки;
     * @param in      поток ввода для READ_INT;
     * @param out     поток вывода для PRINT/WRITE;
     * @param err     поток диагностики (ошибки, трассировка).
     */
    VM(const Program& program, VmOptions options, std::istream& in, std::ostream& out, std::ostream& err);

    /**
     * @brief Выполнить программу с точки входа.
     * @return код завершения (см. mvm::ExitCode). Диагностика пишется в err.
     */
    int run();

    /// Текстовое представление значения (так его печатает PRINT).
    std::string format_value(const Value& v) const;

private:
    /// Кадр стека вызовов.
    struct Frame {
        uint32_t fn = 0;              ///< Номер функции.
        uint32_t pc = 0;              ///< Адрес следующей инструкции.
        uint32_t instr_pc = 0;        ///< Адрес выполняемой инструкции (для диагностики).
        std::size_t locals_base = 0;  ///< Начало локальных переменных в locals_.
        std::size_t stack_base = 0;   ///< Дно стека операндов кадра.
    };

    void execute();
    void push_frame(uint32_t fn_index, std::size_t stack_base);
    void call_function(uint32_t fn_index);
    void do_return(Value result);

    // стек операндов
    void push(Value v);
    Value pop();
    Value& top();
    int64_t pop_int(const char* op);

    // диагностика
    [[noreturn]] void fail(const std::string& message) const;
    std::string stack_trace() const;
    std::string location(const Frame& f) const;
    void trace_instruction(const Frame& f) const;

    const Program& prog_;
    VmOptions opts_;
    std::istream& in_;
    std::ostream& out_;
    std::ostream& err_;

    std::vector<Value> stack_;
    std::vector<Value> locals_;
    std::vector<Value> globals_;
    std::vector<Frame> frames_;
    bool halted_ = false;
};

}  // namespace mvm
