; Фатальная ошибка: все объекты остаются достижимыми (список растёт),
; поэтому сборка мусора не помогает и куча заканчивается.
; Запуск с маленькой кучей: --heap=4K (см. .args).
.func main
    .locals list
loop:
    PUSH_INT 2
    NEW_ARRAY
    DUP
    PUSH_INT 1
    LOAD_LOCAL list
    ARRAY_STORE             ; node[1] = list
    STORE_LOCAL list        ; list = node
    JMP loop
.end
