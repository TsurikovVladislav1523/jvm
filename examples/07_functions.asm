; Пример 7. Функции и стек вызовов.
;  - параметры передаются через стек: CALL снимает их и кладёт в локальные
;    переменные нового кадра (первый аргумент — переменная 0);
;  - RET возвращает значение с вершины стека кадра (или null, если стек пуст);
;  - функцию можно вызывать до её определения (ассемблер двухпроходный).

.func main
    PUSH_STR "fact(10) = "
    WRITE
    PUSH_INT 10
    CALL fact               ; вызов функции, определённой ниже
    PRINT

    PUSH_STR "fib(20) = "
    WRITE
    PUSH_INT 20
    CALL fib
    PRINT

    PUSH_STR "gcd(1071, 462) = "
    WRITE
    PUSH_INT 1071
    PUSH_INT 462
    CALL gcd                ; два аргумента: a = 1071, b = 462
    PRINT

    PUSH_STR "pow(3, 13) = "
    WRITE
    PUSH_INT 3
    PUSH_INT 13
    CALL pow
    PRINT

    PUSH_STR "is_even(17) = "
    WRITE
    PUSH_INT 17
    CALL is_even            ; взаимная рекурсия is_even <-> is_odd
    PRINT

    PUSH_INT 3
    CALL print_stars        ; функция без результата возвращает null
    POP                     ; результат не нужен
    HALT
.end

; Рекурсивный факториал: fact(n) = n <= 1 ? 1 : n * fact(n - 1)
.func fact n
    LOAD_LOCAL n
    PUSH_INT 1
    CMP_LE
    JMP_IF_FALSE recurse
    PUSH_INT 1
    RET
recurse:
    LOAD_LOCAL n
    LOAD_LOCAL n
    PUSH_INT 1
    SUB
    CALL fact
    MUL
    RET
.end

; Числа Фибоначчи (двойная рекурсия — много кадров)
.func fib n
    LOAD_LOCAL n
    PUSH_INT 2
    CMP_LT
    JMP_IF_FALSE rec
    LOAD_LOCAL n
    RET
rec:
    LOAD_LOCAL n
    PUSH_INT 1
    SUB
    CALL fib
    LOAD_LOCAL n
    PUSH_INT 2
    SUB
    CALL fib
    ADD
    RET
.end

; НОД алгоритмом Евклида (итеративно), с дополнительной локальной переменной
.func gcd a b
    .locals t
loop:
    LOAD_LOCAL b
    PUSH_INT 0
    CMP_EQ
    JMP_IF_TRUE done
    LOAD_LOCAL b
    STORE_LOCAL t
    LOAD_LOCAL a
    LOAD_LOCAL b
    MOD
    STORE_LOCAL b
    LOAD_LOCAL t
    STORE_LOCAL a
    JMP loop
done:
    LOAD_LOCAL a
    RET
.end

; Быстрое возведение в степень: pow(x, n) = (n == 0) ? 1 : (n чётно ? pow(x*x, n/2) : x * pow(x, n-1))
.func pow x n
    LOAD_LOCAL n
    PUSH_INT 0
    CMP_EQ
    JMP_IF_FALSE nonzero
    PUSH_INT 1
    RET
nonzero:
    LOAD_LOCAL n
    PUSH_INT 2
    MOD
    JMP_IF_TRUE odd
    LOAD_LOCAL x
    LOAD_LOCAL x
    MUL
    LOAD_LOCAL n
    PUSH_INT 2
    DIV
    CALL pow
    RET
odd:
    LOAD_LOCAL x
    LOAD_LOCAL x
    LOAD_LOCAL n
    PUSH_INT 1
    SUB
    CALL pow
    MUL
    RET
.end

.func is_even n
    LOAD_LOCAL n
    PUSH_INT 0
    CMP_EQ
    JMP_IF_FALSE no
    PUSH_INT 1
    RET
no:
    LOAD_LOCAL n
    PUSH_INT 1
    SUB
    CALL is_odd
    RET
.end

.func is_odd n
    LOAD_LOCAL n
    PUSH_INT 0
    CMP_EQ
    JMP_IF_FALSE no
    PUSH_INT 0
    RET
no:
    LOAD_LOCAL n
    PUSH_INT 1
    SUB
    CALL is_even
    RET
.end

; Печатает n звёздочек; ничего не кладёт на стек, поэтому RET вернёт null
.func print_stars n
loop:
    LOAD_LOCAL n
    PUSH_INT 0
    CMP_GT
    JMP_IF_FALSE end
    PUSH_STR "*"
    WRITE
    LOAD_LOCAL n
    PUSH_INT 1
    SUB
    STORE_LOCAL n
    JMP loop
end:
    PUSH_STR ""
    PRINT
    RET
.end
