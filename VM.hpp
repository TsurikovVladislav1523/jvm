
#pragma once
#include "Runtime.hpp"
#include "Disassembler.hpp"
#include <array>
#include <bit>
#include <expected>
#include <print>

class VirtualMachine {
private:
    std::vector<Value> operand_stack;
    std::vector<StackFrame> call_stack;
    Heap heap;
    bool trace_enabled = false;
    const Program* program = nullptr;
    bool running = false;

public:
    void set_trace(bool enabled) noexcept { trace_enabled = enabled; }
    [[nodiscard]] std::expected<void, std::string> execute(const Program& prog) {
        if (!prog.functions.contains(prog.entry_func_id)) {
            return std::unexpected("Entry point function not found");
        }

        program = &prog;
        call_stack.clear();
        operand_stack.clear();
        call_stack.emplace_back(&prog.functions.at(prog.entry_func_id));
        running = true;

        while (running && !call_stack.empty()) {
            StackFrame& frame = call_stack.back();

            if (frame.pc >= frame.func->code.size()) {
                call_stack.pop_back();
                continue;
            }

            if (trace_enabled) {
                trace_step(frame);
            }

            const auto op = static_cast<OpCode>(frame.func->code[frame.pc++]);

            switch (op) {
                case OpCode::NOP: break;

                case OpCode::PUSH_INT: {
                    operand_stack.emplace_back(read_bytes<int64_t>(frame));
                    break;
                }
                case OpCode::ADD: {
                    const int64_t b = std::get<int64_t>(pop());
                    const int64_t a = std::get<int64_t>(pop());
                    operand_stack.emplace_back(a + b);
                    break;
                }
                case OpCode::SUB: {
                    const int64_t b = std::get<int64_t>(pop());
                    const int64_t a = std::get<int64_t>(pop());
                    operand_stack.emplace_back(a - b);
                    break;
                }
                case OpCode::MUL: {
                    const int64_t b = std::get<int64_t>(pop());
                    const int64_t a = std::get<int64_t>(pop());
                    operand_stack.emplace_back(a * b);
                    break;
                }
                case OpCode::DIV: {
                    const int64_t b = std::get<int64_t>(pop());
                    const int64_t a = std::get<int64_t>(pop());
                    if (b == 0) {
                        throw_exception(1); // ArithmeticException
                        break;
                    }
                    operand_stack.emplace_back(a / b);
                    break;
                }
                case OpCode::CMP_EQ: {
                    const int64_t b = std::get<int64_t>(pop());
                    const int64_t a = std::get<int64_t>(pop());
                    operand_stack.emplace_back(static_cast<int64_t>(a == b));
                    break;
                }
                case OpCode::CMP_LT: {
                    const int64_t b = std::get<int64_t>(pop());
                    const int64_t a = std::get<int64_t>(pop());
                    operand_stack.emplace_back(static_cast<int64_t>(a < b));
                    break;
                }
                case OpCode::LOAD_LOCAL: {
                    const auto idx = read_bytes<uint16_t>(frame);
                    operand_stack.push_back(frame.locals.at(idx));
                    break;
                }
                case OpCode::STORE_LOCAL: {
                    const auto idx = read_bytes<uint16_t>(frame);
                    frame.locals.at(idx) = pop();
                    break;
                }
                case OpCode::JMP: {
                    frame.pc = read_bytes<uint32_t>(frame);
                    break;
                }
                case OpCode::JMP_IF_FALSE: {
                    const auto target = read_bytes<uint32_t>(frame);
                    if (std::get<int64_t>(pop()) == 0) {
                        frame.pc = target;
                    }
                    break;
                }
                case OpCode::CALL: {
                    const auto func_id = read_bytes<uint32_t>(frame);
                    const auto arg_count = read_bytes<uint8_t>(frame);
                    invoke_function(&program->functions.at(func_id), arg_count);
                    break;
                }
                case OpCode::INVOKE_VIRTUAL: {
                    const auto vtable_idx = read_bytes<uint16_t>(frame);
                    const auto arg_count = read_bytes<uint8_t>(frame);

                    if (arg_count == 0 || operand_stack.size() < arg_count) {
                        return std::unexpected("Invalid virtual call stack state");
                    }

                    const Value receiver = operand_stack[operand_stack.size() - arg_count];
                    auto* obj_ptr = std::get_if<GcObject*>(&receiver);
                    if (!obj_ptr || !*obj_ptr) {
                        throw_exception(1); // NullPointerException
                        break;
                    }

                    const Function* target_fn = (*obj_ptr)->klass->vtable.at(vtable_idx);
                    invoke_function(target_fn, arg_count);
                    break;
                }
                case OpCode::RET: {
                    call_stack.pop_back();
                    break;
                }
                case OpCode::NEW_OBJ: {
                    const auto class_id = read_bytes<uint32_t>(frame);
                    if (heap.should_collect()) {
                        trigger_gc();
                    }
                    const ClassMetadata* cls = &program->classes.at(class_id);
                    operand_stack.emplace_back(heap.allocate(cls));
                    break;
                }
                case OpCode::SET_FIELD: {
                    const auto field_idx = read_bytes<uint16_t>(frame);
                    Value val = pop();
                    Value obj_val = pop();
                    if (auto* obj_ptr = std::get_if<GcObject*>(&obj_val); obj_ptr && *obj_ptr) {
                        (*obj_ptr)->fields.at(field_idx) = val;
                    } else {
                        throw_exception(1);
                    }
                    break;
                }
                case OpCode::GET_FIELD: {
                    const auto field_idx = read_bytes<uint16_t>(frame);
                    Value obj_val = pop();
                    if (auto* obj_ptr = std::get_if<GcObject*>(&obj_val); obj_ptr && *obj_ptr) {
                        operand_stack.push_back((*obj_ptr)->fields.at(field_idx));
                    } else {
                        throw_exception(1);
                    }
                    break;
                }
                case OpCode::THROW: {
                    handle_throw(pop());
                    break;
                }
                case OpCode::PRINT: {
                    std::visit([](const auto& arg) {
                        using T = std::decay_t<decltype(arg)>;
                        if constexpr (std::is_same_v<T, std::nullptr_t>) {
                            std::println("[VM Out]: null");
                        } else if constexpr (std::is_same_v<T, int64_t>) {
                            std::println("[VM Out]: {}", arg);
                        } else if constexpr (std::is_same_v<T, GcObject*>) {
                            std::println("[VM Out]: Object<{}>@{:p}",
                                arg ? arg->klass->name : "null", static_cast<void*>(arg));
                        }
                    }, pop());
                    break;
                }
                case OpCode::HALT: {
                    running = false;
                    break;
                }
                default:
                    return std::unexpected(std::format("Unknown OpCode: 0x{:02X}", static_cast<uint8_t>(op)));
            }
        }
        return {};
    }

private:
void trace_step(const StackFrame& frame) const {
        size_t temp_pc = frame.pc;
        const std::string instr = Disassembler::format_instruction(frame.func->code, temp_pc, *program);

        std::string stack_str = "[";
        for (size_t i = 0; i < operand_stack.size(); ++i) {
            if (i > 0) stack_str += ", ";
            std::visit([&](const auto& arg) {
                using T = std::decay_t<decltype(arg)>;
                if constexpr (std::is_same_v<T, std::nullptr_t>) stack_str += "null";
                else if constexpr (std::is_same_v<T, int64_t>) stack_str += std::to_string(arg);
                else if constexpr (std::is_same_v<T, GcObject*>) {
                    stack_str += std::format("Obj<{}>", arg ? arg->klass->name : "null");
                }
            }, operand_stack[i]);
        }
        stack_str += "]";

        std::println("[TRACE] {:<14} | {:<32} | Stack: {}", frame.func->name, instr, stack_str);
    }
    void invoke_function(const Function* target_fn, uint8_t arg_count) {
        StackFrame new_frame(target_fn);
        for (int i = arg_count - 1; i >= 0; --i) {
            new_frame.locals.at(i) = pop();
        }
        call_stack.push_back(std::move(new_frame));
    }

