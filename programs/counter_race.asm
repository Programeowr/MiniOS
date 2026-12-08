; Force a reproducible lost update with Round Robin and quantum 1.
.word counter 0
MOV r0, 7
MOV r1, worker
SYSCALL
MOV r6, r0
MOV r0, 7
MOV r1, worker
SYSCALL
MOV r7, r0
MOV r0, 8
MOV r1, r6
SYSCALL
MOV r0, 8
MOV r1, r7
SYSCALL
LOAD r6, counter
MOV r0, 27
MOV r1, r6
SYSCALL
HALT
worker:
    LOAD r4, counter
    MOV r0, 4
    SYSCALL
    MOV r0, 4
    SYSCALL
    ADD r4, 1
    STORE r4, counter
    HALT
