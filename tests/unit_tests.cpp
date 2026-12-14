/**
 * @file unit_tests.cpp
 * @brief Модульные тесты ядра ВМ (без внешних библиотек).
 *
 * Запуск: ./build/unit_tests (или ctest / make test).
 */
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "mvm/Assembler.hpp"
#include "mvm/BytecodeFile.hpp"
#include "mvm/Bytes.hpp"
#include "mvm/Disassembler.hpp"
#include "mvm/Errors.hpp"
#include "mvm/Heap.hpp"
#include "mvm/Opcodes.hpp"
#include "mvm/Validator.hpp"
#include "mvm/VM.hpp"

using namespace mvm;

// ===================================================================== мини-фреймворк

namespace {

struct TestCase {
    const char* name;
    std::function<void()> fn;
};

std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

struct CheckFailed {
    std::string what;
};

#define TEST(name)                                         \
    static void name();                                    \
    static Registrar registrar_##name(#name, name);        \
    static void name()

#define CHECK(cond)                                                                                   \
    do {                                                                                              \
        if (!(cond)) throw CheckFailed{std::string(__FILE__) + ":" + std::to_string(__LINE__) + ": " #cond}; \
    } while (0)

#define CHECK_EQ(a, b)                                                                                 \
    do {                                                                                               \
        auto va = (a);                                                                                 \
        auto vb = (b);                                                                                 \
        if (!(va == vb)) {                                                                             \
            std::ostringstream os;                                                                     \
            os << __FILE__ << ":" << __LINE__ << ": " #a " == " #b "\n    слева:  " << va              \
               << "\n    справа: " << vb;                                                              \
            throw CheckFailed{os.str()};                                                               \
        }                                                                                              \
    } while (0)

template <typename E, typename F>
bool throws(F&& f) {
    try {
        f();
    } catch (const E&) {
        return true;
    }
    return false;
}

/// Результат запуска программы.
struct RunResult {
    int code;
    std::string out;
    std::string err;
};

RunResult run_source(const std::string& src, const std::string& input = "", VmOptions opts = {}) {
    Program p = Assembler::assemble(src, "test.asm");
    validate_program(p);
    std::istringstream in(input);
    std::ostringstream out, err;
    VM vm(p, opts, in, out, err);
    int code = vm.run();
    return {code, out.str(), err.str()};
}

bool contains(const std::string& s, const std::string& sub) { return s.find(sub) != std::string::npos; }

}  // namespace

// ===================================================================== ISA и байты

TEST(opcode_table_is_consistent) {
    int count = 0;
    for (int code = 0; code < 256; ++code) {
        auto info = op_info(static_cast<uint8_t>(code));
        if (!info) continue;
        ++count;
        CHECK_EQ(static_cast<int>(info->op), code);
        auto by_name = op_info_by_name(info->name);
        CHECK(by_name.has_value());
        CHECK_EQ(static_cast<int>(by_name->op), code);
    }
    CHECK(count >= 40);
    CHECK(!op_info_by_name("NO_SUCH_OP").has_value());
}

TEST(little_endian_roundtrip) {
    std::vector<uint8_t> buf;
    bytes::write_le<uint16_t>(buf, 0xBEEF);
    bytes::write_le<uint32_t>(buf, 0xDEADBEEF);
    bytes::write_le<int64_t>(buf, -2);
    CHECK_EQ(buf.size(), std::size_t{14});
    CHECK_EQ(buf[0], 0xEF);  // младший байт первым
    CHECK_EQ(bytes::read_u16(buf.data()), 0xBEEF);
    CHECK_EQ(bytes::read_u32(buf.data() + 2), 0xDEADBEEFu);
    CHECK_EQ(bytes::read_i64(buf.data() + 6), int64_t{-2});
}

// ===================================================================== ассемблер

TEST(assembler_simple_program) {
    auto r = run_source(".func main\n PUSH_INT 2\n PUSH_INT 3\n ADD\n PRINT\n.end\n");
    CHECK_EQ(r.code, 0);
    CHECK_EQ(r.out, std::string("5\n"));
}

TEST(assembler_forward_call_and_named_locals) {
    auto r = run_source(R"(
.func main
    PUSH_INT 4
    CALL sq
    PRINT
.end
.func sq x
    .locals y
    LOAD_LOCAL x
    LOAD_LOCAL x
    MUL
    STORE_LOCAL y
    LOAD_LOCAL y
    RET
.end
)");
    CHECK_EQ(r.out, std::string("16\n"));
}

TEST(assembler_reports_all_errors_with_lines) {
    try {
        Assembler::assemble(".func main\n FOO\n JMP missing\n PUSH_INT zz\n.end\n", "x.asm");
        CHECK(false);
    } catch (const AssembleError& e) {
        CHECK_EQ(e.diagnostics().size(), std::size_t{3});
        CHECK(contains(e.diagnostics()[0], "x.asm:2:"));
        CHECK(contains(e.diagnostics()[1], "x.asm:3:"));
        CHECK(contains(e.diagnostics()[2], "x.asm:4:"));
    }
}

TEST(assembler_constants_and_literals) {
    auto r = run_source(".const K 0x10\n.func main\n PUSH_INT K\n PRINT\n PUSH_INT 'z'\n PRINT\n"
                        " PUSH_STR \"a\\tb\"\n PRINT\n PUSH_INT -9223372036854775808\n PRINT\n.end\n");
    CHECK_EQ(r.out, std::string("16\n122\na\tb\n-9223372036854775808\n"));
}

TEST(assembler_rejects_int_overflow_literal) {
    CHECK(throws<AssembleError>([] { Assembler::assemble(".func main\n PUSH_INT 9223372036854775808\n.end\n"); }));
}

// ===================================================================== бинарный формат и загрузчик

static const char* kRichProgram = R"(
.global g
.class A
    .field x
.end
.class B extends A
    .field y
.end
.method A get
    LOAD_LOCAL this
    GET_FIELD A.x
    RET
.end
.method B get
    PUSH_INT 100
    RET
.end
.func main
    .locals o
    .catch t e h ANY
t:
    NEW_OBJ B
    STORE_LOCAL o
    LOAD_LOCAL o
    INVOKE_VIRTUAL A.get
    STORE_GLOBAL g
    PUSH_STR "ok"
    PRINT
e:
    LOAD_GLOBAL g
    PRINT
    HALT
h:
    POP
.end
)";

