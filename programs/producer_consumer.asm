; A one-item buffer. Semaphore 1 counts empty slots and semaphore 2 counts full slots.
.word item 0
.word total 0
MOV r0, 20
MOV r1, 1
MOV r2, 1
MOV r3, 1
SYSCALL
MOV r0, 20
MOV r1, 2
MOV r2, 0
SYSCALL
MOV r0, 7
MOV r1, consume
SYSCALL
MOV r7, r0
MOV r4, 1
produce:
    MOV r0, 18
    MOV r1, 1
    SYSCALL
    STORE r4, item
    MOV r0, 19
    MOV r1, 2
    SYSCALL
    ADD r4, 1
    CMP r4, 4
    JZ done
    JMP produce
done:
    MOV r0, 8
    MOV r1, r7
    SYSCALL
    LOAD r6, total
    MOV r0, 27
    MOV r1, r6
    SYSCALL
    HALT
consume:
    MOV r5, 3
consume_next:
    MOV r0, 18
    MOV r1, 2
    SYSCALL
    LOAD r4, item
    ADD r6, r4
    MOV r0, 19
    MOV r1, 1
    SYSCALL
    SUB r5, 1
    CMP r5, 0
    JZ consumed
    JMP consume_next
consumed:
    STORE r6, total
    HALT
