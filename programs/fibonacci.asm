MOV r4, 0
MOV r5, 1
MOV r7, 8
next:
    MOV r1, r4
    MOV r0, 27
    SYSCALL
    MOV r6, r4
    ADD r6, r5
    MOV r4, r5
    MOV r5, r6
    SUB r7, 1
    CMP r7, 0
    JZ done
    JMP next
done:
    HALT
