; Пример 5. Ввод и вывод: читает N, затем N чисел; печатает сумму, минимум и максимум.
; Запуск: echo "5  3 -7 12 0 4" | mvm run examples/05_io_stats.asm

.func main
    .locals n i x sum min max
    PUSH_STR "Введите количество чисел: "
    WRITE
    READ_INT
    STORE_LOCAL n
    LOAD_LOCAL n
    PUSH_INT 0
    CMP_LE
    JMP_IF_FALSE ok
    PUSH_STR "нечего считать"
    PRINT
    HALT
ok:
    PUSH_INT 0
    STORE_LOCAL sum
    PUSH_INT 9223372036854775807
    STORE_LOCAL min
    PUSH_INT -9223372036854775808
    STORE_LOCAL max
    PUSH_INT 0
    STORE_LOCAL i
loop:
    LOAD_LOCAL i
    LOAD_LOCAL n
    CMP_LT
    JMP_IF_FALSE report
    READ_INT
    STORE_LOCAL x
    LOAD_LOCAL sum
    LOAD_LOCAL x
    ADD
    STORE_LOCAL sum
    LOAD_LOCAL x
    LOAD_LOCAL min
    CMP_LT
    JMP_IF_FALSE check_max
    LOAD_LOCAL x
    STORE_LOCAL min
check_max:
    LOAD_LOCAL x
    LOAD_LOCAL max
    CMP_GT
    JMP_IF_FALSE step
    LOAD_LOCAL x
    STORE_LOCAL max
step:
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP loop
report:
    PUSH_STR ""
    PRINT
    PUSH_STR "сумма = "
    WRITE
    LOAD_LOCAL sum
    PRINT
    PUSH_STR "мин = "
    WRITE
    LOAD_LOCAL min
    PRINT
    PUSH_STR "макс = "
    WRITE
    LOAD_LOCAL max
    PRINT
    HALT
.end
