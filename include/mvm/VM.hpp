/**
 * @file VM.hpp
 * @brief Интерпретатор байткода.
 *
 * Виртуальная машина исполняет mvm::Program. Состояние ВМ:
 *  - стек операндов (общий для всех кадров, у кадра есть «дно» stack_base);
 *  - стек локальных переменных (у кадра есть locals_base);
 *  - стек вызовов (кадры mvm::VM::Frame) — явный, рекурсия программы
 *    не использует рекурсию C++ и ограничена только max_call_depth;
 *  - глобальные переменные;
 *  - куча (mvm::Heap) — все эти области являются корнями для сборщика мусора.
 *
 * Исключения ВМ: инструкция THROW или ошибка, которую программа может
 * перехватить (деление на ноль, null, выход за границы...), создают объект
 * исключения и запускают раскрутку стека: в каждом кадре, начиная с текущего,
 * ищется подходящая запись таблицы обработчиков; кадры без обработчика
 * снимаются. Если обработчик не найден — печатается сообщение и стек вызовов
 * в точке возникновения, код завершения 3.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <unordered_map>
#include <vector>

#include "mvm/Errors.hpp"
#include "mvm/Heap.hpp"
#include "mvm/Program.hpp"
#include "mvm/Value.hpp"

namespace mvm {

/// Настройки запуска ВМ (задаются ключами командной строки).
struct VmOptions {
    bool trace = false;                      ///< Печатать каждую инструкцию (--trace).
    std::size_t max_stack = 1u << 20;        ///< Предельный размер стека операндов (значений).
    std::size_t max_call_depth = 10000;      ///< Предельная глубина стека вызовов (--max-depth).
    uint64_t max_steps = 0;                  ///< Лимит выполненных инструкций, 0 — без лимита (--max-steps).
    std::size_t heap_size = 4u << 20;        ///< Размер кучи в байтах (--heap=SIZE).
    GcMode gc_mode = GcMode::MarkCompact;    ///< Алгоритм сборки мусора (--gc=...).
    bool gc_stress = false;                  ///< Сборка перед каждым выделением (--gc-stress).
    bool gc_log = false;                     ///< Журнал каждой сборки в stderr (--gc-log).
    bool gc_stats = false;                   ///< Итоговая статистика кучи в stderr (--gc-stats).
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
    VM(const VM&) = delete;
    VM& operator=(const VM&) = delete;

    /**
     * @brief Выполнить программу с точки входа.
     * @return код завершения (см. mvm::ExitCode). Диагностика пишется в err.
     */
    int run();

    /**
     * @brief Текстовое представление значения (так его печатает PRINT).
     * @param with_address для ссылок добавлять адрес в куче (трассировка).
     */
    std::string format_value(const Value& v, bool with_address = false) const;

    /// Куча ВМ (для тестов и статистики).
    const Heap& heap() const { return heap_; }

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
    uint32_t pop_ref(const char* op, ObjKind kind);
    uint32_t pop_instance(const char* op, uint32_t cls);
    void invoke_virtual(uint32_t cls, uint16_t slot);

    // исключения
    /// Сигнал главному циклу: подготовлено исключение pending_, нужна раскрутка.
    struct PendingThrow {};
    [[noreturn]] void raise(const char* builtin_class, const std::string& message);
    void throw_value(Value exception);
    uint32_t runtime_string(const std::string& s);
    std::string class_name_of(uint32_t ref) const;
    uint32_t allocate(ObjKind kind, uint32_t aux, uint32_t nslots);
    std::string describe_ref(uint32_t ref, bool with_address) const;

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
    Heap heap_;
    Value pending_;                       ///< Исключение в процессе раскрутки (корень GC).
    std::vector<std::string> runtime_strings_;  ///< Строки, созданные ВМ (сообщения исключений).
    std::unordered_map<std::string, uint32_t> runtime_string_index_;
    bool halted_ = false;
    bool uncaught_ = false;
    uint64_t steps_ = 0;                  ///< Число выполненных инструкций.
};

}  // namespace mvm
