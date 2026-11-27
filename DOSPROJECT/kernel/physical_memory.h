#ifndef MINISO_PHYSICAL_MEMORY_H
#define MINISO_PHYSICAL_MEMORY_H

typedef unsigned int physical_u32;

void physical_memory_initialize(physical_u32 memory_upper_kib,
                                physical_u32 kernel_end,
                                physical_u32 boot_info_address,
                                physical_u32 memory_map_length,
                                physical_u32 memory_map_address,
                                int memory_map_available);
physical_u32 physical_memory_managed_pages(void);
physical_u32 physical_memory_free_pages(void);
physical_u32 physical_memory_total_kib(void);
physical_u32 physical_memory_allocate_page(void);
int physical_memory_release_page(physical_u32 address);

#endif
