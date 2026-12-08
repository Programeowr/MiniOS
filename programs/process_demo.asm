.string child_name "child"
MOV r0, 2
MOV r1, child_name
MOV r2, 5
SYSCALL
MOV r1, r0
MOV r0, 3
SYSCALL
MOV r1, r0
MOV r0, 27
SYSCALL
HALT
