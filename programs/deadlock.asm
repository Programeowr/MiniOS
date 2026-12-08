; Each worker holds one mutex before requesting the other.
MOV r0, 20
MOV r1, 1
MOV r2, 0
MOV r3, 1
SYSCALL
MOV r0, 7
MOV r1, first
SYSCALL
MOV r4, r0
MOV r0, 7
MOV r1, second
SYSCALL
MOV r0, 8
MOV r1, r4
SYSCALL
HALT
first:
    MOV r0, 16
    MOV r1, 1
    SYSCALL
    MOV r0, 18
    SYSCALL
    MOV r0, 16
    MOV r1, 2
    SYSCALL
    HALT
second:
    MOV r0, 16
    MOV r1, 2
    SYSCALL
    MOV r0, 19
    MOV r1, 1
    SYSCALL
    MOV r0, 16
    SYSCALL
    HALT
