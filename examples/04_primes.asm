; Пример 4. Вложенные циклы и ветвления: простые числа до N (перебор делителей).
;   for n in 2..N:
;     d = 2; prime = 1
;     while d * d <= n:
;       if n % d == 0: prime = 0; break
;       d += 1
;     if prime: print n

.const N 50

.func main
    .locals n d count
    PUSH_INT 0
    STORE_LOCAL count
    PUSH_INT 2
    STORE_LOCAL n
outer:
    LOAD_LOCAL n
    PUSH_INT N
    CMP_GT
    JMP_IF_TRUE finish
    PUSH_INT 2
    STORE_LOCAL d
inner:
    LOAD_LOCAL d
    LOAD_LOCAL d
    MUL
    LOAD_LOCAL n
    CMP_GT              ; d*d > n  -> число простое
    JMP_IF_TRUE is_prime
    LOAD_LOCAL n
    LOAD_LOCAL d
    MOD
    PUSH_INT 0
    CMP_EQ
    JMP_IF_TRUE next    ; нашли делитель -> составное
    LOAD_LOCAL d
    PUSH_INT 1
    ADD
    STORE_LOCAL d
    JMP inner
is_prime:
    LOAD_LOCAL n
    WRITE
    PUSH_STR " "
    WRITE
    LOAD_LOCAL count
    PUSH_INT 1
    ADD
    STORE_LOCAL count
next:
    LOAD_LOCAL n
    PUSH_INT 1
    ADD
    STORE_LOCAL n
    JMP outer
finish:
    PUSH_STR ""
    PRINT
    PUSH_STR "Всего простых: "
    WRITE
    LOAD_LOCAL count
    PRINT
    HALT
.end
