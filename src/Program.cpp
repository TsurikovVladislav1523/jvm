/**
 * @file Program.cpp
 * @brief Поиск по таблицам программы.
 */
#include "mvm/Program.hpp"

namespace mvm {

uint32_t Function::line_of(uint32_t pc) const {
    uint32_t line = 0;
    for (const LineEntry& e : lines) {
        if (e.pc > pc) break;
        line = e.line;
    }
    return line;
}

std::optional<uint32_t> Program::find_function(const std::string& name) const {
    for (std::size_t i = 0; i < functions.size(); ++i)
        if (functions[i].name == name) return static_cast<uint32_t>(i);
    return std::nullopt;
}

std::optional<uint32_t> Program::find_class(const std::string& name) const {
    for (std::size_t i = 0; i < classes.size(); ++i)
        if (classes[i].name == name) return static_cast<uint32_t>(i);
    return std::nullopt;
}

bool Program::is_subclass(uint32_t cls, uint32_t base) const {
    // Глубина ограничена числом классов — защита от цикла в повреждённом файле.
    for (std::size_t guard = 0; cls != kNone && cls < classes.size() && guard <= classes.size(); ++guard) {
        if (cls == base) return true;
        cls = classes[cls].parent;
    }
    return false;
}

std::string Program::method_name(uint32_t cls, uint16_t slot) const {
    if (cls >= classes.size() || slot >= classes[cls].vtable.size()) return "?";
    uint32_t fn = classes[cls].vtable[slot];
    if (fn >= functions.size()) return "?";
    const std::string& full = functions[fn].name;
    auto dot = full.rfind('.');
    return dot == std::string::npos ? full : full.substr(dot + 1);
}

}  // namespace mvm
