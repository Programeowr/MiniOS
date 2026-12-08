.string ack "!"
.string message "via pipe\n"
MOV r0, 33
MOV r1, 7
MOV r2, 1
MOV r3, 0
SYSCALL
MOV r5, r0
LOAD r4, r5
ADD r4, 35
STORE r4, r5
MOV r0, 29
MOV r1, 8
MOV r2, 0
SYSCALL
MOV r0, 30
MOV r2, ack
MOV r3, 1
SYSCALL
MOV r0, 28
MOV r1, 9
MOV r2, 2
SYSCALL
MOV r1, r0
MOV r0, 11
MOV r2, message
MOV r3, 9
SYSCALL
HALT
