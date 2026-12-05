/**
 * @file Assembler.hpp
 * @brief Ассемблер: текст программы (.asm) → mvm::Program.
 *
 * Ассемблер двухпроходный:
 *  1. разбор структуры файла — директивы, объявления функций, классов,
 *     констант и глобальных переменных (поэтому функцию можно вызывать
 *     до её определения, а классы объявлять в любом порядке);
 *  2. кодирование тел функций в байткод, разрешение меток и имён.
 *
 * Синтаксис описан в docs/ISA.md. Ошибки накапливаются, и все они
 * выдаются разом в mvm::AssembleError с указанием файла и строки.
 */
#pragma once

#include <string>
#include <string_view>

#include "mvm/Program.hpp"

namespace mvm {

/// Ассемблер текстового представления программы.
class Assembler {
public:
    /**
     * @brief Ассемблировать исходный текст.
     * @param source    текст программы;
     * @param file_name имя файла для сообщений об ошибках;
     * @param debug_info записывать ли таблицу номеров строк.
     * @throws AssembleError при любых ошибках в тексте.
     */
    static Program assemble(std::string_view source, const std::string& file_name = "<input>",
                            bool debug_info = true);
};

}  // namespace mvm
