.set ALIGN,    1 << 0
.set MEMINFO,  1 << 1
.set VIDEO,    1 << 2
.set FLAGS,    ALIGN | MEMINFO | VIDEO
.set MAGIC,    0x1BADB002
.set CHECKSUM, -(MAGIC + FLAGS)

.section .multiboot,"a"
.align 4
.long MAGIC
.long FLAGS
.long CHECKSUM

/* Campos de endereco (zerados para kernel ELF) */
.long 0     /* header_addr */
.long 0     /* load_addr */
.long 0     /* load_end_addr */
.long 0     /* bss_end_addr */
.long 0     /* entry_addr */

/* Parametros de video linear solicitados ao bootloader */
.long 0     /* mode_type: 0 = grafico linear */
.long 800   /* width */
.long 600   /* height */
.long 32    /* depth (bpp) */

.section .bss
.align 16
stack_bottom:
.skip 16384
stack_top:

.section .text
.global _start
.type _start, @function
_start:
    cli
    mov %eax, %edi
    mov %ebx, %ebp
    lgdt gdt_descriptor
    ljmp $0x08, $gdt_reload_segments

gdt_reload_segments:
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov $0x10, %ax
    mov %ax, %ss
    mov $stack_top, %esp
    mov %edi, %eax
    mov %ebp, %ebx
    push %ebx
    push %eax
    call kernel_main

1:
    cli
    hlt
    jmp 1b

.size _start, . - _start

.section .rodata
.align 8
gdt_start:
    .quad 0x0000000000000000
    .quad 0x00CF9A000000FFFF
    .quad 0x00CF92000000FFFF
gdt_end:
gdt_descriptor:
    .word gdt_end - gdt_start - 1
    .long gdt_start

.section .text
.global context_switch
.type context_switch, @function
context_switch:
    push %ebp
    push %ebx
    push %esi
    push %edi
    mov 20(%esp), %eax
    mov %esp, (%eax)
    mov 24(%esp), %eax
    mov (%eax), %esp
    pop %edi
    pop %esi
    pop %ebx
    pop %ebp
    ret
.size context_switch, . - context_switch

.global calcasm_asm
.type calcasm_asm, @function
calcasm_asm:
    mov 4(%esp), %eax
    mov 8(%esp), %ecx
    mov 12(%esp), %edx
    cmp $'+', %dl
    je 1f
    cmp $'-', %dl
    je 2f
    cmp $'*', %dl
    je 3f
    cmp $'/', %dl
    je 4f
    xor %eax, %eax
    ret
1:
    add %ecx, %eax
    ret
2:
    sub %ecx, %eax
    ret
3:
    imul %ecx, %eax
    ret
4:
    cdq
    idiv %ecx
    ret
.size calcasm_asm, . - calcasm_asm
