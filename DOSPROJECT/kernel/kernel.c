#include "storage.h"
#include "physical_memory.h"
#include "paging.h"
#include "gui_platform.h"
#include "miniso_gui.h"
#include "user_mode.h"
#include "user_apps.h"

#define VGA_WIDTH 80
#define VGA_HEIGHT 25
#define VGA_MEMORY ((volatile u16 *)0xB8000)
#define MULTIBOOT_BOOTLOADER_MAGIC 0x2BADB002
#define SIMULATED_RAM_SIZE (1024 * 1024)
#define SIMULATED_CONVENTIONAL_START 0x5000
#define SIMULATED_CONVENTIONAL_END 0xA0000
#define SIMULATED_UPPER_START 0xA0000
#define SIMULATED_UPPER_END 0xC0000
#define SIMULATED_ROM_START 0xC0000
#define SIMULATED_ROM_END 0x100000
#define ALLOCATION_LIMIT 64
#define ALLOCATION_ALIGNMENT 16
#define CACHE_BUCKET_COUNT 128
#define SNAKE_MAX_LENGTH 256
#define SNAKE_WIDTH 40
#define SNAKE_HEIGHT 18
#define MINESWEEPER_WIDTH 9
#define MINESWEEPER_HEIGHT 9
#define MINESWEEPER_MINES 10
#define TETRIS_ROWS 18
#define TETRIS_COLUMNS 10

typedef struct __attribute__((packed))
{
    u32 flags;
    u32 mem_lower;
    u32 mem_upper;
    u32 boot_device;
    u32 command_line;
    u32 modules_count;
    u32 modules_address;
    u32 symbols[4];
    u32 memory_map_length;
    u32 memory_map_address;
    u32 drives_length;
    u32 drives_address;
    u32 config_table;
    u32 boot_loader_name;
    u32 apm_table;
    u32 vbe_control_info;
    u32 vbe_mode_info;
    u16 vbe_mode;
    u16 vbe_interface_seg;
    u16 vbe_interface_off;
    u16 vbe_interface_len;
    u32 framebuffer_addr_low;
    u32 framebuffer_addr_high;
    u32 framebuffer_pitch;
    u32 framebuffer_width;
    u32 framebuffer_height;
    u8 framebuffer_bpp;
    u8 framebuffer_type;
} MultibootInfo;

typedef struct
{
    u32 start;
    u32 size;
    u32 id;
    u8 active;
    u8 area;
} Allocation;

typedef struct
{
    char key[32];
    u32 allocation_id;
    int next;
    u8 active;
} CacheEntry;

typedef struct
{
    u32 stack_pointer;
    u32 interrupt_stack;
} SchedulerContext;

typedef struct __attribute__((packed))
{
    u16 offset_low;
    u16 selector;
    u8 zero;
    u8 attributes;
    u16 offset_high;
} IdtEntry;

typedef struct __attribute__((packed))
{
    u16 limit;
    u32 base;
} IdtPointer;

typedef enum
{
    RV16_FETCH,
    RV16_DECODE,
    RV16_MEMORY_ADDRESS,
    RV16_MEMORY_READ,
    RV16_MEMORY_WRITEBACK,
    RV16_MEMORY_WRITE,
    RV16_EXECUTE_REGISTER,
    RV16_ALU_WRITEBACK,
    RV16_EXECUTE_IMMEDIATE,
    RV16_BRANCH
} Rv16State;

typedef struct
{
    int pc_write;
    int address_source;
    int memory_write;
    int instruction_write;
    int register_write;
    int result_source;
    int alu_control;
    int alu_source_a;
    int alu_source_b;
    int immediate_source;
    int branch;
} Rv16Control;

typedef struct
{
    u16 memory[1024];
    u16 registers[8];
    u16 pc;
    u16 instruction;
    u16 read_data;
    u16 data;
    u16 write_data;
    u16 operand_b;
    u16 alu_out;
    Rv16State state;
    u32 cycles;
} Rv16;

static u8 simulated_ram[SIMULATED_RAM_SIZE];
static Allocation allocations[ALLOCATION_LIMIT];
static CacheEntry cache_entries[ALLOCATION_LIMIT];
static int cache_buckets[CACHE_BUCKET_COUNT];
static u32 next_allocation_id = 1;
static u32 random_state = 1;
static u32 current_directory;
static int storage_available;
static u8 snake_x[SNAKE_MAX_LENGTH];
static u8 snake_y[SNAKE_MAX_LENGTH];
static u16 cursor_x;
static u16 cursor_y;
static u8 text_attribute = 0x07;
static SchedulerContext scheduler_main_context;
static SchedulerContext scheduler_task_contexts[2];
static u32 scheduler_fallback_stacks[2][1024] __attribute__((aligned(16)));
static u32 *scheduler_task_stacks[2];
static u8 rv16_source_buffer[65536];
static u32 scheduler_current_task;
static int scheduler_running;
static u32 scheduler_current_slot;
static u32 scheduler_quantum;
static int scheduler_preemptive_running;
static IdtEntry interrupt_table[256];
volatile u32 timer_ticks;
static volatile u8 keyboard_scan_queue[128];
static volatile u8 keyboard_scan_head;
static volatile u8 keyboard_scan_tail;
static volatile u8 keyboard_scan_overflow;
static u8 keyboard_shift_pressed;
static u8 keyboard_extended_prefix;

extern void context_switch(SchedulerContext *current,
                           const SchedulerContext *next);
extern int calcasm_asm(int left, int right, int operation);
extern void timer_irq_stub(void);
extern void keyboard_irq_stub(void);
extern void mouse_irq_stub(void);
extern void user_syscall_stub(void);
extern void user_yield_stub(void);
extern void (*exception_stub_table[32])(void);
extern const u8 rv16_program_start[];
extern const u8 rv16_program_end[];
extern u8 __kernel_end;
u32 *timer_irq_handler(u32 *interrupted_stack);
void keyboard_irq_handler(void);
u32 exception_handler(u32 vector, u32 error, u32 instruction_pointer,
                      u32 code_segment);

static void console_clear(void);
static void console_putc(char character);
static void console_write(const char *text);
static void console_write_u32(u32 number);
static void console_write_hex(u32 number);
static void memory_move(void *destination, const void *source, u32 size);
static void run_command(char *line, const MultibootInfo *boot_info);
static void serial_initialize(void);
static void serial_clear(void);
static int serial_try_read_char(char *character);
static void serial_write_char(char character);
static void storage_error(const char *operation);
static char keyboard_read_char(void);
static int keyboard_try_read_char(char *character);
static char ascii_lower(char character);
static u32 random_next(void);
static int command_is(const char *input, const char *expected);
static int parse_u32(const char *text, u32 *value, const char **end);
static void exception_initialize(void);
static void timer_initialize(void);
static void timer_wait(u32 ticks);
static int scheduler_prepare_stacks(void);

