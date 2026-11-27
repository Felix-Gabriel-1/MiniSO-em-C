#include "user_apps.h"
#include "physical_memory.h"
#include "paging.h"
#include "user_mode.h"
#include "miniso_gui.h"

#define APP_LIMIT 2u
#define APP_IMAGE_LIMIT (256u * 1024u)
#define APP_PAGE_SIZE 4096u
#define APP_PAGE_COUNT 1024u
#define APP_BASE 0x40000000u
#define APP_END 0x40400000u
#define APP_STACK_BOTTOM 0x403F0000u
#define APP_STACK_TOP 0x40400000u
#define APP_STACK_PAGES 16u
#define APP_EVENT_COUNT 16u
#define APP_RUNNING 1u
#define APP_EXITED 2u
#define ELF_PT_LOAD 1u
#define ELF_PT_DYNAMIC 2u
#define ELF_PT_INTERP 3u
#define ELF_PF_X 1u

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

typedef struct __attribute__((packed))
{
    u8 ident[16];
    u16 type;
    u16 machine;
    u32 version;
    u32 entry;
    u32 program_offset;
    u32 section_offset;
    u32 flags;
    u16 header_size;
    u16 program_entry_size;
    u16 program_count;
    u16 section_entry_size;
    u16 section_count;
    u16 section_names;
} ElfHeader;

typedef struct __attribute__((packed))
{
    u32 type;
    u32 offset;
    u32 virtual_address;
    u32 physical_address;
    u32 file_size;
    u32 memory_size;
    u32 flags;
    u32 alignment;
} ElfProgramHeader;

typedef struct
{
    u32 edi, esi, ebp, saved_esp, ebx, edx, ecx, eax;
    u32 eip, cs, eflags, user_esp, user_ss;
} UserInterruptFrame;

typedef struct
{
    u32 pid;
    u32 state;
    u32 directory;
    u32 kernel_stack;
    u32 interrupt_stack;
    u32 mapped_pages[APP_PAGE_COUNT];
    MinisoAppEvent events[APP_EVENT_COUNT];
    u8 event_head;
    u8 event_tail;
    char name[MINISO_FS_NAME_LENGTH];
} UserApp;

extern volatile u32 timer_ticks;
extern void user_mode_set_kernel_stack(u32 stack_top);
extern int miniso_gui_external_open(u32 pid, const char *name);
extern void miniso_gui_external_close(u32 pid);
extern void miniso_gui_external_write(u32 pid, const char *text, u32 length);
extern void miniso_gui_external_clear(u32 pid);

static UserApp applications[APP_LIMIT];
static u8 image_buffer[APP_IMAGE_LIMIT];
static u32 program_directory;
static u32 install_directory;
static u32 next_pid = 1;
static u32 current_slot;
static u32 *main_interrupt_stack;
static int scheduler_active;

static int any_running_app(void);

static u32 string_length(const char *text, u32 maximum)
{
    u32 length = 0;
    while (length < maximum && text[length] != '\0') ++length;
    return length;
}

static void copy_name(char *destination, const char *source)
{
    u32 index = 0;
    while (index + 1 < MINISO_FS_NAME_LENGTH && source[index] != '\0')
    {
        destination[index] = source[index];
        ++index;
    }
    destination[index] = '\0';
}

static int ensure_directory(const char *name, u32 *directory)
{
    MinisoFsEntry entry;
    if (!miniso_storage_find(0, name, &entry))
    {
        if (!miniso_storage_create(0, name, 1) ||
            !miniso_storage_find(0, name, &entry))
            return 0;
    }
    if (!entry.directory) return 0;
    *directory = entry.id;
    return 1;
}

int user_apps_initialize(void)
{
    if (!miniso_storage_ready()) return 0;
    return ensure_directory("PROGRAMS", &program_directory) &&
           ensure_directory("INSTALL", &install_directory);
}

u32 user_apps_program_directory(void) { return program_directory; }
u32 user_apps_install_directory(void) { return install_directory; }

int user_apps_list(u32 directory, MinisoFsEntry *entries,
                   u32 capacity, u32 *count)
{
    return miniso_storage_list(directory, entries, capacity, count);
}

