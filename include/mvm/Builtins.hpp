/**
 * @file Builtins.hpp
 * @brief Встроенные классы исключений.
 *
 * Ассемблер добавляет их в начало таблицы классов любой программы, поэтому
 * программа может перехватывать их и наследовать от них свои исключения:
 *
 * @code
 *   Exception {message}
 *    ├── ArithmeticException         деление на ноль (DIV, MOD)
 *    ├── NullPointerException        обращение к полю/элементу/методу у null
 *    ├── IndexOutOfBoundsException   индекс массива вне границ
 *    ├── NegativeArraySizeException  NEW_ARRAY с отрицательным размером
 *    ├── StackOverflowError          превышена глубина стека вызовов
 *    └── InputException              READ_INT не смог прочитать число
 * @endcode
 */
#pragma once

#include <string>
#include <vector>

#include "mvm/Program.hpp"

namespace mvm::builtin {

inline constexpr const char* kException = "Exception";                            ///< Базовый класс.
inline constexpr const char* kArithmetic = "ArithmeticException";                 ///< Деление на ноль.
inline constexpr const char* kNullPointer = "NullPointerException";               ///< Доступ через null.
inline constexpr const char* kIndexOutOfBounds = "IndexOutOfBoundsException";     ///< Индекс вне границ.
inline constexpr const char* kNegativeArraySize = "NegativeArraySizeException";   ///< Отрицательный размер.
inline constexpr const char* kStackOverflow = "StackOverflowError";               ///< Глубокая рекурсия.
inline constexpr const char* kInput = "InputException";                           ///< Ошибка ввода.

/// Имена всех встроенных классов (в порядке добавления).
const std::vector<std::string>& class_names();

/// Является ли имя именем встроенного класса.
bool is_builtin_class(const std::string& name);

/// Добавить встроенные классы в пустую таблицу классов программы.
void add_builtin_classes(Program& program);

}  // namespace mvm::builtin
