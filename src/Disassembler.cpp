/**
 * @file Disassembler.cpp
 * @brief Реализация дизассемблера.
 */
#include "mvm/Disassembler.hpp"

#include <cstdio>
#include <set>
#include <sstream>

#include "mvm/Bytes.hpp"
#include "mvm/Opcodes.hpp"

namespace mvm {
namespace {

std::string hex4(uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04X", v);
    return buf;
}

std::string class_name(const Program& p, uint32_t id) {
    return id < p.classes.size() ? p.classes[id].name : "<класс#" + std::to_string(id) + ">";
}

}  // namespace

std::string Disassembler::label_name(uint32_t pc) { return "L_" + hex4(pc); }

std::string Disassembler::quote(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            case '\0': out += "\\0"; break;
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            default: out += c;
        }
    }
    return out + "\"";
}

std::string Disassembler::format_instruction(const Program& p, const Function& fn, uint32_t pc,
                                             uint32_t* next_pc) {
    if (pc >= fn.code.size()) {
        if (next_pc) *next_pc = pc + 1;
        return "<конец кода>";
    }
    auto info = op_info(fn.code[pc]);
    if (!info) {
        if (next_pc) *next_pc = pc + 1;
        return "<неизвестный код 0x" + hex4(fn.code[pc]) + ">";
    }
    const uint32_t size = static_cast<uint32_t>(instruction_size(*info));
    if (next_pc) *next_pc = pc + size;
    std::string out(info->name);
    if (pc + size > fn.code.size()) return out + " <обрезанный операнд>";
    const uint8_t* a = fn.code.data() + pc + 1;

    switch (info->operand) {
        case Operand::None: break;
        case Operand::Imm64: out += " " + std::to_string(bytes::read_i64(a)); break;
        case Operand::Str: {
            uint32_t i = bytes::read_u32(a);
            out += " " + (i < p.strings.size() ? quote(p.strings[i]) : "<строка#" + std::to_string(i) + ">");
            break;
        }
        case Operand::Local: out += " " + std::to_string(bytes::read_u16(a)); break;
        case Operand::Global: {
            uint16_t i = bytes::read_u16(a);
            out += " " + (i < p.globals.size() ? p.globals[i] : std::to_string(i));
            break;
        }
        case Operand::Target: out += " " + label_name(bytes::read_u32(a)); break;
        case Operand::Func: {
            uint32_t i = bytes::read_u32(a);
            out += " " + (i < p.functions.size() ? p.functions[i].name : "<функция#" + std::to_string(i) + ">");
            break;
        }
        case Operand::Class: out += " " + class_name(p, bytes::read_u32(a)); break;
        case Operand::Field: {
            uint32_t c = bytes::read_u32(a);
            uint16_t f = bytes::read_u16(a + 4);
            std::string fname = (c < p.classes.size() && f < p.classes[c].fields.size()) ? p.classes[c].fields[f]
                                                                                       : std::to_string(f);
            out += " " + class_name(p, c) + "." + fname;
            break;
        }
        case Operand::Method: {
            uint32_t c = bytes::read_u32(a);
            uint16_t s = bytes::read_u16(a + 4);
            out += " " + class_name(p, c) + "." + p.method_name(c, s);
            break;
        }
    }
    return out;
}

std::string Disassembler::disassemble(const Program& p) {
    std::ostringstream os;
    os << "; дизассемблировано MVM (" << p.functions.size() << " функций, " << p.classes.size()
       << " классов, " << p.strings.size() << " строк)\n";

    if (!p.globals.empty()) {
        os << ".global";
        for (const auto& g : p.globals) os << ' ' << g;
        os << "\n";
    }

    // Встроенные классы ассемблер добавляет сам — их не выводим.
    for (std::size_t c = 0; c < p.classes.size(); ++c) {
        const ClassInfo& cls = p.classes[c];
        if (cls.name.empty() || cls.name.front() == '$') continue;
        bool builtin = false;
        for (const char* b : {"Exception", "ArithmeticException", "NullPointerException",
                              "IndexOutOfBoundsException", "NegativeArraySizeException", "StackOverflowError",
                              "InputException"})
            if (cls.name == b) builtin = true;
        if (builtin) continue;
        os << "\n.class " << cls.name;
        std::size_t inherited = 0;
        if (cls.parent != kNone && cls.parent < p.classes.size()) {
            os << " extends " << p.classes[cls.parent].name;
            inherited = p.classes[cls.parent].fields.size();
        }
        os << "\n";
        if (cls.fields.size() > inherited) {
            os << "    .field";
            for (std::size_t f = inherited; f < cls.fields.size(); ++f) os << ' ' << cls.fields[f];
            os << "\n";
        }
        os << ".end\n";
    }

    for (std::size_t fi = 0; fi < p.functions.size(); ++fi) {
        const Function& fn = p.functions[fi];
        // метки: все цели переходов и границы обработчиков исключений
        std::set<uint32_t> targets;
        for (uint32_t pc = 0; pc < fn.code.size();) {
            uint32_t next = 0;
            auto info = op_info(fn.code[pc]);
            format_instruction(p, fn, pc, &next);
            if (info && info->operand == Operand::Target && pc + 5 <= fn.code.size())
                targets.insert(bytes::read_u32(fn.code.data() + pc + 1));
            pc = next;
        }
        for (const auto& h : fn.handlers) {
            targets.insert(h.start);
            targets.insert(h.end);
            targets.insert(h.handler);
        }

        os << "\n";
        std::size_t first_param = 0;
        if (fn.owner_class != kNone && fn.owner_class < p.classes.size()) {
            auto dot = fn.name.rfind('.');
            os << ".method " << p.classes[fn.owner_class].name << ' ' << fn.name.substr(dot + 1);
            first_param = 1;  // this добавляется неявно
        } else {
            os << ".func " << fn.name;
        }
        for (std::size_t i = first_param; i < fn.num_params; ++i) os << " a" << i;
        os << "\n";
        if (fn.num_locals > fn.num_params) {
            os << "    .locals";
            for (std::size_t i = fn.num_params; i < fn.num_locals; ++i) os << " a" << i;
            os << "\n";
        }
        for (const auto& h : fn.handlers) {
            os << "    .catch " << label_name(h.start) << ' ' << label_name(h.end) << ' ' << label_name(h.handler)
               << ' ' << (h.class_id == kNone ? std::string("ANY") : class_name(p, h.class_id)) << "\n";
        }
        uint32_t pc = 0;
        while (pc < fn.code.size()) {
            if (targets.count(pc)) os << label_name(pc) << ":\n";
            uint32_t next = 0;
            std::string text = format_instruction(p, fn, pc, &next);
            os << "    " << text;
            const uint32_t line = fn.line_of(pc);
            os << std::string(text.size() < 32 ? 32 - text.size() : 1, ' ') << "; 0x" << hex4(pc);
            if (line) os << "  строка " << line;
            os << "\n";
            pc = next;
        }
        if (targets.count(pc)) os << label_name(pc) << ":\n";
        os << ".end\n";
    }
    if (p.entry < p.functions.size() && p.functions[p.entry].name != "main")
        os << "\n.entry " << p.functions[p.entry].name << "\n";
    return os.str();
}

}  // namespace mvm
