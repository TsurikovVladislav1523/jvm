/**
 * @file Value.cpp
 * @brief Вспомогательные функции для mvm::Value.
 */
#include "mvm/Value.hpp"

namespace mvm {

const char* tag_name(Tag tag) {
    switch (tag) {
        case Tag::Null: return "null";
        case Tag::Int: return "int";
        case Tag::Ref: return "ссылка";
        case Tag::Str: return "строка";
    }
    return "?";
}

}  // namespace mvm