TEST(bytecode_roundtrip_preserves_program) {
    Program p = Assembler::assemble(kRichProgram, "rich.asm");
    auto bin = bytecode::serialize(p);
    CHECK(bytecode::has_magic(std::string(bin.begin(), bin.end())));
    Program q = bytecode::deserialize(bin);
    validate_program(q);
    CHECK(q.strings == p.strings);
    CHECK(q.globals == p.globals);
    CHECK_EQ(q.classes.size(), p.classes.size());
    CHECK_EQ(q.functions.size(), p.functions.size());
    for (std::size_t i = 0; i < p.functions.size(); ++i) {
        CHECK(q.functions[i].code == p.functions[i].code);
        CHECK_EQ(q.functions[i].handlers.size(), p.functions[i].handlers.size());
        CHECK_EQ(q.functions[i].lines.size(), p.functions[i].lines.size());
    }
    for (std::size_t i = 0; i < p.classes.size(); ++i) {
        CHECK_EQ(q.classes[i].name, p.classes[i].name);
        CHECK(q.classes[i].vtable == p.classes[i].vtable);
        CHECK(q.classes[i].fields == p.classes[i].fields);
    }
    CHECK_EQ(q.entry, p.entry);
    // повторная сериализация даёт те же байты
    CHECK(bytecode::serialize(q) == bin);
}

TEST(bytecode_every_truncation_is_rejected) {
    Program p = Assembler::assemble(kRichProgram, "rich.asm");
    auto bin = bytecode::serialize(p);
    for (std::size_t len = 0; len < bin.size(); ++len) {
        std::vector<uint8_t> cut(bin.begin(), bin.begin() + static_cast<std::ptrdiff_t>(len));
        CHECK(throws<LoadError>([&] {
            Program q = bytecode::deserialize(cut);
            validate_program(q);
        }));
    }
}

