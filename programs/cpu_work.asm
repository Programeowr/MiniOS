MOV r4, 500
MOV r5, 0
work:
    ADD r5, r4
    SUB r4, 1
    CMP r4, 0
    JZ done
    JMP work
done:
    MOV r0, 27
    MOV r1, r5
    SYSCALL
    HALT
