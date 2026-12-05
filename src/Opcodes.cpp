/**
 * @file Opcodes.cpp
 * @brief Таблица инструкций и поиск по коду/мнемонике.
 */
#include "mvm/Opcodes.hpp"

#include <array>

namespace mvm {
namespace {

/// Таблица всех инструкций, построенная из X-макроса MVM_OPCODES.
constexpr OpInfo kTable[] = {
#define MVM_X(name, code, kind) OpInfo{Op::name, #name, Operand::kind},
    MVM_OPCODES(MVM_X)
#undef MVM_X
};

/// Индекс по коду операции: 256 ячеек, -1 — нет инструкции.
constexpr std::array<int, 256> make_index() {
    std::array<int, 256> idx{};
    for (auto& v : idx) v = -1;
    for (std::size_t i = 0; i < sizeof(kTable) / sizeof(kTable[0]); ++i)
        idx[static_cast<uint8_t>(kTable[i].op)] = static_cast<int>(i);
    return idx;
}
constexpr std::array<int, 256> kIndex = make_index();

}  // namespace

std::optional<OpInfo> op_info(uint8_t code) {
    int i = kIndex[code];
    if (i < 0) return std::nullopt;
    return kTable[i];
}

std::optional<OpInfo> op_info_by_name(std::string_view name) {
    for (const OpInfo& info : kTable)
        if (info.name == name) return info;
    return std::nullopt;
}

}  // namespace mvm
