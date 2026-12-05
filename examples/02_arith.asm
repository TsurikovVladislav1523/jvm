; Пример 2. Арифметика, константы, переменные.
; Вычисляет выражение ((a + b) * c - d) / e % 7 и несколько других операций.

.const A  17
.const B  25
.const C  3
.const D  0x10        ; шестнадцатеричная константа = 16
.const E  -4

.func main
    .locals a b r
    PUSH_INT A
    STORE_LOCAL a
    PUSH_INT B
    STORE_LOCAL b

    ; r = ((a + b) * C - D) / E
    LOAD_LOCAL a
    LOAD_LOCAL b
    ADD                 ; 42
    PUSH_INT C
    MUL                 ; 126
    PUSH_INT D
    SUB                 ; 110
    PUSH_INT E
    DIV                 ; -27 (деление с округлением к нулю)
    STORE_LOCAL r
    PUSH_STR "r = "
    WRITE
    LOAD_LOCAL r
    PRINT

    PUSH_STR "r mod 7 = "
    WRITE
    LOAD_LOCAL r
    PUSH_INT 7
    MOD                 ; -6 (знак как у делимого)
    PRINT

    PUSH_STR "-r = "
    WRITE
    LOAD_LOCAL r
    NEG
    PRINT

    PUSH_STR "0b1100 & 0b1010 = "
    WRITE
    PUSH_INT 0b1100
    PUSH_INT 0b1010
    AND
    PRINT

    PUSH_STR "12 | 10 = "
    WRITE
    PUSH_INT 12
    PUSH_INT 10
    OR
    PRINT

    PUSH_STR "12 ^ 10 = "
    WRITE
    PUSH_INT 12
    PUSH_INT 10
    XOR
    PRINT

    PUSH_STR "код символа 'A' = "
    WRITE
    PUSH_INT 'A'
    PRINT

    PUSH_STR "переполнение: max + 1 = "
    WRITE
    PUSH_INT 9223372036854775807
    PUSH_INT 1
    ADD                 ; арифметика по модулю 2^64
    PRINT

    ; DUP и SWAP: (a - b) через SWAP
    LOAD_LOCAL a
    LOAD_LOCAL b
    SWAP
    SUB                 ; b - a = 8
    DUP
    MUL                 ; 64
    PUSH_STR "(b - a)^2 = "
    WRITE
    PRINT
    HALT
.end