static int valid_elf_image(const u8 *image, u32 size, ElfHeader *header)
{
    u32 end;
    if (size < sizeof(ElfHeader)) return 0;
    *header = *(const ElfHeader *)image;
    if (header->ident[0] != 0x7F || header->ident[1] != 'E' ||
        header->ident[2] != 'L' || header->ident[3] != 'F' ||
        header->ident[4] != 1 || header->ident[5] != 1 ||
        header->type != 2 || header->machine != 3 || header->version != 1 ||
        header->header_size != sizeof(ElfHeader) ||
        header->program_entry_size != sizeof(ElfProgramHeader) ||
        header->program_count == 0 || header->program_count > 32)
        return 0;
    end = header->program_offset +
          (u32)header->program_count * sizeof(ElfProgramHeader);
    if (end < header->program_offset || end > size ||
        header->entry < APP_BASE || header->entry >= APP_END)
        return 0;
    {
        const ElfProgramHeader *segments =
            (const ElfProgramHeader *)(image + header->program_offset);
        u32 index;
        for (index = 0; index < header->program_count; ++index)
        {
            if (segments[index].type == ELF_PT_DYNAMIC ||
                segments[index].type == ELF_PT_INTERP)
                return 0;
        }
    }
    return 1;
}

static int read_image(u32 directory, const char *name, u32 *size,
                     ElfHeader *header)
{
    if (!miniso_storage_read(directory, name, image_buffer,
                             sizeof(image_buffer), size))
        return 0;
    return valid_elf_image(image_buffer, *size, header);
}

int user_apps_install(const char *name)
{
    ElfHeader header;
    u32 size;
    if (string_length(name, MINISO_FS_NAME_LENGTH) == 0 ||
        !read_image(install_directory, name, &size, &header))
        return 0;
    return miniso_storage_write(program_directory, name, image_buffer, size);
}

static int map_app_page(UserApp *app, u32 virtual_address)
{
    u32 page_index = (virtual_address - APP_BASE) / APP_PAGE_SIZE;
    u32 physical;
    if (page_index >= APP_PAGE_COUNT) return 0;
    if (app->mapped_pages[page_index] != 0) return 1;
    physical = physical_memory_allocate_page();
    if (physical == 0 ||
        !paging_user_map(app->directory, virtual_address, physical))
    {
        if (physical != 0) physical_memory_release_page(physical);
        return 0;
    }
    app->mapped_pages[page_index] = physical;
    return 1;
}

static int copy_segment(UserApp *app, const ElfProgramHeader *segment,
                        u32 image_size)
{
    u32 end = segment->virtual_address + segment->memory_size;
    u32 file_end = segment->offset + segment->file_size;
    u32 address;
    u32 index;
    if (segment->memory_size == 0 || end < segment->virtual_address ||
        segment->virtual_address < APP_BASE || end > APP_STACK_BOTTOM ||
        segment->file_size > segment->memory_size ||
        file_end < segment->offset || file_end > image_size)
        return 0;

    address = segment->virtual_address & ~(APP_PAGE_SIZE - 1u);
    while (address < end)
    {
        if (!map_app_page(app, address)) return 0;
        if (address > 0xFFFFFFFFu - APP_PAGE_SIZE) return 0;
        address += APP_PAGE_SIZE;
    }
    for (index = 0; index < segment->file_size; ++index)
    {
        u32 virtual_address = segment->virtual_address + index;
        u32 physical = paging_user_lookup(app->directory, virtual_address);
        if (physical == 0) return 0;
        *(u8 *)physical = image_buffer[segment->offset + index];
    }
    for (index = segment->file_size; index < segment->memory_size; ++index)
    {
        u32 virtual_address = segment->virtual_address + index;
        u32 physical = paging_user_lookup(app->directory, virtual_address);
        if (physical == 0) return 0;
        *(u8 *)physical = 0;
    }
    return 1;
}

static int load_elf(UserApp *app, const u8 *image, u32 size,
                    const ElfHeader *header)
{
    u32 index;
    int entry_executable = 0;
    const ElfProgramHeader *segments =
        (const ElfProgramHeader *)(image + header->program_offset);
    for (index = 0; index < header->program_count; ++index)
    {
        const ElfProgramHeader *segment = &segments[index];
        if (segment->type != ELF_PT_LOAD) continue;
        if (!copy_segment(app, segment, size)) return 0;
        if ((segment->flags & ELF_PF_X) != 0 &&
            header->entry >= segment->virtual_address &&
            header->entry < segment->virtual_address + segment->memory_size)
            entry_executable = 1;
    }
    if (!entry_executable) return 0;
    for (index = 0; index < APP_STACK_PAGES; ++index)
    {
        u32 address = APP_STACK_BOTTOM + index * APP_PAGE_SIZE;
        if (!map_app_page(app, address)) return 0;
    }
    return 1;
}

static void release_app_pages(UserApp *app)
{
    u32 index;
    for (index = 0; index < APP_PAGE_COUNT; ++index)
    {
        if (app->mapped_pages[index] != 0)
        {
            physical_memory_release_page(app->mapped_pages[index]);
            app->mapped_pages[index] = 0;
        }
    }
}

