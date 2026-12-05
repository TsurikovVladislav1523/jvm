; Ошибки объектной модели, которые находит ассемблер.
.class A extends B              ; цикл наследования A -> B -> A
.end
.class B extends A
.end
.class Base
    .field x
.end
.class Derived extends Base
    .field x                    ; поле с таким именем уже есть у родителя
.end
.class Orphan extends Missing   ; неизвестный родитель
.end

.method Base f a
    RET
.end
.method Derived f               ; переопределение с другим числом параметров
    RET
.end

.func main
    NEW_OBJ Base
    GET_FIELD Base.y            ; нет такого поля
    INVOKE_VIRTUAL Base.g       ; нет такого метода
    NEW_OBJ Nobody              ; нет такого класса
.end
