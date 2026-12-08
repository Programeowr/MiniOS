; Two permits allow concurrent readers. This single writer holds both permits during updates.
.word value 0
.word result_a 0
.word result_b 0
MOV r0, 20
MOV r1, 1
MOV r2, 2
MOV r3, 2
SYSCALL
MOV r0, 18
SYSCALL
MOV r0, 18
SYSCALL
MOV r0, 7
MOV r1, reader
MOV r2, result_a
SYSCALL
MOV r4, r0
MOV r0, 7
MOV r2, result_b
SYSCALL
MOV r5, r0
MOV r6, 42
STORE r6, value
MOV r0, 19
MOV r1, 1
SYSCALL
MOV r0, 19
SYSCALL
MOV r0, 8
MOV r1, r4
SYSCALL
MOV r0, 8
MOV r1, r5
SYSCALL
LOAD r6, result_a
LOAD r7, result_b
MOV r0, 27
MOV r1, r6
SYSCALL
MOV r0, 27
MOV r1, r7
SYSCALL
HALT
reader:
    MOV r5, r1
    MOV r0, 18
    MOV r1, 1
    SYSCALL
    LOAD r4, value
    STORE r4, r5
    MOV r0, 19
    SYSCALL
    HALT
