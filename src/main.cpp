/**
 * @file main.cpp
 * @brief Утилита командной строки mvm: запуск, ассемблирование, дизассемблирование.
 *
 * Использование:
 * @code
 *   mvm run <программа.asm|программа.mvm> [опции]
 *   mvm <программа> [опции]                 — то же, что run
 *   mvm asm <программа.asm> -o <программа.mvm> [--no-debug]
 *   mvm disasm <программа>
 * @endcode
 */
#include <fstream>
#include <iostream>
#include <optional>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "mvm/Assembler.hpp"
#include "mvm/BytecodeFile.hpp"
#include "mvm/Disassembler.hpp"
#include "mvm/Errors.hpp"
#include "mvm/Validator.hpp"
#include "mvm/VM.hpp"
#include "mvm/Version.hpp"

namespace {

const char* kUsage =
    "Использование:\n"
    "  mvm run <файл> [опции]      выполнить программу (.asm — текст, .mvm — байткод)\n"
    "  mvm <файл> [опции]          то же, что run\n"
    "  mvm asm <файл.asm> -o <файл.mvm> [--no-debug]\n"
    "                              собрать байткод в бинарный файл\n"
    "  mvm disasm <файл>           дизассемблировать программу (вывод — снова корректный .asm)\n"
    "  mvm --help | --version\n"
    "\n"
    "Опции запуска:\n"
    "  --trace                     печатать каждую выполняемую инструкцию и стек (в stderr)\n"
    "  --max-depth=N               предельная глубина стека вызовов (по умолчанию 10000)\n"
    "  --max-steps=N               лимит выполненных инструкций (по умолчанию без лимита)\n"
    "  --heap=SIZE                 размер кучи в байтах, можно с K/M (по умолчанию 4M)\n"
    "  --gc=mark-compact|mark-sweep  алгоритм сборки мусора: с перемещением объектов\n"
    "                              (по умолчанию) или без перемещения\n"
    "  --gc-log                    печатать сведения о каждой сборке мусора (в stderr)\n"
    "  --gc-stats                  печатать статистику кучи после завершения (в stderr)\n"
    "  --gc-stress                 собирать мусор перед каждым выделением памяти (отладка ВМ)\n";

/// Прочитать файл целиком; std::nullopt, если открыть не удалось.
std::optional<std::string> read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

/**
 * @brief Загрузчик: прочитать программу из файла.
 *
 * Формат определяется по содержимому, а не по расширению: файл,
 * начинающийся с сигнатуры "MVMB", загружается как байткод, иначе
 * ассемблируется как текст. После загрузки программа проверяется
 * валидатором.
 */
mvm::Program load_program(const std::string& path, bool debug_info = true) {
    auto data = read_file(path);
    if (!data) throw mvm::LoadError("не удалось открыть файл '" + path + "'");
    mvm::Program prog;
    if (mvm::bytecode::has_magic(*data)) {
        prog = mvm::bytecode::deserialize(std::vector<uint8_t>(data->begin(), data->end()));
    } else {
        prog = mvm::Assembler::assemble(*data, path, debug_info);
    }
    mvm::validate_program(prog);
    return prog;
}

/// Разобрать неотрицательное число с необязательным суффиксом K/M (×1024, ×1024²).
std::optional<std::size_t> parse_size(const std::string& s) {
    if (s.empty()) return std::nullopt;
    std::size_t mult = 1;
    std::string digits = s;
    char last = s.back();
    if (last == 'K' || last == 'k') mult = 1024;
    if (last == 'M' || last == 'm') mult = 1024 * 1024;
    if (mult != 1) digits.pop_back();
    if (digits.empty() || digits.find_first_not_of("0123456789") != std::string::npos || digits.size() > 15)
        return std::nullopt;
    return static_cast<std::size_t>(std::stoull(digits)) * mult;
}

int usage_error(const std::string& msg) {
    std::cerr << "mvm: " << msg << "\n\n" << kUsage;
    return mvm::kExitUsage;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty()) return usage_error("не указана команда или файл");

