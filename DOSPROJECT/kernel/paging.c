#include "paging.h"
#include "physical_memory.h"

typedef unsigned int u32;

#define PAGE_DIRECTORY_ENTRIES 1024u
#define PAGE_TABLE_ENTRIES 1024u
#define IDENTITY_TABLE_COUNT 64u
#define PAGE_SIZE 4096u
#define PAGE_PRESENT 0x01u
#define PAGE_RW 0x02u
#define PAGE_USER 0x04u
#define USER_DIRECTORY_INDEX 256u
#define USER_ADDRESS_START 0x40000000u
#define USER_ADDRESS_END 0x40400000u

static u32 page_directory[PAGE_DIRECTORY_ENTRIES]
    __attribute__((aligned(PAGE_SIZE)));
static u32 identity_page_tables[IDENTITY_TABLE_COUNT][PAGE_TABLE_ENTRIES]
    __attribute__((aligned(PAGE_SIZE)));

void paging_initialize(void)
{
    u32 directory_index;
    u32 table_index;
    u32 cr0;
    u32 page_directory_address;

    for (directory_index = 0;
         directory_index < PAGE_DIRECTORY_ENTRIES;
         ++directory_index)
    {
        page_directory[directory_index] = 0;
    }
    for (directory_index = 0;
         directory_index < IDENTITY_TABLE_COUNT;
         ++directory_index)
    {
        page_directory[directory_index] =
            (u32)identity_page_tables[directory_index] |
            (PAGE_PRESENT | PAGE_RW);
        for (table_index = 0; table_index < PAGE_TABLE_ENTRIES; ++table_index)
        {
            u32 physical_address =
                (directory_index * PAGE_TABLE_ENTRIES + table_index) *
                PAGE_SIZE;
            identity_page_tables[directory_index][table_index] =
                physical_address == 0 ?
                    0 : (physical_address | PAGE_PRESENT | PAGE_RW);
        }
    }

    page_directory_address = (u32)page_directory;
    __asm__ volatile ("mov %0, %%cr3"
                      :
                      : "r"(page_directory_address)
                      : "memory");
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000u;
    __asm__ volatile ("mov %0, %%cr0"
                      :
                      : "r"(cr0)
                      : "memory");
}

int paging_is_enabled(void)
{
    u32 cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    return (cr0 & 0x80000000u) != 0;
}

int paging_map_identity_range(u32 physical_start, u32 size)
{
    u32 addr;
    u32 end_page;
    u32 page_directory_address;

    if (size == 0u)
    {
        return 1;
    }

    addr = physical_start & ~(PAGE_SIZE - 1u);
    end_page = (physical_start + size - 1u) & ~(PAGE_SIZE - 1u);

    for (;;)
    {
        u32 directory_index = addr >> 22;
        u32 table_index = (addr >> 12) & 0x3FFu;
        u32 *page_table;

        if ((page_directory[directory_index] & PAGE_PRESENT) == 0u)
        {
            u32 table_phys = physical_memory_allocate_page();
            u32 i;

            if (table_phys == 0u)
            {
                return 0;
            }
            page_table = (u32 *)table_phys;
            for (i = 0; i < PAGE_TABLE_ENTRIES; ++i)
            {
                page_table[i] = 0u;
            }
            page_directory[directory_index] =
                table_phys | PAGE_PRESENT | PAGE_RW;
        }
        else
        {
            page_table = (u32 *)(page_directory[directory_index] & ~0xFFFu);
        }

        page_table[table_index] =
            (addr == 0u) ? 0u : (addr | PAGE_PRESENT | PAGE_RW);

        if (addr == end_page)
        {
            break;
        }
        addr += PAGE_SIZE;
    }

    page_directory_address = (u32)page_directory;
    __asm__ volatile ("mov %0, %%cr3"
                      :
                      : "r"(page_directory_address)
                      : "memory");
    return 1;
}

