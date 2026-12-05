/**
 * @file Errors.cpp
 * @brief Реализация классов ошибок.
 */
#include "mvm/Errors.hpp"

namespace mvm {
namespace {
std::string join(const std::vector<std::string>& lines) {
    std::string out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i) out += '\n';
        out += lines[i];
    }
    return out;
}
}  // namespace

AssembleError::AssembleError(std::vector<std::string> diagnostics)
    : std::runtime_error(join(diagnostics)), diagnostics_(std::move(diagnostics)) {}

}  // namespace mvm
