/**
 * @file VM.cpp
 * @brief Реализация интерпретатора: главный цикл, стек, диагностика.
 */
#include "mvm/VM.hpp"

#include <cstdio>
#include <istream>
#include <limits>
#include <ostream>
#include <sstream>

#include "mvm/Builtins.hpp"
#include "mvm/Bytes.hpp"
#include "mvm/Disassembler.hpp"
#include "mvm/Opcodes.hpp"

namespace mvm {
namespace {

std::string hex4(uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%04X", v);
    return buf;
}

/// Сложение/вычитание/умножение с переполнением по модулю 2^64 (без UB).
int64_t wrap_add(int64_t a, int64_t b) { return static_cast<int64_t>(static_cast<uint64_t>(a) + static_cast<uint64_t>(b)); }
int64_t wrap_sub(int64_t a, int64_t b) { return static_cast<int64_t>(static_cast<uint64_t>(a) - static_cast<uint64_t>(b)); }
int64_t wrap_mul(int64_t a, int64_t b) { return static_cast<int64_t>(static_cast<uint64_t>(a) * static_cast<uint64_t>(b)); }

}  // namespace

VM::VM(const Program& program, VmOptions options, std::istream& in, std::ostream& out, std::ostream& err)
    : prog_(program), opts_(options), in_(in), out_(out), err_(err), heap_(options.heap_size, options.gc_mode) {
    // Корни сборщика мусора: всё, откуда программа может достать ссылку.
    heap_.set_roots([this](const Heap::RootVisitor& visit) {
        for (Value& v : stack_) visit(v);
        for (Value& v : locals_) visit(v);
        for (Value& v : globals_) visit(v);
        visit(pending_);
    });
    heap_.set_stress(opts_.gc_stress);
    if (opts_.gc_log || opts_.trace) heap_.set_log(&err_);  // при трассировке видны и сборки мусора
}

// ===================================================================== запуск

int VM::run() {
    stack_.clear();
    locals_.clear();
    frames_.clear();
    globals_.assign(prog_.globals.size(), Value::null());
    pending_ = Value::null();
    halted_ = false;
    uncaught_ = false;
    steps_ = 0;

    if (prog_.entry >= prog_.functions.size()) {
        err_ << "ошибка: в программе нет точки входа\n";
        return kExitLoadError;
    }
    try {
        push_frame(prog_.entry, 0);
        execute();
    } catch (const RuntimeError& e) {
        out_.flush();
        err_ << e.what() << "\n";
        if (opts_.gc_stats) heap_.print_stats(err_);
        return kExitRuntimeError;
    }
    out_.flush();
    if (opts_.gc_stats) heap_.print_stats(err_);
    return uncaught_ ? kExitUncaughtException : kExitOk;
}

void VM::push_frame(uint32_t fn_index, std::size_t stack_base) {
    const Function& fn = prog_.functions[fn_index];
    Frame f;
    f.fn = fn_index;
    f.locals_base = locals_.size();
    f.stack_base = stack_base;
    locals_.resize(locals_.size() + fn.num_locals, Value::null());
    frames_.push_back(f);
}

/**
 * Вызов функции: аргументы снимаются со стека операндов вызывающего кадра
 * и становятся первыми локальными переменными нового кадра
 * (первый аргумент — в переменной 0). Стек операндов вызываемой функции
 * начинается с того места, где лежали аргументы.
 */
void VM::call_function(uint32_t fn_index) {
    const Function& callee = prog_.functions[fn_index];
    if (frames_.size() >= opts_.max_call_depth)
        raise(builtin::kStackOverflow, "переполнение стека вызовов (глубина " + std::to_string(opts_.max_call_depth) +
                                           ") при вызове '" + callee.name + "'");
    const std::size_t argc = callee.num_params;
    const std::size_t available = stack_.size() - frames_.back().stack_base;
    if (available < argc)
        fail("вызов '" + callee.name + "': ожидается аргументов — " + std::to_string(argc) + ", на стеке — " +
             std::to_string(available));
    const std::size_t args_start = stack_.size() - argc;
    push_frame(fn_index, args_start);
    const std::size_t base = frames_.back().locals_base;
    for (std::size_t i = 0; i < argc; ++i) locals_[base + i] = stack_[args_start + i];
    stack_.resize(args_start);
}

void VM::do_return(Value result) {
    const Frame f = frames_.back();
    frames_.pop_back();
    locals_.resize(f.locals_base);
    stack_.resize(f.stack_base);
    if (!frames_.empty()) push(result);
}

// ===================================================================== стек

void VM::push(Value v) {
    if (stack_.size() >= opts_.max_stack) fail("переполнение стека операндов (" + std::to_string(opts_.max_stack) + " значений)");
    stack_.push_back(v);
}

Value VM::pop() {
    if (stack_.size() <= frames_.back().stack_base) fail("стек операндов пуст: инструкции не хватает операндов");
    Value v = stack_.back();
    stack_.pop_back();
    return v;
}

Value& VM::top() {
    if (stack_.size() <= frames_.back().stack_base) fail("стек операндов пуст: инструкции не хватает операндов");
    return stack_.back();
}

int64_t VM::pop_int(const char* op) {
    Value v = pop();
    if (!v.is_int()) fail(std::string(op) + ": ожидалось целое (int), получено " + tag_name(v.tag) + " (" + format_value(v) + ")");
    return v.raw;
}

/// Снять со стека ссылку на блок вида @p kind (с проверкой null и типа).
uint32_t VM::pop_ref(const char* op, ObjKind kind) {
    Value v = pop();
    const char* want = kind == ObjKind::Array ? "массив" : "объект";
    if (v.is_null()) raise(builtin::kNullPointer, std::string(op) + ": обращение к null (ожидался " + want + ")");
    if (!v.is_ref()) fail(std::string(op) + ": ожидался " + want + ", получено " + tag_name(v.tag) + " (" + format_value(v) + ")");
    if (!heap_.is_object(v.as_ref())) fail(std::string(op) + ": недействительная ссылка " + hex4(v.as_ref()));
    if (heap_.kind(v.as_ref()) != kind)
        fail(std::string(op) + ": ожидался " + want + ", получено " + describe_ref(v.as_ref(), false));
    return v.as_ref();
}

/// Выделить блок в куче; нехватка памяти — фатальная ошибка с подробностями.
uint32_t VM::allocate(ObjKind kind, uint32_t aux, uint32_t nslots) {
    try {
        return heap_.allocate(kind, aux, nslots);
    } catch (const HeapExhausted& e) {
        fail(std::string("недостаточно памяти в куче: ") + e.what());
    }
}

// ===================================================================== исключения

/// Строка, созданная во время выполнения; индекс продолжает пул строк программы.
uint32_t VM::runtime_string(const std::string& s) {
    auto it = runtime_string_index_.find(s);
    if (it != runtime_string_index_.end()) return it->second;
    auto idx = static_cast<uint32_t>(prog_.strings.size() + runtime_strings_.size());
    runtime_strings_.push_back(s);
    runtime_string_index_.emplace(s, idx);
    return idx;
}

/**
 * Возбудить встроенное исключение: создать объект класса @p builtin_class
 * с полем message и прервать текущую инструкцию (C++-исключение
 * PendingThrow ловит главный цикл и запускает раскрутку стека ВМ).
 */
void VM::raise(const char* builtin_class, const std::string& message) {
    auto cls = prog_.find_class(builtin_class);
    if (!cls) fail(message);  // в программе нет встроенных классов — остаётся фатальная ошибка
    const uint32_t obj = allocate(ObjKind::Object, *cls, static_cast<uint32_t>(prog_.classes[*cls].fields.size()));
    heap_.set(obj, 0, Value::str(runtime_string(message)));
    pending_ = Value::ref(obj);
    throw PendingThrow{};
}

/**
 * Раскрутка стека. В каждом кадре (сверху вниз) по таблице обработчиков
 * ищется запись, диапазон которой содержит адрес текущей инструкции кадра
 * (для вызывающих кадров — адрес инструкции CALL), а класс совпадает с
 * классом исключения или является его предком. Найден — стек операндов
 * кадра очищается, на него кладётся исключение, выполнение продолжается с
 * обработчика. Нет — кадр снимается.
 */
void VM::throw_value(Value exception) {
    pending_ = exception;
    const uint32_t cls = heap_.aux(exception.as_ref());
    const std::string trace = stack_trace();  // запоминаем, где возникло исключение
    if (opts_.trace) {
        const uint32_t r = exception.as_ref();
        err_ << "[trace] исключение " << class_name_of(r);
        if (heap_.nslots(r) > 0 && !heap_.get(r, 0).is_null()) err_ << ": " << format_value(heap_.get(r, 0));
        err_ << "\n";
    }

    while (!frames_.empty()) {
        Frame& f = frames_.back();
        const Function& fn = prog_.functions[f.fn];
        for (const ExceptionEntry& h : fn.handlers) {
            if (f.instr_pc >= h.start && f.instr_pc < h.end && (h.class_id == kNone || prog_.is_subclass(cls, h.class_id))) {
                stack_.resize(f.stack_base);
                stack_.push_back(pending_);
                pending_ = Value::null();
                f.pc = h.handler;
                if (opts_.trace)
                    err_ << "[trace]   обработчик найден: " << fn.name << " " << hex4(h.handler) << "\n";
                return;
            }
        }
        if (opts_.trace) err_ << "[trace]   снят кадр " << fn.name << " (обработчика нет)\n";
        locals_.resize(f.locals_base);
        stack_.resize(f.stack_base);
        frames_.pop_back();
    }

    // обработчик не найден
    out_.flush();
    const uint32_t ref = pending_.as_ref();
    err_ << "необработанное исключение " << class_name_of(ref);
    if (heap_.nslots(ref) > 0 && !heap_.get(ref, 0).is_null()) err_ << ": " << format_value(heap_.get(ref, 0));
    err_ << "\n  " << trace << "\n";
    pending_ = Value::null();
    uncaught_ = true;
    halted_ = true;
}

// ===================================================================== вывод

std::string VM::describe_ref(uint32_t ref, bool with_address) const {
    std::string s;
    if (!heap_.is_object(ref)) return "<недействительная ссылка " + hex4(ref) + ">";
    if (heap_.kind(ref) == ObjKind::Array) {
        s = "<массив[" + std::to_string(heap_.aux(ref)) + "]";
    } else {
        s = "<" + class_name_of(ref);
    }
    if (with_address) s += "@" + hex4(ref);
    return s + ">";
}

std::string VM::format_value(const Value& v, bool with_address) const {
    switch (v.tag) {
        case Tag::Null: return "null";
        case Tag::Int: return std::to_string(v.raw);
        case Tag::Str: {
            const auto idx = static_cast<std::size_t>(v.raw);
            if (v.raw >= 0 && idx < prog_.strings.size()) return prog_.strings[idx];
            if (v.raw >= 0 && idx - prog_.strings.size() < runtime_strings_.size())
                return runtime_strings_[idx - prog_.strings.size()];
            return "<строка?>";
        }
        case Tag::Ref: {
            const uint32_t ref = v.as_ref();
            // Массив печатается поэлементно (вложенные ссылки — кратко), объект — именем класса.
            if (!with_address && heap_.is_object(ref) && heap_.kind(ref) == ObjKind::Array) {
                std::string s = "[";
                const uint32_t n = heap_.aux(ref);
                for (uint32_t i = 0; i < n; ++i) {
                    if (i) s += ", ";
                    if (i == 64) {
                        s += "... всего " + std::to_string(n);
                        break;
                    }
                    Value e = heap_.get(ref, i);
                    s += e.is_ref() ? describe_ref(e.as_ref(), false) : format_value(e);
                }
                return s + "]";
            }
            // Объект печатается с полями: Point{x=3, y=4}.
            if (!with_address && heap_.is_object(ref) && heap_.kind(ref) == ObjKind::Object) {
                const uint32_t cls = heap_.aux(ref);
                std::string s = class_name_of(ref) + "{";
                for (uint32_t i = 0; i < heap_.nslots(ref); ++i) {
                    if (i) s += ", ";
                    if (cls < prog_.classes.size() && i < prog_.classes[cls].fields.size()) s += prog_.classes[cls].fields[i] + "=";
                    Value e = heap_.get(ref, i);
                    s += e.is_ref() ? describe_ref(e.as_ref(), false) : format_value(e);
                }
                return s + "}";
            }
            return describe_ref(ref, with_address);
        }
    }
    return "?";
}

std::string VM::class_name_of(uint32_t ref) const {
    const uint32_t cls = heap_.aux(ref);
    return cls < prog_.classes.size() ? prog_.classes[cls].name : "<класс?>";
}

/// Снять со стека объект и проверить, что он экземпляр класса @p cls (или наследника).
uint32_t VM::pop_instance(const char* op, uint32_t cls) {
    uint32_t ref = pop_ref(op, ObjKind::Object);
    if (!prog_.is_subclass(heap_.aux(ref), cls))
        fail(std::string(op) + ": объект класса " + class_name_of(ref) + " не является экземпляром " + prog_.classes[cls].name);
    return ref;
}

/**
 * Виртуальный вызов: получатель (this) — самый глубокий из аргументов
 * метода на стеке. Функция берётся из vtable *фактического* класса
 * получателя по слоту, вычисленному ассемблером для статического класса.
 */
void VM::invoke_virtual(uint32_t cls, uint16_t slot) {
    const uint32_t declared = prog_.classes[cls].vtable[slot];
    const std::size_t argc = prog_.functions[declared].num_params;
    const std::size_t available = stack_.size() - frames_.back().stack_base;
    const std::string mname = prog_.classes[cls].name + "." + prog_.method_name(cls, slot);
    if (available < argc)
        fail("INVOKE_VIRTUAL " + mname + ": ожидается аргументов (с this) — " + std::to_string(argc) + ", на стеке — " +
             std::to_string(available));
    const Value receiver = stack_[stack_.size() - argc];
    if (receiver.is_null()) raise(builtin::kNullPointer, "INVOKE_VIRTUAL " + mname + ": вызов метода у null");
    if (!receiver.is_ref() || !heap_.is_object(receiver.as_ref()) || heap_.kind(receiver.as_ref()) != ObjKind::Object)
        fail("INVOKE_VIRTUAL " + mname + ": получатель не объект (" + format_value(receiver) + ")");
    const uint32_t actual = heap_.aux(receiver.as_ref());
    if (!prog_.is_subclass(actual, cls))
        fail("INVOKE_VIRTUAL " + mname + ": объект класса " + prog_.classes[actual].name + " не является " + prog_.classes[cls].name);
    call_function(prog_.classes[actual].vtable[slot]);
}

// ===================================================================== диагностика

std::string VM::location(const Frame& f) const {
    const Function& fn = prog_.functions[f.fn];
    std::string s = fn.name + "  pc=" + hex4(f.instr_pc);
    if (uint32_t line = fn.line_of(f.instr_pc)) s += "  (" + prog_.source_name + ":" + std::to_string(line) + ")";
    return s;
}

std::string VM::stack_trace() const {
    // Длинный стек (глубокая рекурсия) сокращается: 10 верхних и 5 нижних кадров.
    std::string s = "стек вызовов (последний вызов сверху):";
    const std::size_t n = frames_.size();
    for (std::size_t k = 0; k < n; ++k) {
        const std::size_t i = n - 1 - k;  // индекс кадра, сверху вниз
        if (n > 15 && k == 10) {
            s += "\n    ... пропущено кадров: " + std::to_string(n - 15) + " ...";
            k = n - 6;
            continue;
        }
        s += "\n    #" + std::to_string(i) + " " + location(frames_[i]);
    }
    return s;
}

void VM::fail(const std::string& message) const {
    std::ostringstream os;
    os << "ошибка выполнения: " << message;
    if (!frames_.empty()) {
        const Frame& f = frames_.back();
        const Function& fn = prog_.functions[f.fn];
        os << "\n  инструкция: " << Disassembler::format_instruction(prog_, fn, f.instr_pc);
        os << "\n  " << stack_trace();
    }
    throw RuntimeError(os.str());
}

void VM::trace_instruction(const Frame& f) const {
    const Function& fn = prog_.functions[f.fn];
    std::string instr = Disassembler::format_instruction(prog_, fn, f.instr_pc);
    std::ostringstream os;
    os << "[trace] " << std::string(frames_.size() - 1, ' ') << fn.name << " " << hex4(f.instr_pc) << "  " << instr;
    std::string line = os.str();
    if (line.size() < 60) line += std::string(60 - line.size(), ' ');
    line += " | стек: [";
    for (std::size_t i = f.stack_base; i < stack_.size(); ++i) {
        if (i > f.stack_base) line += ", ";
        line += stack_[i].is_str() ? Disassembler::quote(format_value(stack_[i])) : format_value(stack_[i], true);
    }
    line += "]";
    err_ << line << "\n";
}

// ===================================================================== главный цикл

void VM::execute() {
    while (!halted_ && !frames_.empty()) {
        Frame& fr = frames_.back();
        const Function& fn = prog_.functions[fr.fn];

        if (fr.pc >= fn.code.size()) {  // дошли до конца кода — неявный RET null
            fr.instr_pc = fr.pc;
            do_return(Value::null());
            continue;
        }
        fr.instr_pc = fr.pc;
        // Лимит шагов: гарантирует, что программа (в том числе с бесконечным
        // циклом) завершится за ограниченное число инструкций. Перехватить нельзя.
        if (opts_.max_steps && ++steps_ > opts_.max_steps)
            fail("превышен лимит шагов исполнения (" + std::to_string(opts_.max_steps) + " инструкций)");
        if (opts_.trace) trace_instruction(fr);

        const uint8_t opcode = fn.code[fr.pc];
        auto info = op_info(opcode);
        if (!info) fail("неизвестный код операции " + hex4(opcode));
        if (fr.pc + instruction_size(*info) > fn.code.size()) fail("операнд инструкции выходит за конец кода функции");
        const uint8_t* a = fn.code.data() + fr.pc + 1;  // операнд
        fr.pc += static_cast<uint32_t>(instruction_size(*info));

        try {
        switch (info->op) {
            // ------------------------------------------------ стек и константы
            case Op::NOP: break;
            case Op::PUSH_INT: push(Value::integer(bytes::read_i64(a))); break;
            case Op::PUSH_STR: {
                uint32_t idx = bytes::read_u32(a);
                if (idx >= prog_.strings.size()) fail("PUSH_STR: нет строки с индексом " + std::to_string(idx));
                push(Value::str(idx));
                break;
            }
            case Op::PUSH_NULL: push(Value::null()); break;
            case Op::POP: pop(); break;
            case Op::DUP: {
                Value v = top();
                push(v);
                break;
            }
            case Op::SWAP: {
                Value b = pop();
                Value a2 = pop();
                push(b);
                push(a2);
                break;
            }

            // ------------------------------------------------ переменные
            case Op::LOAD_LOCAL: {
                uint16_t idx = bytes::read_u16(a);
                if (idx >= fn.num_locals) fail("LOAD_LOCAL: нет локальной переменной " + std::to_string(idx));
                push(locals_[fr.locals_base + idx]);
                break;
            }
            case Op::STORE_LOCAL: {
                uint16_t idx = bytes::read_u16(a);
                if (idx >= fn.num_locals) fail("STORE_LOCAL: нет локальной переменной " + std::to_string(idx));
                Value v = pop();
                locals_[frames_.back().locals_base + idx] = v;
                break;
            }
            case Op::LOAD_GLOBAL: {
                uint16_t idx = bytes::read_u16(a);
                if (idx >= globals_.size()) fail("LOAD_GLOBAL: нет глобальной переменной " + std::to_string(idx));
                push(globals_[idx]);
                break;
            }
            case Op::STORE_GLOBAL: {
                uint16_t idx = bytes::read_u16(a);
                if (idx >= globals_.size()) fail("STORE_GLOBAL: нет глобальной переменной " + std::to_string(idx));
                globals_[idx] = pop();
                break;
            }

            // ------------------------------------------------ арифметика
            case Op::ADD: { int64_t b = pop_int("ADD"), x = pop_int("ADD"); push(Value::integer(wrap_add(x, b))); break; }
            case Op::SUB: { int64_t b = pop_int("SUB"), x = pop_int("SUB"); push(Value::integer(wrap_sub(x, b))); break; }
            case Op::MUL: { int64_t b = pop_int("MUL"), x = pop_int("MUL"); push(Value::integer(wrap_mul(x, b))); break; }
            case Op::DIV:
            case Op::MOD: {
                const char* name = info->op == Op::DIV ? "DIV" : "MOD";
                int64_t b = pop_int(name), x = pop_int(name);
                if (b == 0) raise(builtin::kArithmetic, std::string(name) + ": деление на ноль");
                int64_t r;
                if (x == std::numeric_limits<int64_t>::min() && b == -1) r = info->op == Op::DIV ? x : 0;
                else r = info->op == Op::DIV ? x / b : x % b;
                push(Value::integer(r));
                break;
            }
            case Op::NEG: push(Value::integer(wrap_sub(0, pop_int("NEG")))); break;
            case Op::AND: { int64_t b = pop_int("AND"), x = pop_int("AND"); push(Value::integer(x & b)); break; }
            case Op::OR:  { int64_t b = pop_int("OR"),  x = pop_int("OR");  push(Value::integer(x | b)); break; }
            case Op::XOR: { int64_t b = pop_int("XOR"), x = pop_int("XOR"); push(Value::integer(x ^ b)); break; }
            case Op::NOT: push(Value::integer(pop_int("NOT") == 0 ? 1 : 0)); break;

            // ------------------------------------------------ сравнения
            case Op::CMP_EQ: { Value b = pop(), x = pop(); push(Value::integer(x == b ? 1 : 0)); break; }
            case Op::CMP_NE: { Value b = pop(), x = pop(); push(Value::integer(x == b ? 0 : 1)); break; }
            case Op::CMP_LT: { int64_t b = pop_int("CMP_LT"), x = pop_int("CMP_LT"); push(Value::integer(x < b)); break; }
            case Op::CMP_LE: { int64_t b = pop_int("CMP_LE"), x = pop_int("CMP_LE"); push(Value::integer(x <= b)); break; }
            case Op::CMP_GT: { int64_t b = pop_int("CMP_GT"), x = pop_int("CMP_GT"); push(Value::integer(x > b)); break; }
            case Op::CMP_GE: { int64_t b = pop_int("CMP_GE"), x = pop_int("CMP_GE"); push(Value::integer(x >= b)); break; }

            // ------------------------------------------------ переходы
            case Op::JMP: frames_.back().pc = bytes::read_u32(a); break;
            case Op::JMP_IF_FALSE: {
                uint32_t target = bytes::read_u32(a);
                if (pop_int("JMP_IF_FALSE") == 0) frames_.back().pc = target;
                break;
            }
            case Op::JMP_IF_TRUE: {
                uint32_t target = bytes::read_u32(a);
                if (pop_int("JMP_IF_TRUE") != 0) frames_.back().pc = target;
                break;
            }

            // ------------------------------------------------ функции
            case Op::CALL: call_function(bytes::read_u32(a)); break;  // fr больше не действителен
            case Op::RET: {
                Value result = stack_.size() > fr.stack_base ? stack_.back() : Value::null();
                do_return(result);
                break;
            }

            case Op::INVOKE_VIRTUAL: invoke_virtual(bytes::read_u32(a), bytes::read_u16(a + 4)); break;

            // ------------------------------------------------ объекты
            case Op::NEW_OBJ: {
                const uint32_t cls = bytes::read_u32(a);
                const auto nfields = static_cast<uint32_t>(prog_.classes[cls].fields.size());
                push(Value::ref(allocate(ObjKind::Object, cls, nfields)));
                break;
            }
            case Op::GET_FIELD: {
                const uint32_t cls = bytes::read_u32(a);
                const uint16_t field = bytes::read_u16(a + 4);
                const uint32_t obj = pop_instance("GET_FIELD", cls);
                push(heap_.get(obj, field));
                break;
            }
            case Op::SET_FIELD: {
                const uint32_t cls = bytes::read_u32(a);
                const uint16_t field = bytes::read_u16(a + 4);
                Value v = pop();
                const uint32_t obj = pop_instance("SET_FIELD", cls);
                heap_.set(obj, field, v);
                break;
            }
            case Op::INSTANCEOF: {
                const uint32_t cls = bytes::read_u32(a);
                Value v = pop();
                bool yes = v.is_ref() && heap_.is_object(v.as_ref()) && heap_.kind(v.as_ref()) == ObjKind::Object &&
                           prog_.is_subclass(heap_.aux(v.as_ref()), cls);
                push(Value::integer(yes ? 1 : 0));
                break;
            }

            // ------------------------------------------------ массивы
            case Op::NEW_ARRAY: {
                int64_t n = pop_int("NEW_ARRAY");
                if (n < 0) raise(builtin::kNegativeArraySize, "NEW_ARRAY: отрицательный размер массива " + std::to_string(n));
                if (n > 0x7FFFFFFF) fail("NEW_ARRAY: слишком большой массив (" + std::to_string(n) + ")");
                push(Value::ref(allocate(ObjKind::Array, static_cast<uint32_t>(n), static_cast<uint32_t>(n))));
                break;
            }
            case Op::ARRAY_LOAD: {
                int64_t i = pop_int("ARRAY_LOAD");
                uint32_t arr = pop_ref("ARRAY_LOAD", ObjKind::Array);
                if (i < 0 || i >= heap_.aux(arr))
                    raise(builtin::kIndexOutOfBounds, "ARRAY_LOAD: индекс " + std::to_string(i) + " вне границ массива длины " + std::to_string(heap_.aux(arr)));
                push(heap_.get(arr, static_cast<uint32_t>(i)));
                break;
            }
            case Op::ARRAY_STORE: {
                Value v = pop();
                int64_t i = pop_int("ARRAY_STORE");
                uint32_t arr = pop_ref("ARRAY_STORE", ObjKind::Array);
                if (i < 0 || i >= heap_.aux(arr))
                    raise(builtin::kIndexOutOfBounds, "ARRAY_STORE: индекс " + std::to_string(i) + " вне границ массива длины " + std::to_string(heap_.aux(arr)));
                heap_.set(arr, static_cast<uint32_t>(i), v);
                break;
            }
            case Op::ARRAY_LEN: {
                uint32_t arr = pop_ref("ARRAY_LEN", ObjKind::Array);
                push(Value::integer(heap_.aux(arr)));
                break;
            }

            // ------------------------------------------------ ввод-вывод
            case Op::PRINT: out_ << format_value(pop()) << '\n'; break;
            case Op::WRITE: out_ << format_value(pop()); break;
            case Op::READ_INT: {
                out_.flush();
                long long v = 0;
                if (!(in_ >> v)) {
                    const bool eof = in_.eof();
                    in_.clear();
                    if (!eof) in_.ignore(1);  // пропустить неверный символ, чтобы можно было повторить чтение
                    raise(builtin::kInput, eof ? "READ_INT: конец ввода" : "READ_INT: ожидалось целое число");
                }
                push(Value::integer(static_cast<int64_t>(v)));
                break;
            }

            // ------------------------------------------------ исключения
            case Op::THROW: {
                Value v = pop();
                if (v.is_null()) raise(builtin::kNullPointer, "THROW: попытка бросить null");
                if (!v.is_ref() || !heap_.is_object(v.as_ref()) || heap_.kind(v.as_ref()) != ObjKind::Object)
                    fail("THROW: бросать можно только объекты, получено " + std::string(tag_name(v.tag)) + " (" + format_value(v) + ")");
                auto base = prog_.find_class(builtin::kException);
                if (base && !prog_.is_subclass(heap_.aux(v.as_ref()), *base))
                    fail("THROW: класс " + class_name_of(v.as_ref()) + " не является наследником Exception");
                throw_value(v);
                break;
            }

            // ------------------------------------------------ служебные
            case Op::GC: heap_.collect("инструкция GC"); break;
            case Op::HALT: halted_ = true; break;
        }
        } catch (const PendingThrow&) {
            throw_value(pending_);
        }
    }
}

}  // namespace mvm
