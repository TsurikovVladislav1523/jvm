/**
 * @file Heap.hpp
 * @brief Куча ВМ и сборщик мусора.
 *
 * Куча — непрерывная область памяти фиксированного размера (--heap=SIZE),
 * которой ВМ управляет сама, без new/delete на каждый объект. Каждый блок
 * начинается с заголовка mvm::ObjHeader, за которым идут слоты (mvm::Value):
 *
 * @code
 *   смещение: 16        16+size1         ...                 top        capacity
 *             [hdr|слоты][hdr|свободно][hdr|слоты] ... [hdr|слоты]  ...свободно...
 * @endcode
 *
 * Ссылка на объект (Value с тегом Ref) — смещение его заголовка от начала
 * кучи. Смещение 0 никогда не бывает объектом.
 *
 * Сборщик мусора — точный (exact), трассирующий:
 *  - фаза пометки (mark) обходит граф объектов от корней — стека операндов,
 *    локальных и глобальных переменных — итеративно, с явным рабочим списком
 *    (без рекурсии, поэтому длинные списки не переполняют стек C++);
 *  - режим GcMode::MarkSweep: непомеченные блоки становятся свободными,
 *    соседние свободные блоки сливаются, выделение — first-fit по списку
 *    свободных блоков, затем из хвоста кучи. Объекты не двигаются, поэтому
 *    возможна фрагментация;
 *  - режим GcMode::MarkCompact (по умолчанию): живые объекты сдвигаются к
 *    началу кучи (алгоритм LISP2: вычисление новых адресов, обновление
 *    ссылок в корнях и полях, перемещение), после сборки вся свободная
 *    память — один непрерывный блок, выделение — сдвигом указателя.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "mvm/Value.hpp"

namespace mvm {

/// Вид блока кучи.
enum class ObjKind : uint8_t {
    Free = 0,    ///< Свободный блок.
    Object = 1,  ///< Экземпляр класса (aux = номер класса).
    Array = 2,   ///< Массив значений (aux = длина).
};

/// Заголовок блока кучи (24 байта).
struct ObjHeader {
    uint32_t size;     ///< Полный размер блока в байтах, включая заголовок (кратен 8).
    uint8_t kind;      ///< ObjKind.
    uint8_t marked;    ///< Флаг пометки сборщика.
    uint16_t reserved; ///< Выравнивание.
    uint32_t aux;      ///< Номер класса (Object) или длина (Array).
    uint32_t nslots;   ///< Число слотов Value после заголовка.
    uint32_t forward;  ///< Новый адрес объекта при уплотнении.
    uint32_t pad;      ///< Выравнивание до 24 байт.
};

/// Алгоритм сборки мусора.
enum class GcMode {
    MarkSweep,    ///< Пометка и очистка, объекты не перемещаются.
    MarkCompact,  ///< Пометка и уплотнение (перемещение объектов).
};

/// Название режима ("mark-sweep" / "mark-compact").
const char* gc_mode_name(GcMode mode);

/// Накопленная статистика кучи и сборщика.
struct HeapStats {
    uint64_t collections = 0;        ///< Число сборок мусора.
    uint64_t objects_allocated = 0;  ///< Всего выделено объектов.
    uint64_t bytes_allocated = 0;    ///< Всего выделено байт.
    uint64_t objects_freed = 0;      ///< Всего освобождено объектов.
    uint64_t bytes_freed = 0;        ///< Всего освобождено байт.
    uint64_t objects_moved = 0;      ///< Всего перемещено объектов (только MarkCompact).
    uint64_t bytes_moved = 0;        ///< Всего перемещено байт.
    std::size_t peak_used = 0;       ///< Максимальный занятый объём, байт.
    double gc_time_ms = 0;           ///< Суммарное время сборок, мс.
};

/// Куча исчерпана: даже после сборки мусора нет блока нужного размера.
class HeapExhausted : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/**
 * @brief Управляемая куча с точным сборщиком мусора.
 */
class Heap {
public:
    /// Функция, которую сборщик вызывает для каждого корня (значение можно изменить).
    using RootVisitor = std::function<void(Value&)>;
    /// Функция, перечисляющая все корни ВМ.
    using RootEnumerator = std::function<void(const RootVisitor&)>;

    /// Размер заголовка блока.
    static constexpr std::size_t kHeaderSize = sizeof(ObjHeader);
    /// Размер слота.
    static constexpr std::size_t kSlotSize = sizeof(Value);
    /// Смещение первого блока (0 — «не объект»).
    static constexpr uint32_t kBase = 16;

