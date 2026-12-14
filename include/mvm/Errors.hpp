/**
 * @file Errors.hpp
 * @brief Классы ошибок ВМ и коды завершения процесса.
 *
 * Различаются три вида ошибок:
 *  - AssembleError — ошибки в исходном тексте .asm (все найденные сразу);
 *  - LoadError — повреждённый или некорректный бинарный файл / байткод;
 *  - RuntimeError — фатальная ошибка выполнения (неверный тип операнда,
 *    опустошение стека, нехватка памяти и т.п.), которую программа
 *    перехватить не может.
 *
 * Ошибки, которые программа может перехватить (деление на ноль, обращение
 * к null, выход за границы массива...), — это исключения ВМ, а не C++.
 */
#pragma once

#include <stdexcept>
#include <string>
#include <vector>

namespace mvm {

/// Коды завершения процесса mvm.
enum ExitCode : int {
    kExitOk = 0,                  ///< Программа завершилась нормально.
    kExitRuntimeError = 1,        ///< Фатальная ошибка выполнения.
    kExitLoadError = 2,           ///< Ошибка ассемблирования или загрузки.
    kExitUncaughtException = 3,   ///< Необработанное исключение ВМ.
    kExitUsage = 64,              ///< Неверные аргументы командной строки.
};

/// Ошибки ассемблирования: список сообщений вида "файл:строка: ошибка: ...".
class AssembleError : public std::runtime_error {
public:
    explicit AssembleError(std::vector<std::string> diagnostics);
    /// Все найденные ошибки.
    const std::vector<std::string>& diagnostics() const { return diagnostics_; }

private:
    std::vector<std::string> diagnostics_;
};

/// Ошибка загрузки бинарного файла или проверки байткода.
class LoadError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Фатальная ошибка выполнения (сообщение уже содержит контекст и стек вызовов).
class RuntimeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

}  // namespace mvm
