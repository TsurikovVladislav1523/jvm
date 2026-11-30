
#pragma once
#include "Runtime.hpp"
#include <array>
#include <bit>
#include <expected>
#include <format>
#include <sstream>
#include <string_view>

class Assembler {
private:
    struct LabelPatch {
        size_t patch_offset;
        std::string label_name;
        size_t line_num;
    };

    struct CatchPatch {
        std::string start_label;
        std::string end_label;
        std::string handler_label;
        uint32_t catch_class_id;
        size_t line_num;
    };

    struct PendingVTable {
        uint32_t class_id;
        std::vector<std::string> func_names;
        size_t line_num;
    };

public:
    [[nodiscard]] std::expected<Program, std::string> assemble(std::string_view source) {
        Program prog;
        std::unordered_map<std::string, uint32_t> func_name_to_id;
        std::unordered_map<std::string, uint32_t> class_name_to_id;
        std::vector<PendingVTable> pending_vtables;

        Function* current_func = nullptr;
        std::unordered_map<std::string, uint32_t> labels;
        std::vector<LabelPatch> patches;
        std::vector<CatchPatch> catch_patches;

        uint32_t next_func_id = 1;
        uint32_t next_class_id = 1;

        auto finalize_current_func = [&]() -> std::expected<void, std::string> {
            if (!current_func) return {};

            for (const auto& p : patches) {
                if (!labels.contains(p.label_name)) {
                    return std::unexpected(std::format("Line {}: Undefined label '{}'", p.line_num, p.label_name));
                }
                const auto bytes = std::bit_cast<std::array<uint8_t, 4>>(labels.at(p.label_name));
                std::ranges::copy(bytes, current_func->code.begin() + p.patch_offset);
            }

            for (const auto& cp : catch_patches) {
                if (!labels.contains(cp.start_label) || !labels.contains(cp.end_label) || !labels.contains(cp.handler_label)) {
                    return std::unexpected(std::format("Line {}: Invalid label in .catch directive", cp.line_num));
                }
                current_func->exception_table.push_back({
                    labels.at(cp.start_label),
                    labels.at(cp.end_label),
                    labels.at(cp.handler_label),
                    cp.catch_class_id
                });
            }

            labels.clear();
            patches.clear();
            catch_patches.clear();
            current_func = nullptr;
            return {};
        };

        std::istringstream stream{std::string(source)};
        std::string line;
        size_t line_num = 0;

        while (std::getline(stream, line)) {
            ++line_num;
            if (const auto comment_pos = line.find(';'); comment_pos != std::string::npos) {
                line.erase(comment_pos);
            }
            const std::string_view sv = trim(line);
            if (sv.empty()) continue;

            if (sv.ends_with(':')) {
                if (!current_func) {
                    return std::unexpected(std::format("Line {}: Label outside function", line_num));
                }
                std::string label(sv.substr(0, sv.size() - 1));
                labels[std::move(label)] = static_cast<uint32_t>(current_func->code.size());
                continue;
            }

            std::istringstream iss{std::string(sv)};
            std::string token;
            iss >> token;

            if (token == ".class") {
                std::string name, kw, parent_name;
                uint16_t fields = 0;
                iss >> name >> fields;

                const uint32_t id = next_class_id++;
                class_name_to_id[name] = id;

                ClassMetadata meta{.id = id, .name = std::move(name), .field_count = fields};

                if (iss >> kw && kw == "extends") {
                    iss >> parent_name;
                    if (!class_name_to_id.contains(parent_name)) {
                        return std::unexpected(std::format("Line {}: Unknown parent class '{}'", line_num, parent_name));
                    }
                    meta.parent_id = class_name_to_id.at(parent_name);
                    meta.field_count += prog.classes.at(meta.parent_id).field_count;
                }
                prog.classes.emplace(id, std::move(meta));
            }
            else if (token == ".vtable") {
                std::string class_name, method_name;
                iss >> class_name;
                if (!class_name_to_id.contains(class_name)) {
                    return std::unexpected(std::format("Line {}: Unknown class '{}'", line_num, class_name));
                }
                PendingVTable pvt{.class_id = class_name_to_id.at(class_name), .line_num = line_num};
                while (iss >> method_name) {
                    pvt.func_names.push_back(std::move(method_name));
                }
                pending_vtables.push_back(std::move(pvt));
            }
            else if (token == ".func") {
                if (auto res = finalize_current_func(); !res) return std::unexpected(res.error());

                std::string name;
                uint16_t locals = 0;
                iss >> name >> locals;

                const uint32_t id = next_func_id++;
                func_name_to_id[name] = id;
                if (name == "main") prog.entry_func_id = id;

                prog.functions.emplace(id, Function{.id = id, .name = std::move(name), .locals_count = locals});
                current_func = &prog.functions.at(id);
            }
            else if (token == ".catch") {
                std::string s_lbl, e_lbl, h_lbl, exc_cls;
                iss >> s_lbl >> e_lbl >> h_lbl >> exc_cls;
                uint32_t exc_id = 0;
                if (exc_cls != "ANY") {
                    if (!class_name_to_id.contains(exc_cls)) {
                        return std::unexpected(std::format("Line {}: Unknown exception class '{}'", line_num, exc_cls));
                    }
                    exc_id = class_name_to_id.at(exc_cls);
                }
                catch_patches.push_back({std::move(s_lbl), std::move(e_lbl), std::move(h_lbl), exc_id, line_num});
            }
            else {
                if (!current_func) {
                    return std::unexpected(std::format("Line {}: Instruction '{}' outside function", line_num, token));
                }
                auto& code = current_func->code;

                if (token == "NOP") code.push_back(std::to_underlying(OpCode::NOP));
                else if (token == "ADD") code.push_back(std::to_underlying(OpCode::ADD));
                else if (token == "SUB") code.push_back(std::to_underlying(OpCode::SUB));
                else if (token == "MUL") code.push_back(std::to_underlying(OpCode::MUL));
                else if (token == "DIV") code.push_back(std::to_underlying(OpCode::DIV));
                else if (token == "CMP_EQ") code.push_back(std::to_underlying(OpCode::CMP_EQ));
                else if (token == "CMP_LT") code.push_back(std::to_underlying(OpCode::CMP_LT));
                else if (token == "RET") code.push_back(std::to_underlying(OpCode::RET));
                else if (token == "THROW") code.push_back(std::to_underlying(OpCode::THROW));
                else if (token == "PRINT") code.push_back(std::to_underlying(OpCode::PRINT));
                else if (token == "HALT") code.push_back(std::to_underlying(OpCode::HALT));
                else if (token == "PUSH_INT") {
                    int64_t val = 0; iss >> val;
                    code.push_back(std::to_underlying(OpCode::PUSH_INT));
                    emit_val(code, val);
                }
                else if (token == "LOAD_LOCAL" || token == "STORE_LOCAL") {
                    uint16_t idx = 0; iss >> idx;
                    const OpCode op = (token == "LOAD_LOCAL") ? OpCode::LOAD_LOCAL : OpCode::STORE_LOCAL;
                    code.push_back(std::to_underlying(op));
                    emit_val(code, idx);
                }
                else if (token == "JMP" || token == "JMP_IF_FALSE") {
                    std::string lbl; iss >> lbl;
                    const OpCode op = (token == "JMP") ? OpCode::JMP : OpCode::JMP_IF_FALSE;
                    code.push_back(std::to_underlying(op));
                    patches.push_back({code.size(), std::move(lbl), line_num});
                    emit_val<uint32_t>(code, 0);
                }
                else if (token == "NEW_OBJ") {
                    std::string cls_name; iss >> cls_name;
                    if (!class_name_to_id.contains(cls_name)) {
                        return std::unexpected(std::format("Line {}: Unknown class '{}'", line_num, cls_name));
                    }
                    code.push_back(std::to_underlying(OpCode::NEW_OBJ));
                    emit_val<uint32_t>(code, class_name_to_id.at(cls_name));
                }
                else if (token == "GET_FIELD" || token == "SET_FIELD") {
                    uint16_t idx = 0; iss >> idx;
                    const OpCode op = (token == "GET_FIELD") ? OpCode::GET_FIELD : OpCode::SET_FIELD;
                    code.push_back(std::to_underlying(op));
                    emit_val(code, idx);
                }
                else if (token == "CALL") {
                    std::string fn_name; uint16_t argc = 0;
                    iss >> fn_name >> argc;
                    if (!func_name_to_id.contains(fn_name)) {
                        return std::unexpected(std::format("Line {}: Unknown function '{}'", line_num, fn_name));
                    }
                    code.push_back(std::to_underlying(OpCode::CALL));
                    emit_val<uint32_t>(code, func_name_to_id.at(fn_name));
                    code.push_back(static_cast<uint8_t>(argc));
                }
                else if (token == "INVOKE_VIRTUAL") {
                    uint16_t v_idx = 0, argc = 0;
                    iss >> v_idx >> argc;
                    code.push_back(std::to_underlying(OpCode::INVOKE_VIRTUAL));
                    emit_val<uint16_t>(code, v_idx);
                    code.push_back(static_cast<uint8_t>(argc));
                }
                else {
                    return std::unexpected(std::format("Line {}: Unknown instruction '{}'", line_num, token));
                }
            }
        }

        if (auto res = finalize_current_func(); !res) return std::unexpected(res.error());

        for (const auto& pvt : pending_vtables) {
            auto& cls = prog.classes.at(pvt.class_id);
            for (const auto& fn_name : pvt.func_names) {
                if (!func_name_to_id.contains(fn_name)) {
                    return std::unexpected(std::format("Line {}: Unknown method '{}' in .vtable", pvt.line_num, fn_name));
                }
                cls.vtable.push_back(&prog.functions.at(func_name_to_id.at(fn_name)));
            }
        }

        return prog;
    }

private:
    template <typename T>
        requires std::is_trivially_copyable_v<T>
    static void emit_val(std::vector<uint8_t>& code, T val) {
        const auto bytes = std::bit_cast<std::array<uint8_t, sizeof(T)>>(val);
        code.insert(code.end(), bytes.begin(), bytes.end());
    }

    static constexpr std::string_view trim(std::string_view sv) noexcept {
        const auto start = sv.find_first_not_of(" \t\r\n");
        if (start == std::string_view::npos) return {};
        const auto end = sv.find_last_not_of(" \t\r\n");
        return sv.substr(start, end - start + 1);
    }
};