; Пример 16. Прикладной сценарий: проверка режима труда и отдыха водителя
; по событиям тахографа (упрощённое правило «4.5 часа»):
;   непрерывное вождение не должно превышать 270 минут; счётчик сбрасывает
;   перерыв не короче 45 минут.
; Вход: N, затем N событий «тип минуты» (1 — вождение, 0 — отдых).
; Некорректный тип события -> исключение InvalidEvent, событие пропускается.
; Запуск с лимитом шагов (см. .args): правило гарантированно не зависнет.
;   mvm run examples/16_driving_rules.asm --max-steps=100000 < examples/16_driving_rules.in

.const MAX_DRIVE 270
.const MIN_BREAK 45

.class InvalidEvent extends Exception
.end

.global drive violations

.func main
    .locals n i type minutes e
    PUSH_INT 0
    STORE_GLOBAL drive
    PUSH_INT 0
    STORE_GLOBAL violations
    READ_INT
    STORE_LOCAL n
    PUSH_INT 0
    STORE_LOCAL i
loop:
    LOAD_LOCAL i
    LOAD_LOCAL n
    CMP_LT
    JMP_IF_FALSE report
    READ_INT
    STORE_LOCAL type
    READ_INT
    STORE_LOCAL minutes
    .catch try end bad InvalidEvent
try:
    LOAD_LOCAL type
    LOAD_LOCAL minutes
    CALL on_event
    POP
end:
    JMP next
bad:
    STORE_LOCAL e
    PUSH_STR "  пропущено: "
    WRITE
    LOAD_LOCAL e
    GET_FIELD Exception.message
    PRINT
next:
    LOAD_LOCAL i
    PUSH_INT 1
    ADD
    STORE_LOCAL i
    JMP loop
report:
    PUSH_STR "нарушений: "
    WRITE
    LOAD_GLOBAL violations
    PRINT
.end

; обработка одного события тахографа
.func on_event type minutes
    LOAD_LOCAL type
    PUSH_INT 1
    CMP_EQ
    JMP_IF_TRUE driving
    LOAD_LOCAL type
    PUSH_INT 0
    CMP_EQ
    JMP_IF_TRUE rest
    NEW_OBJ InvalidEvent
    DUP
    PUSH_STR "неизвестный тип события"
    SET_FIELD InvalidEvent.message
    THROW
driving:
    LOAD_GLOBAL drive
    LOAD_LOCAL minutes
    ADD
    STORE_GLOBAL drive
    LOAD_GLOBAL drive
    PUSH_INT MAX_DRIVE
    CMP_GT
    JMP_IF_FALSE done
    PUSH_STR "нарушение: непрерывное вождение "
    WRITE
    LOAD_GLOBAL drive
    WRITE
    PUSH_STR " мин"
    PRINT
    LOAD_GLOBAL violations
    PUSH_INT 1
    ADD
    STORE_GLOBAL violations
    RET
rest:
    LOAD_LOCAL minutes
    PUSH_INT MIN_BREAK
    CMP_GE
    JMP_IF_FALSE done
    PUSH_INT 0
    STORE_GLOBAL drive          ; полноценный перерыв сбрасывает счётчик
done:
    RET
.end
