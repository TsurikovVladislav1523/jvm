/**
 * @file Assembler.cpp
 * @brief Реализация двухпроходного ассемблера.
 */
#include "mvm/Assembler.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <functional>
#include <limits>
#include <map>
#include <sstream>
#include <unordered_map>

#include "mvm/Builtins.hpp"
#include "mvm/Bytes.hpp"
#include "mvm/Errors.hpp"
#include "mvm/Opcodes.hpp"

namespace mvm {
namespace {

/// Лексема строки исходного текста.
struct Token {
    std::string text;        ///< Текст (для строковых литералов — уже без кавычек и экранирования).
    bool is_string = false;  ///< Это строковый литерал "...".
};

/// Строка исходного текста после разбиения на лексемы.
struct Line {
    std::size_t number = 0;     ///< Номер строки в файле (с 1).
    std::vector<Token> tokens;  ///< Лексемы.
};

/// Объявление функции или метода, собранное на первом проходе.
struct FuncDecl {
    std::string name;                 ///< Полное имя ("f" или "Class.method").
    std::string owner;                ///< Имя класса для метода, иначе пусто.
    std::string short_name;           ///< Имя метода без класса.
    std::size_t line = 0;             ///< Строка заголовка.
    std::vector<std::string> params;  ///< Имена параметров (для метода первый — this).
    std::vector<std::string> locals;  ///< Имена дополнительных локальных переменных.
    std::vector<Line> body;           ///< Строки тела.
    uint32_t index = kNone;           ///< Номер функции в Program::functions (kNone — не создана).
};

/// Объявление класса, собранное на первом проходе.
struct ClassDecl {
    std::string name;                 ///< Имя класса.
    std::string parent;               ///< Имя родителя или пусто.
    std::size_t line = 0;             ///< Строка объявления.
    std::vector<std::string> fields;  ///< Собственные поля.
    std::vector<std::size_t> field_lines;  ///< Строки объявления полей.
};

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool is_identifier(const std::string& s) {
    if (s.empty()) return false;
    auto ok_first = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; };
    auto ok_rest = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.'; };
    if (!ok_first(s[0])) return false;
    return std::all_of(s.begin() + 1, s.end(), ok_rest);
}

/// Человекочитаемое описание ожидаемого операнда для сообщений об ошибках.
const char* operand_hint(Operand k) {
    switch (k) {
        case Operand::None: return "без операнда";
        case Operand::Imm64: return "целое число или имя константы";
        case Operand::Str: return "строковый литерал в кавычках";
        case Operand::Local: return "номер или имя локальной переменной";
        case Operand::Global: return "имя или номер глобальной переменной";
        case Operand::Target: return "метку";
        case Operand::Func: return "имя функции";
        case Operand::Class: return "имя класса";
        case Operand::Field: return "поле в виде Класс.поле";
        case Operand::Method: return "метод в виде Класс.метод";
    }
    return "?";
}

/**
 * @brief Внутреннее состояние ассемблера на время одного вызова assemble().
 */
class AsmImpl {
public:
    AsmImpl(std::string file, bool debug) : file_(std::move(file)), debug_(debug) {}

    Program run(std::string_view source) {
        program_.source_name = file_;
        std::vector<Line> lines = tokenize(source);
        // Все проходы выполняются даже при ошибках, чтобы сообщить обо всех сразу.
        pass1(lines);
        build_declarations();
        for (FuncDecl& fd : funcs_)
            if (fd.index != kNone) encode_function(fd);
        resolve_entry();
        if (!errors_.empty()) {
            // сообщения упорядочиваются по номеру строки
            std::stable_sort(errors_.begin(), errors_.end(), [this](const std::string& a, const std::string& b) {
                return line_of_message(a) < line_of_message(b);
            });
            throw AssembleError(errors_);
        }
        return std::move(program_);
    }

private:
    // ------------------------------------------------------------ диагностика
    void error(std::size_t line, const std::string& msg) {
        std::ostringstream os;
        os << file_ << ':' << line << ": ошибка: " << msg;
        errors_.push_back(os.str());
    }

