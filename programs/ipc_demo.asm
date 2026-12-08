; The queue message confirms the child updated shared memory.
.string child_name "ipc_child"
.zero buffer 32
MOV r0, 33
MOV r1, 7
MOV r2, 0
MOV r3, 1
SYSCALL
MOV r5, r0
MOV r4, 7
STORE r4, r5
MOV r0, 29
MOV r1, 8
MOV r2, 1
SYSCALL
MOV r0, 28
MOV r1, 9
MOV r2, 7
SYSCALL
MOV r6, r0
MOV r0, 2
MOV r1, child_name
MOV r2, 9
MOV r3, 0
MOV r4, 0
SYSCALL
MOV r7, r0
MOV r0, 31
MOV r1, 8
MOV r2, buffer
MOV r3, 1
SYSCALL
MOV r0, 10
MOV r1, r6
MOV r3, 32
SYSCALL
MOV r3, r0
MOV r0, 11
MOV r1, 1
SYSCALL
LOAD r1, r5
MOV r0, 27
SYSCALL
MOV r0, 3
MOV r1, r7
SYSCALL
HALT
