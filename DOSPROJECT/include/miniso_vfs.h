#ifndef MINISO_VFS_H_INCLUDED
#define MINISO_VFS_H_INCLUDED

#include <stddef.h>
#include <stdint.h>

#define MINISO_VFS_PATH_MAX 260
#define MINISO_VFS_ATTRIBUTE_DIRECTORY UINT32_C(0x10)
#define MINISO_VFS_ATTRIBUTE_REPARSE_POINT UINT32_C(0x400)
#define MINISO_VFS_ERROR_SUCCESS UINT32_C(0)
#define MINISO_VFS_ERROR_GEN_FAILURE UINT32_C(31)
#define MINISO_VFS_ERROR_FILE_NOT_FOUND UINT32_C(2)
#define MINISO_VFS_ERROR_PATH_NOT_FOUND UINT32_C(3)
#define MINISO_VFS_ERROR_ACCESS_DENIED UINT32_C(5)
#define MINISO_VFS_ERROR_NOT_ENOUGH_MEMORY UINT32_C(8)
#define MINISO_VFS_ERROR_INVALID_DATA UINT32_C(13)
#define MINISO_VFS_ERROR_WRITE_FAULT UINT32_C(29)
#define MINISO_VFS_ERROR_INVALID_PARAMETER UINT32_C(87)
#define MINISO_VFS_ERROR_ALREADY_EXISTS UINT32_C(183)
#define MINISO_VFS_ERROR_FILENAME_EXCED_RANGE UINT32_C(206)
#define MINISO_VFS_ERROR_INVALID_NAME UINT32_C(123)
#define MINISO_VFS_ERROR_DIRECTORY UINT32_C(267)
#define MINISO_VFS_ERROR_DIR_NOT_EMPTY UINT32_C(145)
#define MINISO_VFS_ERROR_INSUFFICIENT_BUFFER UINT32_C(122)
#define MINISO_VFS_ERROR_NO_MORE_FILES UINT32_C(18)

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char name[MINISO_VFS_PATH_MAX];
    uint32_t attributes;
    unsigned long long size;
} MinisoVfsEntry;

int miniso_vfs_initialize(void);
const char *miniso_vfs_root(void);
uint32_t miniso_vfs_last_error(void);
int miniso_vfs_resolve(const char *relative_path, char *absolute_path,
                       size_t capacity);
int miniso_vfs_list(const char *relative_path, MinisoVfsEntry *entries,
                    size_t capacity, size_t *count);
int miniso_vfs_getcwd(char *path, size_t capacity);
int miniso_vfs_chdir(const char *path);
int miniso_vfs_mkdir(const char *relative_path);
int miniso_vfs_create_file(const char *relative_path);
int miniso_vfs_rename(const char *relative_path, const char *new_name);
int miniso_vfs_delete(const char *relative_path, int recursive);
int miniso_vfs_copy(const char *source, const char *destination);
int miniso_vfs_move(const char *source, const char *destination);
int miniso_vfs_read(const char *relative_path, void *buffer, size_t capacity,
                    size_t *bytes_read);
int miniso_vfs_write(const char *relative_path, const void *buffer, size_t size);

#ifdef __cplusplus
}
#endif

#endif
