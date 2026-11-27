#include "physical_memory.h"

typedef unsigned char u8;
typedef unsigned long long u64;

#define PHYSICAL_PAGE_SIZE 4096u
#define PHYSICAL_FIRST_PAGE 256u
#define PHYSICAL_MAX_PAGES 65536u
#define PHYSICAL_BITMAP_BYTES (PHYSICAL_MAX_PAGES / 8u)
#define PHYSICAL_MAX_ADDRESS (PHYSICAL_MAX_PAGES * PHYSICAL_PAGE_SIZE)

static u8 page_bitmap[PHYSICAL_BITMAP_BYTES];
static u8 usable_page_bitmap[PHYSICAL_BITMAP_BYTES];
static physical_u32 first_usable_page;
static physical_u32 page_limit;
static physical_u32 managed_pages;
static physical_u32 free_pages;
static physical_u32 allocation_cursor;
static physical_u32 detected_memory_kib;

typedef struct __attribute__((packed))
{
    physical_u32 size;
    u64 base;
    u64 length;
    physical_u32 type;
} MultibootMemoryMapEntry;

static int page_is_used(physical_u32 page)
{
    return (page_bitmap[page / 8u] & (u8)(1u << (page % 8u))) != 0;
}

static int page_is_usable(physical_u32 page)
{
    return (usable_page_bitmap[page / 8u] &
            (u8)(1u << (page % 8u))) != 0;
}

static void set_page_used(physical_u32 page)
{
    page_bitmap[page / 8u] |= (u8)(1u << (page % 8u));
}

static void set_page_usable(physical_u32 page)
{
    usable_page_bitmap[page / 8u] |=
        (u8)(1u << (page % 8u));
}

static void set_page_unusable(physical_u32 page)
{
    usable_page_bitmap[page / 8u] &=
        (u8)~(1u << (page % 8u));
}

static void set_page_free(physical_u32 page)
{
    page_bitmap[page / 8u] &= (u8)~(1u << (page % 8u));
}

static void clear_page(physical_u32 address)
{
    volatile physical_u32 *words = (volatile physical_u32 *)address;
    physical_u32 index;

    for (index = 0; index < PHYSICAL_PAGE_SIZE / sizeof(*words); ++index)
    {
        words[index] = 0;
    }
}

static physical_u32 disable_interrupts(void)
{
    physical_u32 flags;
    __asm__ volatile ("pushfl; popl %0; cli"
                      : "=r"(flags)
                      :
                      : "memory");
    return flags;
}

static void restore_interrupts(physical_u32 flags)
{
    __asm__ volatile ("pushl %0; popfl"
                      :
                      : "r"(flags)
                      : "memory", "cc");
}

static void make_page_usable(physical_u32 page)
{
    if (page >= first_usable_page && page < PHYSICAL_MAX_PAGES &&
        !page_is_usable(page))
    {
        set_page_usable(page);
        set_page_free(page);
        ++free_pages;
        ++managed_pages;
        if (page_limit <= page)
        {
            page_limit = page + 1u;
        }
    }
}

static void mark_usable_region(u64 base, u64 length)
{
    u64 end = base + length;
    u64 first_address = (u64)first_usable_page * PHYSICAL_PAGE_SIZE;
    physical_u32 first_page;
    physical_u32 end_page;
    physical_u32 page;

    if (length == 0 || end < base || end <= first_address ||
        base >= PHYSICAL_MAX_ADDRESS)
    {
        return;
    }
    if (base < first_address)
    {
        base = first_address;
    }
    if (end > PHYSICAL_MAX_ADDRESS)
    {
        end = PHYSICAL_MAX_ADDRESS;
    }
    first_page = (physical_u32)((base + PHYSICAL_PAGE_SIZE - 1u) /
                                PHYSICAL_PAGE_SIZE);
    end_page = (physical_u32)(end / PHYSICAL_PAGE_SIZE);
    for (page = first_page; page < end_page; ++page)
    {
        make_page_usable(page);
    }
}

static void reserve_page(physical_u32 page)
{
    if (page >= first_usable_page && page < page_limit &&
        page_is_usable(page))
    {
        set_page_unusable(page);
        set_page_used(page);
        --free_pages;
        --managed_pages;
    }
}

