#ifndef PAGING_H
#define PAGING_H

void paging_initialize(void);
int paging_is_enabled(void);
int paging_map_identity_range(unsigned int physical_start, unsigned int size);
unsigned int paging_kernel_directory(void);
unsigned int paging_user_directory_create(void);
void paging_user_directory_destroy(unsigned int directory);
int paging_user_map(unsigned int directory, unsigned int virtual_address,
                    unsigned int physical_address);
unsigned int paging_user_lookup(unsigned int directory,
                                unsigned int virtual_address);
void paging_activate(unsigned int directory);
void paging_activate_kernel(void);

#endif