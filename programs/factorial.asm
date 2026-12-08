; Multiply using repeated addition.
MOV r4, 5
MOV r5, 1
factor:
    CMP r4, 1
    JZ result
    MOV r6, r4
    MOV r7, 0
multiply:
    ADD r7, r5
    SUB r6, 1
    CMP r6, 0
    JZ next
    JMP multiply
next:
    MOV r5, r7
    SUB r4, 1
    JMP factor
result:
    MOV r0, 27
    MOV r1, r5
    SYSCALL
    HALT
