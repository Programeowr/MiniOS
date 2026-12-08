.string path "/io_work"
.string payload "data"
.zero buffer 4
MOV r0, 13
MOV r1, path
MOV r2, 8
SYSCALL
MOV r0, 9
SYSCALL
MOV r6, r0
MOV r5, 8
work:
    MOV r0, 15
    MOV r1, r6
    MOV r2, 0
    MOV r3, 0
    SYSCALL
    MOV r0, 11
    MOV r2, payload
    MOV r3, 4
    SYSCALL
    MOV r0, 15
    MOV r2, 0
    MOV r3, 0
    SYSCALL
    MOV r0, 10
    MOV r2, buffer
    MOV r3, 4
    SYSCALL
    ADD r7, r0
    SUB r5, 1
    CMP r5, 0
    JZ done
    JMP work
done:
    MOV r0, 12
    SYSCALL
    MOV r0, 27
    MOV r1, r7
    SYSCALL
    HALT
