/**
 * @file Disassembler.hpp
 * @brief Дизассемблер: байткод → текст на языке ассемблера.
 *
 * Вывод дизассемблера — корректный исходный текст: его можно снова
 * подать на вход ассемблеру и получить эквивалентную программу
 * (проверяется тестом round-trip). Переходы выводятся через
 * сгенерированные метки L_XXXX, где XXXX — шестнадцатеричный адрес.
 */
#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "mvm/Program.hpp"

namespace mvm {

/// Дизассемблер байткода.
class Disassembler {
public:
    /// Текст всей программы (классы, глобальные переменные, функции).
    static std::string disassemble(const Program& program);

    /**
     * @brief Текст одной инструкции по адресу @p pc без адреса и меток.
     * @param next_pc если не nullptr — сюда записывается адрес следующей инструкции.
     *
     * Используется трассировщиком. Адреса переходов выводятся как L_XXXX.
     */
    static std::string format_instruction(const Program& program, const Function& fn, uint32_t pc,
                                          uint32_t* next_pc = nullptr);

    /// Имя метки, которое дизассемблер даёт адресу @p pc.
    static std::string label_name(uint32_t pc);

    /// Строковый литерал в кавычках с экранированием спецсимволов.
    static std::string quote(const std::string& s);
};

}  // namespace mvm