TEST(bytecode_corruption_never_crashes_loader) {
    // Порча каждого байта: загрузчик+валидатор либо отвергают файл, либо
    // принимают структурно корректную программу — но не падают.
    Program p = Assembler::assemble(kRichProgram, "rich.asm");
    auto bin = bytecode::serialize(p);
    int rejected = 0;
    for (std::size_t i = 4; i < bin.size(); ++i) {
        for (uint8_t val : {uint8_t{0x00}, uint8_t{0xFF}, uint8_t{0x7F}}) {
            auto bad = bin;
            if (bad[i] == val) continue;
            bad[i] = val;
            try {
                Program q = bytecode::deserialize(bad);
                validate_program(q);
            } catch (const LoadError&) {
                ++rejected;
            }
        }
    }
    CHECK(rejected > 0);
}

TEST(bytecode_rejects_bad_magic_and_version) {
    std::vector<uint8_t> junk = {'X', 'Y', 'Z', 'W', 1, 0};
    CHECK(throws<LoadError>([&] { bytecode::deserialize(junk); }));
    Program p = Assembler::assemble(".func main\n HALT\n.end\n");
    auto bin = bytecode::serialize(p);
    bin[4] = 99;  // версия
    CHECK(throws<LoadError>([&] { bytecode::deserialize(bin); }));
}

TEST(validator_rejects_jump_into_instruction) {
    Program p = Assembler::assemble(".func main\n PUSH_INT 1\nl:\n JMP l\n.end\n");
    validate_program(p);
    // JMP находится по адресу 9, цель — 4 байта после кода операции
    bytes::patch_u32(p.functions[0].code, 10, 3);  // адрес 3 — середина PUSH_INT
    CHECK(throws<LoadError>([&] { validate_program(p); }));
}

TEST(validator_rejects_bad_local_index) {
    Program p = Assembler::assemble(".func main\n .locals a\n LOAD_LOCAL a\n PRINT\n.end\n");
    p.functions[0].code[1] = 5;  // LOAD_LOCAL 5 при одной переменной
    CHECK(throws<LoadError>([&] { validate_program(p); }));
}

// ===================================================================== дизассемблер

TEST(disassembler_output_reassembles_to_same_code) {
    Program p = Assembler::assemble(kRichProgram, "rich.asm");
    std::string text = Disassembler::disassemble(p);
    Program q = Assembler::assemble(text, "dis.asm");
    CHECK_EQ(q.functions.size(), p.functions.size());
    for (std::size_t i = 0; i < p.functions.size(); ++i) {
        CHECK_EQ(q.functions[i].name, p.functions[i].name);
        CHECK(q.functions[i].code == p.functions[i].code);
        CHECK_EQ(q.functions[i].handlers.size(), p.functions[i].handlers.size());
    }
    CHECK(Disassembler::disassemble(q).size() > 0);
}

// ===================================================================== куча и сборщик мусора

namespace {
/// Куча с заданным набором корней.
struct HeapFixture {
    Heap heap;
    std::vector<Value> roots;
    HeapFixture(std::size_t size, GcMode mode) : heap(size, mode) {
        heap.set_roots([this](const Heap::RootVisitor& v) {
            for (Value& r : roots) v(r);
        });
    }
};
}  // namespace

TEST(heap_gc_frees_unreachable_keeps_reachable) {
    for (GcMode mode : {GcMode::MarkSweep, GcMode::MarkCompact}) {
        HeapFixture f(64 * 1024, mode);
        uint32_t keep = f.heap.allocate(ObjKind::Array, 2, 2);
        f.heap.set(keep, 0, Value::integer(42));
        f.roots.push_back(Value::ref(keep));
        for (int i = 0; i < 10; ++i) f.heap.allocate(ObjKind::Array, 4, 4);  // мусор
        CHECK_EQ(f.heap.object_count(), std::size_t{11});
        f.heap.collect("тест");
        CHECK_EQ(f.heap.object_count(), std::size_t{1});
        CHECK_EQ(f.heap.stats().objects_freed, uint64_t{10});
        CHECK_EQ(f.heap.get(f.roots[0].as_ref(), 0).raw, int64_t{42});
    }
}

TEST(heap_collects_cycles) {
    HeapFixture f(16 * 1024, GcMode::MarkSweep);
    uint32_t a = f.heap.allocate(ObjKind::Array, 1, 1);
    uint32_t b = f.heap.allocate(ObjKind::Array, 1, 1);
    f.heap.set(a, 0, Value::ref(b));
    f.heap.set(b, 0, Value::ref(a));  // цикл a <-> b без внешних ссылок
    f.heap.collect("тест");
    CHECK_EQ(f.heap.object_count(), std::size_t{0});
}