u32 paging_kernel_directory(void)
{
    return (u32)page_directory;
}

u32 paging_user_directory_create(void)
{
    u32 directory_address = physical_memory_allocate_page();
    u32 table_address;
    u32 *directory;
    u32 index;
    if (directory_address == 0u)
    {
        return 0u;
    }
    table_address = physical_memory_allocate_page();
    if (table_address == 0u)
    {
        physical_memory_release_page(directory_address);
        return 0u;
    }

    directory = (u32 *)directory_address;
    for (index = 0; index < PAGE_DIRECTORY_ENTRIES; ++index)
    {
        directory[index] = page_directory[index];
    }
    directory[USER_DIRECTORY_INDEX] =
        table_address | PAGE_PRESENT | PAGE_RW | PAGE_USER;
    return directory_address;
}

void paging_user_directory_destroy(u32 directory_address)
{
    u32 *directory;
    u32 table_address;
    if (directory_address == 0u || directory_address == (u32)page_directory)
    {
        return;
    }
    directory = (u32 *)directory_address;
    table_address = directory[USER_DIRECTORY_INDEX] & ~(PAGE_SIZE - 1u);
    if ((directory[USER_DIRECTORY_INDEX] & PAGE_PRESENT) != 0u &&
        table_address != 0u)
    {
        physical_memory_release_page(table_address);
    }
    physical_memory_release_page(directory_address);
}

int paging_user_map(u32 directory_address, u32 virtual_address,
                    u32 physical_address)
{
    u32 *directory;
    u32 *table;
    u32 directory_index = virtual_address >> 22;
    u32 table_index = (virtual_address >> 12) & 0x3FFu;
    u32 entry;
    if (directory_address == 0u ||
        (virtual_address & (PAGE_SIZE - 1u)) != 0u ||
        (physical_address & (PAGE_SIZE - 1u)) != 0u ||
        virtual_address < USER_ADDRESS_START ||
        virtual_address >= USER_ADDRESS_END ||
        directory_index != USER_DIRECTORY_INDEX)
    {
        return 0;
    }
    directory = (u32 *)directory_address;
    entry = directory[directory_index];
    if ((entry & (PAGE_PRESENT | PAGE_USER)) !=
        (PAGE_PRESENT | PAGE_USER))
    {
        return 0;
    }
    table = (u32 *)(entry & ~(PAGE_SIZE - 1u));
    if ((table[table_index] & PAGE_PRESENT) != 0u)
    {
        return 0;
    }
    table[table_index] = physical_address | PAGE_PRESENT | PAGE_RW | PAGE_USER;
    return 1;
}

u32 paging_user_lookup(u32 directory_address, u32 virtual_address)
{
    u32 *directory;
    u32 *table;
    u32 entry;
    u32 page_entry;
    if (directory_address == 0u || virtual_address < USER_ADDRESS_START ||
        virtual_address >= USER_ADDRESS_END)
    {
        return 0u;
    }
    directory = (u32 *)directory_address;
    entry = directory[virtual_address >> 22];
    if ((entry & (PAGE_PRESENT | PAGE_USER)) !=
        (PAGE_PRESENT | PAGE_USER))
    {
        return 0u;
    }
    table = (u32 *)(entry & ~(PAGE_SIZE - 1u));
    page_entry = table[(virtual_address >> 12) & 0x3FFu];
    if ((page_entry & (PAGE_PRESENT | PAGE_USER)) !=
        (PAGE_PRESENT | PAGE_USER))
    {
        return 0u;
    }
    return (page_entry & ~(PAGE_SIZE - 1u)) |
           (virtual_address & (PAGE_SIZE - 1u));
}

void paging_activate(u32 directory_address)
{
    if (directory_address != 0u)
    {
        __asm__ volatile ("mov %0, %%cr3"
                          :
                          : "r"(directory_address)
                          : "memory");
    }
}

void paging_activate_kernel(void)
{
    paging_activate((u32)page_directory);
}