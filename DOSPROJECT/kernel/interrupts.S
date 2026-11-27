.section .text
.code32

.global mouse_irq_stub
.type mouse_irq_stub, @function
mouse_irq_stub:
    pusha
    mov %esp, %ebx
    and $-16, %esp
    call mouse_irq_handler
    mov %ebx, %esp
    popa
    iret
.size mouse_irq_stub, . - mouse_irq_stub

.global timer_irq_stub
.type timer_irq_stub, @function
timer_irq_stub:
    pusha
    mov %esp, %eax
    and $-16, %esp
    sub $12, %esp
    push %eax
    call timer_irq_handler
    mov %eax, %esp
    popa
    iret
.size timer_irq_stub, . - timer_irq_stub

.global keyboard_irq_stub
.type keyboard_irq_stub, @function
keyboard_irq_stub:
    pusha
    mov %esp, %ebx
    and $-16, %esp
    call keyboard_irq_handler
    mov %ebx, %esp
    popa
    iret
.size keyboard_irq_stub, . - keyboard_irq_stub

.global user_syscall_stub
.type user_syscall_stub, @function
user_syscall_stub:
    pusha
    mov %esp, %ebx
    and $-16, %esp
    sub $12, %esp
    push %ebx
    call user_apps_syscall
    mov %ebx, %esp
    test %eax, %eax
    jnz 1f
    popa
    iret
1:
    int $0x81
    jmp 1b
.size user_syscall_stub, . - user_syscall_stub

.global user_yield_stub
.type user_yield_stub, @function
user_yield_stub:
    pusha
    mov %esp, %ebx
    and $-16, %esp
    sub $12, %esp
    push %ebx
    call user_apps_schedule
    mov %eax, %esp
    popa
    iret
.size user_yield_stub, . - user_yield_stub

.macro EXCEPTION_NO_ERROR number
.global exception_stub_\number
.type exception_stub_\number, @function
exception_stub_\number:
    push $0
    push $\number
    jmp exception_common_stub
.size exception_stub_\number, . - exception_stub_\number
.endm

.macro EXCEPTION_ERROR number
.global exception_stub_\number
.type exception_stub_\number, @function
exception_stub_\number:
    push $\number
    jmp exception_common_stub
.size exception_stub_\number, . - exception_stub_\number
.endm

EXCEPTION_NO_ERROR 0
EXCEPTION_NO_ERROR 1
EXCEPTION_NO_ERROR 2
EXCEPTION_NO_ERROR 3
EXCEPTION_NO_ERROR 4
EXCEPTION_NO_ERROR 5
EXCEPTION_NO_ERROR 6
EXCEPTION_NO_ERROR 7
EXCEPTION_ERROR 8
EXCEPTION_NO_ERROR 9
EXCEPTION_ERROR 10
EXCEPTION_ERROR 11
EXCEPTION_ERROR 12
EXCEPTION_ERROR 13
EXCEPTION_ERROR 14
EXCEPTION_NO_ERROR 15
EXCEPTION_NO_ERROR 16
EXCEPTION_ERROR 17
EXCEPTION_NO_ERROR 18
EXCEPTION_NO_ERROR 19
EXCEPTION_NO_ERROR 20
EXCEPTION_NO_ERROR 21
EXCEPTION_NO_ERROR 22
EXCEPTION_NO_ERROR 23
EXCEPTION_NO_ERROR 24
EXCEPTION_NO_ERROR 25
EXCEPTION_NO_ERROR 26
EXCEPTION_NO_ERROR 27
EXCEPTION_NO_ERROR 28
EXCEPTION_NO_ERROR 29
EXCEPTION_NO_ERROR 30
EXCEPTION_NO_ERROR 31

.global exception_stub_table
.type exception_stub_table, @object
exception_stub_table:
.long exception_stub_0
.long exception_stub_1
.long exception_stub_2
.long exception_stub_3
.long exception_stub_4
.long exception_stub_5
.long exception_stub_6
.long exception_stub_7
.long exception_stub_8
.long exception_stub_9
.long exception_stub_10
.long exception_stub_11
.long exception_stub_12
.long exception_stub_13
.long exception_stub_14
.long exception_stub_15
.long exception_stub_16
.long exception_stub_17
.long exception_stub_18
.long exception_stub_19
.long exception_stub_20
.long exception_stub_21
.long exception_stub_22
.long exception_stub_23
.long exception_stub_24
.long exception_stub_25
.long exception_stub_26
.long exception_stub_27
.long exception_stub_28
.long exception_stub_29
.long exception_stub_30
.long exception_stub_31
.size exception_stub_table, . - exception_stub_table

.section .text
exception_common_stub:
    cli
    pusha
    mov %esp, %ebx
    mov 32(%ebx), %eax
    mov 36(%ebx), %ecx
    mov 40(%ebx), %edx
    mov 44(%ebx), %esi
    and $-16, %esp
    sub $4, %esp
    push %esi
    push %edx
    push %ecx
    push %eax
    call exception_handler
    test %eax, %eax
    jnz 2f
    mov %ebx, %esp
    popa
    add $8, %esp
    iret
2:
    int $0x81
    jmp 2b