    Value pop() {
        Value v = operand_stack.back();
        operand_stack.pop_back();
        return v;
    }

    // Безопасное чтение тривиально копируемых типов через std::bit_cast (C++20/23)
    template <typename T>
        requires std::is_trivially_copyable_v<T>
    T read_bytes(StackFrame& frame) {
        std::array<uint8_t, sizeof(T)> buf{};
        std::ranges::copy_n(frame.func->code.begin() + frame.pc, sizeof(T), buf.begin());
        frame.pc += sizeof(T);
        return std::bit_cast<T>(buf);
    }

    void trigger_gc() {
        // Ленивая проекция всех локальных переменных без создания промежуточного вектора
        auto all_locals = call_stack
            | std::views::transform(&StackFrame::locals)
            | std::views::join;
        heap.collect_garbage(operand_stack, all_locals);
    }

    void throw_exception(uint32_t default_class_id) {
        const ClassMetadata* cls = program->classes.contains(default_class_id)
            ? &program->classes.at(default_class_id) : nullptr;
        handle_throw(heap.allocate(cls));
    }

    void handle_throw(Value exc_val) {
        uint32_t class_id = 0;
        if (auto* obj_ptr = std::get_if<GcObject*>(&exc_val); obj_ptr && *obj_ptr && (*obj_ptr)->klass) {
            class_id = (*obj_ptr)->klass->id;
        }

        while (!call_stack.empty()) {
            StackFrame& frame = call_stack.back();
            for (const auto& entry : frame.func->exception_table) {
                if (frame.pc >= entry.start_pc && frame.pc <= entry.end_pc) {
                    if (entry.catch_class_id == 0 || entry.catch_class_id == class_id) {
                        frame.pc = entry.handler_pc;
                        operand_stack.push_back(exc_val);
                        return;
                    }
                }
            }
            call_stack.pop_back();
        }

        std::println(stderr, "Unhandled Exception! Execution terminated.");
        running = false;
    }
};