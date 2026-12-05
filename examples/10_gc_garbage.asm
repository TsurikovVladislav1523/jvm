; Пример 10. Сборщик мусора: программа создаёт гораздо больше объектов,
; чем помещается в кучу (запуск с --heap=16K, см. 10_gc_garbage.args).
;  - 20000 временных массивов становятся мусором сразу после создания;
;  - живой «связный список» из 50 узлов [значение, следующий] переживает
;    все сборки и остаётся корректным;
;  - циклические структуры (узел ссылается сам на себя) тоже собираются —
;    трассирующий сборщик, в отличие от подсчёта ссылок, их не «теряет».
; Запустите с --gc-log или --gc-stats, чтобы увидеть работу сборщика.

.const ITER 20000
.global list

.func main
    .locals i tmp node
    PUSH_NULL
    STORE_GLOBAL list
    PUSH_INT 0
    STORE_LOCAL i
loop:
    LOAD_LOCAL i
    PUSH_INT ITER
    CMP_LT
    JMP_IF_FALSE check

    ; мусор: массив из 8 элементов, ссылка теряется на следующей итерации
    PUSH_INT 8
    NEW_ARRAY
    STORE_LOCAL tmp

    ; мусор с циклом: node[1] = node
    PUSH_INT 2
    NEW_ARRAY
    STORE_LOCAL node
    LOAD_LOCAL node
    PUSH_INT 1
    LOAD_LOCAL node
    ARRAY_STORE

    ; каждый 400-й шаг добавляем узел в живой список: list = [i, list]
    LOAD_LOCAL i
    PUSH_INT 400
    MOD
    JMP_IF_TRUE skip
    PUSH_INT 2
    NEW_ARRAY
    DUP
    PUSH_INT 0
    LOAD_LOCAL i
    ARRAY_STORE
    DUP
    PUSH_INT 1
    LOAD_GLOBAL list
    ARRAY_STORE
    STORE_GLOBAL list
skip:
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP loop

check:
    ; проходим по списку и считаем сумму значений
    PUSH_STR "сумма значений в списке: "
    WRITE
    LOAD_GLOBAL list
    CALL list_sum
    PRINT
    PUSH_STR "длина списка: "
    WRITE
    LOAD_GLOBAL list
    CALL list_len
    PRINT
.end

.func list_sum node
    .locals sum
    PUSH_INT 0
    STORE_LOCAL sum
walk:
    LOAD_LOCAL node
    PUSH_NULL
    CMP_EQ
    JMP_IF_TRUE done
    LOAD_LOCAL sum
    LOAD_LOCAL node
    PUSH_INT 0
    ARRAY_LOAD
    ADD
    STORE_LOCAL sum
    LOAD_LOCAL node
    PUSH_INT 1
    ARRAY_LOAD
    STORE_LOCAL node
    JMP walk
done:
    LOAD_LOCAL sum
    RET
.end

.func list_len node
    LOAD_LOCAL node
    PUSH_NULL
    CMP_EQ
    JMP_IF_FALSE more
    PUSH_INT 0
    RET
more:
    LOAD_LOCAL node
    PUSH_INT 1
    ARRAY_LOAD
    CALL list_len
    PUSH_INT 1
    ADD
    RET
.end
