; Необработанное исключение: сообщение, класс и стек вызовов в точке THROW,
; код завершения 3.
.class NotFound extends Exception
.end

.func main
    PUSH_STR "ищем..."
    PRINT
    CALL find
    PRINT
.end

.func find
    CALL lookup
    RET
.end

.func lookup
    NEW_OBJ NotFound
    DUP
    PUSH_STR "ключ не найден"
    SET_FIELD NotFound.message
    THROW
.end
