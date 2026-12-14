; Пример 8. Глубокая рекурсия и функция Аккермана.
; Стек вызовов ВМ явный (вектор кадров), поэтому глубина рекурсии программы
; не зависит от стека процесса C++ и ограничена только --max-depth.

.func main
    PUSH_STR "sum_to(5000) = "
    WRITE
    PUSH_INT 5000
    CALL sum_to             ; 5000 вложенных вызовов
    PRINT

    PUSH_STR "ackermann(2, 3) = "
    WRITE
    PUSH_INT 2
    PUSH_INT 3
    CALL ack
    PRINT

    PUSH_STR "hanoi(10) ходов = "
    WRITE
    PUSH_INT 10
    CALL hanoi
    PRINT
.end

; sum_to(n) = n == 0 ? 0 : n + sum_to(n - 1)
.func sum_to n
    LOAD_LOCAL n
    JMP_IF_TRUE rec
    PUSH_INT 0
    RET
rec:
    LOAD_LOCAL n
    LOAD_LOCAL n
    PUSH_INT 1
    SUB
    CALL sum_to
    ADD
    RET
.end

; A(m, n): m == 0 -> n + 1; n == 0 -> A(m-1, 1); иначе A(m-1, A(m, n-1))
.func ack m n
    LOAD_LOCAL m
    JMP_IF_TRUE m_pos
    LOAD_LOCAL n
    PUSH_INT 1
    ADD
    RET
m_pos:
    LOAD_LOCAL n
    JMP_IF_TRUE n_pos
    LOAD_LOCAL m
    PUSH_INT 1
    SUB
    PUSH_INT 1
    CALL ack
    RET
n_pos:
    LOAD_LOCAL m
    PUSH_INT 1
    SUB
    LOAD_LOCAL m
    LOAD_LOCAL n
    PUSH_INT 1
    SUB
    CALL ack
    CALL ack
    RET
.end

; Число ходов в «Ханойской башне»: h(n) = n == 0 ? 0 : 2 * h(n-1) + 1
.func hanoi n
    LOAD_LOCAL n
    JMP_IF_TRUE rec
    PUSH_INT 0
    RET
rec:
    LOAD_LOCAL n
    PUSH_INT 1
    SUB
    CALL hanoi
    PUSH_INT 2
    MUL
    PUSH_INT 1
    ADD
    RET
.end
