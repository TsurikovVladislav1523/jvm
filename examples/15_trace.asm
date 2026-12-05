; Пример 15. Трассировка исполнения (--trace, вывод в stderr).
; Для каждой инструкции печатается функция (с отступом по глубине вызова),
; адрес, инструкция и содержимое стека операндов кадра; для ссылок — адрес
; объекта в куче. Также видны раскрутка стека при исключении и сборки мусора.
;   mvm run examples/15_trace.asm --trace

.func main
    .catch try end handler ArithmeticException
    PUSH_INT 2
    NEW_ARRAY
    POP
    GC                          ; сборка мусора видна в трассировке
try:
    PUSH_INT 6
    CALL half
    PRINT
    PUSH_INT 0
    CALL inverse
    PRINT
end:
    HALT
handler:
    POP
    PUSH_STR "деление на ноль перехвачено"
    PRINT
.end

.func half x
    LOAD_LOCAL x
    PUSH_INT 2
    DIV
    RET
.end

.func inverse x
    PUSH_INT 100
    LOAD_LOCAL x
    DIV
    RET
.end
