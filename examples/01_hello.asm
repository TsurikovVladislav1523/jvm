; Пример 1. Вывод строк и чисел.
; Запуск: mvm run examples/01_hello.asm

.func main
    PUSH_STR "Привет, MVM!"
    PRINT                       ; печать с переводом строки
    PUSH_STR "Ответ: "
    WRITE                       ; печать без перевода строки
    PUSH_INT 42
    PRINT
    PUSH_NULL
    PRINT
    HALT
.end
