
#pragma once
#include "ISA.hpp"
#include <algorithm>
#include <ranges>
#include <span>
#include <unordered_map>
#include <utility>

struct GcObject {
    bool marked = false;
    const ClassMetadata* klass = nullptr;
    std::vector<Value> fields;
    GcObject* next = nullptr;

    explicit GcObject(const ClassMetadata* cls)
        : klass(cls), fields(cls ? cls->field_count : 0, nullptr) {}
};

class Heap {
private:
    GcObject* head = nullptr;
    size_t allocated_bytes = 0;
    size_t gc_threshold = 1024 * 1024;

public:
    ~Heap() {
        while (head) {
            delete std::exchange(head, head->next);
        }
    }

    [[nodiscard]] GcObject* allocate(const ClassMetadata* cls) {
        auto* obj = new GcObject(cls);
        obj->next = std::exchange(head, obj);
        allocated_bytes += sizeof(GcObject) + obj->fields.size() * sizeof(Value);
        return obj;
    }

    // Принимает любые ranges (стеки, проекции фреймов) без аллокации временных векторов
    template <std::ranges::input_range R1, std::ranges::input_range R2>
    void collect_garbage(R1&& operand_roots, R2&& frame_local_roots) {
        for (const auto& val : operand_roots) mark_value(val);
        for (const auto& val : frame_local_roots) mark_value(val);

        GcObject** curr = &head;
        while (*curr) {
            if (!(*curr)->marked) {
                GcObject* unreached = *curr;
                *curr = unreached->next;
                allocated_bytes -= (sizeof(GcObject) + unreached->fields.size() * sizeof(Value));
                delete unreached;
            } else {
                (*curr)->marked = false;
                curr = &(*curr)->next;
            }
        }
        gc_threshold = std::max(allocated_bytes * 2, size_t{1024 * 1024});
    }

    [[nodiscard]] bool should_collect() const noexcept {
        return allocated_bytes >= gc_threshold;
    }

private:
    void mark_value(const Value& val) {
        if (auto* ptr = std::get_if<GcObject*>(&val); ptr && *ptr && !(*ptr)->marked) {
            (*ptr)->marked = true;
            for (const auto& field : (*ptr)->fields) {
                mark_value(field);
            }
        }
    }
};

struct ExceptionTableEntry {
    uint32_t start_pc;
    uint32_t end_pc;
    uint32_t handler_pc;
    uint32_t catch_class_id;
};

struct Function {
    uint32_t id = 0;
    std::string name;
    std::vector<uint8_t> code;
    uint16_t locals_count = 0;
    std::vector<ExceptionTableEntry> exception_table;
};

struct StackFrame {
    const Function* func;
    size_t pc = 0;
    std::vector<Value> locals;

    explicit StackFrame(const Function* f)
        : func(f), pc(0), locals(f->locals_count, nullptr) {}
};

struct Program {
    std::unordered_map<uint32_t, ClassMetadata> classes;
    std::unordered_map<uint32_t, Function> functions;
    uint32_t entry_func_id = 0;
};