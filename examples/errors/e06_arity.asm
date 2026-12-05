; Фатальная ошибка: функции нужно 2 аргумента, а на стеке только один.
.func main
    PUSH_INT 1
    CALL add2
    PRINT
.end

.func add2 a b
    LOAD_LOCAL a
    LOAD_LOCAL b
    ADD
    RET
.end
