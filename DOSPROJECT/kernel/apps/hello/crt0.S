.section .text.start
.code32
.global _start
.type _start, @function
.extern main

_start:
    call main
    mov %eax, %ebx
    mov $5, %eax
    int $0x80
1:
    int $0x81
    jmp 1b

.size _start, . - _start
