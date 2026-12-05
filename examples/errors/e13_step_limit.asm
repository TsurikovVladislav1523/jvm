; Лимит шагов исполнения (--max-steps, см. .args): бесконечный цикл
; гарантированно прерывается, ВМ не зависает.
.func main
    .locals i
    PUSH_INT 0
    STORE_LOCAL i
loop:
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP loop
.end
