# Guest instruction set

The CPU has eight signed 32-bit registers (`r0` through `r7`), an instruction-index program counter, a byte-addressed stack pointer, an instruction register, a zero flag, and user and kernel modes. The interpreter fetches an instruction and advances the PC before executing it. Arithmetic wraps modulo 2³². Words in memory are little-endian.

## Assembly syntax

Write one instruction or directive per line. A label ends with `:` and can precede an instruction on that line. Label names are case-sensitive and use letters, digits, and underscores, with a letter or underscore first. Mnemonics and register names are case-insensitive. A semicolon or `#` starts a comment outside a string.

A `value` is a register, a signed decimal or hexadecimal literal, or a symbol. The assembler assigns code labels instruction indices and data symbols virtual byte addresses. `PAGE_SIZE` is predefined and equals the address of the first data page.

| Directive | Behavior |
| --- | --- |
| `.string name "text"` | Appends the bytes and one zero terminator. Supports `\n`, `\t`, `\"`, and `\\`. |
| `.word name number` | Aligns to four bytes and appends one little-endian 32-bit word. |
| `.zero name size` | Aligns to four bytes and reserves the given number of zero bytes. |

## Instructions

| Syntax | Semantics |
| --- | --- |
| `LOAD r, address` | Loads the signed word at a four-byte-aligned virtual address into `r`. |
| `STORE r, address` | Writes the four bytes of `r` at a four-byte-aligned virtual address. |
| `LOADB r, address` | Loads one byte, zero-extended to 32 bits. |
| `STOREB r, address` | Writes the low eight bits of `r`. |
| `MOV r, value` | Assigns the value to the destination register. |
| `ADD r, value` | Adds the value to `r` with wrapping arithmetic. |
| `SUB r, value` | Subtracts the value from `r` with wrapping arithmetic. |
| `CMP r, value` | Sets the zero flag if the values are equal and clears it otherwise. |
| `JMP target` | Sets the PC to the supplied instruction index. |
| `JZ target` | Jumps when the zero flag is set. |
| `PUSH value` | Decrements the stack pointer by four and stores a word on the calling thread's stack. |
| `POP r` | Loads the top stack word into `r` and increments the stack pointer by four. |
| `SYSCALL` | Traps to the kernel. A blocking call resumes at the following instruction after it completes. |
| `INT` | Invokes the synchronous software interrupt handler and resumes. The handler records the trap. |
| `HALT` | Terminates the calling thread with status 0. The last thread's status becomes the process status. |

An invalid instruction or target terminates the process with status `-4`. An invalid CPU address, alignment, or stack access terminates it with status `-11`. A valid absent page faults into the kernel and the access continues after paging it in. RAM and swap exhaustion during a CPU instruction exits the process with status `-12`. The kernel enforces separate mapped ranges for each process and bounds stack operations to the current thread's stack.

[System call ABI](system-calls.md)