int user_apps_spawn(const char *name)
{
    UserApp *app = 0;
    ElfHeader header;
    MinisoFsEntry entry;
    u32 size, index;
    if (!miniso_storage_find(program_directory, name, &entry) ||
        entry.directory ||
        !read_image(program_directory, name, &size, &header))
        return 0;
    for (index = 0; index < APP_LIMIT; ++index)
    {
        if (applications[index].state == 0)
        {
            app = &applications[index];
            break;
        }
    }
    if (app == 0) return 0;
    for (index = 0; index < sizeof(*app); ++index)
        ((u8 *)app)[index] = 0;
    app->directory = paging_user_directory_create();
    app->kernel_stack = physical_memory_allocate_page();
    if (app->directory == 0 || app->kernel_stack == 0 ||
        !load_elf(app, image_buffer, size, &header))
    {
        paging_activate_kernel();
        release_app_pages(app);
        if (app->directory != 0)
            paging_user_directory_destroy(app->directory);
        if (app->kernel_stack != 0)
            physical_memory_release_page(app->kernel_stack);
        for (index = 0; index < sizeof(*app); ++index)
            ((u8 *)app)[index] = 0;
        return 0;
    }
    app->pid = next_pid++;
    app->state = APP_RUNNING;
    copy_name(app->name, name);
    {
        u32 *frame = (u32 *)(app->kernel_stack + APP_PAGE_SIZE) - 13;
        for (index = 0; index < 8; ++index) frame[index] = 0;
        frame[8] = header.entry;
        frame[9] = 0x1B;
        frame[10] = 0x202;
        frame[11] = APP_STACK_TOP;
        frame[12] = 0x23;
        app->interrupt_stack = (u32)frame;
    }
    if (!miniso_gui_external_open(app->pid, app->name))
    {
        release_app_pages(app);
        paging_user_directory_destroy(app->directory);
        physical_memory_release_page(app->kernel_stack);
        for (index = 0; index < sizeof(*app); ++index)
            ((u8 *)app)[index] = 0;
        return 0;
    }
    scheduler_active = 1;
    return 1;
}

u32 user_apps_memory_bytes(u32 pid)
{
    u32 index;
    for (index = 0; index < APP_LIMIT; ++index)
    {
        const UserApp *app = &applications[index];
        u32 page_index;
        u32 pages = 0;
        if (app->pid != pid || app->state != APP_RUNNING)
            continue;
        for (page_index = 0; page_index < APP_PAGE_COUNT; ++page_index)
            if (app->mapped_pages[page_index] != 0)
                ++pages;
        if (app->directory != 0) pages += 2;
        if (app->kernel_stack != 0) ++pages;
        return pages * APP_PAGE_SIZE;
    }
    return 0;
}

void user_apps_kill(u32 pid)
{
    u32 index;
    for (index = 0; index < APP_LIMIT; ++index)
    {
        if (applications[index].pid == pid &&
            applications[index].state == APP_RUNNING)
        {
            applications[index].state = APP_EXITED;
            return;
        }
    }
}

void user_apps_reap(void)
{
    u32 index, active = 0, exited = 0;
    for (index = 0; index < APP_LIMIT; ++index)
    {
        if (applications[index].state == APP_RUNNING)
            ++active;
        else if (applications[index].state == APP_EXITED)
            ++exited;
    }
    if (exited == 0)
    {
        if (active == 0 && current_slot == 0) scheduler_active = 0;
        return;
    }
    paging_activate_kernel();
    for (index = 0; index < APP_LIMIT; ++index)
    {
        UserApp *app = &applications[index];
        if (app->state == APP_EXITED)
        {
            u32 pid = app->pid;
            miniso_gui_external_close(pid);
            release_app_pages(app);
            paging_user_directory_destroy(app->directory);
            physical_memory_release_page(app->kernel_stack);
            for (u32 clear = 0; clear < sizeof(*app); ++clear)
                ((u8 *)app)[clear] = 0;
        }
    }
    if (active == 0 && current_slot == 0) scheduler_active = 0;
}

int user_apps_schedule_active(void) { return scheduler_active; }

static u32 *app_stack(u32 slot)
{
    return applications[slot - 1u].state == APP_RUNNING ?
               (u32 *)applications[slot - 1u].interrupt_stack : 0;
}