TEST(heap_compaction_moves_objects_and_updates_references) {
    HeapFixture f(16 * 1024, GcMode::MarkCompact);
    uint32_t garbage = f.heap.allocate(ObjKind::Array, 8, 8);
    uint32_t a = f.heap.allocate(ObjKind::Array, 1, 1);
    uint32_t b = f.heap.allocate(ObjKind::Array, 1, 1);
    f.heap.set(a, 0, Value::ref(b));
    f.heap.set(b, 0, Value::integer(7));
    f.roots.push_back(Value::ref(a));
    (void)garbage;
    f.heap.collect("тест");
    const uint32_t new_a = f.roots[0].as_ref();
    CHECK(new_a < a);                     // объект сдвинулся к началу кучи
    CHECK_EQ(new_a, Heap::kBase);
    const uint32_t new_b = f.heap.get(new_a, 0).as_ref();
    CHECK(new_b < b);                     // ссылка в поле переписана
    CHECK_EQ(f.heap.get(new_b, 0).raw, int64_t{7});
    CHECK_EQ(f.heap.stats().objects_moved, uint64_t{2});
    CHECK_EQ(f.heap.largest_free_block(), f.heap.free_bytes());  // нет фрагментации
}

TEST(heap_mark_sweep_reuses_freed_block) {
    HeapFixture f(16 * 1024, GcMode::MarkSweep);
    uint32_t a = f.heap.allocate(ObjKind::Array, 4, 4);
    uint32_t b = f.heap.allocate(ObjKind::Array, 4, 4);
    f.roots.push_back(Value::ref(b));
    f.heap.collect("тест");                         // a освобождён, b на месте
    CHECK_EQ(f.roots[0].as_ref(), b);               // mark-sweep не двигает объекты
    uint32_t c = f.heap.allocate(ObjKind::Array, 4, 4);
    CHECK_EQ(c, a);                                  // first-fit занял освободившийся блок
}

TEST(heap_exhaustion_throws) {
    HeapFixture f(1024, GcMode::MarkCompact);
    CHECK(throws<HeapExhausted>([&] {
        for (int i = 0; i < 1000; ++i) f.roots.push_back(Value::ref(f.heap.allocate(ObjKind::Array, 2, 2)));
    }));
}

TEST(heap_deep_list_marking_does_not_overflow_native_stack) {
    // 200000 узлов в одной цепочке: рекурсивная пометка переполнила бы стек C++.
    HeapFixture f(32u << 20, GcMode::MarkCompact);
    Value head = Value::null();
    f.roots.push_back(head);
    for (int i = 0; i < 200000; ++i) {
        uint32_t n = f.heap.allocate(ObjKind::Array, 1, 1);
        f.heap.set(n, 0, f.roots[0]);
        f.roots[0] = Value::ref(n);
    }
    f.heap.collect("тест");
    CHECK_EQ(f.heap.object_count(), std::size_t{200000});
}

// ===================================================================== интерпретатор

TEST(vm_arithmetic_wraps_without_ub) {
    auto r = run_source(".func main\n PUSH_INT -9223372036854775808\n PUSH_INT -1\n DIV\n PRINT\n"
                        " PUSH_INT -9223372036854775808\n PUSH_INT -1\n MOD\n PRINT\n"
                        " PUSH_INT 9223372036854775807\n PUSH_INT 2\n MUL\n PRINT\n.end\n");
    CHECK_EQ(r.code, 0);
    CHECK_EQ(r.out, std::string("-9223372036854775808\n0\n-2\n"));
}

TEST(vm_reads_input) {
    auto r = run_source(".func main\n READ_INT\n READ_INT\n MUL\n PRINT\n.end\n", "6 7");
    CHECK_EQ(r.out, std::string("42\n"));
}

TEST(vm_type_error_is_fatal_with_location) {
    auto r = run_source(".func main\n PUSH_NULL\n PUSH_INT 1\n ADD\n.end\n");
    CHECK_EQ(r.code, int{kExitRuntimeError});
    CHECK(contains(r.err, "ADD: ожидалось целое"));
    CHECK(contains(r.err, "test.asm:4"));
}

