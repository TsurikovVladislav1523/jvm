/**
 * @file Value.hpp
 * @brief Представление значений виртуальной машины.
 *
 * Все данные, с которыми работает ВМ (стек операндов, локальные и глобальные
 * переменные, поля объектов, элементы массивов), имеют тип mvm::Value —
 * тегированное значение фиксированного размера (16 байт).
 */
#pragma once

#include <cstdint>
#include <string>

namespace mvm {

/// Тег (динамический тип) значения.
enum class Tag : uint8_t {
    Null = 0,  ///< Пустое значение / нулевая ссылка.
    Int = 1,   ///< Знаковое 64-битное целое.
    Ref = 2,   ///< Ссылка на объект или массив в куче (смещение в байтах).
    Str = 3,   ///< Строковая константа (индекс в пуле строк программы).
};

/**
 * @brief Тегированное значение ВМ.
 *
 * Для ссылок хранится не указатель, а смещение объекта внутри кучи.
 * Это позволяет перемещающему сборщику мусора двигать объекты: достаточно
 * переписать смещения во всех корнях и полях, указатели C++ на объекты кучи
 * нигде не хранятся.
 */
struct Value {
    Tag tag = Tag::Null;  ///< Динамический тип.
    int64_t raw = 0;      ///< Полезная нагрузка: число, смещение или индекс строки.

    /// Создать null.
    static Value null() { return Value{}; }
    /// Создать целое.
    static Value integer(int64_t v) { return Value{Tag::Int, v}; }
    /// Создать ссылку на объект кучи по смещению @p offset.
    static Value ref(uint32_t offset) { return Value{Tag::Ref, static_cast<int64_t>(offset)}; }
    /// Создать строковую константу с индексом @p index в пуле строк.
    static Value str(uint32_t index) { return Value{Tag::Str, static_cast<int64_t>(index)}; }

    bool is_null() const { return tag == Tag::Null; }  ///< Это null?
    bool is_int() const { return tag == Tag::Int; }    ///< Это целое?
    bool is_ref() const { return tag == Tag::Ref; }    ///< Это ссылка?
    bool is_str() const { return tag == Tag::Str; }    ///< Это строка?

    /// Смещение объекта в куче (только для Tag::Ref).
    uint32_t as_ref() const { return static_cast<uint32_t>(raw); }

    /// Побитовое равенство (для ссылок — идентичность объектов).
    friend bool operator==(const Value& a, const Value& b) { return a.tag == b.tag && a.raw == b.raw; }
};

/// Имя тега для диагностических сообщений ("int", "null", ...).
const char* tag_name(Tag tag);

}  // namespace mvm
