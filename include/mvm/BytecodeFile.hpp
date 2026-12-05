/**
 * @file BytecodeFile.hpp
 * @brief Бинарный формат программы (.mvm): сохранение и загрузка.
 *
 * Формат (все числа little-endian, строка = u32 длина + байты UTF-8):
 * @code
 *   magic      4 байта  "MVMB"
 *   version    u16      = 1
 *   flags      u16      бит 0 — есть отладочная информация (таблицы строк)
 *   source     строка   имя исходного файла
 *   strings    u32 N, затем N строк          — пул строковых констант
 *   globals    u32 N, затем N строк          — имена глобальных переменных
 *   classes    u32 N, затем N записей:
 *                 имя, u32 parent, u32 nfields + строки, u32 nvtable + u32[]
 *   functions  u32 N, затем N записей:
 *                 имя, u16 params, u16 locals, u32 owner,
 *                 u32 len + байткод,
 *                 u32 nhandlers + (u32 start, end, handler, class)[],
 *                 u32 nlines + (u32 pc, u32 line)[]
 *   entry      u32      номер функции точки входа
 * @endcode
 *
 * Загрузчик проверяет границы каждого поля, после чего программа
 * проходит mvm::validate_program().
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "mvm/Program.hpp"

namespace mvm::bytecode {

/// Сигнатура бинарного файла.
inline constexpr char kMagic[4] = {'M', 'V', 'M', 'B'};
/// Текущая версия формата.
inline constexpr uint16_t kVersion = 1;

/// Сериализовать программу в байты.
std::vector<uint8_t> serialize(const Program& program);

/**
 * @brief Десериализовать программу.
 * @throws LoadError при неверной сигнатуре, версии или повреждённых данных.
 */
Program deserialize(const std::vector<uint8_t>& data);

/// Начинаются ли данные с сигнатуры бинарного формата.
bool has_magic(const std::string& data);

}  // namespace mvm::bytecode
