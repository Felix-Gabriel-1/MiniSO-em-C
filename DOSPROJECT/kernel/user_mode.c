#include "user_mode.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

typedef struct __attribute__((packed))
{
    u32 previous_task;
    u32 esp0;
    u32 ss0;
    u32 esp1;
    u32 ss1;
    u32 esp2;
    u32 ss2;
    u32 cr3;
    u32 eip;
    u32 eflags;
    u32 eax;
    u32 ecx;
    u32 edx;
    u32 ebx;
    u32 esp;
    u32 ebp;
    u32 esi;
    u32 edi;
    u32 es;
    u32 cs;
    u32 ss;
    u32 ds;
    u32 fs;
    u32 gs;
    u32 ldt;
    u16 trap;
    u16 iomap_base;
} TaskStateSegment;

typedef struct __attribute__((packed))
{
    u16 limit;
    u32 base;
} GdtPointer;

static u64 global_descriptor_table[6];
static TaskStateSegment task_state;

static u64 make_tss_descriptor(u32 base, u32 limit)
{
    u64 descriptor = 0;
    descriptor |= (u64)(limit & 0xFFFFu);
    descriptor |= (u64)(base & 0xFFFFu) << 16;
    descriptor |= (u64)((base >> 16) & 0xFFu) << 32;
    descriptor |= (u64)0x89u << 40;
    descriptor |= (u64)((limit >> 16) & 0x0Fu) << 48;
    descriptor |= (u64)((base >> 24) & 0xFFu) << 56;
    return descriptor;
}

void user_mode_initialize(void)
{
    GdtPointer pointer;
    u32 index;
    u8 *bytes = (u8 *)&task_state;
    for (index = 0; index < sizeof(task_state); ++index)
        bytes[index] = 0;

    global_descriptor_table[0] = 0;
    global_descriptor_table[1] = 0x00CF9A000000FFFFULL;
    global_descriptor_table[2] = 0x00CF92000000FFFFULL;
    global_descriptor_table[3] = 0x00CFFA000000FFFFULL;
    global_descriptor_table[4] = 0x00CFF2000000FFFFULL;
    task_state.ss0 = 0x10;
    task_state.iomap_base = sizeof(task_state);
    global_descriptor_table[5] =
        make_tss_descriptor((u32)&task_state, sizeof(task_state) - 1u);

    pointer.limit = sizeof(global_descriptor_table) - 1u;
    pointer.base = (u32)global_descriptor_table;
    __asm__ volatile ("lgdt %0" : : "m"(pointer));
    __asm__ volatile ("ltr %%ax" : : "a"((u16)0x28));
}

void user_mode_set_kernel_stack(u32 stack_top)
{
    task_state.esp0 = stack_top;
}
