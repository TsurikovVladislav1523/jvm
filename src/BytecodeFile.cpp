/**
 * @file BytecodeFile.cpp
 * @brief Реализация сохранения и загрузки бинарного формата .mvm.
 */
#include "mvm/BytecodeFile.hpp"

#include <algorithm>

#include "mvm/Bytes.hpp"
#include "mvm/Errors.hpp"

namespace mvm::bytecode {
namespace {

/// Писатель: дописывает поля в буфер.
class Writer {
public:
    void u16(uint16_t v) { bytes::write_le<uint16_t>(buf_, v); }
    void u32(uint32_t v) { bytes::write_le<uint32_t>(buf_, v); }
    void str(const std::string& s) {
        u32(static_cast<uint32_t>(s.size()));
        buf_.insert(buf_.end(), s.begin(), s.end());
    }
    void raw(const std::vector<uint8_t>& v) {
        u32(static_cast<uint32_t>(v.size()));
        buf_.insert(buf_.end(), v.begin(), v.end());
    }
    std::vector<uint8_t> take() { return std::move(buf_); }

private:
    std::vector<uint8_t> buf_;
};

/// Читатель с проверкой границ: любое чтение за концом данных — LoadError.
class Reader {
public:
    explicit Reader(const std::vector<uint8_t>& d) : d_(d) {}

