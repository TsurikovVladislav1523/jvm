#!/usr/bin/env python3
"""Прогон примеров из каталога examples/.

Для каждого examples/NAME.asm:
  * stdin берётся из NAME.in (если есть);
  * stdout сравнивается с NAME.expected;
  * код возврата сравнивается с NAME.exitcode (по умолчанию 0);
  * каждая строка NAME.expected_err должна встречаться в stderr;
  * дополнительные опции запуска — в NAME.args (одна строка);
  * NAME.modes — список режимов (по одному в строке), если пример имеет
    смысл не во всех режимах (например, зависит от алгоритма сборщика).

Каждый пример прогоняется в нескольких режимах (см. MODES).

Использование: run_examples.py <путь к mvm> <каталог examples>
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

# (имя режима, дополнительные ключи, преобразование программы перед запуском):
#   None       — запуск исходного .asm;
#   "bytecode" — asm -> .mvm -> run (проверка бинарного формата и загрузчика);
#   "disasm"   — disasm -> новый .asm -> run (проверка, что вывод дизассемблера
#                является корректной эквивалентной программой).
MODES = [
    ("text", [], None),
    ("bytecode", [], "bytecode"),
    ("disasm", [], "disasm"),
    # сборка мусора перед каждым выделением — в обоих режимах сборщика:
    ("compact-stress", ["--gc=mark-compact", "--gc-stress"], None),
    ("sweep-stress", ["--gc=mark-sweep", "--gc-stress"], None),
]


def read_opt(path: Path, default=None):
    return path.read_text(encoding="utf-8") if path.exists() else default


def run_case(mvm: str, src: Path, mode, tmpdir: Path):
    name, extra, transform = mode
    stem = src.with_suffix("")
    stdin = read_opt(stem.with_suffix(".in"), "")
    expected = read_opt(stem.with_suffix(".expected"))
    expected_err = read_opt(stem.with_suffix(".expected_err"))
    exit_code = int(read_opt(stem.with_suffix(".exitcode"), "0").strip())
    args = read_opt(stem.with_suffix(".args"), "").split()

    program = str(src)
    if transform and exit_code == 2:
        return None  # ошибки ассемблирования проверяются только в текстовом режиме
    if transform == "bytecode":
        program = str(tmpdir / (src.stem + ".mvm"))
        r = subprocess.run([mvm, "asm", str(src), "-o", program], capture_output=True, text=True)
        if r.returncode != 0:
            return f"не удалось собрать байткод: {r.stderr.strip()}"
    elif transform == "disasm":
        program = str(tmpdir / (src.stem + ".dis.asm"))
        r = subprocess.run([mvm, "disasm", str(src)], capture_output=True, text=True)
        if r.returncode != 0:
            return f"не удалось дизассемблировать: {r.stderr.strip()}"
        Path(program).write_text(r.stdout, encoding="utf-8")
        expected_err = None  # номера строк в сообщениях будут другими

    cmd = [mvm, "run", program] + args + extra
    r = subprocess.run(cmd, input=stdin, capture_output=True, text=True, timeout=60)
    problems = []
    if r.returncode != exit_code:
        problems.append(f"код возврата {r.returncode}, ожидался {exit_code}\nstderr:\n{r.stderr}")
    if expected is not None and r.stdout != expected:
        problems.append(f"stdout отличается.\n--- ожидалось ---\n{expected}--- получено ---\n{r.stdout}")
    if expected_err is not None:
        for line in expected_err.splitlines():
            if line.strip() and line not in r.stderr:
                problems.append(f"в stderr нет строки: {line!r}\nstderr:\n{r.stderr}")
    return "\n".join(problems) if problems else None


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 64
    mvm = os.path.abspath(sys.argv[1])
    root = Path(sys.argv[2])
    cases = sorted(root.rglob("*.asm"))
    failed = 0
    total = 0
    with tempfile.TemporaryDirectory() as tmp:
        for src in cases:
            allowed = read_opt(src.with_suffix(".modes"))
            allowed = set(allowed.split()) if allowed else None
            for mode in MODES:
                if allowed is not None and mode[0] not in allowed:
                    continue
                total += 1
                problem = run_case(mvm, src, mode, Path(tmp))
                label = f"{src.relative_to(root)} [{mode[0]}]"
                if problem:
                    failed += 1
                    print(f"FAIL {label}\n{problem}\n")
                else:
                    print(f"ok   {label}")
    print(f"\nИтого: {total - failed}/{total} успешно")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
