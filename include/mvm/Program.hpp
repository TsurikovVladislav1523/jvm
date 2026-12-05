/**
 * @file Program.hpp
 * @brief Загруженная программа: функции, классы, пул строк, глобальные переменные.
 *
 * Program — результат работы ассемблера или загрузчика бинарного файла.
 * Интерпретатор получает Program только для чтения и сам его не меняет.
 */
#pragma once

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace mvm {

/// Значение «нет» для номеров классов/функций.
inline constexpr uint32_t kNone = std::numeric_limits<uint32_t>::max();

/**
 * @brief Запись таблицы обработчиков исключений функции.
 *
 * Если исключение возникло в инструкции с адресом pc, где
 * `start <= pc < end`, и класс исключения совпадает с class_id или является
 * его наследником (class_id == kNone означает «любое»), управление
 * передаётся на handler, а объект исключения кладётся на стек.
 */
struct ExceptionEntry {
    uint32_t start = 0;         ///< Начало защищённого диапазона (включительно).
    uint32_t end = 0;           ///< Конец защищённого диапазона (не включительно).
    uint32_t handler = 0;       ///< Адрес обработчика.
    uint32_t class_id = kNone;  ///< Класс перехватываемого исключения или kNone.
};

/// Соответствие адреса инструкции строке исходного файла (отладочная информация).
struct LineEntry {
    uint32_t pc = 0;    ///< Адрес первой инструкции строки.
    uint32_t line = 0;  ///< Номер строки в исходном .asm файле.
};

/**
 * @brief Функция (или метод класса) в байткоде.
 *
 * Первые num_params локальных переменных — параметры. Для методов нулевой
 * параметр — `this`.
 */
struct Function {
    std::string name;                     ///< Полное имя ("main", "Point.length").
    uint16_t num_params = 0;              ///< Число параметров.
    uint16_t num_locals = 0;              ///< Число локальных переменных (включая параметры).
    uint32_t owner_class = kNone;         ///< Класс-владелец для методов, иначе kNone.
    std::vector<uint8_t> code;            ///< Байткод.
    std::vector<ExceptionEntry> handlers; ///< Таблица обработчиков исключений.
    std::vector<LineEntry> lines;         ///< Таблица номеров строк (может быть пустой).

    /// Номер строки исходника для адреса @p pc (0, если информации нет).
    uint32_t line_of(uint32_t pc) const;
};

/**
 * @brief Описание класса.
 *
 * Поля наследуются: fields содержит сначала поля всех предков, затем
 * собственные. vtable — таблица виртуальных методов: слот i содержит номер
 * функции; у наследника первые слоты совпадают по смыслу со слотами
 * родителя (переопределённые методы подменяют функцию в слоте).
 */
struct ClassInfo {
    std::string name;                 ///< Имя класса.
    uint32_t parent = kNone;          ///< Родительский класс или kNone.
    std::vector<std::string> fields;  ///< Имена всех полей (с унаследованными).
    std::vector<uint32_t> vtable;     ///< Таблица виртуальных методов (номера функций).
};

/// Программа целиком.
struct Program {
    std::vector<std::string> strings;   ///< Пул строковых констант.
    std::vector<std::string> globals;   ///< Имена глобальных переменных.
    std::vector<ClassInfo> classes;     ///< Классы (встроенные идут первыми).
    std::vector<Function> functions;    ///< Функции и методы.
    uint32_t entry = kNone;             ///< Номер функции-точки входа.
    std::string source_name;            ///< Имя исходного файла (для диагностики).

    /// Номер функции по имени.
    std::optional<uint32_t> find_function(const std::string& name) const;
    /// Номер класса по имени.
    std::optional<uint32_t> find_class(const std::string& name) const;
    /// Является ли класс @p cls классом @p base или его наследником.
    bool is_subclass(uint32_t cls, uint32_t base) const;
    /// Имя метода по слоту vtable: часть имени функции после точки.
    std::string method_name(uint32_t cls, uint16_t slot) const;
};

}  // namespace mvm
