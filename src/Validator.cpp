/**
 * @file Validator.cpp
 * @brief Реализация проверки программы при загрузке.
 */
#include "mvm/Validator.hpp"

#include <cstdio>
#include <vector>

#include "mvm/Bytes.hpp"
#include "mvm/Errors.hpp"
#include "mvm/Opcodes.hpp"

namespace mvm {
namespace {

std::string hex4(uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%04X", v);
    return buf;
}

[[noreturn]] void bad(const std::string& where, const std::string& what) {
    throw LoadError("некорректная программа: " + where + ": " + what);
}

void check_classes(const Program& p) {
    for (std::size_t i = 0; i < p.classes.size(); ++i) {
        const ClassInfo& c = p.classes[i];
        const std::string where = "класс '" + c.name + "'";
        if (c.parent != kNone) {
            if (c.parent >= p.classes.size()) bad(where, "неверный номер родителя");
            // цикл в иерархии: поднимаемся не больше чем на число классов
            uint32_t cur = c.parent;
            for (std::size_t steps = 0; cur != kNone; ++steps) {
                if (cur == i || steps > p.classes.size()) bad(where, "циклическое наследование");
                cur = p.classes[cur].parent;
            }
            const ClassInfo& parent = p.classes[c.parent];
            if (c.fields.size() < parent.fields.size()) bad(where, "полей меньше, чем у родителя");
            if (c.vtable.size() < parent.vtable.size()) bad(where, "vtable короче, чем у родителя");
        }
        for (uint32_t fn : c.vtable) {
            if (fn >= p.functions.size()) bad(where, "vtable ссылается на несуществующую функцию");
            if (p.functions[fn].num_params < 1) bad(where, "метод в vtable без параметра this");
        }
    }
}

void check_function(const Program& p, const Function& f) {
    const std::string where = "функция '" + f.name + "'";
    if (f.num_params > f.num_locals) bad(where, "параметров больше, чем локальных переменных");
    if (f.owner_class != kNone && f.owner_class >= p.classes.size()) bad(where, "неверный класс-владелец");

    // 1) разметка начал инструкций
    std::vector<bool> starts(f.code.size() + 1, false);
    for (uint32_t pc = 0; pc < f.code.size();) {
        auto info = op_info(f.code[pc]);
        if (!info) bad(where, "неизвестный код операции " + hex4(f.code[pc]) + " по адресу " + hex4(pc));
        starts[pc] = true;
        std::size_t size = instruction_size(*info);
        if (pc + size > f.code.size()) bad(where, "инструкция по адресу " + hex4(pc) + " обрезана");
        pc += static_cast<uint32_t>(size);
    }
    starts[f.code.size()] = true;  // переход на конец = неявный возврат

    // 2) проверка операндов
    for (uint32_t pc = 0; pc < f.code.size();) {
        auto info = *op_info(f.code[pc]);
        const uint8_t* a = f.code.data() + pc + 1;
        const std::string at = std::string(info.name) + " по адресу " + hex4(pc);
        switch (info.operand) {
            case Operand::None:
            case Operand::Imm64: break;
            case Operand::Str:
                if (bytes::read_u32(a) >= p.strings.size()) bad(where, at + ": нет строки с таким номером");
                break;
            case Operand::Local:
                if (bytes::read_u16(a) >= f.num_locals) bad(where, at + ": нет локальной переменной с таким номером");
                break;
            case Operand::Global:
                if (bytes::read_u16(a) >= p.globals.size()) bad(where, at + ": нет глобальной переменной с таким номером");
                break;
            case Operand::Target: {
                uint32_t t = bytes::read_u32(a);
                if (t > f.code.size() || !starts[t]) bad(where, at + ": переход не на начало инструкции (" + hex4(t) + ")");
                break;
            }
            case Operand::Func:
                if (bytes::read_u32(a) >= p.functions.size()) bad(where, at + ": нет функции с таким номером");
                break;
            case Operand::Class:
                if (bytes::read_u32(a) >= p.classes.size()) bad(where, at + ": нет класса с таким номером");
                break;
            case Operand::Field: {
                uint32_t c = bytes::read_u32(a);
                if (c >= p.classes.size()) bad(where, at + ": нет класса с таким номером");
                if (bytes::read_u16(a + 4) >= p.classes[c].fields.size()) bad(where, at + ": нет поля с таким номером");
                break;
            }
            case Operand::Method: {
                uint32_t c = bytes::read_u32(a);
                if (c >= p.classes.size()) bad(where, at + ": нет класса с таким номером");
                if (bytes::read_u16(a + 4) >= p.classes[c].vtable.size()) bad(where, at + ": нет слота vtable с таким номером");
                break;
            }
        }
        pc += static_cast<uint32_t>(instruction_size(info));
    }

    // 3) таблица обработчиков исключений
    for (const ExceptionEntry& h : f.handlers) {
        if (h.start > h.end || h.end > f.code.size()) bad(where, "неверный диапазон обработчика исключений");
        if (!starts[h.start] || !starts[h.end]) bad(where, "границы обработчика исключений не на начале инструкции");
        if (h.handler >= f.code.size() || !starts[h.handler]) bad(where, "неверный адрес обработчика исключений");
        if (h.class_id != kNone && h.class_id >= p.classes.size()) bad(where, "обработчик для несуществующего класса");
    }
}

}  // namespace

void validate_program(const Program& p) {
    if (p.entry >= p.functions.size()) bad("программа", "неверный номер функции точки входа");
    if (p.functions[p.entry].num_params != 0) bad("программа", "у точки входа не должно быть параметров");
    if (p.globals.size() > 0xFFFF) bad("программа", "слишком много глобальных переменных");
    check_classes(p);
    for (const Function& f : p.functions) check_function(p, f);
}

}  // namespace mvm
