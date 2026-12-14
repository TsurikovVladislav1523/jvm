; Деление на ноль без обработчика -> необработанное ArithmeticException.
.func main
    PUSH_INT 1
    PUSH_INT 0
    DIV
    PRINT
.end
