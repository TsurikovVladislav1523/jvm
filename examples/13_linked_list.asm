; Пример 13. Связный список на объектах + сборка мусора с перемещением.
; Класс LinkedList с методами push/sum/reverse/to_array. Программа много раз
; строит и выбрасывает списки по 200 узлов в куче 32 КиБ (см. .args), при этом
; один «долгоживущий» список переживает все сборки, а его узлы перемещаются
; уплотняющим сборщиком. Порядок и сумма проверяются в конце.

.class Node
    .field value next
.end

.class LinkedList
    .field head size
.end

.method LinkedList push x       ; добавить в начало
    .locals node
    NEW_OBJ Node
    STORE_LOCAL node
    LOAD_LOCAL node
    LOAD_LOCAL x
    SET_FIELD Node.value
    LOAD_LOCAL node
    LOAD_LOCAL this
    GET_FIELD LinkedList.head
    SET_FIELD Node.next
    LOAD_LOCAL this
    LOAD_LOCAL node
    SET_FIELD LinkedList.head
    LOAD_LOCAL this
    LOAD_LOCAL this
    GET_FIELD LinkedList.size
    PUSH_INT 1
    ADD
    SET_FIELD LinkedList.size
    RET
.end

.method LinkedList sum
    .locals node acc
    PUSH_INT 0
    STORE_LOCAL acc
    LOAD_LOCAL this
    GET_FIELD LinkedList.head
    STORE_LOCAL node
walk:
    LOAD_LOCAL node
    PUSH_NULL
    CMP_EQ
    JMP_IF_TRUE done
    LOAD_LOCAL acc
    LOAD_LOCAL node
    GET_FIELD Node.value
    ADD
    STORE_LOCAL acc
    LOAD_LOCAL node
    GET_FIELD Node.next
    STORE_LOCAL node
    JMP walk
done:
    LOAD_LOCAL acc
    RET
.end

.method LinkedList reverse      ; разворот на месте (перестановка ссылок)
    .locals prev cur next
    PUSH_NULL
    STORE_LOCAL prev
    LOAD_LOCAL this
    GET_FIELD LinkedList.head
    STORE_LOCAL cur
loop:
    LOAD_LOCAL cur
    PUSH_NULL
    CMP_EQ
    JMP_IF_TRUE done
    LOAD_LOCAL cur
    GET_FIELD Node.next
    STORE_LOCAL next
    LOAD_LOCAL cur
    LOAD_LOCAL prev
    SET_FIELD Node.next
    LOAD_LOCAL cur
    STORE_LOCAL prev
    LOAD_LOCAL next
    STORE_LOCAL cur
    JMP loop
done:
    LOAD_LOCAL this
    LOAD_LOCAL prev
    SET_FIELD LinkedList.head
    RET
.end

.method LinkedList to_array     ; первые элементы списка в массив (не больше 10)
    .locals n arr i node
    LOAD_LOCAL this
    GET_FIELD LinkedList.size
    STORE_LOCAL n
    LOAD_LOCAL n
    PUSH_INT 10
    CMP_GT
    JMP_IF_FALSE sized
    PUSH_INT 10
    STORE_LOCAL n
sized:
    LOAD_LOCAL n
    NEW_ARRAY
    STORE_LOCAL arr
    LOAD_LOCAL this
    GET_FIELD LinkedList.head
    STORE_LOCAL node
    PUSH_INT 0
    STORE_LOCAL i
fill:
    LOAD_LOCAL i
    LOAD_LOCAL n
    CMP_LT
    JMP_IF_FALSE done
    LOAD_LOCAL arr
    LOAD_LOCAL i
    LOAD_LOCAL node
    GET_FIELD Node.value
    ARRAY_STORE
    LOAD_LOCAL node
    GET_FIELD Node.next
    STORE_LOCAL node
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP fill
done:
    LOAD_LOCAL arr
    RET
.end

; построить список 1..n (push в начало, поэтому потом reverse)
.func build n
    .locals list i
    NEW_OBJ LinkedList
    DUP
    PUSH_INT 0
    SET_FIELD LinkedList.size
    STORE_LOCAL list
    PUSH_INT 1
    STORE_LOCAL i
loop:
    LOAD_LOCAL i
    LOAD_LOCAL n
    CMP_LE
    JMP_IF_FALSE done
    LOAD_LOCAL list
    LOAD_LOCAL i
    INVOKE_VIRTUAL LinkedList.push
    POP
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP loop
done:
    LOAD_LOCAL list
    INVOKE_VIRTUAL LinkedList.reverse
    POP
    LOAD_LOCAL list
    RET
.end

.func main
    .locals keep round tmp checksum
    PUSH_INT 100
    CALL build
    STORE_LOCAL keep            ; долгоживущий список 1..100

    PUSH_INT 0
    STORE_LOCAL checksum
    PUSH_INT 0
    STORE_LOCAL round
again:                          ; 50 раундов: временный список из 200 узлов
    LOAD_LOCAL round
    PUSH_INT 50
    CMP_LT
    JMP_IF_FALSE report
    PUSH_INT 200
    CALL build
    STORE_LOCAL tmp
    LOAD_LOCAL checksum
    LOAD_LOCAL tmp
    INVOKE_VIRTUAL LinkedList.sum
    ADD
    STORE_LOCAL checksum
    LOAD_LOCAL round
    PUSH_INT 1
    ADD
    STORE_LOCAL round
    JMP again
report:
    PUSH_STR "сумма по временным спискам: "
    WRITE
    LOAD_LOCAL checksum
    PRINT
    PUSH_STR "долгоживущий список: размер "
    WRITE
    LOAD_LOCAL keep
    GET_FIELD LinkedList.size
    WRITE
    PUSH_STR ", сумма "
    WRITE
    LOAD_LOCAL keep
    INVOKE_VIRTUAL LinkedList.sum
    PRINT
    PUSH_STR "первые элементы: "
    WRITE
    LOAD_LOCAL keep
    INVOKE_VIRTUAL LinkedList.to_array
    PRINT
    LOAD_LOCAL keep
    INVOKE_VIRTUAL LinkedList.reverse
    POP
    PUSH_STR "после reverse: "
    WRITE
    LOAD_LOCAL keep
    INVOKE_VIRTUAL LinkedList.to_array
    PRINT
.end
