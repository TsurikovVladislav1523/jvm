/**
 * @file Heap.cpp
 * @brief Реализация кучи: выделение памяти, пометка, очистка.
 */
#include "mvm/Heap.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <ostream>
#include <sstream>

namespace mvm {
namespace {

/// Размер в удобочитаемом виде: "512 Б", "3.5 КиБ".
std::string human(std::size_t bytes) {
    std::ostringstream os;
    if (bytes < 1024) os << bytes << " Б";
    else if (bytes < 1024 * 1024) os << std::fixed << std::setprecision(1) << bytes / 1024.0 << " КиБ";
    else os << std::fixed << std::setprecision(1) << bytes / (1024.0 * 1024.0) << " МиБ";
    return os.str();
}

}  // namespace

const char* gc_mode_name(GcMode mode) {
    switch (mode) {
        case GcMode::MarkSweep: return "mark-sweep";
        case GcMode::MarkCompact: return "mark-compact";
    }
    return "?";
}

Heap::Heap(std::size_t capacity, GcMode mode) : mode_(mode) {
    capacity_ = (std::max<std::size_t>(capacity, 256) + 7) & ~std::size_t{7};
    if (capacity_ > (1u << 30)) capacity_ = 1u << 30;  // смещения 32-битные
    storage_.assign((kBase + capacity_) / 8, 0);
    mem_ = reinterpret_cast<uint8_t*>(storage_.data());
    limit_ = static_cast<uint32_t>(kBase + capacity_);
}

// ===================================================================== доступ

ObjHeader& Heap::header(uint32_t ref) { return *reinterpret_cast<ObjHeader*>(mem_ + ref); }
const ObjHeader& Heap::header(uint32_t ref) const { return *reinterpret_cast<const ObjHeader*>(mem_ + ref); }
Value* Heap::slots(uint32_t ref) { return reinterpret_cast<Value*>(mem_ + ref + kHeaderSize); }
const Value* Heap::slots(uint32_t ref) const { return reinterpret_cast<const Value*>(mem_ + ref + kHeaderSize); }

bool Heap::is_object(uint32_t ref) const {
    if (ref < kBase || ref + kHeaderSize > top_ || (ref & 7) != 0) return false;
    const ObjHeader& h = header(ref);
    return h.kind != static_cast<uint8_t>(ObjKind::Free) && h.size >= kHeaderSize && ref + h.size <= top_;
}

ObjKind Heap::kind(uint32_t ref) const { return static_cast<ObjKind>(header(ref).kind); }
uint32_t Heap::aux(uint32_t ref) const { return header(ref).aux; }
uint32_t Heap::nslots(uint32_t ref) const { return header(ref).nslots; }
Value Heap::get(uint32_t ref, uint32_t slot) const { return slots(ref)[slot]; }
void Heap::set(uint32_t ref, uint32_t slot, Value value) { slots(ref)[slot] = value; }

std::size_t Heap::largest_free_block() const {
    std::size_t best = limit_ - top_;
    for (const FreeBlock& b : free_list_) best = std::max<std::size_t>(best, b.size);
    return best;
}

// ===================================================================== выделение

void Heap::init_block(uint32_t off, std::size_t size, ObjKind kind, uint32_t aux, uint32_t nslots) {
    ObjHeader& h = header(off);
    h.size = static_cast<uint32_t>(size);
    h.kind = static_cast<uint8_t>(kind);
    h.marked = 0;
    h.reserved = 0;
    h.aux = aux;
    h.nslots = nslots;
    h.forward = 0;
    h.pad = 0;
    Value* s = slots(off);
    for (uint32_t i = 0; i < nslots; ++i) s[i] = Value::null();
}

void Heap::make_free(uint32_t off, std::size_t size) {
    ObjHeader& h = header(off);
    h.size = static_cast<uint32_t>(size);
    h.kind = static_cast<uint8_t>(ObjKind::Free);
    h.marked = 0;
    h.aux = 0;
    h.nslots = 0;
}

/// Найти место под блок размера @p size без сборки мусора; возвращает (смещение, фактический размер).
std::optional<std::pair<uint32_t, std::size_t>> Heap::try_allocate(std::size_t size) {
    // 1) first-fit по списку свободных блоков
    for (std::size_t i = 0; i < free_list_.size(); ++i) {
        FreeBlock& b = free_list_[i];
        if (b.size < size) continue;
        const uint32_t off = b.offset;
        const std::size_t rest = b.size - size;
        if (rest >= kHeaderSize) {  // отрезаем начало, остаток остаётся свободным
            b.offset = static_cast<uint32_t>(off + size);
            b.size = static_cast<uint32_t>(rest);
            make_free(b.offset, rest);
            return std::make_pair(off, size);
        }
        // остаток слишком мал для отдельного блока — отдаём блок целиком
        const std::size_t whole = b.size;
        free_list_.erase(free_list_.begin() + static_cast<std::ptrdiff_t>(i));
        return std::make_pair(off, whole);
    }
    // 2) «хвост» кучи
    if (size <= limit_ - top_) {
        const uint32_t off = top_;
        top_ += static_cast<uint32_t>(size);
        return std::make_pair(off, size);
    }
    return std::nullopt;
}

uint32_t Heap::allocate(ObjKind kind, uint32_t aux, uint32_t nslots) {
    const std::size_t size = block_size(nslots);
    if (size > capacity_)
        throw HeapExhausted("запрошено " + human(size) + " — больше, чем размер всей кучи (" + human(capacity_) + ")");

    if (stress_) collect("стресс-режим");
    auto block = try_allocate(size);
    if (!block) {
        collect("нехватка памяти (запрос " + human(size) + ")");
        block = try_allocate(size);
    }
    if (!block) {
        throw HeapExhausted("запрошено " + human(size) + ", свободно " + human(free_bytes()) +
                            ", наибольший свободный блок " + human(largest_free_block()) + " (размер кучи " +
                            human(capacity_) + ")");
    }
    const auto [off, real] = *block;  // блок из free list мог оказаться чуть больше запрошенного
    init_block(off, real, kind, aux, nslots);
    used_ += real;
    ++live_objects_;
    ++stats_.objects_allocated;
    stats_.bytes_allocated += real;
    stats_.peak_used = std::max(stats_.peak_used, used_);
    return off;
}

// ===================================================================== сборка мусора

void Heap::mark(uint32_t ref, std::vector<uint32_t>& work) {
    if (!is_object(ref)) return;
    ObjHeader& h = header(ref);
    if (h.marked) return;
    h.marked = 1;
    work.push_back(ref);
}

void Heap::mark_from_roots() {
    std::vector<uint32_t> work;
    if (roots_) {
        roots_([&](Value& v) {
            if (v.is_ref()) mark(v.as_ref(), work);
        });
    }
    // Итеративный обход графа объектов: рабочий список вместо рекурсии.
    while (!work.empty()) {
        uint32_t ref = work.back();
        work.pop_back();
        const ObjHeader& h = header(ref);
        const Value* s = slots(ref);
        for (uint32_t i = 0; i < h.nslots; ++i)
            if (s[i].is_ref()) mark(s[i].as_ref(), work);
    }
}

/**
 * Линейный проход по куче: непомеченные блоки освобождаются, соседние
 * свободные блоки сливаются в один, список свободных блоков строится
 * заново. Свободный участок в самом конце возвращается в «хвост».
 */
void Heap::sweep(uint64_t& freed_objects, uint64_t& freed_bytes) {
    free_list_.clear();
    uint32_t off = kBase;
    uint32_t run_start = 0;  // начало текущей серии свободных блоков
    std::size_t run_size = 0;
    auto flush_run = [&]() {
        if (run_size) {
            make_free(run_start, run_size);
            free_list_.push_back({run_start, static_cast<uint32_t>(run_size)});
            run_size = 0;
        }
    };
    while (off < top_) {
        ObjHeader& h = header(off);
        const uint32_t size = h.size;
        const bool is_free = h.kind == static_cast<uint8_t>(ObjKind::Free);
        if (!is_free && h.marked) {
            h.marked = 0;
            flush_run();
        } else {
            if (!is_free) {
                ++freed_objects;
                freed_bytes += size;
                used_ -= size;
                --live_objects_;
            }
            if (!run_size) run_start = off;
            run_size += size;
        }
        off += size;
    }
    // свободная серия в конце кучи сливается с хвостом
    if (run_size) {
        top_ = run_start;
        run_size = 0;
    }
}

/**
 * Уплотнение (алгоритм LISP2), выполняется после пометки:
 *  1. вычисление новых адресов: идём по куче по возрастанию адресов,
 *     каждому живому объекту назначаем адрес сразу за предыдущим живым
 *     (ObjHeader::forward);
 *  2. обновление ссылок: во всех корнях и во всех слотах живых объектов
 *     ссылка заменяется на forward объекта, на который она указывает;
 *  3. перемещение: объекты копируются (memmove) на новые адреса в порядке
 *     возрастания — новый адрес никогда не больше старого, поэтому ещё не
 *     перемещённые объекты не затираются.
 * После этого вся память от top_ до конца кучи свободна.
 */
void Heap::compact(uint64_t& freed_objects, uint64_t& freed_bytes, uint64_t& moved_objects, uint64_t& moved_bytes) {
    auto live = [](const ObjHeader& h) { return h.kind != static_cast<uint8_t>(ObjKind::Free) && h.marked; };

    // 1) новые адреса
    uint32_t dst = kBase;
    for (uint32_t off = kBase; off < top_; off += header(off).size) {
        ObjHeader& h = header(off);
        if (live(h)) {
            h.forward = dst;
            dst += h.size;
        } else if (h.kind != static_cast<uint8_t>(ObjKind::Free)) {
            ++freed_objects;
            freed_bytes += h.size;
            used_ -= h.size;
            --live_objects_;
        }
    }

    // 2) обновление ссылок в корнях и в полях живых объектов
    auto fix = [this](Value& v) {
        if (v.is_ref() && is_object(v.as_ref()) && header(v.as_ref()).marked)
            v = Value::ref(header(v.as_ref()).forward);
    };
    if (roots_) roots_(fix);
    for (uint32_t off = kBase; off < top_; off += header(off).size) {
        ObjHeader& h = header(off);
        if (!live(h)) continue;
        Value* s = slots(off);
        for (uint32_t i = 0; i < h.nslots; ++i) fix(s[i]);
    }

    // 3) перемещение
    for (uint32_t off = kBase; off < top_;) {
        ObjHeader& h = header(off);
        const uint32_t size = h.size;
        if (live(h)) {
            const uint32_t to = h.forward;
            if (to != off) {
                std::memmove(mem_ + to, mem_ + off, size);
                ++moved_objects;
                moved_bytes += size;
            }
            header(to).marked = 0;
        }
        off += size;
    }
    top_ = dst;
    free_list_.clear();
}

void Heap::collect(const std::string& reason) {
    if (collecting_) return;
    collecting_ = true;
    const auto t0 = std::chrono::steady_clock::now();
    const std::size_t used_before = used_;

    uint64_t freed_objects = 0, freed_bytes = 0, moved_objects = 0, moved_bytes = 0;
    mark_from_roots();
    if (mode_ == GcMode::MarkCompact) compact(freed_objects, freed_bytes, moved_objects, moved_bytes);
    else sweep(freed_objects, freed_bytes);

    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ++stats_.collections;
    stats_.objects_freed += freed_objects;
    stats_.bytes_freed += freed_bytes;
    stats_.objects_moved += moved_objects;
    stats_.bytes_moved += moved_bytes;
    stats_.gc_time_ms += ms;
    collecting_ = false;

    if (log_) {
        *log_ << "[gc #" << stats_.collections << " " << gc_mode_name(mode_) << "] " << reason << ": живых "
              << live_objects_ << " (" << human(used_) << "), освобождено " << freed_objects << " ("
              << human(freed_bytes) << ")";
        if (mode_ == GcMode::MarkCompact) *log_ << ", перемещено " << moved_objects << " (" << human(moved_bytes) << ")";
        *log_ << ", занято " << human(used_before) << " -> " << human(used_) << " из " << human(capacity_)
              << ", наибольший свободный блок " << human(largest_free_block()) << ", " << std::fixed
              << std::setprecision(3) << ms << " мс\n";
    }
}

void Heap::print_stats(std::ostream& os) const {
    os << "=== статистика кучи (" << gc_mode_name(mode_) << ") ===\n"
       << "  размер кучи:            " << human(capacity_) << "\n"
       << "  выделено объектов:      " << stats_.objects_allocated << " (" << human(stats_.bytes_allocated) << ")\n"
       << "  сборок мусора:          " << stats_.collections << "\n"
       << "  освобождено объектов:   " << stats_.objects_freed << " (" << human(stats_.bytes_freed) << ")\n"
       << (mode_ == GcMode::MarkCompact
               ? "  перемещено объектов:    " + std::to_string(stats_.objects_moved) + " (" + human(stats_.bytes_moved) + ")\n"
               : std::string())
       << "  наибольший своб. блок:  " << human(largest_free_block()) << "\n"
       << "  пиковое использование:  " << human(stats_.peak_used) << "\n"
       << "  занято сейчас:          " << live_objects_ << " объектов, " << human(used_) << "\n"
       << "  время сборок:           " << std::fixed << std::setprecision(3) << stats_.gc_time_ms << " мс\n";
}

}  // namespace mvm
