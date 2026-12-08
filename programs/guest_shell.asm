.string menu "h help, p PID, t ticks, r run hello, q quit\n"
.string hello "hello"
.zero input 4
help:
    MOV r0, 11
    MOV r1, 1
    MOV r2, menu
    MOV r3, 44
    SYSCALL
read:
    MOV r0, 10
    MOV r1, 0
    MOV r2, input
    MOV r3, 1
    SYSCALL
    LOADB r4, input
    CMP r4, 10
    JZ read
    CMP r4, 113
    JZ quit
    CMP r4, 112
    JZ pid
    CMP r4, 116
    JZ ticks
    CMP r4, 114
    JZ run
    JMP help
pid:
    MOV r0, 6
    JMP print_number
ticks:
    MOV r0, 37
print_number:
    SYSCALL
    MOV r1, r0
    MOV r0, 27
    SYSCALL
    JMP read
run:
    MOV r0, 2
    MOV r1, hello
    MOV r2, 5
    MOV r3, 0
    MOV r4, 0
    SYSCALL
    MOV r1, r0
    MOV r0, 3
    SYSCALL
    JMP read
quit:
    HALT