    std::string cmd = args[0];
    if (cmd == "--help" || cmd == "-h") {
        std::cout << kUsage;
        return mvm::kExitOk;
    }
    if (cmd == "--version") {
        std::cout << mvm::version_string() << "\n";
        return mvm::kExitOk;
    }

    std::vector<std::string> rest;
    if (cmd == "run" || cmd == "disasm" || cmd == "asm") {
        rest.assign(args.begin() + 1, args.end());
    } else {
        rest = args;
        cmd = "run";
    }

    std::string input;
    std::string output;
    bool debug_info = true;
    mvm::VmOptions opts;
    for (std::size_t i = 0; i < rest.size(); ++i) {
        const std::string& a = rest[i];
        if (cmd == "asm" && a == "-o") {
            if (i + 1 >= rest.size()) return usage_error("после -o нужно имя выходного файла");
            output = rest[++i];
        } else if (cmd == "asm" && a == "--no-debug") {
            debug_info = false;
        } else if (cmd == "run" && a == "--trace") {
            opts.trace = true;
        } else if (cmd == "run" && a.rfind("--max-depth=", 0) == 0) {
            auto n = parse_size(a.substr(12));
            if (!n || *n == 0) return usage_error("некорректное значение в '" + a + "'");
            opts.max_call_depth = *n;
        } else if (cmd == "run" && a.rfind("--max-steps=", 0) == 0) {
            auto n = parse_size(a.substr(12));
            if (!n || *n == 0) return usage_error("некорректное значение в '" + a + "'");
            opts.max_steps = *n;
        } else if (cmd == "run" && a.rfind("--heap=", 0) == 0) {
            auto n = parse_size(a.substr(7));
            if (!n || *n < 256 || *n > (1u << 30)) return usage_error("размер кучи должен быть от 256 байт до 1G: '" + a + "'");
            opts.heap_size = *n;
        } else if (cmd == "run" && a == "--gc=mark-compact") {
            opts.gc_mode = mvm::GcMode::MarkCompact;
        } else if (cmd == "run" && a == "--gc=mark-sweep") {
            opts.gc_mode = mvm::GcMode::MarkSweep;
        } else if (cmd == "run" && a.rfind("--gc=", 0) == 0) {
            return usage_error("неизвестный алгоритм сборки мусора в '" + a + "' (mark-compact или mark-sweep)");
        } else if (cmd == "run" && a == "--gc-log") {
            opts.gc_log = true;
        } else if (cmd == "run" && a == "--gc-stats") {
            opts.gc_stats = true;
        } else if (cmd == "run" && a == "--gc-stress") {
            opts.gc_stress = true;
        } else if (!a.empty() && a[0] == '-') {
            return usage_error("неизвестная опция '" + a + "'");
        } else if (input.empty()) {
            input = a;
        } else {
            return usage_error("лишний аргумент '" + a + "'");
        }
    }
    if (input.empty()) return usage_error("не указан файл программы");
    if (cmd == "asm" && output.empty()) return usage_error("для asm нужно указать выходной файл: -o <файл.mvm>");

    try {
        mvm::Program prog = load_program(input, debug_info);
        if (cmd == "asm") {
            std::vector<uint8_t> bin = mvm::bytecode::serialize(prog);
            std::ofstream out(output, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bin.data()), static_cast<std::streamsize>(bin.size()));
            if (!out) throw mvm::LoadError("не удалось записать файл '" + output + "'");
            std::cout << "записано " << bin.size() << " байт в " << output << "\n";
            return mvm::kExitOk;
        }
        if (cmd == "disasm") {
            std::cout << mvm::Disassembler::disassemble(prog);
            return mvm::kExitOk;
        }
        mvm::VM vm(prog, opts, std::cin, std::cout, std::cerr);
        return vm.run();
    } catch (const mvm::AssembleError& e) {
        for (const auto& d : e.diagnostics()) std::cerr << d << "\n";
        std::cerr << "ассемблирование прервано: ошибок — " << e.diagnostics().size() << "\n";
        return mvm::kExitLoadError;
    } catch (const mvm::LoadError& e) {
        std::cerr << "ошибка загрузки: " << e.what() << "\n";
        return mvm::kExitLoadError;
    }
}