TEST(vm_exception_caught_by_base_class_across_frames) {
    auto r = run_source(R"(
.class MyError extends Exception
.end
.func main
    .catch t e h Exception
t:
    CALL thrower
e:
    HALT
h:
    GET_FIELD Exception.message
    PRINT
.end
.func thrower
    NEW_OBJ MyError
    DUP
    PUSH_STR "boom"
    SET_FIELD MyError.message
    THROW
.end
)");
    CHECK_EQ(r.code, 0);
    CHECK_EQ(r.out, std::string("boom\n"));
}

TEST(vm_uncaught_exception_exit_code) {
    auto r = run_source(".func main\n PUSH_INT 3\n NEW_ARRAY\n PUSH_INT 3\n ARRAY_LOAD\n.end\n");
    CHECK_EQ(r.code, int{kExitUncaughtException});
    CHECK(contains(r.err, "необработанное исключение IndexOutOfBoundsException"));
}

TEST(vm_stack_overflow_is_catchable) {
    VmOptions o;
    o.max_call_depth = 50;
    auto r = run_source(R"(
.func main
    .catch t e h StackOverflowError
t:
    CALL rec
e:
    HALT
h:
    PUSH_STR "caught"
    PRINT
.end
.func rec
    CALL rec
    RET
.end
)", "", o);
    CHECK_EQ(r.out, std::string("caught\n"));
}

TEST(vm_step_limit_stops_infinite_loop) {
    VmOptions o;
    o.max_steps = 1000;
    auto r = run_source(".func main\nl:\n JMP l\n.end\n", "", o);
    CHECK_EQ(r.code, int{kExitRuntimeError});
    CHECK(contains(r.err, "превышен лимит шагов"));
    o.max_steps = 4;  // ровно 4 инструкции укладываются в лимит
    auto ok = run_source(".func main\n PUSH_INT 1\n PRINT\n PUSH_INT 2\n PRINT\n.end\n", "", o);
    CHECK_EQ(ok.code, 0);
}

TEST(vm_virtual_dispatch_uses_runtime_class) {
    Program p = Assembler::assemble(kRichProgram, "rich.asm");
    std::istringstream in;
    std::ostringstream out, err;
    VM vm(p, {}, in, out, err);
    CHECK_EQ(vm.run(), 0);
    CHECK_EQ(out.str(), std::string("ok\n100\n"));  // вызван B.get, а не A.get
}

TEST(vm_gc_stress_preserves_semantics) {
    const char* src = R"(
.func main
    .locals list i
    PUSH_INT 0
    STORE_LOCAL i
loop:
    LOAD_LOCAL i
    PUSH_INT 300
    CMP_LT
    JMP_IF_FALSE done
    PUSH_INT 2
    NEW_ARRAY
    DUP
    PUSH_INT 0
    LOAD_LOCAL i
    ARRAY_STORE
    DUP
    PUSH_INT 1
    LOAD_LOCAL list
    ARRAY_STORE
    STORE_LOCAL list
    PUSH_INT 5
    NEW_ARRAY
    POP
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP loop
done:
    LOAD_LOCAL list
    PUSH_INT 0
    ARRAY_LOAD
    PRINT
.end
)";
    for (GcMode mode : {GcMode::MarkSweep, GcMode::MarkCompact}) {
        VmOptions o;
        o.gc_mode = mode;
        o.gc_stress = true;
        o.heap_size = 64 * 1024;
        auto r = run_source(src, "", o);
        CHECK_EQ(r.code, 0);
        CHECK_EQ(r.out, std::string("299\n"));
    }
}

// ===================================================================== запуск

int main() {
    int failed = 0;
    for (const TestCase& t : registry()) {
        try {
            t.fn();
            std::cout << "ok   " << t.name << "\n";
        } catch (const CheckFailed& e) {
            ++failed;
            std::cout << "FAIL " << t.name << "\n    " << e.what << "\n";
        } catch (const std::exception& e) {
            ++failed;
            std::cout << "FAIL " << t.name << "\n    исключение: " << e.what() << "\n";
        }
    }
    std::cout << "\nИтого: " << registry().size() - failed << "/" << registry().size() << " успешно\n";
    return failed ? 1 : 0;
}