static inline void outb(u16 port, u8 value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline u8 inb(u16 port)
{
    u8 value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static u8 cmos_read(u8 index)
{
    outb(0x70, index);
    return inb(0x71);
}

static u8 cmos_bcd_to_binary(u8 value)
{
    return (u8)((value & 0x0F) + ((value >> 4) * 10));
}

static void set_interrupt_gate(u8 interrupt, u32 handler)
{
    IdtEntry *entry = &interrupt_table[interrupt];

    entry->offset_low = (u16)(handler & 0xFFFF);
    entry->selector = 0x08;
    entry->zero = 0;
    entry->attributes = 0x8E;
    entry->offset_high = (u16)(handler >> 16);
}

void keyboard_irq_handler(void)
{
    u8 scan_code = inb(0x60);
    u8 next = (u8)((keyboard_scan_head + 1) & 0x7F);

    if (gui_platform_ready())
    {
        gui_feed_scancode(scan_code);
    }
    if (next != keyboard_scan_tail)
    {
        keyboard_scan_queue[keyboard_scan_head] = scan_code;
        keyboard_scan_head = next;
    }
    else
    {
        keyboard_scan_overflow = 1;
        (void)inb(0x60);
    }
    outb(0x20, 0x20);
}

u32 *timer_irq_handler(u32 *interrupted_stack)
{
    SchedulerContext *current;
    SchedulerContext *next;

    ++timer_ticks;
    outb(0x20, 0x20);

    if (user_apps_schedule_active())
    {
        return user_apps_schedule(interrupted_stack);
    }

    if (scheduler_current_slot == 0)
    {
        current = &scheduler_main_context;
    }
    else
    {
        current = &scheduler_task_contexts[scheduler_current_slot - 1];
    }
    current->interrupt_stack = (u32)interrupted_stack;

    if (!scheduler_preemptive_running)
    {
        if (scheduler_current_slot != 0 &&
            scheduler_main_context.interrupt_stack != 0)
        {
            scheduler_current_slot = 0;
            scheduler_quantum = 0;
            return (u32 *)scheduler_main_context.interrupt_stack;
        }
        return interrupted_stack;
    }

    if (++scheduler_quantum < 10)
    {
        return interrupted_stack;
    }
    scheduler_quantum = 0;
    scheduler_current_slot = (scheduler_current_slot + 1) % 3;
    if (scheduler_current_slot == 0)
    {
        next = &scheduler_main_context;
    }
    else
    {
        next = &scheduler_task_contexts[scheduler_current_slot - 1];
    }
    if (next->interrupt_stack == 0)
    {
        scheduler_current_slot = 0;
        return interrupted_stack;
    }
    return (u32 *)next->interrupt_stack;
}

static void timer_initialize(void)
{
    u16 divisor = 11932;
    u32 handler = (u32)timer_irq_stub;

    set_interrupt_gate(0x20, handler);
    set_interrupt_gate(0x21, (u32)keyboard_irq_stub);
    set_interrupt_gate(0x2C, (u32)mouse_irq_stub);

    outb(0x20, 0x11);
    outb(0x80, 0);
    outb(0xA0, 0x11);
    outb(0x80, 0);
    outb(0x21, 0x20);
    outb(0x80, 0);
    outb(0xA1, 0x28);
    outb(0x80, 0);
    outb(0x21, 0x04);
    outb(0x80, 0);
    outb(0xA1, 0x02);
    outb(0x80, 0);
    outb(0x21, 0x01);
    outb(0x80, 0);
    outb(0xA1, 0x01);
    outb(0x80, 0);

    /* Habilita IRQ0 (timer), IRQ1 (teclado) e IRQ2 (cascata PIC2): ~0x07 = 0xF8 */
    outb(0x21, 0xF8);
    /* Habilita IRQ12 (bit 4 do PIC escravo): ~0x10 = 0xEF */
    outb(0xA1, 0xEF);

    outb(0x43, 0x36);
    outb(0x40, (u8)(divisor & 0xFF));
    outb(0x40, (u8)(divisor >> 8));
    __asm__ volatile ("sti");
}

static void exception_initialize(void)
{
    IdtPointer idt_pointer;
    u32 index;

    for (index = 0; index < 256; ++index)
    {
        interrupt_table[index].offset_low = 0;
        interrupt_table[index].selector = 0;
        interrupt_table[index].zero = 0;
        interrupt_table[index].attributes = 0;
        interrupt_table[index].offset_high = 0;
    }
    for (index = 0; index < 32; ++index)
    {
        set_interrupt_gate((u8)index, (u32)exception_stub_table[index]);
    }
    set_interrupt_gate(0x80, (u32)user_syscall_stub);
    interrupt_table[0x80].attributes = 0xEE;
    set_interrupt_gate(0x81, (u32)user_yield_stub);
    idt_pointer.limit = sizeof(interrupt_table) - 1;
    idt_pointer.base = (u32)interrupt_table;
    __asm__ volatile ("lidt %0" : : "m"(idt_pointer));
}

u32 exception_handler(u32 vector, u32 error, u32 instruction_pointer,
                      u32 code_segment)
{
    if ((code_segment & 3u) == 3u && user_apps_schedule_active())
    {
        user_apps_fault(vector, instruction_pointer);
        return 1;
    }
    text_attribute = 0x4F;
    console_clear();
    console_write("KERNEL EXCEPTION\n\nCPU vector: ");
    console_write_u32(vector);
    console_write("\nError code: ");
    console_write_hex(error);
    console_write("\nInstruction pointer: ");
    console_write_hex(instruction_pointer);
    if (vector == 14)
    {
        u32 fault_address;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(fault_address));
        console_write("\nPage fault address: ");
        console_write_hex(fault_address);
    }
    console_write("\n\nSystem halted.\n");
    for (;;)
    {
        __asm__ volatile ("cli; hlt");
    }
    return 0;
}

static void timer_wait(u32 ticks)
{
    u32 start = timer_ticks;
    while ((u32)(timer_ticks - start) < ticks)
    {
        __asm__ volatile ("hlt");
    }
}

static void show_clock(void)
{
    u8 status;
    u8 seconds;
    u8 minutes;
    u8 hours;
    u8 day;
    u8 month;
    u8 year;
    u8 century;
    u32 timeout = 1000000;

    while ((cmos_read(0x0A) & 0x80) != 0 && timeout != 0)
    {
        --timeout;
    }
    if (timeout == 0)
    {
        console_write("Relogio RTC indisponivel.\n");
        return;
    }
    status = cmos_read(0x0B);
    seconds = cmos_read(0x00);
    minutes = cmos_read(0x02);
    hours = cmos_read(0x04);
    day = cmos_read(0x07);
    month = cmos_read(0x08);
    year = cmos_read(0x09);
    century = cmos_read(0x32);

    if ((status & 0x04) == 0)
    {
        seconds = cmos_bcd_to_binary(seconds);
        minutes = cmos_bcd_to_binary(minutes);
        hours = (u8)((hours & 0x80) | cmos_bcd_to_binary(hours & 0x7F));
        day = cmos_bcd_to_binary(day);
        month = cmos_bcd_to_binary(month);
        year = cmos_bcd_to_binary(year);
        century = cmos_bcd_to_binary(century);
    }
    if ((status & 0x02) == 0)
    {
        u8 pm = hours & 0x80;
        hours &= 0x7F;
        if (hours == 12)
        {
            hours = 0;
        }
        if (pm != 0)
        {
            hours = (u8)(hours + 12);
        }
    }

    console_write("RTC: ");
    if (hours < 10) console_putc('0');
    console_write_u32(hours);
    console_putc(':');
    if (minutes < 10) console_putc('0');
    console_write_u32(minutes);
    console_putc(':');
    if (seconds < 10) console_putc('0');
    console_write_u32(seconds);
    console_write("  ");
    if (day < 10) console_putc('0');
    console_write_u32(day);
    console_putc('/');
    if (month < 10) console_putc('0');
    console_write_u32(month);
    console_putc('/');
    console_write_u32((century >= 19 && century <= 99 ?
                           century * 100 : 2000) + year);
    console_putc('\n');
}

static void clear_row(u16 row)
{
    u16 column;
    for (column = 0; column < VGA_WIDTH; ++column)
    {
        VGA_MEMORY[row * VGA_WIDTH + column] =
            (u16)text_attribute << 8 | ' ';
    }
}

static void scroll_console(void)
{
    u16 row;
    u16 column;

    for (row = 1; row < VGA_HEIGHT; ++row)
    {
        for (column = 0; column < VGA_WIDTH; ++column)
        {
            VGA_MEMORY[(row - 1) * VGA_WIDTH + column] =
                VGA_MEMORY[row * VGA_WIDTH + column];
        }
    }
    clear_row(VGA_HEIGHT - 1);
    cursor_y = VGA_HEIGHT - 1;
}

static void console_putc(char character)
{
    serial_write_char(character);
    if (character == '\n')
    {
        cursor_x = 0;
        ++cursor_y;
    }
    else if (character == '\r')
    {
        cursor_x = 0;
    }
    else if (character == '\b')
    {
        if (cursor_x != 0)
        {
            --cursor_x;
            VGA_MEMORY[cursor_y * VGA_WIDTH + cursor_x] =
                (u16)text_attribute << 8 | ' ';
        }
    }
    else
    {
        VGA_MEMORY[cursor_y * VGA_WIDTH + cursor_x] =
            (u16)text_attribute << 8 | (u8)character;
        ++cursor_x;
        if (cursor_x == VGA_WIDTH)
        {
            cursor_x = 0;
            ++cursor_y;
        }
    }

    if (cursor_y >= VGA_HEIGHT)
    {
        scroll_console();
    }
}

static void console_write(const char *text)
{
    while (*text != '\0')
    {
        console_putc(*text++);
    }
}

static void console_write_u32(u32 number)
{
    char digits[10];
    u8 count = 0;

    if (number == 0)
    {
        console_putc('0');
        return;
    }

    while (number != 0)
    {
        digits[count++] = (char)('0' + number % 10);
        number /= 10;
    }
    while (count != 0)
    {
        console_putc(digits[--count]);
    }
}

static void console_write_i32(int number)
{
    u32 magnitude;

    if (number < 0)
    {
        console_putc('-');
        magnitude = (u32)(-(number + 1)) + 1;
    }
    else
    {
        magnitude = (u32)number;
    }
    console_write_u32(magnitude);
}

static void console_write_hex(u32 number)
{
    static const char digits[] = "0123456789ABCDEF";
    int shift;

    console_write("0x");
    for (shift = 28; shift >= 0; shift -= 4)
    {
        console_putc(digits[(number >> shift) & 0x0F]);
    }
}

static void memory_zero(void *destination, u32 size)
{
    u8 *bytes = (u8 *)destination;
    u32 index;

    for (index = 0; index < size; ++index)
    {
        bytes[index] = 0;
    }
}

static void memory_move(void *destination, const void *source, u32 size)
{
    u8 *to = (u8 *)destination;
    const u8 *from = (const u8 *)source;
    u32 index;

    if (to < from)
    {
        for (index = 0; index < size; ++index)
        {
            to[index] = from[index];
        }
    }
    else if (to > from)
    {
        for (index = size; index != 0; --index)
        {
            to[index - 1] = from[index - 1];
        }
    }
}

void *memcpy(void *destination, const void *source, unsigned int size)
{
    u8 *to = (u8 *)destination;
    const u8 *from = (const u8 *)source;
    unsigned int index;
    for (index = 0; index < size; ++index)
        to[index] = from[index];
    return destination;
}

static u32 string_length(const char *text)
{
    u32 length = 0;
    while (text[length] != '\0')
    {
        ++length;
    }
    return length;
}

static u32 memory_align(u32 value)
{
    return (value + ALLOCATION_ALIGNMENT - 1) & ~(ALLOCATION_ALIGNMENT - 1);
}

static Allocation *allocation_by_id(u32 id)
{
    u32 index;

    for (index = 0; index < ALLOCATION_LIMIT; ++index)
    {
        if (allocations[index].active && allocations[index].id == id)
        {
            return &allocations[index];
        }
    }
    return 0;
}

static int allocation_overlaps(u32 start, u32 end, u8 area,
                               const Allocation *ignore)
{
    u32 index;

    for (index = 0; index < ALLOCATION_LIMIT; ++index)
    {
        const Allocation *allocation = &allocations[index];
        u32 allocation_end;

        if (!allocation->active || allocation == ignore ||
            allocation->area != area)
        {
            continue;
        }
        allocation_end = allocation->start + allocation->size;
        if (start < allocation_end && allocation->start < end)
        {
            return 1;
        }
    }
    return 0;
}

static int simulated_allocate(u32 size, u8 area, u32 *id, u32 *address)
{
    u32 start;
    u32 limit;
    u32 index;
    u32 slot = ALLOCATION_LIMIT;

    if (area == 0)
    {
        start = SIMULATED_CONVENTIONAL_START;
        limit = SIMULATED_CONVENTIONAL_END;
    }
    else if (area == 1)
    {
        start = SIMULATED_UPPER_START;
        limit = SIMULATED_UPPER_END;
    }
    else if (area == 2)
    {
        start = SIMULATED_ROM_START;
        limit = SIMULATED_ROM_END;
    }
    else
    {
        return 0;
    }
    if (size == 0 || size > limit - start || next_allocation_id == 0)
    {
        return 0;
    }
    for (index = 0; index < ALLOCATION_LIMIT; ++index)
    {
        if (!allocations[index].active)
        {
            slot = index;
            break;
        }
    }
    if (slot == ALLOCATION_LIMIT)
    {
        return 0;
    }

    for (start = memory_align(start); start <= limit - size;
         start = memory_align(start + 1))
    {
        if (!allocation_overlaps(start, start + size, area, 0))
        {
            allocations[slot].start = start;
            allocations[slot].size = size;
            allocations[slot].id = next_allocation_id++;
            allocations[slot].active = 1;
            allocations[slot].area = area;
            memory_zero(&simulated_ram[start], size);
            *id = allocations[slot].id;
            *address = start;
            return 1;
        }
    }
    return 0;
}

static int simulated_free(u32 id)
{
    Allocation *allocation = allocation_by_id(id);
    if (allocation == 0)
    {
        return 0;
    }
    memory_zero(&simulated_ram[allocation->start], allocation->size);
    allocation->active = 0;
    return 1;
}

static u32 simulated_used(u8 area)
{
    u32 used = 0;
    u32 index;
    for (index = 0; index < ALLOCATION_LIMIT; ++index)
    {
        if (allocations[index].active && allocations[index].area == area)
        {
            used += allocations[index].size;
        }
    }
    return used;
}

static void memory_report(void)
{
    u32 conventional_total =
        SIMULATED_CONVENTIONAL_END - SIMULATED_CONVENTIONAL_START;
    u32 upper_total = SIMULATED_UPPER_END - SIMULATED_UPPER_START;
    u32 rom_total = SIMULATED_ROM_END - SIMULATED_ROM_START;
    u32 conventional_used = simulated_used(0);
    u32 upper_used = simulated_used(1);
    u32 rom_used = simulated_used(2);

    console_write("RAM simulada: 1024 KiB\n");
    console_write("Convencional: ");
    console_write_u32((conventional_total - conventional_used) / 1024);
    console_write(" KiB livres de ");
    console_write_u32(conventional_total / 1024);
    console_write(" KiB\nUpper:        ");
    console_write_u32((upper_total - upper_used) / 1024);
    console_write(" KiB livres de ");
    console_write_u32(upper_total / 1024);
    console_write(" KiB\nROM/cache:    ");
    console_write_u32((rom_total - rom_used) / 1024);
    console_write(" KiB livres de ");
    console_write_u32(rom_total / 1024);
    console_write(" KiB\n");
    console_write("Blocos ativos: ");
    {
        u32 count = 0;
        u32 index;
        for (index = 0; index < ALLOCATION_LIMIT; ++index)
        {
            if (allocations[index].active)
            {
                ++count;
            }
        }
        console_write_u32(count);
    }
    console_putc('\n');
}

static int snake_contains(u8 x, u8 y, u32 length)
{
    u32 index;
    for (index = 0; index < length; ++index)
    {
        if (snake_x[index] == x && snake_y[index] == y)
        {
            return 1;
        }
    }
    return 0;
}

static void snake_place_food(u8 *food_x, u8 *food_y, u32 length)
{
    do
    {
        *food_x = (u8)(random_next() % (SNAKE_WIDTH - 2) + 1);
        *food_y = (u8)(random_next() % (SNAKE_HEIGHT - 2) + 1);
    } while (snake_contains(*food_x, *food_y, length));
}

static void snake_draw(u8 food_x, u8 food_y, u32 length)
{
    u32 x;
    u32 y;

    console_clear();
    for (y = 0; y < SNAKE_HEIGHT; ++y)
    {
        for (x = 0; x < SNAKE_WIDTH; ++x)
        {
            char cell = ' ';
            if (x == 0 || y == 0 || x == SNAKE_WIDTH - 1 ||
                y == SNAKE_HEIGHT - 1)
            {
                cell = '#';
            }
            else if (x == snake_x[0] && y == snake_y[0])
            {
                cell = '@';
            }
            else if (snake_contains((u8)x, (u8)y, length))
            {
                cell = 'o';
            }
            else if (x == food_x && y == food_y)
            {
                cell = '*';
            }
            console_putc(cell);
        }
        console_putc('\n');
    }
    console_write("Cobra: w/a/s/d direcionam; q sai. Pontos: ");
    console_write_u32(length - 3);
    console_putc('\n');
}

static void run_snake_game(void)
{
    u32 length = 3;
    u8 food_x;
    u8 food_y;
    char direction = 'd';

    snake_x[0] = 5;
    snake_y[0] = 5;
    snake_x[1] = 4;
    snake_y[1] = 5;
    snake_x[2] = 3;
    snake_y[2] = 5;
    snake_place_food(&food_x, &food_y, length);

    for (;;)
    {
        int next_x;
        int next_y;
        int eating;
        u32 index;
        u32 tick_start;
        int quit = 0;
        char key;

        snake_draw(food_x, food_y, length);
        tick_start = timer_ticks;
        while ((u32)(timer_ticks - tick_start) < 15)
        {
            if (!keyboard_try_read_char(&key))
            {
                __asm__ volatile ("pause");
                continue;
            }
            key = ascii_lower(key);
            if (key == 'q')
            {
                quit = 1;
                break;
            }
            if (key == 'w' && direction != 's')
                direction = 'w';
            else if (key == 's' && direction != 'w')
                direction = 's';
            else if (key == 'a' && direction != 'd')
                direction = 'a';
            else if (key == 'd' && direction != 'a')
                direction = 'd';
        }
        if (quit)
        {
            console_write("\nJogo encerrado. Pontos: ");
            console_write_u32(length - 3);
            console_putc('\n');
            break;
        }
        next_x = snake_x[0];
        next_y = snake_y[0];
        if (direction == 'w')
        {
            --next_y;
        }
        else if (direction == 's')
        {
            ++next_y;
        }
        else if (direction == 'a')
        {
            --next_x;
        }
        else if (direction == 'd')
        {
            ++next_x;
        }
        eating = next_x == food_x && next_y == food_y;
        if (next_x <= 0 || next_x >= SNAKE_WIDTH - 1 ||
            next_y <= 0 || next_y >= SNAKE_HEIGHT - 1 ||
            snake_contains((u8)next_x, (u8)next_y,
                           length - (eating ? 0 : 1)))
        {
            console_write("\nFim de jogo. Pontos: ");
            console_write_u32(length - 3);
            console_putc('\n');
            break;
        }
        if (eating && length < SNAKE_MAX_LENGTH)
        {
            ++length;
        }
        for (index = length - 1; index > 0; --index)
        {
            snake_x[index] = snake_x[index - 1];
            snake_y[index] = snake_y[index - 1];
        }
        snake_x[0] = (u8)next_x;
        snake_y[0] = (u8)next_y;
        if (eating)
        {
            snake_place_food(&food_x, &food_y, length);
        }
    }
}

static void memory_list_allocations(void)
{
    u32 index;
    int found = 0;

    console_write("ID   INICIO     TAMANHO   AREA\n");
    for (index = 0; index < ALLOCATION_LIMIT; ++index)
    {
        const Allocation *allocation = &allocations[index];
        if (!allocation->active)
        {
            continue;
        }
        found = 1;
        console_write_u32(allocation->id);
        console_write("    ");
        console_write_hex(allocation->start);
        console_write("  ");
        console_write_u32(allocation->size);
        console_write(" B  ");
        console_write(allocation->area == 0 ? "convencional\n" :
                          allocation->area == 1 ? "upper\n" : "ROM/cache\n");
    }
    if (!found)
    {
        console_write("(nenhum bloco alocado)\n");
    }
}

static void memory_free_all(void)
{
    u32 index;
    for (index = 0; index < ALLOCATION_LIMIT; ++index)
    {
        if (allocations[index].active)
        {
            memory_zero(&simulated_ram[allocations[index].start],
                        allocations[index].size);
            allocations[index].active = 0;
        }
    }
    memory_zero(cache_entries, sizeof(cache_entries));
    memory_zero(cache_buckets, sizeof(cache_buckets));
    console_write("Memoria simulada liberada.\n");
}

static void memory_compact(void)
{
    u32 destination[ALLOCATION_LIMIT];
    u32 floor = SIMULATED_CONVENTIONAL_START;
    u32 index;
    u32 moved = 0;

    for (;;)
    {
        Allocation *next = 0;
        for (index = 0; index < ALLOCATION_LIMIT; ++index)
        {
            if (allocations[index].active && allocations[index].area == 0 &&
                allocations[index].start >= floor &&
                (next == 0 || allocations[index].start < next->start))
            {
                next = &allocations[index];
            }
        }
        if (next == 0)
        {
            break;
        }
        destination[next - allocations] = memory_align(floor);
        floor = destination[next - allocations] + next->size;
        if (destination[next - allocations] != next->start)
        {
            ++moved;
        }
    }
    for (index = 0; index < ALLOCATION_LIMIT; ++index)
    {
        Allocation *allocation = &allocations[index];
        if (allocation->active && allocation->area == 0 &&
            allocation->start != destination[index])
        {
            memory_move(&simulated_ram[destination[index]],
                        &simulated_ram[allocation->start], allocation->size);
            allocation->start = destination[index];
        }
    }
    console_write("Compactacao concluida; blocos movidos: ");
    console_write_u32(moved);
    console_putc('\n');
}

static u32 cache_hash(const char *key)
{
    u32 value = 0;
    while (*key != '\0')
    {
        value = (value * 31 + (u8)*key++) % CACHE_BUCKET_COUNT;
    }
    return value;
}

static int cache_find(const char *key)
{
    u32 bucket = cache_hash(key);
    int current = cache_buckets[bucket];
    while (current != 0)
    {
        CacheEntry *entry = &cache_entries[current - 1];
        if (entry->active && allocation_by_id(entry->allocation_id) != 0 &&
            command_is(entry->key, key))
        {
            return current - 1;
        }
        current = entry->next;
    }
    return -1;
}

static int cache_insert(const char *key, u32 allocation_id)
{
    u32 bucket = cache_hash(key);
    u32 index;
    u32 length = string_length(key);
    for (index = 0; index < ALLOCATION_LIMIT; ++index)
    {
        if (!cache_entries[index].active)
        {
            CacheEntry *entry = &cache_entries[index];
            memory_zero(entry, sizeof(*entry));
            for (u32 char_index = 0; char_index <= length; ++char_index)
            {
                entry->key[char_index] = key[char_index];
            }
            entry->allocation_id = allocation_id;
            entry->next = cache_buckets[bucket];
            entry->active = 1;
            cache_buckets[bucket] = (int)index + 1;
            return 1;
        }
    }
    return 0;
}

static void memory_cache_load(void)
{
    u32 driver;
    for (driver = 0; driver < 2; ++driver)
    {
        char key[] = "driversROM0";
        u32 id;
        u32 address;
        key[10] = (char)('0' + driver);
        if (cache_find(key) >= 0)
        {
            continue;
        }
        if (!simulated_allocate(8192, 2, &id, &address))
        {
            console_write("Sem espaco na area ROM/cache simulada.\n");
            return;
        }
        if (!cache_insert(key, id))
        {
            simulated_free(id);
            console_write("Tabela hash de cache cheia.\n");
            return;
        }
        console_write("Cache ");
        console_write(key);
        console_write(" carregada em ");
        console_write_hex(address);
        console_putc('\n');
    }
}

static void memory_cache_list(void)
{
    u32 index;
    int found = 0;
    console_write("Cache ROM:\n");
    for (index = 0; index < ALLOCATION_LIMIT; ++index)
    {
        CacheEntry *entry = &cache_entries[index];
        Allocation *allocation;
        if (!entry->active ||
            (allocation = allocation_by_id(entry->allocation_id)) == 0)
        {
            continue;
        }
        found = 1;
        console_write("  ");
        console_write(entry->key);
        console_write(" -> ");
        console_write_hex(allocation->start);
        console_putc('\n');
    }
    if (!found)
    {
        console_write("(cache vazia; use memcache.exe)\n");
    }
}

static int parse_u32(const char *text, u32 *value, const char **end)
{
    u32 result = 0;
    const char *cursor = text;

    while (*cursor == ' ')
    {
        ++cursor;
    }
    if (*cursor < '0' || *cursor > '9')
    {
        return 0;
    }
    while (*cursor >= '0' && *cursor <= '9')
    {
        u32 digit = (u32)(*cursor - '0');
        if (result > (0xFFFFFFFFU - digit) / 10)
        {
            return 0;
        }
        result = result * 10 + digit;
        ++cursor;
    }
    if (*cursor != '\0' && *cursor != ' ')
    {
        return 0;
    }
    *value = result;
    if (end != 0)
    {
        *end = cursor;
    }
    return 1;
}

static int parse_i32(const char *text, int *value)
{
    u32 magnitude;
    const char *end;
    int negative = 0;

    while (*text == ' ')
    {
        ++text;
    }
    if (*text == '-' || *text == '+')
    {
        negative = *text == '-';
        ++text;
    }
    if (!parse_u32(text, &magnitude, &end))
    {
        return 0;
    }
    while (*end == ' ')
    {
        ++end;
    }
    if (*end != '\0' ||
        magnitude > (negative ? 2147483648U : 2147483647U))
    {
        return 0;
    }
    if (negative)
    {
        *value = magnitude == 2147483648U ? (-2147483647 - 1) : -(int)magnitude;
    }
    else
    {
        *value = (int)magnitude;
    }
    return 1;
}

static u32 random_next(void)
{
    u32 low;
    u32 high;
    __asm__ volatile ("rdtsc" : "=a"(low), "=d"(high));
    random_state ^= low + (high << 7) + (random_state << 13);
    random_state = random_state * 1664525U + 1013904223U;
    return random_state;
}

static int rv16_hex_digit(char character)
{
    character = ascii_lower(character);
    if (character >= '0' && character <= '9')
    {
        return character - '0';
    }
    if (character >= 'a' && character <= 'f')
    {
        return character - 'a' + 10;
    }
    return -1;
}

static int rv16_parse_hex(const char *begin, const char *end, u32 *value)
{
    u32 result = 0;
    u32 digits = 0;
    int digit;

    while (begin < end && (*begin == ' ' || *begin == '\t'))
    {
        ++begin;
    }
    while (begin < end && (digit = rv16_hex_digit(*begin)) >= 0)
    {
        if (result > (0xFFFFFFFFU - (u32)digit) / 16)
        {
            return 0;
        }
        result = result * 16 + (u32)digit;
        ++digits;
        ++begin;
    }
    while (begin < end && (*begin == ' ' || *begin == '\t' ||
                            *begin == '\r'))
    {
        ++begin;
    }
    if (digits == 0 || begin != end)
    {
        return 0;
    }
    *value = result;
    return 1;
}

static int rv16_parse_assignment(char *line, u32 *first_address,
                                 u32 *last_address, u32 *value)
{
    char *colon = line;
    char *semicolon;
    char *address_end;
    char *closing_bracket;
    char *range;
    char *separator;
    char *trailing;

    while (*colon != '\0' && *colon != ':')
    {
        ++colon;
    }
    if (*colon == '\0')
    {
        return 0;
    }
    semicolon = colon + 1;
    while (*semicolon != '\0' && *semicolon != ';')
    {
        ++semicolon;
    }
    if (*semicolon == '\0')
    {
        return -1;
    }
    trailing = semicolon + 1;
    while (*trailing == ' ' || *trailing == '\t' || *trailing == '\r')
    {
        ++trailing;
    }
    if (*trailing != '\0' ||
        !rv16_parse_hex(colon + 1, semicolon, value))
    {
        return -1;
    }

    address_end = colon;
    while (address_end > line &&
           (address_end[-1] == ' ' || address_end[-1] == '\t'))
    {
        --address_end;
    }
    while (line < address_end && (*line == ' ' || *line == '\t'))
    {
        ++line;
    }
    if (line < address_end && *line == '[')
    {
        closing_bracket = address_end - 1;
        if (*closing_bracket != ']')
        {
            return -1;
        }
        range = line + 1;
        separator = range;
        while (separator + 1 < closing_bracket &&
               !(separator[0] == '.' && separator[1] == '.'))
        {
            ++separator;
        }
        if (separator + 1 >= closing_bracket ||
            !rv16_parse_hex(range, separator, first_address) ||
            !rv16_parse_hex(separator + 2, closing_bracket, last_address))
        {
            return -1;
        }
    }
    else
    {
        if (!rv16_parse_hex(line, address_end, first_address))
        {
            return -1;
        }
        *last_address = *first_address;
    }
    return *first_address <= *last_address ? 1 : -1;
}

static int rv16_load_program(Rv16 *cpu, const u8 *source, u32 source_size)
{
    u32 offset = 0;
    u32 line_number = 0;
    u32 assignments = 0;

    while (offset < source_size)
    {
        char line[512];
        u32 length = 0;
        u32 first;
        u32 last;
        u32 value;
        u32 address;
        int parsed;

        while (offset < source_size && source[offset] != '\n')
        {
            if (length + 1 >= sizeof(line))
            {
                console_write("Linha MIF muito longa no programa RV16Cm.\n");
                return 0;
            }
            line[length++] = (char)source[offset++];
        }
        if (offset < source_size)
        {
            ++offset;
        }
        line[length] = '\0';
        ++line_number;

        parsed = rv16_parse_assignment(line, &first, &last, &value);
        if (parsed == 0)
        {
            continue;
        }
        if (parsed < 0 || value > 0xFFFF)
        {
            console_write("Atribuicao MIF invalida na linha ");
            console_write_u32(line_number);
            console_putc('\n');
            return 0;
        }
        ++assignments;
        for (address = first;
             address < 1024 && address <= last; ++address)
        {
            cpu->memory[address] = (u16)value;
        }
    }
    if (assignments == 0)
    {
        console_write("Imagem MIF do RV16Cm sem instrucoes validas.\n");
        return 0;
    }
    return 1;
}

static void rv16_get_control(Rv16State state, u16 instruction,
                             Rv16Control *control)
{
    int funct3 = (instruction >> 13) & 0x7;

    memory_zero(control, sizeof(*control));
    switch (state)
    {
    case RV16_FETCH:
        control->instruction_write = 1;
        control->result_source = 2;
        control->alu_source_b = 2;
        control->pc_write = 1;
        break;
    case RV16_DECODE:
        break;
    case RV16_MEMORY_ADDRESS:
        control->alu_source_a = 1;
        control->alu_source_b = 1;
        control->immediate_source = 1;
        break;
    case RV16_MEMORY_READ:
        control->address_source = 1;
        break;
    case RV16_MEMORY_WRITEBACK:
        control->result_source = 1;
        control->register_write = 1;
        break;
    case RV16_MEMORY_WRITE:
        control->address_source = 1;
        control->memory_write = 1;
        break;
    case RV16_EXECUTE_REGISTER:
        control->alu_source_a = 2;
        control->alu_control = funct3;
        break;
    case RV16_ALU_WRITEBACK:
        control->register_write = 1;
        break;
    case RV16_EXECUTE_IMMEDIATE:
        control->alu_source_a = 2;
        control->alu_source_b = 1;
        control->alu_control = funct3;
        break;
    case RV16_BRANCH:
        control->alu_source_a = 1;
        control->alu_source_b = 1;
        control->result_source = 2;
        control->immediate_source = 2;
        control->branch = 1;
        break;
    }
}

static Rv16State rv16_next_state(Rv16State state, u16 instruction)
{
    int op = instruction & 0x3;
    int funct3 = (instruction >> 13) & 0x7;

    switch (state)
    {
    case RV16_FETCH:
        return RV16_DECODE;
    case RV16_DECODE:
        if (op == 0) return RV16_EXECUTE_REGISTER;
        if (op == 1) return RV16_EXECUTE_IMMEDIATE;
        if (op == 2 && (funct3 == 0 || funct3 == 1))
            return RV16_MEMORY_ADDRESS;
        if (op == 3) return RV16_BRANCH;
        return RV16_FETCH;
    case RV16_MEMORY_ADDRESS:
        if (funct3 == 0) return RV16_MEMORY_READ;
        if (funct3 == 1) return RV16_MEMORY_WRITE;
        return RV16_FETCH;
    case RV16_MEMORY_READ:
        return RV16_MEMORY_WRITEBACK;
    case RV16_MEMORY_WRITEBACK:
    case RV16_MEMORY_WRITE:
    case RV16_ALU_WRITEBACK:
    case RV16_BRANCH:
        return RV16_FETCH;
    case RV16_EXECUTE_REGISTER:
    case RV16_EXECUTE_IMMEDIATE:
        return RV16_ALU_WRITEBACK;
    }
    return RV16_FETCH;
}

static u16 rv16_immediate(u16 instruction, int source)
{
    u16 immediate8 =
        (u16)((((instruction >> 8) & 0x1F) << 3) |
              ((instruction >> 2) & 0x7));

    if (source == 2)
    {
        return (u16)((((instruction >> 5) & 0x7) << 8) |
                     (((instruction >> 8) & 0x1F) << 3) |
                     ((instruction >> 2) & 0x7));
    }
    if (source == 1 && (immediate8 & 0x80) != 0)
    {
        return (u16)(immediate8 | 0xFF00);
    }
    return immediate8;
}

static u16 rv16_alu(u16 a, u16 b, int control)
{
    u16 difference;

    switch (control)
    {
    case 0: return (u16)(a + b);
    case 1: return (u16)(a - b);
    case 2: return (u16)(a & b);
    case 3: return (u16)(a | b);
    case 5:
        difference = (u16)(a - b);
        return (difference & 0x8000) != 0 ? 1 : 0;
    default: return 0;
    }
}

static u16 rv16_alu_a(const Rv16 *cpu, int source)
{
    if (source == 1) return 0;
    if (source == 2) return cpu->write_data;
    return cpu->pc;
}

static u16 rv16_alu_b(const Rv16 *cpu, int source,
                      const Rv16Control *control)
{
    if (source == 1)
        return rv16_immediate(cpu->instruction, control->immediate_source);
    if (source == 2) return 2;
    if (source == 0) return cpu->operand_b;
    return 0;
}

static u16 rv16_result(const Rv16 *cpu, int source, u16 alu_result)
{
    if (source == 1) return cpu->data;
    if (source == 2) return alu_result;
    if (source == 3) return 0;
    return cpu->alu_out;
}

static void rv16_clock(Rv16 *cpu)
{
    Rv16Control control;
    Rv16Control falling_control;
    u16 alu_a;
    u16 alu_b;
    u16 alu_result;
    u16 result;
    u16 old_instruction = cpu->instruction;
    u16 next_pc;
    u16 next_instruction;
    u16 next_data;
    u16 next_write_data;
    u16 next_operand_b;
    u16 next_alu_out;
    u16 falling_alu_result;
    u16 falling_result;
    u16 falling_address;
    Rv16State next_state;
    u32 destination = (old_instruction >> 5) & 0x7;

    rv16_get_control(cpu->state, old_instruction, &control);
    alu_a = rv16_alu_a(cpu, control.alu_source_a);
    alu_b = rv16_alu_b(cpu, control.alu_source_b, &control);
    alu_result = rv16_alu(alu_a, alu_b, control.alu_control);
    result = rv16_result(cpu, control.result_source, alu_result);

    next_pc = cpu->pc;
    if (control.pc_write || (control.branch && alu_result != 0))
        next_pc = result;
    next_instruction = control.instruction_write ?
                           cpu->read_data : cpu->instruction;
    next_data = cpu->read_data;
    next_write_data = cpu->registers[(old_instruction >> 5) & 0x7];
    next_operand_b = cpu->registers[(old_instruction >> 2) & 0x7];
    next_alu_out = alu_result;
    next_state = rv16_next_state(cpu->state, old_instruction);

    if (control.register_write)
        cpu->registers[destination] = destination == 0 ? 0 : result;
    cpu->pc = next_pc;
    cpu->instruction = next_instruction;
    cpu->data = next_data;
    cpu->write_data = next_write_data;
    cpu->operand_b = next_operand_b;
    cpu->alu_out = next_alu_out;
    cpu->state = next_state;

    rv16_get_control(cpu->state, cpu->instruction, &falling_control);
    alu_a = rv16_alu_a(cpu, falling_control.alu_source_a);
    alu_b = rv16_alu_b(cpu, falling_control.alu_source_b,
                       &falling_control);
    falling_alu_result = rv16_alu(alu_a, alu_b,
                                  falling_control.alu_control);
    falling_result = rv16_result(cpu, falling_control.result_source,
                                 falling_alu_result);
    falling_address = falling_control.address_source ?
                          falling_result : cpu->pc;
    if (falling_control.memory_write)
        cpu->memory[(falling_address >> 1) & 0x03FF] = cpu->write_data;
    cpu->read_data = cpu->memory[(falling_address >> 1) & 0x03FF];
    ++cpu->cycles;
}

static void rv16_write_hex16(u16 value)
{
    static const char digits[] = "0123456789ABCDEF";
    int shift;

    for (shift = 12; shift >= 0; shift -= 4)
        console_putc(digits[(value >> shift) & 0x0F]);
}

static void run_rv16_simulator(const char *arguments)
{
    Rv16 cpu;
    u32 fetched = 0;
    u32 index;
    u32 program_size = (u32)rv16_program_end - (u32)rv16_program_start;
    const u8 *program_source = rv16_program_start;
    const char *program_name = "program.mif embutida";
    char file_name[MINISO_FS_NAME_LENGTH];

    while (*arguments == ' ')
    {
        ++arguments;
    }
    if (*arguments != '\0')
    {
        MinisoFsEntry entry;
        u32 name_length = 0;
        u32 cursor = 0;
        u32 bytes_read;

        while (arguments[cursor] != '\0' && arguments[cursor] != ' ')
        {
            if (name_length + 1 >= sizeof(file_name))
            {
                console_write("Nome MIF muito longo.\n");
                return;
            }
            file_name[name_length] = arguments[cursor];
            ++name_length;
            ++cursor;
        }
        while (arguments[cursor] == ' ')
        {
            ++cursor;
        }
        if (arguments[cursor] != '\0')
        {
            console_write("Uso: rv16cm [arquivo.mif]\n");
            return;
        }
        file_name[name_length] = '\0';
        if (file_name[0] == '\0')
        {
            console_write("Informe o nome do arquivo MIF.\n");
            return;
        }
        if (!storage_available ||
            !miniso_storage_find(current_directory, file_name, &entry) ||
            entry.directory)
        {
            console_write("Arquivo MIF nao encontrado no diretorio atual.\n");
            return;
        }
        if (entry.size > sizeof(rv16_source_buffer))
        {
            console_write("Arquivo MIF excede o limite de 64 KiB.\n");
            return;
        }
        if (!miniso_storage_read(current_directory, file_name,
                                 rv16_source_buffer,
                                 sizeof(rv16_source_buffer), &bytes_read) ||
            bytes_read != entry.size)
        {
            storage_error("Leitura do arquivo MIF");
            return;
        }
        program_source = rv16_source_buffer;
        program_size = bytes_read;
        program_name = file_name;
    }

    memory_zero(&cpu, sizeof(cpu));
    cpu.state = RV16_FETCH;
    if (!rv16_load_program(&cpu, program_source, program_size))
    {
        return;
    }
    cpu.read_data = cpu.memory[0];
    console_write("Simulador C do RV16Cm - imagem ");
    console_write(program_name);
    console_write(" (");
    console_write_u32(program_size);
    console_write(" bytes).\n");
    console_write("Executando ate 20 buscas de instrucao.\n");

    while (fetched < 20)
    {
        if (cpu.state == RV16_FETCH)
        {
            ++fetched;
            console_write("FETCH ");
            if (fetched < 10) console_putc('0');
            console_write_u32(fetched);
            console_write(" PC=");
            rv16_write_hex16(cpu.pc);
            console_write(" Instr=");
            rv16_write_hex16(cpu.read_data);
            console_putc('\n');
        }
        rv16_clock(&cpu);
    }
    console_write("Ciclos: ");
    console_write_u32(cpu.cycles);
    console_write("  PC final: ");
    rv16_write_hex16(cpu.pc);
    console_write("\nRegistradores:");
    for (index = 0; index < 8; ++index)
    {
        console_write(" R");
        console_write_u32(index);
        console_putc('=');
        rv16_write_hex16(cpu.registers[index]);
    }
    console_putc('\n');
}

static void console_clear(void)
{
    u16 row;

    serial_clear();
    for (row = 0; row < VGA_HEIGHT; ++row)
    {
        clear_row(row);
    }
    cursor_x = 0;
    cursor_y = 0;
}

static int keyboard_pop_scan_code(u8 *scan_code)
{
    u8 tail = keyboard_scan_tail;

    if (tail == keyboard_scan_head)
    {
        return 0;
    }
    *scan_code = keyboard_scan_queue[tail];
    keyboard_scan_tail = (u8)((tail + 1) & 0x7F);
    return 1;
}

static char keyboard_translate_scan_code(u8 scan_code)
{
    static const char normal[128] =
    {
        [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4',
        [0x06] = '5', [0x07] = '6', [0x08] = '7', [0x09] = '8',
        [0x0A] = '9', [0x0B] = '0', [0x0C] = '-', [0x0D] = '=',
        [0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r',
        [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
        [0x18] = 'o', [0x19] = 'p', [0x1A] = '[', [0x1B] = ']',
        [0x1E] = 'a', [0x1F] = 's', [0x20] = 'd', [0x21] = 'f',
        [0x22] = 'g', [0x23] = 'h', [0x24] = 'j', [0x25] = 'k',
        [0x26] = 'l', [0x27] = ';', [0x28] = '\'', [0x29] = '`',
        [0x2B] = '\\', [0x2C] = 'z', [0x2D] = 'x', [0x2E] = 'c',
        [0x2F] = 'v', [0x30] = 'b', [0x31] = 'n', [0x32] = 'm',
        [0x33] = ',', [0x34] = '.', [0x35] = '/', [0x39] = ' '
    };
    static const char shifted[128] =
    {
        [0x02] = '!', [0x03] = '@', [0x04] = '#', [0x05] = '$',
        [0x06] = '%', [0x07] = '^', [0x08] = '&', [0x09] = '*',
        [0x0A] = '(', [0x0B] = ')', [0x0C] = '_', [0x0D] = '+',
        [0x10] = 'Q', [0x11] = 'W', [0x12] = 'E', [0x13] = 'R',
        [0x14] = 'T', [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I',
        [0x18] = 'O', [0x19] = 'P', [0x1A] = '{', [0x1B] = '}',
        [0x1E] = 'A', [0x1F] = 'S', [0x20] = 'D', [0x21] = 'F',
        [0x22] = 'G', [0x23] = 'H', [0x24] = 'J', [0x25] = 'K',
        [0x26] = 'L', [0x27] = ':', [0x28] = '"', [0x29] = '~',
        [0x2B] = '|', [0x2C] = 'Z', [0x2D] = 'X', [0x2E] = 'C',
        [0x2F] = 'V', [0x30] = 'B', [0x31] = 'N', [0x32] = 'M',
        [0x33] = '<', [0x34] = '>', [0x35] = '?', [0x39] = ' '
    };
    u8 key;

    if (scan_code == 0xE0)
    {
        keyboard_extended_prefix = 1;
        return '\0';
    }
    if (keyboard_extended_prefix)
    {
        keyboard_extended_prefix = 0;
        return '\0';
    }
    if (scan_code == 0x2A || scan_code == 0x36)
    {
        keyboard_shift_pressed = 1;
        return '\0';
    }
    if (scan_code == 0xAA || scan_code == 0xB6)
    {
        keyboard_shift_pressed = 0;
        return '\0';
    }
    if ((scan_code & 0x80) != 0)
    {
        return '\0';
    }
    if (scan_code == 0x1C)
    {
        return '\n';
    }
    if (scan_code == 0x0E)
    {
        return '\b';
    }
    key = scan_code & 0x7F;
    return keyboard_shift_pressed ? shifted[key] : normal[key];
}

static int keyboard_try_read_char(char *character)
{
    u8 scan_code;

    if (serial_try_read_char(character))
    {
        return 1;
    }
    if (keyboard_scan_overflow)
    {
        keyboard_scan_overflow = 0;
        console_write("Teclado: buffer cheio; algumas teclas foram descartadas.\n");
    }
    while (keyboard_pop_scan_code(&scan_code))
    {
        *character = keyboard_translate_scan_code(scan_code);
        if (*character != '\0')
        {
            return 1;
        }
    }
    return 0;
}

static void serial_initialize(void)
{
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x80);
    outb(0x3F8, 0x03);
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x03);
    outb(0x3FA, 0xC1);
    outb(0x3FC, 0x0B);
}

static void serial_write_raw(u8 character)
{
    u32 timeout = 100000;
    while ((inb(0x3FD) & 0x20) == 0 && timeout != 0)
    {
        --timeout;
    }
    if (timeout != 0)
    {
        outb(0x3F8, character);
    }
}

static void serial_write_char(char character)
{
    if (character == '\n')
    {
        serial_write_raw('\r');
        serial_write_raw('\n');
    }
    else if (character == '\b')
    {
        serial_write_raw('\b');
        serial_write_raw(' ');
        serial_write_raw('\b');
    }
    else
    {
        serial_write_raw((u8)character);
    }
}

static void serial_clear(void)
{
    serial_write_raw(0x1B);
    serial_write_raw('[');
    serial_write_raw('2');
    serial_write_raw('J');
    serial_write_raw(0x1B);
    serial_write_raw('[');
    serial_write_raw('H');
}

static int serial_try_read_char(char *character)
{
    u8 received;

    if ((inb(0x3FD) & 0x01) == 0)
    {
        return 0;
    }
    received = inb(0x3F8);
    if (received == '\r' || received == '\n')
    {
        *character = '\n';
        return 1;
    }
    if (received == '\b' || received == 0x7F)
    {
        *character = '\b';
        return 1;
    }
    if (received >= 0x20 && received <= 0x7E)
    {
        *character = (char)received;
        return 1;
    }
    return 0;
}

static char keyboard_read_char(void)
{
    char character;

    for (;;)
    {
        if (keyboard_try_read_char(&character))
        {
            return character;
        }
        __asm__ volatile ("sti; hlt" : : : "memory");
    }
}

static void read_line(char *buffer, u32 capacity)
{
    u32 length = 0;

    for (;;)
    {
        char character = keyboard_read_char();
        if (character == '\n')
        {
            console_putc('\n');
            buffer[length] = '\0';
            return;
        }
        if (character == '\b')
        {
            if (length != 0)
            {
                --length;
                console_putc('\b');
            }
            continue;
        }
        if ((u8)character < 0x20 || (u8)character > 0x7E)
        {
            continue;
        }
        if (length + 1 < capacity)
        {
            buffer[length++] = character;
            console_putc(character);
        }
    }
}

static char ascii_lower(char character)
{
    if (character >= 'A' && character <= 'Z')
    {
        return (char)(character - 'A' + 'a');
    }
    return character;
}

static int command_is(const char *input, const char *expected)
{
    while (*input != '\0' && *expected != '\0')
    {
        if (ascii_lower(*input++) != *expected++)
        {
            return 0;
        }
    }
    return *input == '\0' && *expected == '\0';
}

static void scheduler_yield(void)
{
    context_switch(&scheduler_task_contexts[scheduler_current_task],
                   &scheduler_main_context);
}

static void scheduler_task_returned(void)
{
    scheduler_running = 0;
    context_switch(&scheduler_task_contexts[scheduler_current_task],
                   &scheduler_main_context);
    for (;;)
    {
        __asm__ volatile ("cli; hlt");
    }
}

static void scheduler_task_one(void)
{
    while (scheduler_running)
    {
        console_write("Tarefa 1\n");
        timer_wait(100);
        scheduler_yield();
    }
    scheduler_task_returned();
}

static void scheduler_task_two(void)
{
    while (scheduler_running)
    {
        console_write("Tarefa 2\n");
        timer_wait(100);
        scheduler_yield();
    }
    scheduler_task_returned();
}

static void scheduler_preemptive_task_one(void)
{
    while (scheduler_preemptive_running)
    {
        console_write("Tarefa preemptiva 1\n");
        timer_wait(100);
    }
    for (;;)
    {
        __asm__ volatile ("hlt");
    }
}

static void scheduler_preemptive_task_two(void)
{
    while (scheduler_preemptive_running)
    {
        console_write("Tarefa preemptiva 2\n");
        timer_wait(100);
    }
    for (;;)
    {
        __asm__ volatile ("hlt");
    }
}

static void scheduler_preemptive_task_returned(void)
{
    scheduler_preemptive_running = 0;
    for (;;)
    {
        __asm__ volatile ("hlt");
    }
}

static int scheduler_prepare_stacks(void)
{
    u32 first_page;
    u32 second_page;

    scheduler_task_stacks[0] = scheduler_fallback_stacks[0];
    scheduler_task_stacks[1] = scheduler_fallback_stacks[1];
    first_page = physical_memory_allocate_page();
    second_page = physical_memory_allocate_page();
    if (first_page == 0 || second_page == 0)
    {
        if (first_page != 0)
        {
            physical_memory_release_page(first_page);
        }
        if (second_page != 0)
        {
            physical_memory_release_page(second_page);
        }
        return 0;
    }

    scheduler_task_stacks[0] = (u32 *)first_page;
    scheduler_task_stacks[1] = (u32 *)second_page;
    return 1;
}

static void scheduler_initialize_context(SchedulerContext *context,
                                         u32 *stack, void (*entry)(void))
{
    u32 *top = stack + 1024;
    top = (u32 *)((u32)top & ~0x0F);
    *--top = (u32)scheduler_task_returned;
    *--top = (u32)entry;
    *--top = 0;
    *--top = 0;
    *--top = 0;
    *--top = 0;
    context->stack_pointer = (u32)top;
}

static void scheduler_initialize_interrupt_context(
    SchedulerContext *context, u32 *stack, void (*entry)(void))
{
    u32 *top = stack + 1024;
    top = (u32 *)((u32)top & ~0x0F);
    *--top = (u32)scheduler_preemptive_task_returned;
    *--top = 0x202;
    *--top = 0x08;
    *--top = (u32)entry;
    *--top = 0;
    *--top = 0;
    *--top = 0;
    *--top = 0;
    *--top = 0;
    *--top = 0;
    *--top = 0;
    *--top = 0;
    context->interrupt_stack = (u32)top;
}

static void run_preemptive_scheduler(int start)
{
    if (start)
    {
        if (scheduler_preemptive_running)
        {
            console_write("O escalonador preemptivo ja esta ativo.\n");
            return;
        }
        scheduler_initialize_interrupt_context(
            &scheduler_task_contexts[0], scheduler_task_stacks[0],
            scheduler_preemptive_task_one);
        scheduler_initialize_interrupt_context(
            &scheduler_task_contexts[1], scheduler_task_stacks[1],
            scheduler_preemptive_task_two);
        scheduler_current_slot = 0;
        scheduler_quantum = 0;
        scheduler_preemptive_running = 1;
        console_write("Escalonador preemptivo iniciado; use sched stop para parar.\n");
        return;
    }

    if (!scheduler_preemptive_running)
    {
        console_write("O escalonador preemptivo nao esta ativo.\n");
        return;
    }
    scheduler_preemptive_running = 0;
    console_write("Escalonador preemptivo parado.\n");
}

static void run_scheduler(const char *arguments)
{
    static void (*const entries[2])(void) = {
        scheduler_task_one,
        scheduler_task_two
    };
    u32 dispatch_limit = 6;
    u32 dispatches;
    u32 index;
    const char *end;

    while (*arguments == ' ')
    {
        ++arguments;
    }
    if (command_is(arguments, "start"))
    {
        run_preemptive_scheduler(1);
        return;
    }
    if (command_is(arguments, "stop"))
    {
        run_preemptive_scheduler(0);
        return;
    }
    if (scheduler_preemptive_running)
    {
        console_write("Pare o escalonador preemptivo antes de usar trocas limitadas.\n");
        return;
    }
    if (*arguments != '\0')
    {
        if (!parse_u32(arguments, &dispatch_limit, &end))
        {
            console_write("Uso: sched [trocas 1..100]\n");
            return;
        }
        while (*end == ' ')
        {
            ++end;
        }
        if (*end != '\0' || dispatch_limit == 0 || dispatch_limit > 100)
        {
            console_write("Numero de trocas invalido (use 1..100).\n");
            return;
        }
    }

    for (index = 0; index < 2; ++index)
    {
        scheduler_initialize_context(&scheduler_task_contexts[index],
                                    scheduler_task_stacks[index],
                                    entries[index]);
    }
    scheduler_running = 1;
    console_write("Escalonador cooperativo: ");
    console_write_u32(dispatch_limit);
    console_write(" trocas.\n");
    for (dispatches = 0; dispatches < dispatch_limit; ++dispatches)
    {
        scheduler_current_task = dispatches & 1;
        context_switch(&scheduler_main_context,
                       &scheduler_task_contexts[scheduler_current_task]);
    }
    scheduler_running = 0;
    console_write("Escalonador cooperativo finalizado.\n");
}

static void run_sleep(const char *arguments)
{
    u32 seconds;
    const char *end;

    if (!parse_u32(arguments, &seconds, &end))
    {
        console_write("Uso: sleep <segundos 1..3600>\n");
        return;
    }
    while (*end == ' ')
    {
        ++end;
    }
    if (*end != '\0' || seconds == 0 || seconds > 3600)
    {
        console_write("Duracao invalida (use 1..3600 segundos).\n");
        return;
    }
    timer_wait(seconds * 100);
    console_write("Espera concluida.\n");
}

static void show_uptime(void)
{
    u32 ticks = timer_ticks;
    u32 centiseconds = ticks % 100;

    console_write("Tempo desde a inicializacao: ");
    console_write_u32(ticks / 100);
    console_putc('.');
    if (centiseconds < 10)
    {
        console_putc('0');
    }
    console_write_u32(centiseconds);
    console_write(" s\n");
}

static void print_help(void)
{
    console_write("Comandos portados:\n");
    console_write("  help, about, versao, hora, uptime, sleep, sched [trocas|start|stop]\n");
    console_write("  menu (atalhos em texto), rv16cm [arquivo.mif], clear, reboot, halt\n");
    console_write("  mem, mem.exe, memex, alloc <bytes> [c|u|r], free <id>\n");
    console_write("  physmem - alocador de paginas fisicas do kernel\n");
    console_write("  paging - estado da paginacao i386\n");
    console_write("  free.exe, memmaker, memcache.exe, listacache.exe\n");
    console_write("  calc (expressoes), calcasm, rv16cm, adivinha.exe, cobra.exe\n");
    console_write("  minas, pong, tetris, defrag\n");
    console_write("  vfs, vdir, vcd, vmd, vnew, vwrite, vtype, vren, vdel\n");
    console_write("  vcopy, vmove, dir, md, md.., editor <arquivo>\n");
    console_write("A interface grafica SDL e independente, em GUI/main.cpp.\n");
}

typedef struct
{
    const char *cursor;
    int invalid;
} CalculatorParser;

static void calculator_skip_spaces(CalculatorParser *parser)
{
    while (*parser->cursor == ' ' || *parser->cursor == '\t')
    {
        ++parser->cursor;
    }
}

static int calculator_value_in_range(long long value)
{
    return value >= -2147483648LL && value <= 2147483647LL;
}

static long long calculator_parse_expression(CalculatorParser *parser);

static long long calculator_parse_value(CalculatorParser *parser)
{
    long long value = 0;
    char operation;
    const char *digits;

    calculator_skip_spaces(parser);
    if (*parser->cursor == '+' || *parser->cursor == '-')
    {
        operation = *parser->cursor++;
        value = calculator_parse_value(parser);
        if (parser->invalid)
        {
            return 0;
        }
        return operation == '-' ? -value : value;
    }
    if (*parser->cursor == '(')
    {
        ++parser->cursor;
        value = calculator_parse_expression(parser);
        calculator_skip_spaces(parser);
        if (*parser->cursor != ')')
        {
            parser->invalid = 1;
            return 0;
        }
        ++parser->cursor;
        return value;
    }

    digits = parser->cursor;
    while (*parser->cursor >= '0' && *parser->cursor <= '9')
    {
        u32 digit = (u32)(*parser->cursor - '0');
        if (value > (2147483648LL - digit) / 10)
        {
            parser->invalid = 1;
            return 0;
        }
        value = value * 10 + digit;
        ++parser->cursor;
    }
    if (parser->cursor == digits)
    {
        parser->invalid = 1;
        return 0;
    }
    return value;
}

static long long calculator_parse_term(CalculatorParser *parser)
{
    long long value = calculator_parse_value(parser);

    while (!parser->invalid)
    {
        char operation;
        long long right;

        calculator_skip_spaces(parser);
        operation = *parser->cursor;
        if (operation != '*' && operation != '/')
        {
            break;
        }
        ++parser->cursor;
        right = calculator_parse_value(parser);
        if (parser->invalid || !calculator_value_in_range(value) ||
            !calculator_value_in_range(right))
        {
            parser->invalid = 1;
            return 0;
        }
        if (operation == '/' && right == 0)
        {
            parser->invalid = 1;
            return 0;
        }
        if (operation == '/' && value == -2147483648LL && right == -1)
        {
            parser->invalid = 1;
            return 0;
        }
        value = operation == '*' ? value * right :
                (int)value / (int)right;
        if (!calculator_value_in_range(value))
        {
            parser->invalid = 1;
            return 0;
        }
    }
    return value;
}

static long long calculator_parse_expression(CalculatorParser *parser)
{
    long long value = calculator_parse_term(parser);

    while (!parser->invalid)
    {
        char operation;
        long long right;

        calculator_skip_spaces(parser);
        operation = *parser->cursor;
        if (operation != '+' && operation != '-')
        {
            break;
        }
        ++parser->cursor;
        right = calculator_parse_term(parser);
        if (parser->invalid || !calculator_value_in_range(value) ||
            !calculator_value_in_range(right))
        {
            parser->invalid = 1;
            return 0;
        }
        value = operation == '+' ? value + right : value - right;
        if (!calculator_value_in_range(value))
        {
            parser->invalid = 1;
            return 0;
        }
    }
    return value;
}

int calculator_evaluate(const char *expression, long long *result)
{
    CalculatorParser parser;
    parser.cursor = expression;
    parser.invalid = 0;
    *result = calculator_parse_expression(&parser);
    calculator_skip_spaces(&parser);
    return !parser.invalid && *parser.cursor == '\0' &&
           calculator_value_in_range(*result);
}

static void run_calculator(int use_assembly)
{
    char expression[80];
    char *cursor;
    char *operator;
    char operation;
    int left;
    int right;
    long long result;

    if (!use_assembly)
    {
        console_write("Expressao inteira (ex: (12 + 3) * 2): ");
        read_line(expression, sizeof(expression));
        if (!calculator_evaluate(expression, &result))
        {
            console_write("Expressao invalida, divisao por zero ou overflow de 32 bits.\n");
            return;
        }
        console_write("Resultado: ");
        console_write_i32((int)result);
        console_putc('\n');
        return;
    }

    console_write("Expressao (ex: 12 + 3): ");
    read_line(expression, sizeof(expression));
    cursor = expression;
    while (*cursor == ' ')
    {
        ++cursor;
    }

    {
        char *number_start = cursor;
        if (*cursor == '-' || *cursor == '+')
        {
            ++cursor;
        }
        while (*cursor >= '0' && *cursor <= '9')
        {
            ++cursor;
        }
        if (cursor == number_start ||
            (cursor == number_start + 1 &&
             (*number_start == '-' || *number_start == '+')))
        {
            console_write("Numero invalido.\n");
            return;
        }
        if (*cursor != '\0')
        {
            char saved = *cursor;
            *cursor = '\0';
            if (!parse_i32(number_start, &left))
            {
                console_write("Numero fora do intervalo de 32 bits.\n");
                return;
            }
            *cursor = saved;
        }
        else
        {
            if (!parse_i32(number_start, &left))
            {
                console_write("Numero invalido.\n");
                return;
            }
            console_write("Use: numero operador numero.\n");
            return;
        }
    }

    while (*cursor == ' ')
    {
        ++cursor;
    }
    operator = cursor;
    while (*cursor != '\0' && *cursor != ' ')
    {
        ++cursor;
    }
    if (*cursor == '\0')
    {
        console_write("Use: numero operador numero.\n");
        return;
    }
    {
        u32 operator_length = (u32)(cursor - operator);
        if (operator_length == 1)
        {
            operation = *operator;
        }
        else if (operator_length == 3 && ascii_lower(operator[0]) == 'a' &&
                 ascii_lower(operator[1]) == 'd' &&
                 ascii_lower(operator[2]) == 'd')
        {
            operation = '+';
        }
        else if (operator_length == 3 && ascii_lower(operator[0]) == 's' &&
                 ascii_lower(operator[1]) == 'u' &&
                 ascii_lower(operator[2]) == 'b')
        {
            operation = '-';
        }
        else if (operator_length == 3 && ascii_lower(operator[0]) == 'm' &&
                 ascii_lower(operator[1]) == 'u' &&
                 ascii_lower(operator[2]) == 'l')
        {
            operation = '*';
        }
        else if (operator_length == 3 && ascii_lower(operator[0]) == 'd' &&
                 ascii_lower(operator[1]) == 'i' &&
                 ascii_lower(operator[2]) == 'v')
        {
            operation = '/';
        }
        else
        {
            console_write("Operador invalido; use + - * / ou add/sub/mul/div.\n");
            return;
        }
    }
    while (*cursor == ' ')
    {
        ++cursor;
    }
    if (!parse_i32(cursor, &right))
    {
        console_write("Segundo numero invalido.\n");
        return;
    }

    switch (operation)
    {
    case '+': result = (long long)left + right; break;
    case '-': result = (long long)left - right; break;
    case '*': result = (long long)left * right; break;
    case '/':
        if (right == 0)
        {
            console_write("Divisao por zero.\n");
            return;
        }
        result = left == (-2147483647 - 1) && right == -1 ?
                     2147483648LL : left / right;
        break;
    default:
        console_write("Operador invalido; use + - * /.\n");
        return;
    }
    if (result > 2147483647LL || result < -2147483648LL)
    {
        console_write("Overflow: resultado fora do intervalo de 32 bits.\n");
        return;
    }
    if (use_assembly)
    {
        result = calcasm_asm(left, right, operation);
    }
    console_write("Resultado: ");
    console_write_i32((int)result);
    console_putc('\n');
}

static void run_guess_game(void)
{
    u32 secret = random_next() % 100 + 1;
    u32 attempt;
    char input[32];

    console_write("Adivinhe o numero de 1 a 100 em ate 10 tentativas.\n");
    for (attempt = 1; attempt <= 10; ++attempt)
    {
        u32 guess;
        console_write("Tentativa ");
        console_write_u32(attempt);
        console_write("/10: ");
        read_line(input, sizeof(input));
        if (!parse_u32(input, &guess, 0) || guess < 1 || guess > 100)
        {
            console_write("Digite um numero entre 1 e 100.\n");
            --attempt;
            continue;
        }
        if (guess == secret)
        {
            console_write("Acertou!\n");
            return;
        }
        console_write(guess < secret ? "Mais alto.\n" : "Mais baixo.\n");
    }
    console_write("Fim de jogo. O numero era ");
    console_write_u32(secret);
    console_putc('\n');
}

static void minesweeper_place_mines(u8 mines[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
                                    u8 adjacent[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
                                    u32 safe_row, u32 safe_column)
{
    u32 placed = 0;
    u32 row;
    u32 column;

    while (placed < MINESWEEPER_MINES)
    {
        row = random_next() % MINESWEEPER_HEIGHT;
        column = random_next() % MINESWEEPER_WIDTH;
        if (mines[row][column] ||
            (row + 1 >= safe_row && row <= safe_row + 1 &&
             column + 1 >= safe_column && column <= safe_column + 1))
        {
            continue;
        }
        mines[row][column] = 1;
        ++placed;
    }

    for (row = 0; row < MINESWEEPER_HEIGHT; ++row)
    {
        for (column = 0; column < MINESWEEPER_WIDTH; ++column)
        {
            int dy;
            int dx;
            u8 count = 0;

            for (dy = -1; dy <= 1; ++dy)
            {
                for (dx = -1; dx <= 1; ++dx)
                {
                    int next_row = (int)row + dy;
                    int next_column = (int)column + dx;
                    if (next_row >= 0 && next_row < MINESWEEPER_HEIGHT &&
                        next_column >= 0 && next_column < MINESWEEPER_WIDTH &&
                        mines[next_row][next_column])
                    {
                        ++count;
                    }
                }
            }
            adjacent[row][column] = count;
        }
    }
}

static void clear_game_buffer(u8 *buffer, u32 length)
{
    volatile u8 *destination = buffer;
    while (length != 0)
    {
        *destination++ = 0;
        --length;
    }
}

static void minesweeper_draw(
    const u8 mines[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
    const u8 adjacent[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
    const u8 revealed[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
    const u8 flagged[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
    int show_mines)
{
    u32 row;
    u32 column;

    console_clear();
    console_write("Campo Minado 9x9 - r <linha> <coluna> revela, f marca, q sai\n\n");
    console_write("   1 2 3 4 5 6 7 8 9\n");
    for (row = 0; row < MINESWEEPER_HEIGHT; ++row)
    {
        console_putc('1' + row);
        console_write("  ");
        for (column = 0; column < MINESWEEPER_WIDTH; ++column)
        {
            char cell = '#';
            if (flagged[row][column] && !revealed[row][column])
            {
                cell = 'F';
            }
            else if (revealed[row][column])
            {
                if (mines[row][column])
                {
                    cell = '*';
                }
                else if (adjacent[row][column] != 0)
                {
                    cell = '0' + adjacent[row][column];
                }
                else
                {
                    cell = '.';
                }
            }
            else if (show_mines && mines[row][column])
            {
                cell = '*';
            }
            console_putc(cell);
            console_putc(' ');
        }
        console_putc('\n');
    }
}

static int minesweeper_reveal(
    u8 mines[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
    u8 adjacent[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
    u8 revealed[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
    u8 flagged[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH],
    u32 row, u32 column, int *initialized, u32 *revealed_count)
{
    u8 queue[MINESWEEPER_HEIGHT * MINESWEEPER_WIDTH];
    u32 head = 0;
    u32 tail = 0;
    int dy;
    int dx;

    if (flagged[row][column] || revealed[row][column])
    {
        return 0;
    }
    if (!*initialized)
    {
        minesweeper_place_mines(mines, adjacent, row, column);
        *initialized = 1;
    }
    if (mines[row][column])
    {
        for (dy = 0; dy < MINESWEEPER_HEIGHT; ++dy)
        {
            for (dx = 0; dx < MINESWEEPER_WIDTH; ++dx)
            {
                if (mines[dy][dx])
                {
                    revealed[dy][dx] = 1;
                }
            }
        }
        return -1;
    }

    revealed[row][column] = 1;
    ++*revealed_count;
    if (adjacent[row][column] == 0)
    {
        queue[tail++] = (u8)(row * MINESWEEPER_WIDTH + column);
    }
    while (head < tail)
    {
        u8 position = queue[head++];
        u32 current_row = position / MINESWEEPER_WIDTH;
        u32 current_column = position % MINESWEEPER_WIDTH;

        for (dy = -1; dy <= 1; ++dy)
        {
            for (dx = -1; dx <= 1; ++dx)
            {
                int next_row = (int)current_row + dy;
                int next_column = (int)current_column + dx;

                if (next_row < 0 || next_row >= MINESWEEPER_HEIGHT ||
                    next_column < 0 || next_column >= MINESWEEPER_WIDTH ||
                    revealed[next_row][next_column] ||
                    flagged[next_row][next_column] ||
                    mines[next_row][next_column])
                {
                    continue;
                }
                revealed[next_row][next_column] = 1;
                ++*revealed_count;
                if (adjacent[next_row][next_column] == 0)
                {
                    queue[tail++] = (u8)(next_row * MINESWEEPER_WIDTH +
                                         next_column);
                }
            }
        }
    }
    return *revealed_count == MINESWEEPER_WIDTH * MINESWEEPER_HEIGHT -
                                  MINESWEEPER_MINES ? 1 : 0;
}

static void run_minesweeper(void)
{
    u8 mines[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH];
    u8 adjacent[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH];
    u8 revealed[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH];
    u8 flagged[MINESWEEPER_HEIGHT][MINESWEEPER_WIDTH];
    u32 revealed_count = 0;
    int initialized = 0;
    int show_mines = 0;
    char input[32];

    clear_game_buffer(&mines[0][0], sizeof(mines));
    clear_game_buffer(&adjacent[0][0], sizeof(adjacent));
    clear_game_buffer(&revealed[0][0], sizeof(revealed));
    clear_game_buffer(&flagged[0][0], sizeof(flagged));

    for (;;)
    {
        u32 row;
        u32 column;
        const char *cursor;
        const char *end;
        int result;
        char action;

        minesweeper_draw(mines, adjacent, revealed, flagged, show_mines);
        console_write("Acao: ");
        read_line(input, sizeof(input));
        if (command_is(input, "q"))
        {
            return;
        }
        action = ascii_lower(input[0]);
        if ((action != 'r' && action != 'f') || input[1] != ' ')
        {
            console_write("Use r <linha> <coluna>, f <linha> <coluna> ou q.\n");
            timer_wait(100);
            continue;
        }
        cursor = input + 1;
        while (*cursor == ' ')
        {
            ++cursor;
        }
        if (!parse_u32(cursor, &row, &end))
        {
            console_write("Linha invalida.\n");
            timer_wait(100);
            continue;
        }
        cursor = end;
        while (*cursor == ' ')
        {
            ++cursor;
        }
        if (!parse_u32(cursor, &column, &end) || *end != '\0' ||
            row < 1 || row > MINESWEEPER_HEIGHT ||
            column < 1 || column > MINESWEEPER_WIDTH)
        {
            console_write("Coordenada invalida; use linhas e colunas de 1 a 9.\n");
            timer_wait(100);
            continue;
        }
        --row;
        --column;
        if (action == 'f')
        {
            if (!revealed[row][column])
            {
                flagged[row][column] = !flagged[row][column];
            }
            continue;
        }
        result = minesweeper_reveal(mines, adjacent, revealed, flagged,
                                    row, column, &initialized,
                                    &revealed_count);
        if (result != 0)
        {
            show_mines = 1;
            minesweeper_draw(mines, adjacent, revealed, flagged, show_mines);
            console_write(result > 0 ? "Vitoria! Todas as casas seguras foram reveladas.\n" :
                                       "Explodiu! Voce encontrou uma mina.\n");
            return;
        }
    }
}

static void pong_draw(int player_y, int computer_y, int ball_x, int ball_y,
                      u32 player_score, u32 computer_score)
{
    int row;
    int column;

    console_clear();
    console_write("Pong contra o computador - w/s move, q sai\n");
    console_write("Placar: voce ");
    console_write_u32(player_score);
    console_write(" - ");
    console_write_u32(computer_score);
    console_write(" computador\n");
    for (row = 0; row < 18; ++row)
    {
        for (column = 0; column < 60; ++column)
        {
            char cell = ' ';
            if (row == 0 || row == 17)
            {
                cell = '-';
            }
            else if ((column == 2 && row >= player_y - 1 &&
                      row <= player_y + 1) ||
                     (column == 57 && row >= computer_y - 1 &&
                      row <= computer_y + 1))
            {
                cell = '|';
            }
            else if (column == ball_x && row == ball_y)
            {
                cell = 'O';
            }
            console_putc(cell);
        }
        console_putc('\n');
    }
}

static void run_pong(void)
{
    int player_y = 9;
    int computer_y = 9;
    int ball_x = 30;
    int ball_y = 9;
    int ball_dx = random_next() & 1 ? 1 : -1;
    int ball_dy = (int)(random_next() % 3) - 1;
    u32 player_score = 0;
    u32 computer_score = 0;
    u32 last_step = timer_ticks;
    int redraw = 1;

    while (player_score < 5 && computer_score < 5)
    {
        char key;
        if (keyboard_try_read_char(&key))
        {
            key = ascii_lower(key);
            if (key == 'q')
            {
                return;
            }
            if (key == 'w' && player_y > 2)
            {
                --player_y;
                redraw = 1;
            }
            else if (key == 's' && player_y < 15)
            {
                ++player_y;
                redraw = 1;
            }
        }
        if ((u32)(timer_ticks - last_step) >= 8)
        {
            last_step = timer_ticks;
            if (computer_y < ball_y && computer_y < 15)
            {
                ++computer_y;
            }
            else if (computer_y > ball_y && computer_y > 2)
            {
                --computer_y;
            }
            ball_x += ball_dx;
            ball_y += ball_dy;
            if (ball_y <= 1 || ball_y >= 16)
            {
                ball_dy = -ball_dy;
                ball_y += ball_dy * 2;
            }
            if (ball_dx < 0 && ball_x == 2 &&
                ball_y >= player_y - 1 && ball_y <= player_y + 1)
            {
                ball_dx = 1;
                ball_dy = ball_y < player_y ? -1 : (ball_y > player_y ? 1 : 0);
            }
            else if (ball_dx > 0 && ball_x == 57 &&
                     ball_y >= computer_y - 1 && ball_y <= computer_y + 1)
            {
                ball_dx = -1;
                ball_dy = ball_y < computer_y ? -1 :
                          (ball_y > computer_y ? 1 : 0);
            }
            if (ball_x <= 0)
            {
                ++computer_score;
                ball_x = 30;
                ball_y = 9;
                ball_dx = 1;
                ball_dy = 0;
            }
            else if (ball_x >= 59)
            {
                ++player_score;
                ball_x = 30;
                ball_y = 9;
                ball_dx = -1;
                ball_dy = 0;
            }
            redraw = 1;
        }
        if (redraw)
        {
            pong_draw(player_y, computer_y, ball_x, ball_y,
                      player_score, computer_score);
            redraw = 0;
        }
        __asm__ volatile ("hlt");
    }
    pong_draw(player_y, computer_y, ball_x, ball_y, player_score, computer_score);
    console_write(player_score > computer_score ? "Voce venceu! Pressione uma tecla.\n" :
                                                    "Computador venceu. Pressione uma tecla.\n");
    (void)keyboard_read_char();
}

static const u8 tetris_cells[7][4][2] = {
    {{0, 1}, {1, 1}, {2, 1}, {3, 1}},
    {{1, 0}, {2, 0}, {1, 1}, {2, 1}},
    {{1, 0}, {0, 1}, {1, 1}, {2, 1}},
    {{1, 0}, {2, 0}, {0, 1}, {1, 1}},
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}},
    {{0, 0}, {0, 1}, {1, 1}, {2, 1}},
    {{2, 0}, {0, 1}, {1, 1}, {2, 1}}
};

static void tetris_cell(u32 piece, u32 rotation, u32 cell,
                        int *x, int *y)
{
    u32 turn;
    *x = tetris_cells[piece][cell][0];
    *y = tetris_cells[piece][cell][1];
    for (turn = 0; turn < rotation; ++turn)
    {
        int rotated_x = 3 - *y;
        *y = *x;
        *x = rotated_x;
    }
}

static int tetris_can_place(
    const u8 board[TETRIS_ROWS][TETRIS_COLUMNS], u32 piece,
    int x, int y, u32 rotation)
{
    u32 cell;
    for (cell = 0; cell < 4; ++cell)
    {
        int offset_x;
        int offset_y;
        int board_x;
        int board_y;
        tetris_cell(piece, rotation, cell, &offset_x, &offset_y);
        board_x = x + offset_x;
        board_y = y + offset_y;
        if (board_x < 0 || board_x >= TETRIS_COLUMNS ||
            board_y >= TETRIS_ROWS ||
            (board_y >= 0 && board[board_y][board_x] != 0))
        {
            return 0;
        }
    }
    return 1;
}

static void tetris_draw(
    const u8 board[TETRIS_ROWS][TETRIS_COLUMNS], u32 piece,
    int piece_x, int piece_y, u32 rotation, u32 lines, u32 score)
{
    int row;
    int column;

    console_clear();
    console_write("Tetris - a/d move, w gira, s desce, q sai\n");
    console_write("Linhas: ");
    console_write_u32(lines);
    console_write("  Pontos: ");
    console_write_u32(score);
    console_putc('\n');
    for (row = 0; row < TETRIS_ROWS; ++row)
    {
        console_putc('|');
        for (column = 0; column < TETRIS_COLUMNS; ++column)
        {
            int filled = board[row][column] != 0;
            u32 cell;
            for (cell = 0; cell < 4; ++cell)
            {
                int offset_x;
                int offset_y;
                tetris_cell(piece, rotation, cell, &offset_x, &offset_y);
                if (piece_x + offset_x == column &&
                    piece_y + offset_y == row)
                {
                    filled = 1;
                }
            }
            console_putc(filled ? '#' : ' ');
        }
        console_write("|\n");
    }
    console_write("+----------+\n");
}

static void run_tetris(void)
{
    u8 board[TETRIS_ROWS][TETRIS_COLUMNS];
    u32 piece = random_next() % 7;
    u32 rotation = 0;
    u32 lines = 0;
    u32 score = 0;
    u32 last_drop = timer_ticks;
    int piece_x = TETRIS_COLUMNS / 2 - 2;
    int piece_y = 0;
    int game_over = 0;
    int redraw = 1;

    clear_game_buffer(&board[0][0], sizeof(board));

    while (!game_over)
    {
        char key;
        if (keyboard_try_read_char(&key))
        {
            key = ascii_lower(key);
            if (key == 'q')
            {
                return;
            }
            if (key == 'a' &&
                tetris_can_place(board, piece, piece_x - 1, piece_y, rotation))
            {
                --piece_x;
                redraw = 1;
            }
            else if (key == 'd' &&
                     tetris_can_place(board, piece, piece_x + 1, piece_y, rotation))
            {
                ++piece_x;
                redraw = 1;
            }
            else if (key == 'w')
            {
                u32 next_rotation = (rotation + 1) & 3;
                if (tetris_can_place(board, piece, piece_x, piece_y, next_rotation))
                {
                    rotation = next_rotation;
                    redraw = 1;
                }
            }
            else if (key == 's' &&
                     tetris_can_place(board, piece, piece_x, piece_y + 1, rotation))
            {
                ++piece_y;
                redraw = 1;
            }
        }
        if ((u32)(timer_ticks - last_drop) >= 45)
        {
            last_drop = timer_ticks;
            if (tetris_can_place(board, piece, piece_x, piece_y + 1, rotation))
            {
                ++piece_y;
            }
            else
            {
                u32 cell;
                int row;
                int cleared = 0;
                for (cell = 0; cell < 4; ++cell)
                {
                    int offset_x;
                    int offset_y;
                    tetris_cell(piece, rotation, cell, &offset_x, &offset_y);
                    if (piece_y + offset_y < 0)
                    {
                        game_over = 1;
                        break;
                    }
                    board[piece_y + offset_y][piece_x + offset_x] = 1;
                }
                row = TETRIS_ROWS - 1;
                while (!game_over && row >= 0)
                {
                    int column;
                    int full = 1;
                    for (column = 0; column < TETRIS_COLUMNS; ++column)
                    {
                        if (!board[row][column])
                        {
                            full = 0;
                            break;
                        }
                    }
                    if (!full)
                    {
                        --row;
                        continue;
                    }
                    for (column = row; column > 0; --column)
                    {
                        u32 copy_column;
                        for (copy_column = 0; copy_column < TETRIS_COLUMNS;
                             ++copy_column)
                        {
                            board[column][copy_column] =
                                board[column - 1][copy_column];
                        }
                    }
                    for (column = 0; column < TETRIS_COLUMNS; ++column)
                    {
                        board[0][column] = 0;
                    }
                    ++cleared;
                }
                if (!game_over)
                {
                    piece = random_next() % 7;
                    rotation = 0;
                    piece_x = TETRIS_COLUMNS / 2 - 2;
                    piece_y = 0;
                    if (!tetris_can_place(board, piece, piece_x, piece_y, rotation))
                    {
                        game_over = 1;
                    }
                }
                if (cleared != 0)
                {
                    lines += cleared;
                    score += (u32)(cleared * cleared * 100);
                }
            }
            redraw = 1;
        }
        if (redraw)
        {
            tetris_draw(board, piece, piece_x, piece_y, rotation, lines, score);
            redraw = 0;
        }
        __asm__ volatile ("hlt");
    }
    tetris_draw(board, piece, piece_x, piece_y, rotation, lines, score);
    console_write("Fim de jogo. Pontos: ");
    console_write_u32(score);
    console_write(". Pressione uma tecla.\n");
    (void)keyboard_read_char();
}

static void virtual_defrag_reset(u8 blocks[64], u8 target[64],
                                 u32 *progress)
{
    static const u8 runs[][3] = {
        {0, 4, 0}, {5, 3, 1}, {8, 1, 2}, {10, 3, 0},
        {13, 3, 3}, {18, 4, 2}, {22, 1, 4}, {23, 1, 1},
        {25, 4, 5}, {29, 2, 4}, {31, 3, 6}, {35, 2, 3},
        {37, 4, 7}, {41, 4, 4}, {45, 4, 1}, {50, 3, 6},
        {53, 4, 0}, {57, 3, 5}, {60, 4, 4}
    };
    u32 index;
    u32 run;
    u32 destination = 0;
    u32 file;

    for (index = 0; index < 64; ++index)
    {
        blocks[index] = 0xFF;
        target[index] = 0xFF;
    }
    for (run = 0; run < sizeof(runs) / sizeof(runs[0]); ++run)
    {
        u32 block;
        for (block = runs[run][0]; block < runs[run][0] + runs[run][1]; ++block)
        {
            blocks[block] = runs[run][2];
        }
    }
    for (file = 0; file < 8; ++file)
    {
        u32 count = 0;
        for (index = 0; index < 64; ++index)
        {
            if (blocks[index] == file)
            {
                ++count;
            }
        }
        while (count != 0)
        {
            target[destination++] = (u8)file;
            --count;
        }
    }
    *progress = 0;
}

static void virtual_defrag_draw(const u8 blocks[64], u32 progress, int running)
{
    u32 row;
    u32 column;

    console_clear();
    console_write("Desfragmentador virtual - mapa demonstrativo de 64 blocos\n");
    console_write("O disco MiniSOFS nao sera alterado.\nEstado: ");
    if (running)
    {
        console_write("otimizando");
    }
    else if (progress == 64)
    {
        console_write("concluido");
    }
    else
    {
        console_write("pronto");
    }
    console_write("  Progresso: ");
    console_write_u32(progress);
    console_write("/64\n\n");
    console_write("   0 1 2 3 4 5 6 7\n");
    for (row = 0; row < 8; ++row)
    {
        console_putc('0' + row);
        console_write("  ");
        for (column = 0; column < 8; ++column)
        {
            u8 file = blocks[row * 8 + column];
            console_putc(file == 0xFF ? '.' : '1' + file);
            console_putc(' ');
        }
        console_putc('\n');
    }
    console_write("\n1-8 representam arquivos; . representa espaco livre.\n");
    console_write("d inicia, r reinicia, q retorna.\n");
}

static void run_virtual_defragmenter(void)
{
    u8 blocks[64];
    u8 target[64];
    u32 progress;
    char input[16];

    virtual_defrag_reset(blocks, target, &progress);
    for (;;)
    {
        virtual_defrag_draw(blocks, progress, 0);
        console_write("Acao: ");
        read_line(input, sizeof(input));
        if (command_is(input, "q"))
        {
            return;
        }
        if (command_is(input, "r"))
        {
            virtual_defrag_reset(blocks, target, &progress);
            continue;
        }
        if (!command_is(input, "d"))
        {
            console_write("Use d para otimizar, r para reiniciar ou q para sair.\n");
            timer_wait(100);
            continue;
        }
        while (progress < 64)
        {
            char key;
            int reset_requested = 0;
            u32 tick_start = timer_ticks;
            while ((u32)(timer_ticks - tick_start) < 5)
            {
                if (keyboard_try_read_char(&key))
                {
                    key = ascii_lower(key);
                    if (key == 'q')
                    {
                        return;
                    }
                    if (key == 'r')
                    {
                        virtual_defrag_reset(blocks, target, &progress);
                        reset_requested = 1;
                        break;
                    }
                }
                __asm__ volatile ("hlt");
            }
            if (reset_requested)
            {
                break;
            }
            if ((u32)(timer_ticks - tick_start) < 5)
            {
                continue;
            }
            blocks[progress] = target[progress];
            ++progress;
            virtual_defrag_draw(blocks, progress, progress < 64);
        }
    }
}

static void run_allocation_command(const char *arguments)
{
    u32 size;
    u32 id;
    u32 address;
    const char *end;
    u8 area = 0;

    if (!parse_u32(arguments, &size, &end) || size == 0)
    {
        console_write("Uso: alloc <bytes> [c|u|r]\n");
        return;
    }
    while (*end == ' ')
    {
        ++end;
    }
    if (*end != '\0')
    {
        if (ascii_lower(*end) == 'u' && end[1] == '\0')
        {
            area = 1;
        }
        else if (ascii_lower(*end) == 'r' && end[1] == '\0')
        {
            area = 2;
        }
        else if (ascii_lower(*end) != 'c' || end[1] != '\0')
        {
            console_write("Area invalida; use c, u ou r (ROM/cache).\n");
            return;
        }
    }
    if (!simulated_allocate(size, area, &id, &address))
    {
        console_write("Falha: tamanho, espaco ou tabela de blocos invalido.\n");
        return;
    }
    console_write("Bloco ");
    console_write_u32(id);
    console_write(" alocado em ");
    console_write_hex(address);
    console_write(" (");
    console_write_u32(size);
    console_write(" bytes, ");
    console_write(area == 0 ? "convencional).\n" :
                      area == 1 ? "upper).\n" : "ROM/cache).\n");
}

static void run_free_command(const char *arguments)
{
    u32 id;
    if (!parse_u32(arguments, &id, 0) || id == 0)
    {
        console_write("Uso: free <id-do-bloco>\n");
        return;
    }
    if (!simulated_free(id))
    {
        console_write("Bloco inexistente ou ja liberado.\n");
        return;
    }
    console_write("Bloco liberado.\n");
}

static int read_token(const char **input, char *output, u32 capacity)
{
    u32 length = 0;
    while (**input == ' ')
    {
        ++*input;
    }
    if (**input == '\0')
    {
        return 0;
    }
    while (**input != '\0' && **input != ' ')
    {
        if (length + 1 >= capacity)
        {
            return 0;
        }
        output[length++] = *(*input)++;
    }
    output[length] = '\0';
    while (**input == ' ')
    {
        ++*input;
    }
    return 1;
}

static void storage_error(const char *operation)
{
    console_write(operation);
    console_write(" falhou (erro ");
    console_write_hex(miniso_storage_error());
    console_write(").\n");
}

static int storage_list_directory(void)
{
    MinisoFsEntry entries[MINISO_FS_ENTRY_COUNT];
    u32 count;
    u32 index;

    if (!storage_available ||
        !miniso_storage_list(current_directory, entries,
                             MINISO_FS_ENTRY_COUNT, &count))
    {
        storage_error("Leitura do diretorio");
        return 0;
    }
    console_write("MiniSO:\\ (diretorio ");
    console_write_u32(current_directory);
    console_write(")\nNome                                         Tipo     Tamanho\n");
    for (index = 0; index < count; ++index)
    {
        console_write(entries[index].name);
        {
            u32 name_length = 0;
            while (entries[index].name[name_length] != '\0')
            {
                ++name_length;
            }
            while (name_length++ < 44)
            {
                console_putc(' ');
            }
        }
        if (entries[index].directory)
        {
            console_write("<DIR>    \n");
        }
        else
        {
            console_write("ARQ      ");
            console_write_u32(entries[index].size);
            console_write(" B\n");
        }
    }
    if (count == 0)
    {
        console_write("(pasta vazia)\n");
    }
    return 1;
}

static void run_storage_command(const char *command, const char *arguments)
{
    char first[MINISO_FS_NAME_LENGTH];
    char second[MINISO_FS_NAME_LENGTH];
    const char *remaining = arguments;

    if (!storage_available)
    {
        console_write("Disco MiniSO indisponivel; inicie o kernel com o disco QEMU.\n");
        return;
    }
    if (command_is(command, "vfs") || command_is(command, "vinfo"))
    {
        console_write("Disco virtual MiniSO: ATA primario master, 4 MiB.\n");
        console_write("Sistema de arquivos MiniSOFS v1; diretorio atual ID ");
        console_write_u32(current_directory);
        console_putc('\n');
        return;
    }
    if (command_is(command, "vdir") || command_is(command, "vls") ||
        command_is(command, "dir") || command_is(command, "diretorio") ||
        command_is(command, "ed"))
    {
        storage_list_directory();
        return;
    }
    if (command_is(command, "vcd") || command_is(command, "md") ||
        command_is(command, "md.."))
    {
        u32 next;
        if (command_is(command, "md.."))
        {
            first[0] = '.';
            first[1] = '.';
            first[2] = '\0';
        }
        else if (!read_token(&remaining, first, sizeof(first)))
        {
            console_write("Uso: vcd <diretorio|..>\n");
            return;
        }
        if (!miniso_storage_change_directory(current_directory, first, &next))
        {
            storage_error("Alteracao de diretorio");
            return;
        }
        current_directory = next;
        storage_list_directory();
        return;
    }
    if (command_is(command, "vmd") || command_is(command, "vnew"))
    {
        if (!read_token(&remaining, first, sizeof(first)) ||
            *remaining != '\0')
        {
            console_write(command_is(command, "vmd") ?
                              "Uso: vmd <nome-da-pasta>\n" :
                              "Uso: vnew <nome-do-arquivo>\n");
            return;
        }
        if (!miniso_storage_create(current_directory, first,
                                   command_is(command, "vmd")))
        {
            storage_error("Criacao");
            return;
        }
        console_write("Criado: ");
        console_write(first);
        console_putc('\n');
        return;
    }
    if (command_is(command, "vwrite"))
    {
        while (*remaining == ' ')
        {
            ++remaining;
        }
        if (!read_token(&remaining, first, sizeof(first)))
        {
            console_write("Uso: vwrite <arquivo> <texto>\n");
            return;
        }
        if (!miniso_storage_write(current_directory, first, remaining,
                                  (u32)string_length(remaining)))
        {
            storage_error("Gravacao");
            return;
        }
        console_write("Gravado: ");
        console_write(first);
        console_putc('\n');
        return;
    }
    if (command_is(command, "vtype") || command_is(command, "xopen"))
    {
        u8 buffer[256];
        MinisoFsEntry entry;
        u32 offset = 0;
        int ends_with_newline = 0;
        if (!read_token(&remaining, first, sizeof(first)))
        {
            console_write("Uso: vtype <arquivo>\n");
            return;
        }
        if (!miniso_storage_find(current_directory, first, &entry) ||
            entry.directory)
        {
            console_write("Arquivo nao encontrado.\n");
            return;
        }
        while (offset < entry.size)
        {
            u32 bytes_read;
            u32 index;
            if (!miniso_storage_read_range(current_directory, first, offset,
                                           buffer, sizeof(buffer), &bytes_read))
            {
                storage_error("Leitura");
                return;
            }
            for (index = 0; index < bytes_read; ++index)
            {
                console_putc((char)buffer[index]);
            }
            if (bytes_read != 0)
            {
                ends_with_newline = buffer[bytes_read - 1] == '\n';
            }
            offset += bytes_read;
        }
        if (entry.size == 0 || !ends_with_newline)
        {
            console_putc('\n');
        }
        return;
    }
    if (command_is(command, "vren"))
    {
        if (!read_token(&remaining, first, sizeof(first)) ||
            !read_token(&remaining, second, sizeof(second)) ||
            *remaining != '\0')
        {
            console_write("Uso: vren <nome-atual> <novo-nome>\n");
            return;
        }
        if (!miniso_storage_rename(current_directory, first, second))
        {
            storage_error("Renomeacao");
            return;
        }
        console_write("Renomeado.\n");
        return;
    }
    if (command_is(command, "vdel"))
    {
        if (!read_token(&remaining, first, sizeof(first)) ||
            *remaining != '\0')
        {
            console_write("Uso: vdel <nome>\n");
            return;
        }
        if (!miniso_storage_delete(current_directory, first, 1))
        {
            storage_error("Exclusao");
            return;
        }
        console_write("Excluido.\n");
        return;
    }
    if (command_is(command, "vcopy") || command_is(command, "vmove"))
    {
        if (!read_token(&remaining, first, sizeof(first)) ||
            !read_token(&remaining, second, sizeof(second)) ||
            *remaining != '\0')
        {
            console_write("Uso: vcopy|vmove <origem> <destino>\n");
            return;
        }
        if (command_is(command, "vcopy") ?
                !miniso_storage_copy(current_directory, first, second) :
                !miniso_storage_move(current_directory, first, second))
        {
            storage_error(command_is(command, "vcopy") ? "Copia" : "Movimentacao");
            return;
        }
        console_write("Operacao concluida.\n");
        return;
    }
}

static void run_text_editor(const char *arguments)
{
    u8 buffer[4096];
    char filename[MINISO_FS_NAME_LENGTH];
    char line[80];
    const char *remaining = arguments;
    u32 size = 0;
    u32 index;
    MinisoFsEntry entry;

    if (!storage_available ||
        !read_token(&remaining, filename, sizeof(filename)) ||
        *remaining != '\0')
    {
        console_write("Uso: editor <arquivo> (requer disco MiniSO).\n");
        return;
    }
    if (miniso_storage_find(current_directory, filename, &entry))
    {
        if (entry.directory ||
            !miniso_storage_read(current_directory, filename, buffer,
                                 sizeof(buffer), &size))
        {
            storage_error("Abertura do arquivo");
            return;
        }
        console_write("Arquivo carregado (");
        console_write_u32(size);
        console_write(" bytes):\n");
        for (index = 0; index < size; ++index)
        {
            console_putc((char)buffer[index]);
        }
    }
    else
    {
        console_write("Novo arquivo: ");
        console_write(filename);
        console_putc('\n');
    }
    console_write("Digite linhas. Comandos: salvar, limpar, sair.\n");
    for (;;)
    {
        u32 line_length;
        console_write("editor> ");
        read_line(line, sizeof(line));
        if (command_is(line, "sair"))
        {
            return;
        }
        if (command_is(line, "limpar"))
        {
            size = 0;
            console_write("Buffer limpo.\n");
            continue;
        }
        if (command_is(line, "salvar"))
        {
            if (!miniso_storage_write(current_directory, filename,
                                     buffer, size))
            {
                storage_error("Gravacao do editor");
            }
            else
            {
                console_write("Salvo: ");
                console_write(filename);
                console_putc('\n');
            }
            continue;
        }
        line_length = string_length(line);
        if (size + line_length + 1 > sizeof(buffer))
        {
            console_write("Buffer do editor cheio (4 KiB); salve ou limpe.\n");
            continue;
        }
        for (index = 0; index < line_length; ++index)
        {
            buffer[size++] = (u8)line[index];
        }
        buffer[size++] = '\n';
    }
}

static void reboot_machine(void)
{
    u32 timeout = 1000000;

    while ((inb(0x64) & 0x02) != 0 && timeout != 0)
    {
        --timeout;
    }
    outb(0x64, 0xFE);
    for (;;)
    {
        __asm__ volatile ("cli; hlt");
    }
}

static void menu_wait_for_enter(void)
{
    console_write("\nPressione Enter para voltar ao menu.");
    while (keyboard_read_char() != '\n')
    {
    }
    console_putc('\n');
}

static void run_menu_file_manager(void)
{
    char line[80];

    if (!storage_available)
    {
        console_write("Disco MiniSOFS indisponivel.\n");
        return;
    }
    for (;;)
    {
        char command[16];
        char confirmation[8];
        char *arguments;
        char *separator;
        u32 index = 0;

        console_clear();
        console_write("Explorador MiniSOFS - diretorio atual\n");
        storage_list_directory();
        console_write("\nComandos: ls, cd, up, new, mkdir, type, edit\n");
        console_write("          ren/copy/move <origem> <destino>, del, back\n");
        console_write("Digite back para retornar ao menu.\n> ");
        read_line(line, sizeof(line));
        if (command_is(line, "back") || command_is(line, "0"))
        {
            return;
        }

        separator = line;
        while (*separator != '\0' && *separator != ' ')
        {
            if (index + 1 >= sizeof(command))
            {
                index = 0;
                break;
            }
            command[index++] = *separator++;
        }
        command[index] = '\0';
        while (*separator == ' ')
        {
            ++separator;
        }
        arguments = separator;

        console_clear();
        if (command_is(command, "edit"))
        {
            run_text_editor(arguments);
        }
        else if (command_is(command, "up"))
        {
            run_storage_command("vcd", "..");
        }
        else if (command_is(command, "ls"))
        {
            run_storage_command("vdir", "");
        }
        else if (command_is(command, "cd"))
        {
            run_storage_command("vcd", arguments);
        }
        else if (command_is(command, "new"))
        {
            run_storage_command("vnew", arguments);
        }
        else if (command_is(command, "mkdir"))
        {
            run_storage_command("vmd", arguments);
        }
        else if (command_is(command, "type"))
        {
            run_storage_command("vtype", arguments);
        }
        else if (command_is(command, "ren"))
        {
            run_storage_command("vren", arguments);
        }
        else if (command_is(command, "copy"))
        {
            run_storage_command("vcopy", arguments);
        }
        else if (command_is(command, "move"))
        {
            run_storage_command("vmove", arguments);
        }
        else if (command_is(command, "del"))
        {
            console_write("Confirmar exclusao (s/N)? ");
            read_line(confirmation, sizeof(confirmation));
            if (command_is(confirmation, "s") ||
                command_is(confirmation, "sim"))
            {
                run_storage_command("vdel", arguments);
            }
            else
            {
                console_write("Exclusao cancelada.\n");
            }
        }
        else
        {
            console_write("Comando do explorador invalido.\n");
        }
        menu_wait_for_enter();
    }
}

static void run_menu_task_manager(void)
{
    console_write("Gerenciador de tarefas MiniSO\n");
    console_write("PID 0  kernel/shell  ATIVO\n");
    if (scheduler_preemptive_running)
    {
        console_write("PID 1  tarefa 1     PRONTO\n");
        console_write("PID 2  tarefa 2     PRONTO\n");
    }
    else
    {
        console_write("Nenhuma tarefa de usuario escalonada.\n");
    }
    console_write("Tempo ativo: ");
    console_write_u32(timer_ticks / 100);
    console_write(" segundos\n");
    console_write("Use sched start/stop para controlar as tarefas.\n");
}

static void run_menu_editor(void)
{
    char filename[MINISO_FS_NAME_LENGTH];

    console_write("Arquivo para editar: ");
    read_line(filename, sizeof(filename));
    if (filename[0] != '\0')
    {
        run_text_editor(filename);
    }
}

static void run_text_menu(void)
{
    char choice[16];
    u8 previous_attribute = text_attribute;

    for (;;)
    {
        console_clear();
        text_attribute = 0x1F;
        console_write(" MiniSO - Menu de aplicativos (VGA/serial) ");
        text_attribute = previous_attribute;
        console_write("\n\n");
        console_write(" 1. Explorador MiniSOFS\n");
        console_write(" 2. Calculadora\n");
        console_write(" 3. Calculadora i386\n");
        console_write(" 4. Editor de texto\n");
        console_write(" 5. Memoria simulada\n");
        console_write(" 6. Gerenciador de tarefas\n");
        console_write(" 7. Jogo de adivinhacao\n");
        console_write(" 8. Jogo da cobra\n");
        console_write(" 9. Relogio RTC\n");
        console_write("10. Simulador RV16Cm\n");
        console_write("11. Escalonador preemptivo (iniciar/parar)\n");
        console_write("12. Campo Minado\n");
        console_write("13. Pong contra o computador\n");
        console_write("14. Tetris\n");
        console_write("15. Desfragmentador virtual\n");
        console_write(" 0. Voltar ao shell\n\n");
        console_write("Selecao: ");
        read_line(choice, sizeof(choice));
        if (command_is(choice, "0"))
        {
            break;
        }

        console_clear();
        text_attribute = previous_attribute;
        if (command_is(choice, "1"))
        {
            run_menu_file_manager();
        }
        else if (command_is(choice, "2"))
        {
            run_calculator(0);
        }
        else if (command_is(choice, "3"))
        {
            run_calculator(1);
        }
        else if (command_is(choice, "4"))
        {
            run_menu_editor();
        }
        else if (command_is(choice, "5"))
        {
            memory_report();
            memory_list_allocations();
        }
        else if (command_is(choice, "6"))
        {
            run_menu_task_manager();
        }
        else if (command_is(choice, "7"))
        {
            run_guess_game();
        }
        else if (command_is(choice, "8"))
        {
            run_snake_game();
        }
        else if (command_is(choice, "9"))
        {
            show_clock();
        }
        else if (command_is(choice, "10"))
        {
            run_rv16_simulator("");
        }
        else if (command_is(choice, "11"))
        {
            run_preemptive_scheduler(!scheduler_preemptive_running);
        }
        else if (command_is(choice, "12"))
        {
            run_minesweeper();
        }
        else if (command_is(choice, "13"))
        {
            run_pong();
        }
        else if (command_is(choice, "14"))
        {
            run_tetris();
        }
        else if (command_is(choice, "15"))
        {
            run_virtual_defragmenter();
        }
        else
        {
            console_write("Opcao invalida.\n");
        }
        menu_wait_for_enter();
    }
    text_attribute = previous_attribute;
    console_clear();
    console_write("Menu encerrado; retornando ao shell.\n");
}

static void run_command(char *line, const MultibootInfo *boot_info)
{
    char *command = line;
    char *arguments;
    char *separator;
    while (*command == ' ')
    {
        ++command;
    }
    separator = command;
    while (*separator != '\0' && *separator != ' ')
    {
        ++separator;
    }
    if (*separator == ' ')
    {
        *separator++ = '\0';
    }
    while (*separator == ' ')
    {
        ++separator;
    }
    arguments = separator;

    if (command_is(command, "help") || command_is(command, "ajuda"))
    {
        print_help();
    }
    else if (command_is(command, "about"))
    {
        console_write("MiniSO kernel 0.2 - i386 freestanding em QEMU.\n");
    }
    else if (command_is(command, "mem"))
    {
        if (boot_info != 0 && (boot_info->flags & 1) != 0)
        {
            console_write("Memoria reportada pelo GRUB: ");
            console_write_u32(1 + boot_info->mem_upper / 1024);
            console_write(" MiB\n");
        }
        else
        {
            console_write("Informacoes de memoria indisponiveis.\n");
        }
        memory_report();
    }
    else if (command_is(command, "physmem"))
    {
        u32 managed_pages = physical_memory_managed_pages();
        u32 free_pages = physical_memory_free_pages();
        u32 free_before = free_pages;
        u32 page = physical_memory_allocate_page();

        console_write("Paginas fisicas gerenciadas: ");
        console_write_u32(managed_pages);
        console_write(" (");
        console_write_u32(managed_pages * 4);
        console_write(" KiB); livres: ");
        console_write_u32(free_pages);
        console_putc('\n');

        if (page == 0)
        {
            console_write("Alocador sem paginas livres para o autoteste.\n");
        }
        else
        {
            console_write("Autoteste: pagina alocada em ");
            console_write_hex(page);
            if (physical_memory_release_page(page + 1u) ||
                physical_memory_free_pages() != free_before - 1u)
            {
                console_write("\nERRO: pagina desalinhada aceita pelo alocador.\n");
            }
            else if (!physical_memory_release_page(page))
            {
                console_write("\nERRO: falha ao devolver a pagina ao alocador.\n");
            }
            else if (physical_memory_release_page(page))
            {
                console_write("\nERRO: pagina liberada duas vezes foi aceita.\n");
            }
            else if (physical_memory_free_pages() != free_before)
            {
                console_write("\nERRO: contagem de paginas livres inconsistente.\n");
            }
            else
            {
                console_write(" e liberada; alinhamento, duplicatas e contagem validados.\n");
            }
        }
    }
    else if (command_is(command, "paging"))
    {
        if (paging_is_enabled())
        {
            console_write("Paging i386 ativo: paginas de 4 KiB, identidade "
                          "ate 256 MiB; pagina nula protegida.\n");
        }
        else
        {
            console_write("Paging i386 desativado.\n");
        }
    }
    else if (command_is(command, "dump.mem"))
    {
        if (!storage_available ||
            !miniso_storage_write(0, "ram.dump", simulated_ram,
                                  SIMULATED_RAM_SIZE))
        {
            storage_error("Salvamento do dump");
        }
        else
        {
            console_write("RAM simulada gravada em MiniSO:/ram.dump (1 MiB).\n");
        }
    }
    else if (command_is(command, "mem.exe") ||
             command_is(command, "memex") ||
             command_is(command, "exibirmem"))
    {
        memory_report();
        memory_list_allocations();
    }
    else if (command_is(command, "alloc") ||
             command_is(command, "alloc.exe"))
    {
        run_allocation_command(arguments);
    }
    else if (command_is(command, "free"))
    {
        run_free_command(arguments);
    }
    else if (command_is(command, "free.exe"))
    {
        memory_free_all();
    }
    else if (command_is(command, "memmaker") ||
             command_is(command, "otimizarmem"))
    {
        memory_compact();
    }
    else if (command_is(command, "memcache.exe") ||
             command_is(command, "cache.exe"))
    {
        memory_cache_load();
    }
    else if (command_is(command, "listacache.exe") ||
             command_is(command, "cachelista.exe"))
    {
        memory_cache_list();
    }
    else if (command_is(command, "calc") ||
             command_is(command, "calculadora") ||
             command_is(command, "calcasm") ||
             command_is(command, "calculadora_assembly"))
    {
        run_calculator(command_is(command, "calcasm") ||
                       command_is(command, "calculadora_assembly"));
    }
    else if (command_is(command, "adivinha.exe") ||
             command_is(command, "adivinha"))
    {
        run_guess_game();
    }
    else if (command_is(command, "cobra.exe") ||
             command_is(command, "jogocobra.exe") ||
             command_is(command, "cobra"))
    {
        run_snake_game();
    }
    else if (command_is(command, "minas") ||
             command_is(command, "minesweeper"))
    {
        run_minesweeper();
    }
    else if (command_is(command, "pong"))
    {
        run_pong();
    }
    else if (command_is(command, "tetris"))
    {
        run_tetris();
    }
    else if (command_is(command, "defrag"))
    {
        run_virtual_defragmenter();
    }
    else if (command_is(command, "rv16cm") || command_is(command, "rv16"))
    {
        run_rv16_simulator(arguments);
    }
    else if (command_is(command, "apps"))
    {
        console_write("Kernel: menu textual, calc, rv16cm, jogos e editor.\n");
        console_write("GUI SDL e instalador permanecem aplicativos do hospedeiro.\n");
    }
    else if (command_is(command, "versao"))
    {
        console_write("MiniSO kernel 0.2 (i386 freestanding)\n");
    }
    else if (command_is(command, "hora") || command_is(command, "relogio"))
    {
        show_clock();
    }
    else if (command_is(command, "uptime"))
    {
        show_uptime();
    }
    else if (command_is(command, "sleep"))
    {
        run_sleep(arguments);
    }
    else if (command_is(command, "sched") || command_is(command, "scheduler"))
    {
        run_scheduler(arguments);
    }
    else if (command_is(command, "editor"))
    {
        run_text_editor(arguments);
    }
    else if (command_is(command, "vfs") || command_is(command, "vinfo") ||
             command_is(command, "vdir") || command_is(command, "vls") ||
             command_is(command, "vcd") || command_is(command, "vmd") ||
             command_is(command, "vnew") || command_is(command, "vwrite") ||
             command_is(command, "vtype") || command_is(command, "vren") ||
             command_is(command, "vdel") || command_is(command, "vcopy") ||
             command_is(command, "vmove") || command_is(command, "xopen") ||
             command_is(command, "dir") || command_is(command, "diretorio") ||
             command_is(command, "ed") || command_is(command, "md") ||
             command_is(command, "md.."))
    {
        run_storage_command(command, arguments);
    }
    else if (command_is(command, "menu"))
    {
        run_text_menu();
    }
    else if (command_is(command, "clear") || command_is(command, "cls") ||
             command_is(command, "limpar"))
    {
        console_clear();
    }
    else if (command_is(command, "reboot"))
    {
        console_write("Reiniciando...\n");
        reboot_machine();
    }
    else if (command_is(command, "halt") || command_is(command, "sair"))
    {
        console_write("CPU parada. Feche a janela do QEMU para sair.\n");
        for (;;)
        {
            __asm__ volatile ("cli; hlt");
        }
    }
    else if (command[0] != '\0')
    {
        console_write("Comando desconhecido. Digite help.\n");
    }
}

void kernel_main(u32 boot_magic, u32 boot_info_address)
{
    char command[80];
    int scheduler_uses_physical_stacks;
    u32 memory_upper_kib = 0;
    u32 memory_map_length = 0;
    u32 memory_map_address = 0;
    int memory_map_available = 0;
    const MultibootInfo *boot_info =
        (const MultibootInfo *)boot_info_address;

    serial_initialize();
    console_clear();
    if (boot_magic != MULTIBOOT_BOOTLOADER_MAGIC)
    {
        console_write("Erro: inicializacao sem um bootloader Multiboot valido.\n");
        for (;;)
        {
            __asm__ volatile ("cli; hlt");
        }
    }

    exception_initialize();
    paging_initialize();

    if (boot_info != 0)
    {
        if ((boot_info->flags & 1) != 0)
        {
            memory_upper_kib = boot_info->mem_upper;
        }
        if ((boot_info->flags & (1u << 6)) != 0)
        {
            memory_map_available = 1;
            memory_map_length = boot_info->memory_map_length;
            memory_map_address = boot_info->memory_map_address;
        }
    }
    physical_memory_initialize(memory_upper_kib, (u32)&__kernel_end,
                               boot_info_address, memory_map_length,
                               memory_map_address, memory_map_available);
    user_mode_initialize();
    scheduler_uses_physical_stacks = scheduler_prepare_stacks();

    storage_available = miniso_storage_initialize();
    if (storage_available && !user_apps_initialize())
    {
        console_write("Aviso: diretorios de aplicativos indisponiveis.\n");
    }
    console_write("MiniSO kernel 0.2\n");
    console_write("Inicializado em modo protegido x86; sem APIs do Windows.\n");
    console_write("Paginacao i386 ativada com identidade ate 256 MiB.\n");
    console_write("Interface grafica MiniSO em modulo separado do kernel.\n");
    console_write(scheduler_uses_physical_stacks ?
                  "Stacks do escalonador em paginas fisicas.\n" :
                  "Stacks do escalonador em memoria estatica.\n");
    if (storage_available)
    {
        console_write("Disco MiniSOFS ATA detectado e montado.\n");
    }
    else
    {
        console_write("Disco MiniSO indisponivel ou formato invalido (erro ");
        console_write_hex(miniso_storage_error());
        console_write(").\n");
    }
    timer_initialize();

    if (boot_info != 0 && (boot_info->flags & (1u << 12)) != 0 &&
        boot_info->framebuffer_addr_high == 0 &&
        boot_info->framebuffer_pitch >= GUI_WIDTH * 4u &&
        boot_info->framebuffer_pitch % 4u == 0 &&
        boot_info->framebuffer_height >= GUI_HEIGHT &&
        boot_info->framebuffer_pitch <=
            (0xFFFFFFFFu - GUI_WIDTH * 4u) / (GUI_HEIGHT - 1u))
    {
        u32 framebuffer_size =
            boot_info->framebuffer_pitch * (GUI_HEIGHT - 1u) +
            GUI_WIDTH * 4u;
        if (boot_info->framebuffer_addr_low <=
                0xFFFFFFFFu - (framebuffer_size - 1u) &&
            paging_map_identity_range(boot_info->framebuffer_addr_low,
                                      framebuffer_size))
        {
            gui_platform_init(boot_info->framebuffer_addr_low,
                             boot_info->framebuffer_pitch,
                             boot_info->framebuffer_width,
                             boot_info->framebuffer_height,
                             boot_info->framebuffer_bpp);
            if (gui_platform_ready())
            {
                console_write(gui_mouse_ready() ?
                              "Mouse PS/2 inicializado.\n" :
                              "Mouse PS/2 sem resposta na etapa ");
                if (!gui_mouse_ready())
                {
                    console_write_u32(gui_mouse_error_stage());
                    console_write(". Interface sem mouse.\n");
                }
                miniso_gui_init();
                miniso_gui_boot(physical_memory_total_kib());
                miniso_gui_run();
            }
        }
    }

    print_help();

    for (;;)
    {
        console_write("\nminiso> ");
        read_line(command, sizeof(command));
        {
            u32 index = 0;
            while (command[index] != '\0' && command[index] != ' ')
            {
                command[index] = ascii_lower(command[index]);
                ++index;
            }
        }
        run_command(command, boot_info);
    }
}