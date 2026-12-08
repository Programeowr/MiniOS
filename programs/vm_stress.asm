; Touch one word in each of 32 data pages and sum the values.
MOV r4, PAGE_SIZE
MOV r5, 1
fill:
    STORE r5, r4
    ADD r4, PAGE_SIZE
    ADD r5, 1
    CMP r5, 33
    JZ prepare
    JMP fill
prepare:
    MOV r4, PAGE_SIZE
    MOV r5, 32
sum:
    LOAD r6, r4
    ADD r7, r6
    ADD r4, PAGE_SIZE
    SUB r5, 1
    CMP r5, 0
    JZ done
    JMP sum
done:
    MOV r0, 27
    MOV r1, r7
    SYSCALL
    HALT