    void need(std::size_t n, const char* what) {
        if (n > d_.size() - pos_)
            throw LoadError(std::string("файл обрезан или повреждён: не хватает данных (") + what +
                            ", смещение " + std::to_string(pos_) + ")");
    }
    uint16_t u16(const char* what) {
        need(2, what);
        uint16_t v = bytes::read_u16(d_.data() + pos_);
        pos_ += 2;
        return v;
    }
    uint32_t u32(const char* what) {
        need(4, what);
        uint32_t v = bytes::read_u32(d_.data() + pos_);
        pos_ += 4;
        return v;
    }
    /// Количество элементов размером не меньше @p min_item байт — защита от огромных N в битом файле.
    uint32_t count(const char* what, std::size_t min_item) {
        uint32_t n = u32(what);
        if (min_item && n > (d_.size() - pos_) / min_item)
            throw LoadError(std::string("файл обрезан или повреждён: неправдоподобное количество (") + what + " = " +
                            std::to_string(n) + ")");
        return n;
    }
    std::string str(const char* what) {
        uint32_t n = u32(what);
        need(n, what);
        std::string s(d_.begin() + static_cast<std::ptrdiff_t>(pos_), d_.begin() + static_cast<std::ptrdiff_t>(pos_ + n));
        pos_ += n;
        return s;
    }
    std::vector<uint8_t> raw(const char* what) {
        uint32_t n = u32(what);
        need(n, what);
        std::vector<uint8_t> v(d_.begin() + static_cast<std::ptrdiff_t>(pos_), d_.begin() + static_cast<std::ptrdiff_t>(pos_ + n));
        pos_ += n;
        return v;
    }
    bool at_end() const { return pos_ == d_.size(); }
    std::size_t pos() const { return pos_; }

private:
    const std::vector<uint8_t>& d_;
    std::size_t pos_ = 0;
};

}  // namespace

bool has_magic(const std::string& data) {
    return data.size() >= 4 && data.compare(0, 4, std::string(kMagic, 4)) == 0;
}

std::vector<uint8_t> serialize(const Program& p) {
    Writer w;
    std::vector<uint8_t> magic(kMagic, kMagic + 4);
    std::vector<uint8_t> out;
    bool debug = false;
    for (const auto& f : p.functions) debug = debug || !f.lines.empty();

    w.u16(kVersion);
    w.u16(debug ? 1 : 0);
    w.str(p.source_name);

    w.u32(static_cast<uint32_t>(p.strings.size()));
    for (const auto& s : p.strings) w.str(s);

    w.u32(static_cast<uint32_t>(p.globals.size()));
    for (const auto& g : p.globals) w.str(g);

    w.u32(static_cast<uint32_t>(p.classes.size()));
    for (const auto& c : p.classes) {
        w.str(c.name);
        w.u32(c.parent);
        w.u32(static_cast<uint32_t>(c.fields.size()));
        for (const auto& f : c.fields) w.str(f);
        w.u32(static_cast<uint32_t>(c.vtable.size()));
        for (uint32_t fn : c.vtable) w.u32(fn);
    }

    w.u32(static_cast<uint32_t>(p.functions.size()));
    for (const auto& f : p.functions) {
        w.str(f.name);
        w.u16(f.num_params);
        w.u16(f.num_locals);
        w.u32(f.owner_class);
        w.raw(f.code);
        w.u32(static_cast<uint32_t>(f.handlers.size()));
        for (const auto& h : f.handlers) {
            w.u32(h.start);
            w.u32(h.end);
            w.u32(h.handler);
            w.u32(h.class_id);
        }
        w.u32(static_cast<uint32_t>(f.lines.size()));
        for (const auto& l : f.lines) {
            w.u32(l.pc);
            w.u32(l.line);
        }
    }
    w.u32(p.entry);

    std::vector<uint8_t> body = w.take();
    out.insert(out.end(), magic.begin(), magic.end());
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

Program deserialize(const std::vector<uint8_t>& data) {
    if (data.size() < 4 || !std::equal(kMagic, kMagic + 4, data.begin()))
        throw LoadError("неверная сигнатура: это не файл байткода MVM (ожидалось \"MVMB\")");
    std::vector<uint8_t> body(data.begin() + 4, data.end());
    Reader r(body);
    Program p;

    uint16_t version = r.u16("версия");
    if (version != kVersion)
        throw LoadError("неподдерживаемая версия формата " + std::to_string(version) + " (ожидалась " +
                        std::to_string(kVersion) + ")");
    r.u16("флаги");
    p.source_name = r.str("имя исходного файла");

    uint32_t n = r.count("число строк", 4);
    for (uint32_t i = 0; i < n; ++i) p.strings.push_back(r.str("строка пула"));

    n = r.count("число глобальных переменных", 4);
    for (uint32_t i = 0; i < n; ++i) p.globals.push_back(r.str("имя глобальной переменной"));

    n = r.count("число классов", 16);
    for (uint32_t i = 0; i < n; ++i) {
        ClassInfo c;
        c.name = r.str("имя класса");
        c.parent = r.u32("родитель класса");
        uint32_t nf = r.count("число полей", 4);
        for (uint32_t k = 0; k < nf; ++k) c.fields.push_back(r.str("имя поля"));
        uint32_t nv = r.count("размер vtable", 4);
        for (uint32_t k = 0; k < nv; ++k) c.vtable.push_back(r.u32("слот vtable"));
        p.classes.push_back(std::move(c));
    }

    n = r.count("число функций", 24);
    for (uint32_t i = 0; i < n; ++i) {
        Function f;
        f.name = r.str("имя функции");
        f.num_params = r.u16("число параметров");
        f.num_locals = r.u16("число локальных переменных");
        f.owner_class = r.u32("класс-владелец");
        f.code = r.raw("байткод");
        uint32_t nh = r.count("число обработчиков", 16);
        for (uint32_t k = 0; k < nh; ++k) {
            ExceptionEntry h;
            h.start = r.u32("обработчик");
            h.end = r.u32("обработчик");
            h.handler = r.u32("обработчик");
            h.class_id = r.u32("обработчик");
            f.handlers.push_back(h);
        }
        uint32_t nl = r.count("число записей строк", 8);
        for (uint32_t k = 0; k < nl; ++k) {
            LineEntry l;
            l.pc = r.u32("таблица строк");
            l.line = r.u32("таблица строк");
            f.lines.push_back(l);
        }
        p.functions.push_back(std::move(f));
    }
    p.entry = r.u32("точка входа");
    if (!r.at_end()) throw LoadError("лишние данные в конце файла (смещение " + std::to_string(r.pos() + 4) + ")");
    return p;
}

}  // namespace mvm::bytecode
