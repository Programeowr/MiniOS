.string path "/guest"
.string message "inside\n"
.zero buffer 8
MOV r0, 13
MOV r1, path
MOV r2, 6
SYSCALL
MOV r0, 9
SYSCALL
MOV r6, r0
MOV r0, 11
MOV r1, r6
MOV r2, message
MOV r3, 7
SYSCALL
MOV r5, r0
MOV r0, 15
MOV r2, 0
MOV r3, 0
SYSCALL
MOV r0, 10
MOV r2, buffer
MOV r3, 7
SYSCALL
MOV r4, r0
MOV r0, 11
MOV r1, 1
SYSCALL
MOV r0, 12
MOV r1, r6
SYSCALL
HALT
