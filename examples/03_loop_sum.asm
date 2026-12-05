; Пример 3. Цикл while: сумма чисел от 1 до N и таблица квадратов.
;   sum = 0; i = 1
;   while (i <= N) { sum += i; i += 1 }

.const N 100

.func main
    .locals i sum
    PUSH_INT 0
    STORE_LOCAL sum
    PUSH_INT 1
    STORE_LOCAL i
loop:
    LOAD_LOCAL i
    PUSH_INT N
    CMP_LE              ; i <= N ?
    JMP_IF_FALSE done
    LOAD_LOCAL sum
    LOAD_LOCAL i
    ADD
    STORE_LOCAL sum
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP loop
done:
    PUSH_STR "Сумма 1..100 = "
    WRITE
    LOAD_LOCAL sum
    PRINT

    ; цикл do-while с JMP_IF_TRUE: квадраты 1..5
    PUSH_INT 1
    STORE_LOCAL i
square:
    LOAD_LOCAL i
    WRITE
    PUSH_STR "^2 = "
    WRITE
    LOAD_LOCAL i
    LOAD_LOCAL i
    MUL
    PRINT
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    DUP
    STORE_LOCAL i
    PUSH_INT 5
    CMP_LE
    JMP_IF_TRUE square
    HALT
.end
