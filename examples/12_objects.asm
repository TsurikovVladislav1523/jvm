; Пример 12. Объектная модель: классы, наследование полей, виртуальные методы,
; переопределение, вызов метода родителя, INSTANCEOF.
;
;           Shape {name}
;          /            \
;   Circle {r}      Rect {w, h}
;                       |
;                    Square

.class Shape
    .field name
.end

.class Circle extends Shape
    .field r
.end

.class Rect extends Shape
    .field w h                  ; у Rect три поля: name (унаследовано), w, h
.end

.class Square extends Rect      ; классы можно объявлять в любом порядке
.end

; ---------------------------------------------------------------- методы
; .method Класс имя [параметры] — первым неявным параметром идёт this

.method Shape area              ; «абстрактная» площадь
    PUSH_INT 0
    RET
.end

.method Shape describe          ; печатает «имя: площадь = S»
    LOAD_LOCAL this
    GET_FIELD Shape.name
    WRITE
    PUSH_STR ": площадь = "
    WRITE
    LOAD_LOCAL this
    INVOKE_VIRTUAL Shape.area   ; виртуальный вызов: выбирается по классу объекта
    PRINT
    RET
.end

.method Circle area             ; 3 * r * r (целочисленное «пи»)
    PUSH_INT 3
    LOAD_LOCAL this
    GET_FIELD Circle.r
    MUL
    LOAD_LOCAL this
    GET_FIELD Circle.r
    MUL
    RET
.end

.method Rect area
    LOAD_LOCAL this
    GET_FIELD Rect.w
    LOAD_LOCAL this
    GET_FIELD Rect.h
    MUL
    RET
.end

.method Square describe         ; переопределение + вызов реализации родителя
    PUSH_STR "[квадрат] "
    WRITE
    LOAD_LOCAL this
    CALL Shape.describe         ; невиртуальный вызов метода родителя (как super)
    RET
.end

; ---------------------------------------------------------------- «конструкторы»
.func new_circle name r
    .locals obj
    NEW_OBJ Circle
    STORE_LOCAL obj
    LOAD_LOCAL obj
    LOAD_LOCAL name
    SET_FIELD Circle.name       ; унаследованное поле доступно через наследника
    LOAD_LOCAL obj
    LOAD_LOCAL r
    SET_FIELD Circle.r
    LOAD_LOCAL obj
    RET
.end

.func make_rect obj name w h    ; заполняет name, w, h у Rect или Square
    LOAD_LOCAL obj
    LOAD_LOCAL name
    SET_FIELD Rect.name
    LOAD_LOCAL obj
    LOAD_LOCAL w
    SET_FIELD Rect.w
    LOAD_LOCAL obj
    LOAD_LOCAL h
    SET_FIELD Rect.h
    LOAD_LOCAL obj
    RET
.end

; ---------------------------------------------------------------- main
.func main
    .locals shapes i total s
    PUSH_INT 4
    NEW_ARRAY
    STORE_LOCAL shapes

    LOAD_LOCAL shapes
    PUSH_INT 0
    PUSH_STR "круг"
    PUSH_INT 2
    CALL new_circle
    ARRAY_STORE

    LOAD_LOCAL shapes
    PUSH_INT 1
    NEW_OBJ Rect
    PUSH_STR "прямоугольник"
    PUSH_INT 3
    PUSH_INT 5
    CALL make_rect
    ARRAY_STORE

    LOAD_LOCAL shapes
    PUSH_INT 2
    NEW_OBJ Square
    PUSH_STR "квадрат"
    PUSH_INT 4
    PUSH_INT 4
    CALL make_rect              ; Square — наследник Rect, make_rect подходит
    ARRAY_STORE

    LOAD_LOCAL shapes
    PUSH_INT 3
    NEW_OBJ Shape
    DUP
    PUSH_STR "фигура"
    SET_FIELD Shape.name
    ARRAY_STORE

    ; полиморфный обход: для каждого элемента вызывается свой describe/area
    PUSH_INT 0
    STORE_LOCAL total
    PUSH_INT 0
    STORE_LOCAL i
loop:
    LOAD_LOCAL i
    LOAD_LOCAL shapes
    ARRAY_LEN
    CMP_LT
    JMP_IF_FALSE after
    LOAD_LOCAL shapes
    LOAD_LOCAL i
    ARRAY_LOAD
    STORE_LOCAL s
    LOAD_LOCAL s
    INVOKE_VIRTUAL Shape.describe
    POP
    LOAD_LOCAL total
    LOAD_LOCAL s
    INVOKE_VIRTUAL Shape.area
    ADD
    STORE_LOCAL total
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP loop
after:
    PUSH_STR "суммарная площадь = "
    WRITE
    LOAD_LOCAL total
    PRINT

    ; INSTANCEOF учитывает наследование
    LOAD_LOCAL shapes
    PUSH_INT 2
    ARRAY_LOAD
    STORE_LOCAL s
    PUSH_STR "квадрат instanceof Rect = "
    WRITE
    LOAD_LOCAL s
    INSTANCEOF Rect
    PRINT
    PUSH_STR "квадрат instanceof Circle = "
    WRITE
    LOAD_LOCAL s
    INSTANCEOF Circle
    PRINT
    PUSH_STR "null instanceof Shape = "
    WRITE
    PUSH_NULL
    INSTANCEOF Shape
    PRINT

    ; PRINT объекта показывает класс и все поля (включая унаследованные)
    LOAD_LOCAL s
    PRINT
    LOAD_LOCAL shapes
    PRINT
.end