void physical_memory_initialize(physical_u32 memory_upper_kib,
                                physical_u32 kernel_end,
                                physical_u32 boot_info_address,
                                physical_u32 memory_map_length,
                                physical_u32 memory_map_address,
                                int memory_map_available)
{
    physical_u32 index;
    u64 memory_top;
    physical_u32 kernel_first_free_page;
    physical_u32 offset;

    for (index = 0; index < PHYSICAL_BITMAP_BYTES; ++index)
    {
        page_bitmap[index] = 0xFF;
        usable_page_bitmap[index] = 0;
    }
    first_usable_page = 0;
    page_limit = 0;
    managed_pages = 0;
    free_pages = 0;
    detected_memory_kib = memory_upper_kib != 0 ?
        (memory_upper_kib > 0xFFFFFFFFu - 1024u ?
             0xFFFFFFFFu : 1024u + memory_upper_kib) : 0;
    allocation_cursor = 0;
    kernel_first_free_page =
        (kernel_end + PHYSICAL_PAGE_SIZE - 1u) / PHYSICAL_PAGE_SIZE;
    if (kernel_first_free_page < PHYSICAL_FIRST_PAGE)
    {
        kernel_first_free_page = PHYSICAL_FIRST_PAGE;
    }
    if (kernel_first_free_page >= PHYSICAL_MAX_PAGES)
    {
        return;
    }

    first_usable_page = kernel_first_free_page;
    allocation_cursor = first_usable_page;

    if (memory_map_available)
    {
        offset = 0;
        while (offset <= memory_map_length &&
               memory_map_length - offset >= sizeof(physical_u32))
        {
            const MultibootMemoryMapEntry *entry;
            physical_u32 remaining = memory_map_length - offset;
            u64 base;

            if (memory_map_address > 0xFFFFFFFFu - offset ||
                remaining < sizeof(physical_u32))
            {
                break;
            }
            entry = (const MultibootMemoryMapEntry *)
                (memory_map_address + offset);
            if (entry->size < 20u ||
                entry->size > remaining - sizeof(physical_u32))
            {
                break;
            }
            if (entry->type == 1)
            {
                u64 usable_end;
                base = entry->base;
                usable_end = base + entry->length;
                if (usable_end >= base)
                {
                    memory_top = usable_end / 1024u;
                    if (memory_top > 0xFFFFFFFFu)
                        memory_top = 0xFFFFFFFFu;
                    if ((physical_u32)memory_top > detected_memory_kib)
                        detected_memory_kib = (physical_u32)memory_top;
                }
                mark_usable_region(base, entry->length);
            }
            offset += entry->size + sizeof(physical_u32);
        }
    }
    else if (memory_upper_kib != 0)
    {
        memory_top = 0x00100000ULL + (u64)memory_upper_kib * 1024ULL;
        if (memory_top > PHYSICAL_MAX_ADDRESS)
        {
            memory_top = PHYSICAL_MAX_ADDRESS;
        }
        page_limit = (physical_u32)(memory_top / PHYSICAL_PAGE_SIZE);
        for (index = first_usable_page; index < page_limit; ++index)
        {
            make_page_usable(index);
        }
    }

    allocation_cursor = first_usable_page;

    reserve_page(boot_info_address / PHYSICAL_PAGE_SIZE);
    if ((boot_info_address % PHYSICAL_PAGE_SIZE) >
        PHYSICAL_PAGE_SIZE - 12u)
    {
        reserve_page(boot_info_address / PHYSICAL_PAGE_SIZE + 1u);
    }
}

physical_u32 physical_memory_managed_pages(void)
{
    return managed_pages;
}

physical_u32 physical_memory_free_pages(void)
{
    physical_u32 flags = disable_interrupts();
    physical_u32 result = free_pages;
    restore_interrupts(flags);
    return result;
}

physical_u32 physical_memory_total_kib(void)
{
    return detected_memory_kib;
}

physical_u32 physical_memory_allocate_page(void)
{
    physical_u32 flags = disable_interrupts();
    physical_u32 page;
    physical_u32 start = allocation_cursor;

    for (page = start; page < page_limit; ++page)
    {
        if (!page_is_used(page))
        {
            set_page_used(page);
            --free_pages;
            allocation_cursor = page + 1u;
            if (allocation_cursor >= page_limit)
            {
                allocation_cursor = first_usable_page;
            }
            restore_interrupts(flags);
            clear_page(page * PHYSICAL_PAGE_SIZE);
            return page * PHYSICAL_PAGE_SIZE;
        }
    }
    for (page = first_usable_page; page < start; ++page)
    {
        if (!page_is_used(page))
        {
            set_page_used(page);
            --free_pages;
            allocation_cursor = page + 1u;
            restore_interrupts(flags);
            clear_page(page * PHYSICAL_PAGE_SIZE);
            return page * PHYSICAL_PAGE_SIZE;
        }
    }

    restore_interrupts(flags);
    return 0;
}

int physical_memory_release_page(physical_u32 address)
{
    physical_u32 page;
    physical_u32 flags;

    if ((address % PHYSICAL_PAGE_SIZE) != 0)
    {
        return 0;
    }
    page = address / PHYSICAL_PAGE_SIZE;
    flags = disable_interrupts();
    if (page < first_usable_page || page >= page_limit ||
        !page_is_usable(page) ||
        !page_is_used(page))
    {
        restore_interrupts(flags);
        return 0;
    }

    set_page_free(page);
    ++free_pages;
    if (page < allocation_cursor)
    {
        allocation_cursor = page;
    }
    restore_interrupts(flags);
    return 1;
}
