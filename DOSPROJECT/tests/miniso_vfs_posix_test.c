#define _XOPEN_SOURCE 700

#include "../include/miniso_vfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int check(int condition, const char *description)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s (VFS error %u)\n", description,
                (unsigned)miniso_vfs_last_error());
        return 0;
    }
    return 1;
}

int main(void)
{
    const char payload[] = "MiniSO POSIX VFS";
    char buffer[64];
    char cwd[MINISO_VFS_PATH_MAX];
    char resolved[MINISO_VFS_PATH_MAX];
    char link_path[MINISO_VFS_PATH_MAX];
    MinisoVfsEntry entries[4];
    size_t count = 0;
    size_t bytes_read = 0;
    int ok = 1;
    int written;

    if (getenv("MINISO_VFS_ROOT") == NULL) {
        fprintf(stderr, "MINISO_VFS_ROOT must point to a dedicated test directory\n");
        return 2;
    }
    ok &= check(miniso_vfs_initialize(), "initialize configured root");
    ok &= check(miniso_vfs_mkdir("folder"), "create directory");
    ok &= check(miniso_vfs_create_file("folder/source.txt"), "create file");
    ok &= check(miniso_vfs_write("folder/source.txt", payload,
                                 sizeof(payload)), "write file");
    ok &= check(miniso_vfs_mkdir("folder/nested") &&
                miniso_vfs_create_file("folder/nested/deep.txt"),
                "create nested directory and file");
    ok &= check(miniso_vfs_copy("folder/source.txt", "folder/copy.txt"),
                "copy file without replacing existing files");
    ok &= check(!miniso_vfs_copy("folder/source.txt", "folder/copy.txt") &&
                miniso_vfs_last_error() == MINISO_VFS_ERROR_ALREADY_EXISTS,
                "reject overwriting copy destination");
    ok &= check(miniso_vfs_rename("folder/copy.txt", "renamed.txt"),
                "rename file");
    ok &= check(miniso_vfs_move("folder/renamed.txt", "folder/moved.txt"),
                "move file");
    ok &= check(miniso_vfs_read("folder/moved.txt", buffer, sizeof(buffer),
                                &bytes_read) &&
                bytes_read == sizeof(payload) &&
                memcmp(buffer, payload, sizeof(payload)) == 0,
                "read copied file contents");
    ok &= check(!miniso_vfs_read("folder/moved.txt", buffer, 2, &bytes_read) &&
                miniso_vfs_last_error() ==
                    MINISO_VFS_ERROR_INSUFFICIENT_BUFFER &&
                bytes_read == 0,
                "report undersized read buffer");
    ok &= check(!miniso_vfs_list("folder", entries, 1, &count) &&
                miniso_vfs_last_error() ==
                    MINISO_VFS_ERROR_INSUFFICIENT_BUFFER &&
                count == 3,
                "report undersized directory listing buffer");
    ok &= check(miniso_vfs_list("folder", entries, 4, &count) && count == 3,
                "list directory entries");
    ok &= check(miniso_vfs_chdir("folder") &&
                miniso_vfs_getcwd(cwd, sizeof(cwd)) &&
                strcmp(cwd, "folder") == 0 &&
                miniso_vfs_chdir(".."),
                "change and report virtual working directory");
    ok &= check(!miniso_vfs_resolve("../outside", resolved, sizeof(resolved)) &&
                miniso_vfs_last_error() == MINISO_VFS_ERROR_ACCESS_DENIED,
                "reject parent traversal above the virtual root");

    written = snprintf(link_path, sizeof(link_path), "%s/link",
                       miniso_vfs_root());
    ok &= check(written > 0 && (size_t)written < sizeof(link_path) &&
                symlink("/etc/passwd", link_path) == 0,
                "create symlink escape test fixture");
    if (written > 0 && (size_t)written < sizeof(link_path)) {
        ok &= check(!miniso_vfs_resolve("link", resolved, sizeof(resolved)) &&
                    miniso_vfs_last_error() ==
                        MINISO_VFS_ERROR_ACCESS_DENIED,
                    "reject symlinks inside the virtual root");
        unlink(link_path);
    }
    ok &= check(miniso_vfs_delete("folder", 1),
                "recursively delete virtual directory");
    ok &= check(miniso_vfs_list("", NULL, 0, &count) && count == 0,
                "confirm test directory is empty");
    return ok ? 0 : 1;
}