u32 *user_apps_schedule(u32 *interrupted_stack)
{
    u32 start = current_slot;
    u32 next = 0;
    u32 step;
    if (current_slot == 0)
    {
        main_interrupt_stack = interrupted_stack;
        user_mode_set_kernel_stack(0);
    }
    else applications[current_slot - 1u].interrupt_stack =
             (u32)interrupted_stack;
    for (step = 1; step <= APP_LIMIT; ++step)
    {
        u32 candidate = (start + step) % (APP_LIMIT + 1u);
        if (candidate == 0 || app_stack(candidate) != 0)
        {
            next = candidate;
            break;
        }
    }
    if (next == 0)
    {
        scheduler_active = any_running_app();
        paging_activate_kernel();
    }
    else if (next != 0)
    {
        UserApp *app = &applications[next - 1u];
        paging_activate(app->directory);
        user_mode_set_kernel_stack(app->kernel_stack + APP_PAGE_SIZE);
    }
    current_slot = next;
    return next == 0 ? main_interrupt_stack : app_stack(next);
}

static int user_range_valid(u32 address, u32 length)
{
    u32 end;
    u32 cursor;
    UserApp *app;
    if (current_slot == 0 || length == 0 ||
        address < APP_BASE || address > 0xFFFFFFFFu - length)
        return 0;
    end = address + length;
    if (end > APP_END) return 0;
    app = &applications[current_slot - 1u];
    cursor = address & ~(APP_PAGE_SIZE - 1u);
    while (cursor < end)
    {
        if (paging_user_lookup(app->directory, cursor) == 0) return 0;
        cursor += APP_PAGE_SIZE;
    }
    return 1;
}

static int post_event(UserApp *app, const MinisoAppEvent *event)
{
    u8 next = (u8)((app->event_head + 1u) % APP_EVENT_COUNT);
    if (next == app->event_tail) return 0;
    app->events[app->event_head] = *event;
    app->event_head = next;
    return 1;
}

static int any_running_app(void)
{
    u32 index;
    for (index = 0; index < APP_LIMIT; ++index)
        if (applications[index].state == APP_RUNNING) return 1;
    return 0;
}

void user_apps_post_key(u32 pid, const GuiKeyEvent *key)
{
    u32 index;
    MinisoAppEvent event;
    event.type = MINISO_EVENT_KEY;
    event.x = 0; event.y = 0;
    event.key = key->ch != 0 ? (u32)(u8)key->ch : (u32)key->code;
    for (index = 0; index < APP_LIMIT; ++index)
        if (applications[index].pid == pid &&
            applications[index].state == APP_RUNNING)
            (void)post_event(&applications[index], &event);
}

void user_apps_post_mouse(u32 pid, int x, int y)
{
    u32 index;
    MinisoAppEvent event;
    event.type = MINISO_EVENT_MOUSE;
    event.x = x; event.y = y; event.key = 0;
    for (index = 0; index < APP_LIMIT; ++index)
        if (applications[index].pid == pid &&
            applications[index].state == APP_RUNNING)
            (void)post_event(&applications[index], &event);
}

u32 user_apps_syscall(u32 *register_frame)
{
    UserInterruptFrame *frame = (UserInterruptFrame *)register_frame;
    UserApp *app;
    u32 length;
    if (current_slot == 0 ||
        applications[current_slot - 1u].state != APP_RUNNING)
    {
        frame->eax = 0;
        return 1;
    }
    app = &applications[current_slot - 1u];
    switch (frame->eax)
    {
    case MINISO_SYS_WRITE:
        length = frame->ecx;
        if (length <= 1024 && user_range_valid(frame->ebx, length))
        {
            miniso_gui_external_write(app->pid, (const char *)frame->ebx,
                                      length);
            frame->eax = length;
        }
        else
            frame->eax = 0;
        return 0;
    case MINISO_SYS_CLEAR:
        miniso_gui_external_clear(app->pid);
        frame->eax = 0;
        return 0;
    case MINISO_SYS_POLL_EVENT:
        if (!user_range_valid(frame->ebx, sizeof(MinisoAppEvent)))
        {
            frame->eax = 0;
            return 0;
        }
        if (app->event_tail == app->event_head)
            frame->eax = 0;
        else
        {
            *(MinisoAppEvent *)frame->ebx = app->events[app->event_tail];
            app->event_tail =
                (u8)((app->event_tail + 1u) % APP_EVENT_COUNT);
            frame->eax = 1;
        }
        return 0;
    case MINISO_SYS_TICKS:
        frame->eax = timer_ticks;
        return 0;
    case MINISO_SYS_EXIT:
        app->state = APP_EXITED;
        frame->eax = 0;
        return 1;
    default:
        frame->eax = 0;
        return 0;
    }
}

void user_apps_fault(u32 vector, u32 instruction_pointer)
{
    if (current_slot != 0)
    {
        UserApp *app = &applications[current_slot - 1u];
        app->state = APP_EXITED;
        miniso_gui_external_write(app->pid, "\nAPP FAULT\n", 11);
        (void)vector;
        (void)instruction_pointer;
    }
}