    /**
     * @param capacity размер кучи в байтах;
     * @param mode     алгоритм сборки.
     */
    Heap(std::size_t capacity, GcMode mode);

    /// Задать перечислитель корней (его предоставляет ВМ).
    void set_roots(RootEnumerator roots) { roots_ = std::move(roots); }
    /// Включить журнал сборок в поток @p log (nullptr — выключить).
    void set_log(std::ostream* log) { log_ = log; }
    /// Режим стресс-теста: сборка мусора перед каждым выделением.
    void set_stress(bool on) { stress_ = on; }

    /**
     * @brief Выделить блок; при нехватке памяти — собрать мусор и повторить.
     * @param kind   вид блока (Object или Array);
     * @param aux    номер класса или длина массива;
     * @param nslots число слотов (они инициализируются null).
     * @return смещение нового блока.
     * @throws HeapExhausted если памяти нет и после сборки.
     */
    uint32_t allocate(ObjKind kind, uint32_t aux, uint32_t nslots);

    /// Выполнить сборку мусора. @p reason — причина для журнала.
    void collect(const std::string& reason);

    // ------------------------------------------------------------ доступ к объектам
    /// Является ли @p ref началом живого (не свободного) блока.
    bool is_object(uint32_t ref) const;
    ObjKind kind(uint32_t ref) const;     ///< Вид блока.
    uint32_t aux(uint32_t ref) const;     ///< Класс или длина.
    uint32_t nslots(uint32_t ref) const;  ///< Число слотов.
    Value get(uint32_t ref, uint32_t slot) const;        ///< Прочитать слот.
    void set(uint32_t ref, uint32_t slot, Value value);  ///< Записать слот.

    // ------------------------------------------------------------ состояние
    GcMode mode() const { return mode_; }              ///< Алгоритм сборки.
    std::size_t capacity() const { return capacity_; }  ///< Полезный размер кучи.
    std::size_t used() const { return used_; }          ///< Занято живыми и ещё не собранными блоками.
    std::size_t free_bytes() const { return capacity_ - used_; }  ///< Свободно всего.
    std::size_t largest_free_block() const;             ///< Наибольший непрерывный свободный участок.
    std::size_t object_count() const { return live_objects_; }  ///< Число занятых блоков.
    const HeapStats& stats() const { return stats_; }   ///< Статистика.

    /// Байт на объект с @p nslots слотами.
    static std::size_t block_size(uint32_t nslots) { return kHeaderSize + std::size_t{nslots} * kSlotSize; }

    /// Печать итоговой статистики (ключ --gc-stats).
    void print_stats(std::ostream& os) const;

private:
    struct FreeBlock {
        uint32_t offset;
        uint32_t size;
    };

    ObjHeader& header(uint32_t ref);
    const ObjHeader& header(uint32_t ref) const;
    Value* slots(uint32_t ref);
    const Value* slots(uint32_t ref) const;

    std::optional<std::pair<uint32_t, std::size_t>> try_allocate(std::size_t size);
    void init_block(uint32_t off, std::size_t size, ObjKind kind, uint32_t aux, uint32_t nslots);
    void make_free(uint32_t off, std::size_t size);

    void mark_from_roots();
    void mark(uint32_t ref, std::vector<uint32_t>& work);
    void sweep(uint64_t& freed_objects, uint64_t& freed_bytes);
    void compact(uint64_t& freed_objects, uint64_t& freed_bytes, uint64_t& moved_objects, uint64_t& moved_bytes);

    std::vector<uint64_t> storage_;  ///< Память кучи (uint64_t — для выравнивания на 8).
    uint8_t* mem_ = nullptr;         ///< Начало памяти кучи.
    std::size_t capacity_ = 0;
    uint32_t limit_ = 0;             ///< kBase + capacity_.
    uint32_t top_ = kBase;           ///< Граница «хвоста»: за ней память никогда не выделялась.
    std::size_t used_ = 0;
    std::size_t live_objects_ = 0;
    std::vector<FreeBlock> free_list_;  ///< Свободные блоки ниже top_ (только MarkSweep).
    GcMode mode_;
    RootEnumerator roots_;
    std::ostream* log_ = nullptr;
    bool stress_ = false;
    bool collecting_ = false;
    HeapStats stats_;
};

}  // namespace mvm
