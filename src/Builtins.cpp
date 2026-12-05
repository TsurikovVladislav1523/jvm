/**
 * @file Builtins.cpp
 * @brief Таблица встроенных классов исключений.
 */
#include "mvm/Builtins.hpp"

#include <algorithm>

namespace mvm::builtin {

const std::vector<std::string>& class_names() {
    static const std::vector<std::string> names = {kException,         kArithmetic,    kNullPointer, kIndexOutOfBounds,
                                                   kNegativeArraySize, kStackOverflow, kInput};
    return names;
}

bool is_builtin_class(const std::string& name) {
    const auto& n = class_names();
    return std::find(n.begin(), n.end(), name) != n.end();
}

void add_builtin_classes(Program& program) {
    ClassInfo base;
    base.name = kException;
    base.fields = {"message"};
    program.classes.push_back(base);
    const auto base_id = static_cast<uint32_t>(program.classes.size() - 1);
    for (std::size_t i = 1; i < class_names().size(); ++i) {
        ClassInfo c;
        c.name = class_names()[i];
        c.parent = base_id;
        c.fields = base.fields;
        program.classes.push_back(c);
    }
}

}  // namespace mvm::builtin
