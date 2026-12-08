.string greeting "Hello from MiniOS!\n"
MOV r0, 11
MOV r1, 1
MOV r2, greeting
MOV r3, 19
SYSCALL
HALT
