; Фатальная ошибка: GET_FIELD Point.x у объекта другого класса.
; ВМ проверяет, что объект — экземпляр нужного класса (или наследника).
.class Point
    .field x y
.end
.class Color
    .field rgb
.end

.func main
    NEW_OBJ Color
    GET_FIELD Point.x
    PRINT
.end
