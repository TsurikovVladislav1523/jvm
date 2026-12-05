; Пример 14. Механизм исключений.
;  .catch начало конец обработчик Класс|ANY — исключение класса Класс (или его
;  наследника), возникшее в инструкциях между метками [начало, конец),
;  передаёт управление на обработчик; объект исключения кладётся на стек.
;  Если в функции обработчика нет, кадр снимается и поиск продолжается
;  в вызывающей функции (раскрутка стека).

; пользовательское исключение: наследует поле message от Exception
.class ValidationError extends Exception
    .field code
.end

.func main
    .locals e
    ; ---- 1. встроенное исключение в той же функции
    .catch try1 end1 catch1 ArithmeticException
try1:
    PUSH_INT 10
    PUSH_INT 0
    DIV                         ; -> ArithmeticException
    PRINT                       ; не выполнится
end1:
    JMP next1
catch1:
    STORE_LOCAL e
    PUSH_STR "1) поймано: "
    WRITE
    LOAD_LOCAL e
    GET_FIELD Exception.message
    PRINT
next1:

    ; ---- 2. своё исключение из глубины вызовов, перехват по базовому классу
    .catch try2 end2 catch2 Exception
try2:
    PUSH_INT -5
    CALL level1                 ; level1 -> level2 -> validate -> THROW
    POP
end2:
    JMP next2
catch2:
    STORE_LOCAL e
    PUSH_STR "2) поймано: "
    WRITE
    LOAD_LOCAL e
    PRINT                       ; объект исключения с полями
    PUSH_STR "   это ValidationError? "
    WRITE
    LOAD_LOCAL e
    INSTANCEOF ValidationError
    PRINT
next2:

    ; ---- 3. выбор обработчика по классу: первый подходящий в порядке .catch
    .catch try3 end3 catch3_null NullPointerException
    .catch try3 end3 catch3_index IndexOutOfBoundsException
    .catch try3 end3 catch3_any ANY
try3:
    PUSH_INT 3
    NEW_ARRAY
    PUSH_INT 7
    ARRAY_LOAD                  ; -> IndexOutOfBoundsException
    POP
end3:
    JMP next3
catch3_null:
    POP
    PUSH_STR "3) не тот обработчик (null)"
    PRINT
    JMP next3
catch3_index:
    STORE_LOCAL e
    PUSH_STR "3) обработчик IndexOutOfBounds: "
    WRITE
    LOAD_LOCAL e
    GET_FIELD Exception.message
    PRINT
    JMP next3
catch3_any:
    POP
    PUSH_STR "3) не тот обработчик (ANY)"
    PRINT
next3:

    ; ---- 4. повторное возбуждение (rethrow) и NullPointerException
    .catch try4 end4 catch4 NullPointerException
try4:
    CALL rethrower
    POP
end4:
    JMP next4
catch4:
    STORE_LOCAL e
    PUSH_STR "4) main поймал после rethrow: "
    WRITE
    LOAD_LOCAL e
    GET_FIELD Exception.message
    PRINT
next4:

    ; ---- 5. функция-обёртка с обработчиком внутри: safe_div
    PUSH_STR "5) safe_div(7, 2) = "
    WRITE
    PUSH_INT 7
    PUSH_INT 2
    CALL safe_div
    PRINT
    PUSH_STR "   safe_div(7, 0) = "
    WRITE
    PUSH_INT 7
    PUSH_INT 0
    CALL safe_div
    PRINT

    ; ---- 6. бесконечная рекурсия -> StackOverflowError, программа продолжает работу
    .catch try6 end6 catch6 StackOverflowError
try6:
    PUSH_INT 0
    CALL forever
    POP
end6:
    JMP next6
catch6:
    STORE_LOCAL e
    PUSH_STR "6) поймано StackOverflowError: "
    WRITE
    LOAD_LOCAL e
    GET_FIELD Exception.message
    PRINT
next6:

    ; ---- 7. конец ввода при READ_INT -> InputException
    .catch try7 end7 catch7 InputException
try7:
    READ_INT
    POP
end7:
    JMP next7
catch7:
    STORE_LOCAL e
    PUSH_STR "7) "
    WRITE
    LOAD_LOCAL e
    GET_FIELD Exception.message
    PRINT
next7:
    PUSH_STR "программа завершилась нормально"
    PRINT
.end

.func level1 x
    LOAD_LOCAL x
    CALL level2
    RET
.end

.func level2 x
    LOAD_LOCAL x
    CALL validate
    RET
.end

; бросает ValidationError(code = 400), если x < 0
.func validate x
    .locals err
    LOAD_LOCAL x
    PUSH_INT 0
    CMP_LT
    JMP_IF_FALSE ok
    NEW_OBJ ValidationError
    STORE_LOCAL err
    LOAD_LOCAL err
    PUSH_STR "отрицательное значение"
    SET_FIELD ValidationError.message
    LOAD_LOCAL err
    PUSH_INT 400
    SET_FIELD ValidationError.code
    LOAD_LOCAL err
    THROW
ok:
    LOAD_LOCAL x
    RET
.end

; ловит любое исключение, печатает и бросает его дальше
.func rethrower
    .locals e
    .catch try end handler ANY
try:
    PUSH_NULL
    GET_FIELD ValidationError.code      ; -> NullPointerException
    POP
end:
    RET
handler:
    STORE_LOCAL e
    PUSH_STR "4) rethrower: перехватил, бросаю дальше"
    PRINT
    LOAD_LOCAL e
    THROW
.end

; a / b или -1 при делении на ноль
.func safe_div a b
    .catch try end on_error ArithmeticException
try:
    LOAD_LOCAL a
    LOAD_LOCAL b
    DIV
end:
    RET
on_error:
    POP
    PUSH_INT -1
    RET
.end

.func forever n
    LOAD_LOCAL n
    PUSH_INT 1
    ADD
    CALL forever
    RET
.end