    std::size_t line_of_message(const std::string& m) const {
        std::size_t pos = file_.size() + 1;
        std::size_t line = 0;
        while (pos < m.size() && std::isdigit(static_cast<unsigned char>(m[pos]))) line = line * 10 + (m[pos++] - '0');
        return line;
    }

    // ------------------------------------------------------------ лексер
    std::vector<Line> tokenize(std::string_view source) {
        std::vector<Line> result;
        std::size_t line_no = 0;
        std::size_t pos = 0;
        while (pos <= source.size()) {
            std::size_t eol = source.find('\n', pos);
            if (eol == std::string_view::npos) eol = source.size();
            std::string_view raw = source.substr(pos, eol - pos);
            ++line_no;
            Line line{line_no, tokenize_line(raw, line_no)};
            if (!line.tokens.empty()) result.push_back(std::move(line));
            if (eol == source.size()) break;
            pos = eol + 1;
        }
        return result;
    }

    std::vector<Token> tokenize_line(std::string_view s, std::size_t line_no) {
        std::vector<Token> out;
        std::size_t i = 0;
        while (i < s.size()) {
            char c = s[i];
            if (c == ';') break;  // комментарий до конца строки
            if (std::isspace(static_cast<unsigned char>(c)) || c == ',') {
                ++i;
                continue;
            }
            if (c == '"') {  // строковый литерал
                std::string text;
                ++i;
                bool closed = false;
                while (i < s.size()) {
                    char ch = s[i++];
                    if (ch == '"') {
                        closed = true;
                        break;
                    }
                    if (ch == '\\' && i < s.size()) {
                        char e = s[i++];
                        switch (e) {
                            case 'n': text += '\n'; break;
                            case 't': text += '\t'; break;
                            case 'r': text += '\r'; break;
                            case '0': text += '\0'; break;
                            case '\\': text += '\\'; break;
                            case '"': text += '"'; break;
                            default:
                                error(line_no, std::string("неизвестная escape-последовательность \\") + e);
                        }
                    } else {
                        text += ch;
                    }
                }
                if (!closed) error(line_no, "незакрытый строковый литерал");
                out.push_back({std::move(text), true});
                continue;
            }
            if (c == '\'') {  // символьный литерал: 'a', '\n'
                std::size_t start = i++;
                while (i < s.size() && s[i] != '\'') {
                    if (s[i] == '\\') ++i;
                    ++i;
                }
                if (i < s.size()) ++i;
                out.push_back({std::string(s.substr(start, i - start)), false});
                continue;
            }
            std::size_t start = i;
            while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i])) && s[i] != ',' &&
                   s[i] != ';' && s[i] != '"')
                ++i;
            out.push_back({std::string(s.substr(start, i - start)), false});
        }
        return out;
    }

    // ------------------------------------------------------------ числа
    std::optional<int64_t> parse_int(const std::string& t) {
        if (t.size() >= 3 && t.front() == '\'' && t.back() == '\'') {
            std::string body = t.substr(1, t.size() - 2);
            if (body.size() == 1) return static_cast<unsigned char>(body[0]);
            if (body.size() == 2 && body[0] == '\\') {
                switch (body[1]) {
                    case 'n': return '\n';
                    case 't': return '\t';
                    case 'r': return '\r';
                    case '0': return 0;
                    case '\\': return '\\';
                    case '\'': return '\'';
                    default: return std::nullopt;
                }
            }
            return std::nullopt;
        }
        std::string_view v = t;
        bool neg = false;
        if (!v.empty() && (v[0] == '-' || v[0] == '+')) {
            neg = v[0] == '-';
            v.remove_prefix(1);
        }
        int base = 10;
        if (v.size() > 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X')) {
            base = 16;
            v.remove_prefix(2);
        } else if (v.size() > 2 && v[0] == '0' && (v[1] == 'b' || v[1] == 'B')) {
            base = 2;
            v.remove_prefix(2);
        }
        if (v.empty()) return std::nullopt;
        uint64_t mag = 0;
        auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), mag, base);
        if (ec != std::errc() || p != v.data() + v.size()) return std::nullopt;
        constexpr uint64_t kMaxPos = static_cast<uint64_t>(std::numeric_limits<int64_t>::max());
        if (!neg && mag > kMaxPos && base == 10) return std::nullopt;
        if (neg && mag > kMaxPos + 1) return std::nullopt;
        return neg ? static_cast<int64_t>(0 - mag) : static_cast<int64_t>(mag);
    }

    // ------------------------------------------------------------ проход 1
    /// Разбор структуры: директивы верхнего уровня и разбиение на функции/классы.
    void pass1(const std::vector<Line>& lines) {
        FuncDecl* cur_func = nullptr;
        ClassDecl* cur_class = nullptr;

        for (const Line& line : lines) {
            const std::string& head = line.tokens[0].text;
            const auto argc = line.tokens.size() - 1;
            auto arg = [&](std::size_t i) -> const std::string& { return line.tokens[i].text; };

            if (head == ".end") {
                if (cur_func) {
                    cur_func = nullptr;
                } else if (cur_class) {
                    cur_class = nullptr;
                } else {
                    error(line.number, "лишняя директива .end");
                }
                continue;
            }

            if (cur_func) {
                if (head == ".func" || head == ".method" || head == ".class") {
                    error(line.number, "функция '" + cur_func->name + "' не закрыта директивой .end");
                    cur_func = nullptr;
                } else {
                    cur_func->body.push_back(line);
                    continue;
                }
            }

            if (cur_class) {
                if (head == ".field") {
                    if (argc == 0) error(line.number, ".field: ожидается хотя бы одно имя поля");
                    for (std::size_t i = 1; i <= argc; ++i) {
                        if (!is_identifier(arg(i)) || arg(i).find('.') != std::string::npos) {
                            error(line.number, "некорректное имя поля '" + arg(i) + "'");
                        } else {
                            cur_class->fields.push_back(arg(i));
                            cur_class->field_lines.push_back(line.number);
                        }
                    }
                    continue;
                }
                error(line.number, "внутри .class допустимы только .field и .end, встречено '" + head + "'");
                continue;
            }

            if (head == ".const") {
                if (argc != 2) {
                    error(line.number, ".const: ожидается '.const ИМЯ значение'");
                    continue;
                }
                auto v = parse_int(arg(2));
                if (!is_identifier(arg(1))) {
                    error(line.number, "некорректное имя константы '" + arg(1) + "'");
                } else if (!v) {
                    error(line.number, "некорректное значение константы '" + arg(2) + "'");
                } else if (!consts_.emplace(arg(1), *v).second) {
                    error(line.number, "константа '" + arg(1) + "' уже определена");
                }
            } else if (head == ".global") {
                if (argc == 0) error(line.number, ".global: ожидается хотя бы одно имя");
                for (std::size_t i = 1; i <= argc; ++i) {
                    if (!is_identifier(arg(i))) {
                        error(line.number, "некорректное имя глобальной переменной '" + arg(i) + "'");
                    } else if (globals_.count(arg(i))) {
                        error(line.number, "глобальная переменная '" + arg(i) + "' уже объявлена");
                    } else {
                        globals_[arg(i)] = static_cast<uint16_t>(program_.globals.size());
                        program_.globals.push_back(arg(i));
                    }
                }
            } else if (head == ".entry") {
                if (argc != 1) {
                    error(line.number, ".entry: ожидается имя функции");
                } else {
                    entry_name_ = arg(1);
                    entry_line_ = line.number;
                }
            } else if (head == ".func") {
                if (argc < 1 || !is_identifier(arg(1)) || arg(1).find('.') != std::string::npos) {
                    error(line.number, ".func: ожидается '.func имя [параметры...]'");
                    continue;
                }
                FuncDecl fd;
                fd.name = arg(1);
                fd.short_name = arg(1);
                fd.line = line.number;
                for (std::size_t i = 2; i <= argc; ++i) fd.params.push_back(arg(i));
                funcs_.push_back(std::move(fd));
                cur_func = &funcs_.back();
            } else if (head == ".method") {
                if (argc < 2 || !is_identifier(arg(1)) || !is_identifier(arg(2))) {
                    error(line.number, ".method: ожидается '.method Класс имя [параметры...]'");
                    continue;
                }
                FuncDecl fd;
                fd.owner = arg(1);
                fd.short_name = arg(2);
                fd.name = arg(1) + "." + arg(2);
                fd.line = line.number;
                fd.params.push_back("this");
                for (std::size_t i = 3; i <= argc; ++i) fd.params.push_back(arg(i));
                funcs_.push_back(std::move(fd));
                cur_func = &funcs_.back();
            } else if (head == ".class") {
                if (argc < 1 || !is_identifier(arg(1)) || arg(1).find('.') != std::string::npos) {
                    error(line.number, ".class: ожидается '.class Имя [extends Родитель]'");
                    continue;
                }
                ClassDecl cd;
                cd.name = arg(1);
                cd.line = line.number;
                if (argc == 3 && arg(2) == "extends") {
                    cd.parent = arg(3);
                } else if (argc != 1) {
                    error(line.number, ".class: ожидается '.class Имя [extends Родитель]'");
                }
                classes_.push_back(std::move(cd));
                cur_class = &classes_.back();
            } else {
                error(line.number, "'" + head + "' вне функции: инструкции допустимы только внутри .func/.method");
            }
        }
        if (cur_func) error(cur_func->line, "функция '" + cur_func->name + "' не закрыта директивой .end");
        if (cur_class) error(cur_class->line, "класс '" + cur_class->name + "' не закрыт директивой .end");
    }

    // ------------------------------------------------------------ объявления
    /// Построить таблицы функций (и классов) по объявлениям первого прохода.
    void build_declarations() {
        build_classes();
        for (FuncDecl& fd : funcs_) {
            // .locals внутри тела — дополнительные локальные переменные
            std::vector<Line> body;
            for (Line& l : fd.body) {
                if (l.tokens[0].text == ".locals") {
                    for (std::size_t i = 1; i < l.tokens.size(); ++i) fd.locals.push_back(l.tokens[i].text);
                } else {
                    body.push_back(std::move(l));
                }
            }
            fd.body = std::move(body);

            if (func_index_.count(fd.name)) {
                error(fd.line, "функция '" + fd.name + "' уже определена");
                continue;
            }
            std::map<std::string, int> seen;
            for (const auto& n : fd.params) {
                if (!is_identifier(n)) error(fd.line, "некорректное имя параметра '" + n + "'");
                if (seen[n]++) error(fd.line, "повторное имя параметра/переменной '" + n + "'");
            }
            for (const auto& n : fd.locals) {
                if (!is_identifier(n)) error(fd.line, "некорректное имя локальной переменной '" + n + "'");
                if (seen[n]++) error(fd.line, "повторное имя параметра/переменной '" + n + "'");
            }
            if (fd.params.size() + fd.locals.size() > 0xFFFF) {
                error(fd.line, "слишком много локальных переменных");
                continue;
            }
            Function f;
            f.name = fd.name;
            f.num_params = static_cast<uint16_t>(fd.params.size());
            f.num_locals = static_cast<uint16_t>(fd.params.size() + fd.locals.size());
            if (!fd.owner.empty()) {
                auto cls = program_.find_class(fd.owner);
                if (!cls) {
                    error(fd.line, "метод '" + fd.name + "' объявлен для неизвестного класса '" + fd.owner + "'");
                } else {
                    f.owner_class = *cls;
                }
            }
            fd.index = static_cast<uint32_t>(program_.functions.size());
            func_index_[fd.name] = fd.index;
            program_.functions.push_back(std::move(f));
        }
        build_vtables();
    }

    /**
     * @brief Построить таблицу классов.
     *
     * Классы упорядочиваются топологически (родитель раньше наследника),
     * поэтому объявлять их можно в любом порядке. Поля наследника = поля
     * родителя + собственные; совпадение имён полей в иерархии — ошибка.
     */
    void build_classes() {
        builtin::add_builtin_classes(program_);
        for (std::size_t i = 0; i < program_.classes.size(); ++i)
            class_index_[program_.classes[i].name] = static_cast<uint32_t>(i);  // встроенные классы

        std::unordered_map<std::string, std::size_t> decl;
        for (std::size_t i = 0; i < classes_.size(); ++i) {
            const ClassDecl& cd = classes_[i];
            if (class_index_.count(cd.name) || decl.count(cd.name)) {
                error(cd.line, "класс '" + cd.name + "' уже определён");
                continue;
            }
            decl[cd.name] = i;
        }
        // топологическая сортировка обходом в глубину; state: 0 — не посещён, 1 — в обработке, 2 — готов
        std::vector<int> state(classes_.size(), 0);
        std::vector<std::size_t> order;
        std::function<bool(std::size_t)> visit = [&](std::size_t i) -> bool {
            if (state[i] == 2) return true;
            if (state[i] == 1) {
                error(classes_[i].line, "циклическое наследование с участием класса '" + classes_[i].name + "'");
                return false;
            }
            state[i] = 1;
            const std::string& parent = classes_[i].parent;
            if (!parent.empty() && !class_index_.count(parent)) {
                auto it = decl.find(parent);
                if (it == decl.end()) {
                    error(classes_[i].line, "неизвестный родительский класс '" + parent + "'");
                    state[i] = 2;
                    return false;
                }
                if (!visit(it->second)) {
                    state[i] = 2;
                    return false;
                }
            }
            state[i] = 2;
            order.push_back(i);
            return true;
        };
        for (const auto& [name, i] : decl) (void)name, visit(i);
        std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            // устойчивый порядок: глубина в иерархии, затем порядок в файле
            auto depth = [&](std::size_t k) {
                int d = 0;
                for (std::string p = classes_[k].parent; !p.empty() && decl.count(p) && d <= 1000; ++d)
                    p = classes_[decl[p]].parent;
                return d;
            };
            int da = depth(a), db = depth(b);
            return da != db ? da < db : a < b;
        });

        for (std::size_t i : order) {
            const ClassDecl& cd = classes_[i];
            ClassInfo ci;
            ci.name = cd.name;
            if (!cd.parent.empty()) {
                auto it = class_index_.find(cd.parent);
                if (it == class_index_.end()) continue;  // ошибка уже выдана
                ci.parent = it->second;
                ci.fields = program_.classes[ci.parent].fields;
            }
            for (std::size_t k = 0; k < cd.fields.size(); ++k) {
                const std::string& f = cd.fields[k];
                if (std::find(ci.fields.begin(), ci.fields.end(), f) != ci.fields.end()) {
                    error(cd.field_lines[k], "поле '" + f + "' уже есть в классе '" + cd.name + "' или его предке");
                    continue;
                }
                ci.fields.push_back(f);
            }
            if (ci.fields.size() > 0xFFFF) error(cd.line, "слишком много полей в классе '" + cd.name + "'");
            class_index_[cd.name] = static_cast<uint32_t>(program_.classes.size());
            program_.classes.push_back(std::move(ci));
        }
    }

    /**
     * @brief Построить таблицы виртуальных методов.
     *
     * vtable наследника начинается с копии vtable родителя. Метод
     * наследника с тем же именем подменяет функцию в слоте родителя
     * (переопределение, число параметров должно совпадать), новый метод
     * добавляется в конец. Поэтому слот метода одинаков во всей иерархии,
     * и INVOKE_VIRTUAL Базовый.метод работает для любого наследника.
     */
    void build_vtables() {
        for (std::size_t c = 0; c < program_.classes.size(); ++c) {
            ClassInfo& cls = program_.classes[c];
            if (cls.parent != kNone) cls.vtable = program_.classes[cls.parent].vtable;
            for (const FuncDecl& fd : funcs_) {
                if (fd.index == kNone || fd.owner != cls.name) continue;
                const Function& fn = program_.functions[fd.index];
                bool overridden = false;
                for (uint32_t& slot_fn : cls.vtable) {
                    if (short_name(program_.functions[slot_fn].name) != fd.short_name) continue;
                    if (program_.functions[slot_fn].num_params != fn.num_params) {
                        error(fd.line, "метод '" + fd.name + "' переопределяет '" + program_.functions[slot_fn].name +
                                           "' с другим числом параметров");
                    }
                    slot_fn = fd.index;
                    overridden = true;
                    break;
                }
                if (!overridden) cls.vtable.push_back(fd.index);
            }
            if (cls.vtable.size() > 0xFFFF) error(1, "слишком много методов в классе '" + cls.name + "'");
        }
    }

    static std::string short_name(const std::string& full) {
        auto dot = full.rfind('.');
        return dot == std::string::npos ? full : full.substr(dot + 1);
    }

    /// Разобрать "Класс.член"; при ошибке возвращает kNone в номере класса.
    std::pair<uint32_t, std::string> split_member(const std::string& text, std::size_t line, const std::string& mnem) {
        auto dot = text.find('.');
        if (dot == std::string::npos || dot == 0 || dot + 1 == text.size()) {
            error(line, mnem + ": ожидается Класс.имя, получено '" + text + "'");
            return {kNone, ""};
        }
        std::string cname = text.substr(0, dot);
        auto it = class_index_.find(cname);
        if (it == class_index_.end()) {
            error(line, mnem + ": неизвестный класс '" + cname + "'");
            return {kNone, ""};
        }
        return {it->second, text.substr(dot + 1)};
    }

    // ------------------------------------------------------------ проход 2
    struct Patch {
        std::size_t pos;
        std::string label;
        std::size_t line;
    };

    /// Кодирование тела функции в байткод.
    void encode_function(FuncDecl& fd) {
        Function& f = program_.functions[fd.index];
        std::unordered_map<std::string, uint16_t> local_names;
        for (std::size_t i = 0; i < fd.params.size(); ++i) local_names[fd.params[i]] = static_cast<uint16_t>(i);
        for (std::size_t i = 0; i < fd.locals.size(); ++i)
            local_names[fd.locals[i]] = static_cast<uint16_t>(fd.params.size() + i);

        std::unordered_map<std::string, uint32_t> labels;
        std::vector<Patch> patches;

        for (const Line& line : fd.body) {
            std::vector<Token> toks = line.tokens;
            // метки: "имя:" в начале строки, после метки может идти инструкция
            while (!toks.empty() && !toks[0].is_string && toks[0].text.size() > 1 && toks[0].text.back() == ':') {
                std::string name = toks[0].text.substr(0, toks[0].text.size() - 1);
                if (!is_identifier(name)) {
                    error(line.number, "некорректное имя метки '" + name + "'");
                } else if (!labels.emplace(name, static_cast<uint32_t>(f.code.size())).second) {
                    error(line.number, "метка '" + name + "' уже определена в функции '" + fd.name + "'");
                }
                toks.erase(toks.begin());
            }
            if (toks.empty()) continue;

            if (toks[0].text.rfind('.', 0) == 0) {
                if (!encode_directive(fd, line, toks)) {
                    error(line.number, "неизвестная директива внутри функции: '" + toks[0].text + "'");
                }
                continue;
            }

            auto info = op_info_by_name(upper(toks[0].text));
            if (!info) {
                error(line.number, "неизвестная инструкция '" + toks[0].text + "'");
                continue;
            }
            const std::size_t want = info->operand == Operand::None ? 0 : 1;
            if (toks.size() - 1 != want) {
                error(line.number, std::string(info->name) + ": ожидается " + operand_hint(info->operand));
                continue;
            }
            if (debug_ && (f.lines.empty() || f.lines.back().line != line.number)) {
                f.lines.push_back({static_cast<uint32_t>(f.code.size()), static_cast<uint32_t>(line.number)});
            }
            f.code.push_back(static_cast<uint8_t>(info->op));
            if (want == 0) continue;
            const Token& t = toks[1];
            encode_operand(fd, f, line, *info, t, local_names, patches);
        }

        for (const Patch& p : patches) {
            auto it = labels.find(p.label);
            if (it == labels.end()) {
                error(p.line, "неопределённая метка '" + p.label + "' в функции '" + fd.name + "'");
            } else {
                bytes::patch_u32(f.code, p.pos, it->second);
            }
        }
        finish_function(fd, f, labels);
    }

    /// Директива .catch, ожидающая разрешения меток.
    struct PendingCatch {
        std::string start, end, handler;
        uint32_t class_id;
        std::size_t line;
    };
    std::vector<PendingCatch> catches_;

    /**
     * @brief Директивы внутри тела функции (кроме .locals).
     *
     * `.catch начало конец обработчик Класс|ANY` — исключения класса Класс
     * (и его наследников), возникшие в инструкциях [начало, конец), передают
     * управление на метку обработчик. Записи проверяются в порядке
     * объявления, поэтому для вложенных блоков внутренний .catch пишется первым.
     * @return false, если директива неизвестна.
     */
    bool encode_directive(FuncDecl&, const Line& line, const std::vector<Token>& toks) {
        if (toks[0].text != ".catch") return false;
        if (toks.size() != 5) {
            error(line.number, ".catch: ожидается '.catch начало конец обработчик Класс|ANY'");
            return true;
        }
        uint32_t cls = kNone;
        if (toks[4].text != "ANY") {
            auto it = class_index_.find(toks[4].text);
            if (it == class_index_.end()) {
                error(line.number, ".catch: неизвестный класс исключения '" + toks[4].text + "'");
                return true;
            }
            cls = it->second;
        }
        catches_.push_back({toks[1].text, toks[2].text, toks[3].text, cls, line.number});
        return true;
    }

    /// Завершение функции: разрешение меток в директивах .catch.
    void finish_function(FuncDecl& fd, Function& f, const std::unordered_map<std::string, uint32_t>& labels) {
        for (const PendingCatch& c : catches_) {
            bool ok = true;
            for (const std::string* l : {&c.start, &c.end, &c.handler}) {
                if (!labels.count(*l)) {
                    error(c.line, ".catch: неопределённая метка '" + *l + "' в функции '" + fd.name + "'");
                    ok = false;
                }
            }
            if (!ok) continue;
            ExceptionEntry e{labels.at(c.start), labels.at(c.end), labels.at(c.handler), c.class_id};
            if (e.start > e.end) error(c.line, ".catch: начало защищённого блока позже его конца");
            if (e.handler >= f.code.size()) error(c.line, ".catch: обработчик должен указывать на инструкцию");
            f.handlers.push_back(e);
        }
        catches_.clear();
    }

    void encode_operand(FuncDecl& fd, Function& f, const Line& line, const OpInfo& info, const Token& t,
                        const std::unordered_map<std::string, uint16_t>& local_names,
                        std::vector<Patch>& patches) {
        auto& code = f.code;
        const std::string mnem(info.name);
        if (t.is_string && info.operand != Operand::Str) {
            error(line.number, mnem + ": ожидается " + operand_hint(info.operand) + ", а не строка");
            bytes::write_le<uint64_t, 1>(code, 0);
            return;
        }
        switch (info.operand) {
            case Operand::Imm64: {
                std::optional<int64_t> v;
                if (auto it = consts_.find(t.text); it != consts_.end()) v = it->second;
                else v = parse_int(t.text);
                if (!v) error(line.number, mnem + ": некорректное число или неизвестная константа '" + t.text + "'");
                bytes::write_le<int64_t>(code, v.value_or(0));
                break;
            }
            case Operand::Str: {
                if (!t.is_string) error(line.number, mnem + ": ожидается строковый литерал в кавычках");
                bytes::write_le<uint32_t>(code, intern(t.text));
                break;
            }
            case Operand::Local: {
                uint16_t idx = 0;
                if (auto it = local_names.find(t.text); it != local_names.end()) {
                    idx = it->second;
                } else if (auto v = parse_int(t.text); v && *v >= 0 && *v < program_.functions[fd.index].num_locals) {
                    idx = static_cast<uint16_t>(*v);
                } else {
                    error(line.number, mnem + ": неизвестная локальная переменная '" + t.text + "' в функции '" +
                                           fd.name + "'");
                }
                bytes::write_le<uint16_t>(code, idx);
                break;
            }
            case Operand::Global: {
                uint16_t idx = 0;
                if (auto it = globals_.find(t.text); it != globals_.end()) {
                    idx = it->second;
                } else if (auto v = parse_int(t.text); v && *v >= 0 && *v < static_cast<int64_t>(program_.globals.size())) {
                    idx = static_cast<uint16_t>(*v);
                } else {
                    error(line.number, mnem + ": неизвестная глобальная переменная '" + t.text + "'");
                }
                bytes::write_le<uint16_t>(code, idx);
                break;
            }
            case Operand::Target: {
                patches.push_back({code.size(), t.text, line.number});
                bytes::write_le<uint32_t>(code, 0);
                break;
            }
            case Operand::Func: {
                uint32_t idx = 0;
                if (auto it = func_index_.find(t.text); it != func_index_.end()) idx = it->second;
                else error(line.number, mnem + ": неизвестная функция '" + t.text + "'");
                bytes::write_le<uint32_t>(code, idx);
                break;
            }
            case Operand::Class: {
                uint32_t idx = 0;
                if (auto it = class_index_.find(t.text); it != class_index_.end()) idx = it->second;
                else error(line.number, mnem + ": неизвестный класс '" + t.text + "'");
                bytes::write_le<uint32_t>(code, idx);
                break;
            }
            case Operand::Field: {
                auto [cls, member] = split_member(t.text, line.number, mnem);
                uint16_t field = 0;
                if (cls != kNone) {
                    const auto& fields = program_.classes[cls].fields;
                    auto it = std::find(fields.begin(), fields.end(), member);
                    if (it == fields.end()) {
                        error(line.number, mnem + ": в классе '" + program_.classes[cls].name + "' нет поля '" + member + "'");
                    } else {
                        field = static_cast<uint16_t>(it - fields.begin());
                    }
                }
                bytes::write_le<uint32_t>(code, cls == kNone ? 0 : cls);
                bytes::write_le<uint16_t>(code, field);
                break;
            }
            case Operand::Method: {
                auto [cls, member] = split_member(t.text, line.number, mnem);
                uint16_t slot = 0;
                if (cls != kNone) {
                    const auto& vt = program_.classes[cls].vtable;
                    bool found = false;
                    for (std::size_t i = 0; i < vt.size(); ++i) {
                        if (short_name(program_.functions[vt[i]].name) == member) {
                            slot = static_cast<uint16_t>(i);
                            found = true;
                            break;
                        }
                    }
                    if (!found)
                        error(line.number, mnem + ": у класса '" + program_.classes[cls].name + "' нет метода '" + member + "'");
                }
                bytes::write_le<uint32_t>(code, cls == kNone ? 0 : cls);
                bytes::write_le<uint16_t>(code, slot);
                break;
            }
            case Operand::None:
                break;
        }
    }

    uint32_t intern(const std::string& s) {
        auto it = string_index_.find(s);
        if (it != string_index_.end()) return it->second;
        auto idx = static_cast<uint32_t>(program_.strings.size());
        program_.strings.push_back(s);
        string_index_.emplace(s, idx);
        return idx;
    }

    void resolve_entry() {
        const std::string name = entry_name_.empty() ? "main" : entry_name_;
        auto it = func_index_.find(name);
        if (it == func_index_.end()) {
            error(entry_line_ ? entry_line_ : 1, "не найдена функция точки входа '" + name + "'");
            return;
        }
        if (program_.functions[it->second].num_params != 0) {
            error(entry_line_ ? entry_line_ : 1, "функция точки входа '" + name + "' не должна иметь параметров");
        }
        program_.entry = it->second;
    }

    std::string file_;
    bool debug_;
    Program program_;
    std::vector<std::string> errors_;
    std::vector<FuncDecl> funcs_;
    std::vector<ClassDecl> classes_;
    std::unordered_map<std::string, int64_t> consts_;
    std::unordered_map<std::string, uint16_t> globals_;
    std::unordered_map<std::string, uint32_t> func_index_;
    std::unordered_map<std::string, uint32_t> class_index_;
    std::unordered_map<std::string, uint32_t> string_index_;
    std::string entry_name_;
    std::size_t entry_line_ = 0;
};

}  // namespace

Program Assembler::assemble(std::string_view source, const std::string& file_name, bool debug_info) {
    AsmImpl impl(file_name, debug_info);
    return impl.run(source);
}

}  // namespace mvm
