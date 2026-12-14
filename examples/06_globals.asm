; Пример 6. Глобальные переменные и символьные константы.
; Глобальные переменные видны во всех функциях; .const подставляется ассемблером.

.const START 10
.const STEP  -3
.global counter steps

.func main
    PUSH_INT START
    STORE_GLOBAL counter
    PUSH_INT 0
    STORE_GLOBAL steps
again:
    LOAD_GLOBAL counter
    PUSH_INT 0
    CMP_GT
    JMP_IF_FALSE stop
    LOAD_GLOBAL counter
    WRITE
    PUSH_STR " "
    WRITE
    LOAD_GLOBAL counter
    PUSH_INT STEP
    ADD
    STORE_GLOBAL counter
    LOAD_GLOBAL steps
    PUSH_INT 1
    ADD
    STORE_GLOBAL steps
    JMP again
stop:
    PUSH_STR ""
    PRINT
    PUSH_STR "шагов: "
    WRITE
    LOAD_GLOBAL steps
    PRINT
    PUSH_STR "итог: "
    WRITE
    LOAD_GLOBAL counter
    PRINT
.end
