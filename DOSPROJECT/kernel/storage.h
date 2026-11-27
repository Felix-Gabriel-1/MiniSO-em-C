#ifndef MINISO_STORAGE_H
#define MINISO_STORAGE_H

typedef unsigned int storage_u32;

#define MINISO_FS_ENTRY_COUNT 64
#define MINISO_FS_NAME_LENGTH 44

typedef struct
{
    storage_u32 id;
    storage_u32 parent;
    storage_u32 size;
    unsigned char directory;
    char name[MINISO_FS_NAME_LENGTH];
} MinisoFsEntry;

int miniso_storage_initialize(void);
int miniso_storage_ready(void);
storage_u32 miniso_storage_error(void);
int miniso_storage_list(storage_u32 parent, MinisoFsEntry *entries,
                        storage_u32 capacity, storage_u32 *count);
int miniso_storage_find(storage_u32 parent, const char *name,
                        MinisoFsEntry *entry);
int miniso_storage_change_directory(storage_u32 current, const char *name,
                                    storage_u32 *next);
int miniso_storage_create(storage_u32 parent, const char *name, int directory);
int miniso_storage_rename(storage_u32 parent, const char *name,
                          const char *new_name);
int miniso_storage_delete(storage_u32 parent, const char *name,
                          int recursive);
int miniso_storage_read(storage_u32 parent, const char *name, void *buffer,
                        storage_u32 capacity, storage_u32 *size);
int miniso_storage_read_range(storage_u32 parent, const char *name,
                             storage_u32 offset, void *buffer,
                             storage_u32 capacity,
                             storage_u32 *bytes_read);
int miniso_storage_write(storage_u32 parent, const char *name,
                         const void *buffer, storage_u32 size);
int miniso_storage_copy(storage_u32 parent, const char *source,
                        const char *destination);
int miniso_storage_move(storage_u32 parent, const char *source,
                        const char *destination);

#endif
