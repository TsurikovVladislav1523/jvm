; Пример 9. Массивы в куче: чтение, сортировка пузырьком, двумерный массив.
; Массив создаётся динамически (NEW_ARRAY берёт размер со стека).
; Вход: N и N чисел.

.func main
    .locals n arr i matrix
    READ_INT
    STORE_LOCAL n
    LOAD_LOCAL n
    NEW_ARRAY               ; массив длины n, заполнен null
    STORE_LOCAL arr

    PUSH_INT 0
    STORE_LOCAL i
read:
    LOAD_LOCAL i
    LOAD_LOCAL n
    CMP_LT
    JMP_IF_FALSE sort
    LOAD_LOCAL arr          ; arr[i] = READ_INT
    LOAD_LOCAL i
    READ_INT
    ARRAY_STORE
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP read
sort:
    PUSH_STR "исходный: "
    WRITE
    LOAD_LOCAL arr
    PRINT
    LOAD_LOCAL arr
    CALL bubble_sort        ; сортирует массив на месте (передаётся ссылка)
    POP
    PUSH_STR "отсортированный: "
    WRITE
    LOAD_LOCAL arr
    PRINT
    PUSH_STR "длина: "
    WRITE
    LOAD_LOCAL arr
    ARRAY_LEN
    PRINT

    ; двумерный массив 3x4 — массив ссылок на массивы; m[r][c] = r * c
    PUSH_INT 3
    PUSH_INT 4
    CALL make_matrix
    STORE_LOCAL matrix
    PUSH_STR "m[2][3] = "
    WRITE
    LOAD_LOCAL matrix
    PUSH_INT 2
    ARRAY_LOAD              ; строка m[2]
    PUSH_INT 3
    ARRAY_LOAD              ; элемент m[2][3]
    PRINT
    PUSH_STR "строки матрицы: "
    WRITE
    LOAD_LOCAL matrix
    PRINT
    PUSH_STR "m[1] = "
    WRITE
    LOAD_LOCAL matrix
    PUSH_INT 1
    ARRAY_LOAD
    PRINT
.end

; Сортировка пузырьком
.func bubble_sort a
    .locals n i j x y swapped
    LOAD_LOCAL a
    ARRAY_LEN
    STORE_LOCAL n
outer:
    PUSH_INT 0
    STORE_LOCAL swapped
    PUSH_INT 1
    STORE_LOCAL j
inner:
    LOAD_LOCAL j
    LOAD_LOCAL n
    CMP_LT
    JMP_IF_FALSE pass_done
    LOAD_LOCAL a
    LOAD_LOCAL j
    PUSH_INT 1
    SUB
    ARRAY_LOAD
    STORE_LOCAL x           ; x = a[j-1]
    LOAD_LOCAL a
    LOAD_LOCAL j
    ARRAY_LOAD
    STORE_LOCAL y           ; y = a[j]
    LOAD_LOCAL x
    LOAD_LOCAL y
    CMP_GT
    JMP_IF_FALSE no_swap
    LOAD_LOCAL a
    LOAD_LOCAL j
    PUSH_INT 1
    SUB
    LOAD_LOCAL y
    ARRAY_STORE             ; a[j-1] = y
    LOAD_LOCAL a
    LOAD_LOCAL j
    LOAD_LOCAL x
    ARRAY_STORE             ; a[j] = x
    PUSH_INT 1
    STORE_LOCAL swapped
no_swap:
    LOAD_LOCAL j
    PUSH_INT 1
    ADD
    STORE_LOCAL j
    JMP inner
pass_done:
    LOAD_LOCAL swapped
    JMP_IF_TRUE outer
    RET
.end

.func make_matrix rows cols
    .locals m r c row
    LOAD_LOCAL rows
    NEW_ARRAY
    STORE_LOCAL m
    PUSH_INT 0
    STORE_LOCAL r
next_row:
    LOAD_LOCAL r
    LOAD_LOCAL rows
    CMP_LT
    JMP_IF_FALSE done
    LOAD_LOCAL cols
    NEW_ARRAY
    STORE_LOCAL row
    PUSH_INT 0
    STORE_LOCAL c
next_col:
    LOAD_LOCAL c
    LOAD_LOCAL cols
    CMP_LT
    JMP_IF_FALSE row_done
    LOAD_LOCAL row
    LOAD_LOCAL c
    LOAD_LOCAL r
    LOAD_LOCAL c
    MUL
    ARRAY_STORE
    LOAD_LOCAL c
    PUSH_INT 1
    ADD
    STORE_LOCAL c
    JMP next_col
row_done:
    LOAD_LOCAL m
    LOAD_LOCAL r
    LOAD_LOCAL row
    ARRAY_STORE
    LOAD_LOCAL r
    PUSH_INT 1
    ADD
    STORE_LOCAL r
    JMP next_row
done:
    LOAD_LOCAL m
    RET
.end
