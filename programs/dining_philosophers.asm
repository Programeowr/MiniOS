; All philosophers acquire their forks in ascending order.
.word meals 0
MOV r0, 7
MOV r1, eat
MOV r2, 1
SYSCALL
MOV r4, r0
MOV r0, 7
MOV r2, 2
SYSCALL
MOV r5, r0
MOV r0, 7
MOV r2, 3
SYSCALL
MOV r6, r0
MOV r0, 8
MOV r1, r4
SYSCALL
MOV r0, 8
MOV r1, r5
SYSCALL
MOV r0, 8
MOV r1, r6
SYSCALL
LOAD r7, meals
MOV r0, 27
MOV r1, r7
SYSCALL
HALT
eat:
    MOV r5, r1
    MOV r6, r1
    CMP r1, 3
    JZ wrap
    ADD r6, 1
    JMP take
wrap:
    MOV r5, 1
take:
    MOV r0, 16
    MOV r1, r5
    SYSCALL
    MOV r0, 4
    SYSCALL
    MOV r0, 16
    MOV r1, r6
    SYSCALL
    LOAD r7, meals
    ADD r7, 1
    STORE r7, meals
    MOV r0, 17
    SYSCALL
    MOV r0, 17
    MOV r1, r5
    SYSCALL
    HALT
