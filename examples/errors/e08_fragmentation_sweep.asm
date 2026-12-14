; Тот же код, что examples/11_fragmentation.asm, но со сборщиком mark-sweep:
; Запуск с кучей 8 КиБ (см. .args):
;   mvm run examples/11_fragmentation.asm --heap=8K --gc-log
;   mvm run examples/11_fragmentation.asm --heap=8K --gc-log --gc=mark-sweep
;
; 1. Создаём 100 маленьких массивов (по 56 байт) и храним их в holder.
; 2. Обнуляем каждый второй — освобождается ~2.8 КиБ, но кусками по 56 байт,
;    зажатыми между живыми объектами.
; 3. Просим большой массив на 100 элементов (1624 байта).
;
; mark-sweep не двигает объекты: свободной памяти в сумме хватает, но нет
; непрерывного блока нужного размера -> «недостаточно памяти» (это показывает
; тест errors/e08_fragmentation_sweep.asm).
; mark-compact сдвигает живые объекты к началу кучи, все дыры сливаются
; в один блок, и выделение проходит успешно. Ссылки в holder после
; перемещения остаются корректными — это проверяется суммой.

.const N 100

.func main
    .locals holder i big sum
    PUSH_INT N
    NEW_ARRAY
    STORE_LOCAL holder
    PUSH_INT 0
    STORE_LOCAL i
fill:                           ; holder[i] = [i, i*i]
    LOAD_LOCAL i
    PUSH_INT N
    CMP_LT
    JMP_IF_FALSE punch
    LOAD_LOCAL holder
    LOAD_LOCAL i
    PUSH_INT 2
    NEW_ARRAY
    DUP
    PUSH_INT 0
    LOAD_LOCAL i
    ARRAY_STORE
    DUP
    PUSH_INT 1
    LOAD_LOCAL i
    LOAD_LOCAL i
    MUL
    ARRAY_STORE
    ARRAY_STORE
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP fill
punch:                          ; holder[i] = null для нечётных i
    PUSH_INT 1
    STORE_LOCAL i
punch_loop:
    LOAD_LOCAL i
    PUSH_INT N
    CMP_LT
    JMP_IF_FALSE alloc_big
    LOAD_LOCAL holder
    LOAD_LOCAL i
    PUSH_NULL
    ARRAY_STORE
    LOAD_LOCAL i
    PUSH_INT 2
    ADD
    STORE_LOCAL i
    JMP punch_loop
alloc_big:
    PUSH_STR "запрашиваем массив на 100 элементов..."
    PRINT
    PUSH_INT 100
    NEW_ARRAY
    STORE_LOCAL big
    PUSH_STR "большой массив выделен, длина "
    WRITE
    LOAD_LOCAL big
    ARRAY_LEN
    PRINT

    ; проверка, что перемещённые объекты целы: сумма holder[i][1] по чётным i
    PUSH_INT 0
    STORE_LOCAL sum
    PUSH_INT 0
    STORE_LOCAL i
check:
    LOAD_LOCAL i
    PUSH_INT N
    CMP_LT
    JMP_IF_FALSE report
    LOAD_LOCAL sum
    LOAD_LOCAL holder
    LOAD_LOCAL i
    ARRAY_LOAD
    PUSH_INT 1
    ARRAY_LOAD
    ADD
    STORE_LOCAL sum
    LOAD_LOCAL i
    PUSH_INT 2
    ADD
    STORE_LOCAL i
    JMP check
report:
    PUSH_STR "сумма квадратов чётных чисел < 100: "
    WRITE
    LOAD_LOCAL sum
    PRINT
.end
