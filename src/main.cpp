/**
 * @file main.cpp
 * @brief Утилита командной строки mvm: запуск, ассемблирование, дизассемблирование.
 *
 * Использование:
 * @code
 *   mvm run <программа.asm|программа.mvm> [опции]
 *   mvm <программа> [опции]                 — то же, что run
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
#include "mvm/Disassembler.hpp"
#include "mvm/Errors.hpp"
#include "mvm/VM.hpp"
#include "mvm/Version.hpp"

namespace {

const char* kUsage =
    "Использование:\n"
    "  mvm run <файл> [опции]      выполнить программу (.asm — текст, .mvm — байткод)\n"
    "  mvm <файл> [опции]          то же, что run\n"
    "  mvm disasm <файл>           дизассемблировать программу\n"
    "  mvm --help | --version\n"
    "\n"
    "Опции запуска:\n"
    "  --trace                     печатать каждую выполняемую инструкцию и стек (в stderr)\n";

/// Прочитать файл целиком; std::nullopt, если открыть не удалось.
std::optional<std::string> read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

/// Загрузить программу из файла (исходный текст).
mvm::Program load_program(const std::string& path) {
    auto data = read_file(path);
    if (!data) throw mvm::LoadError("не удалось открыть файл '" + path + "'");
    return mvm::Assembler::assemble(*data, path);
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
    if (cmd == "run" || cmd == "disasm") {
        rest.assign(args.begin() + 1, args.end());
    } else {
        rest = args;
        cmd = "run";
    }

    std::string input;
    mvm::VmOptions opts;
    for (std::size_t i = 0; i < rest.size(); ++i) {
        const std::string& a = rest[i];
        if (a == "--trace") {
            opts.trace = true;
        } else if (!a.empty() && a[0] == '-') {
            return usage_error("неизвестная опция '" + a + "'");
        } else if (input.empty()) {
            input = a;
        } else {
            return usage_error("лишний аргумент '" + a + "'");
        }
    }
    if (input.empty()) return usage_error("не указан файл программы");

    try {
        mvm::Program prog = load_program(input);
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
