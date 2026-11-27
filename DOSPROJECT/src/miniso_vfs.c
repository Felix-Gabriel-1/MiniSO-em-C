#define _XOPEN_SOURCE 700

#include "../include/miniso_vfs.h"

#if defined(_WIN32)
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MINISO_BTREE_DEGREE 3
#define MINISO_BTREE_MAX_KEYS (2 * MINISO_BTREE_DEGREE - 1)

typedef struct BTreeNode {
    int count;
    int leaf;
    MinisoVfsEntry entries[MINISO_BTREE_MAX_KEYS];
    struct BTreeNode *children[MINISO_BTREE_MAX_KEYS + 1];
} BTreeNode;

static char g_root_path[MAX_PATH];
static char g_current_directory[MAX_PATH];
static DWORD g_last_error = ERROR_SUCCESS;

static int fail(DWORD error)
{
    g_last_error = error == ERROR_SUCCESS ? ERROR_GEN_FAILURE : error;
    SetLastError(g_last_error);
    return 0;
}

static BTreeNode *btree_create_node(int leaf)
{
    BTreeNode *node = (BTreeNode *)calloc(1, sizeof(*node));
    if (node != NULL) {
        node->leaf = leaf;
    }
    return node;
}

static void btree_destroy(BTreeNode *node)
{
    int i;
    if (node == NULL) {
        return;
    }
    for (i = 0; i <= node->count; ++i) {
        btree_destroy(node->children[i]);
    }
    free(node);
}

static int btree_split_child(BTreeNode *parent, int index)
{
    BTreeNode *child = parent->children[index];
    BTreeNode *right = btree_create_node(child->leaf);
    int i;

    if (right == NULL) {
        return 0;
    }
    right->count = MINISO_BTREE_DEGREE - 1;
    for (i = 0; i < right->count; ++i) {
        right->entries[i] = child->entries[i + MINISO_BTREE_DEGREE];
    }
    if (!child->leaf) {
        for (i = 0; i < MINISO_BTREE_DEGREE; ++i) {
            right->children[i] = child->children[i + MINISO_BTREE_DEGREE];
            child->children[i + MINISO_BTREE_DEGREE] = NULL;
        }
    }
    child->count = MINISO_BTREE_DEGREE - 1;

    for (i = parent->count; i >= index + 1; --i) {
        parent->children[i + 1] = parent->children[i];
    }
    parent->children[index + 1] = right;
    for (i = parent->count - 1; i >= index; --i) {
        parent->entries[i + 1] = parent->entries[i];
    }
    parent->entries[index] = child->entries[MINISO_BTREE_DEGREE - 1];
    ++parent->count;
    return 1;
}

static int btree_insert_non_full(BTreeNode *node, const MinisoVfsEntry *entry)
{
    int index = node->count - 1;
    int comparison;

    while (index >= 0 &&
           (comparison = _stricmp(entry->name, node->entries[index].name)) < 0) {
        if (node->leaf) {
            node->entries[index + 1] = node->entries[index];
        }
        --index;
    }
    if (index >= 0 &&
        _stricmp(entry->name, node->entries[index].name) == 0) {
        node->entries[index] = *entry;
        return 1;
    }
    if (node->leaf) {
        node->entries[index + 1] = *entry;
        ++node->count;
        return 1;
    }

    ++index;
    if (node->children[index]->count == MINISO_BTREE_MAX_KEYS) {
        if (!btree_split_child(node, index)) {
            return 0;
        }
        comparison = _stricmp(entry->name, node->entries[index].name);
        if (comparison == 0) {
            node->entries[index] = *entry;
            return 1;
        }
        if (comparison > 0) {
            ++index;
        }
    }
    return btree_insert_non_full(node->children[index], entry);
}

static int btree_insert(BTreeNode **root, const MinisoVfsEntry *entry)
{
    BTreeNode *new_root;
    if (*root == NULL) {
        *root = btree_create_node(1);
        if (*root == NULL) {
            return 0;
        }
    }
    if ((*root)->count < MINISO_BTREE_MAX_KEYS) {
        return btree_insert_non_full(*root, entry);
    }

    new_root = btree_create_node(0);
    if (new_root == NULL) {
        return 0;
    }
    new_root->children[0] = *root;
    if (!btree_split_child(new_root, 0)) {
        free(new_root);
        return 0;
    }
    *root = new_root;
    return btree_insert_non_full(*root, entry);
}

static int btree_copy_in_order(const BTreeNode *node, MinisoVfsEntry *entries,
                               size_t capacity, size_t *count)
{
    int i;
    if (node == NULL) {
        return 1;
    }
    for (i = 0; i < node->count; ++i) {
        if (!btree_copy_in_order(node->children[i], entries, capacity, count)) {
            return 0;
        }
        if (entries != NULL && *count < capacity) {
            entries[*count] = node->entries[i];
        }
        ++*count;
    }
    return btree_copy_in_order(node->children[node->count], entries,
                               capacity, count);
}

static int valid_component(const char *component, size_t length)
{
    size_t i;
    if (length == 0 || length >= MAX_PATH ||
        component[length - 1] == '.' || component[length - 1] == ' ') {
        return 0;
    }
    for (i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)component[i];
        if (c < 32 || c == 127 || c == ':' || c == '*' || c == '?' ||
            c == '"' || c == '<' || c == '>' || c == '|') {
            return 0;
        }
    }
    return 1;
}

static int normalize_path(const char *path, const char *base, int allow_parent,
                         char *normalized)
{
    size_t out_length = 0;
    const char *cursor;
    char component[MAX_PATH];

    normalized[0] = '\0';
    if (path == NULL) {
        return fail(ERROR_INVALID_PARAMETER);
    }
    if (path[0] != '\\' && path[0] != '/' && base != NULL && *base != '\0') {
        size_t base_length = strlen(base);
        if (base_length >= MAX_PATH) {
            return fail(ERROR_FILENAME_EXCED_RANGE);
        }
        memcpy(normalized, base, base_length + 1);
        out_length = base_length;
    }

    cursor = path;
    if (cursor[0] != '\0' &&
        ((cursor[0] >= 'A' && cursor[0] <= 'Z') ||
         (cursor[0] >= 'a' && cursor[0] <= 'z')) &&
        cursor[1] == ':') {
        return fail(ERROR_ACCESS_DENIED);
    }

    while (*cursor != '\0') {
        size_t length = 0;
        while (*cursor == '\\' || *cursor == '/') {
            ++cursor;
        }
        if (*cursor == '\0') {
            break;
        }
        while (cursor[length] != '\0' &&
               cursor[length] != '\\' && cursor[length] != '/') {
            if (length + 1 >= sizeof(component)) {
                return fail(ERROR_FILENAME_EXCED_RANGE);
            }
            component[length] = cursor[length];
            ++length;
        }
        component[length] = '\0';
        cursor += length;

        if (strcmp(component, ".") == 0) {
            continue;
        }
        if (strcmp(component, "..") == 0) {
            char *last_separator;
            if (!allow_parent) {
                return fail(ERROR_ACCESS_DENIED);
            }
            last_separator = strrchr(normalized, '\\');
            if (last_separator != NULL) {
                *last_separator = '\0';
                out_length = (size_t)(last_separator - normalized);
            } else {
                normalized[0] = '\0';
                out_length = 0;
            }
            continue;
        }
        if (!valid_component(component, length)) {
            return fail(ERROR_INVALID_NAME);
        }
        if (out_length != 0) {
            if (out_length + 1 >= MAX_PATH) {
                return fail(ERROR_FILENAME_EXCED_RANGE);
            }
            normalized[out_length++] = '\\';
        }
        if (out_length + length >= MAX_PATH) {
            return fail(ERROR_FILENAME_EXCED_RANGE);
        }
        memcpy(normalized + out_length, component, length);
        out_length += length;
        normalized[out_length] = '\0';
    }
    return 1;
}

static int ensure_directory(const char *path)
{
    DWORD attributes;
    if (CreateDirectoryA(path, NULL)) {
        return 1;
    }
    if (GetLastError() != ERROR_ALREADY_EXISTS) {
        return fail(GetLastError());
    }
    attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES ||
        (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return fail(attributes == INVALID_FILE_ATTRIBUTES ?
                    GetLastError() : ERROR_DIRECTORY);
    }
    return 1;
}

int miniso_vfs_initialize(void)
{
    char local_app_data[MAX_PATH];
    char configured_root[MAX_PATH];
    DWORD length;
    int written;

    if (g_root_path[0] != '\0') {
        g_last_error = ERROR_SUCCESS;
        return 1;
    }
    length = GetEnvironmentVariableA("MINISO_VFS_ROOT", configured_root,
                                     sizeof(configured_root));
    if (length != 0) {
        if (length >= sizeof(configured_root)) {
            return fail(ERROR_FILENAME_EXCED_RANGE);
        }
        strcpy(g_root_path, configured_root);
        if (!ensure_directory(g_root_path)) {
            g_root_path[0] = '\0';
            return 0;
        }
        g_current_directory[0] = '\0';
        g_last_error = ERROR_SUCCESS;
        return 1;
    }

    length = GetEnvironmentVariableA("LOCALAPPDATA", local_app_data,
                                     sizeof(local_app_data));
    if (length == 0 || length >= sizeof(local_app_data)) {
        return fail(length >= sizeof(local_app_data) ?
                    ERROR_FILENAME_EXCED_RANGE : GetLastError());
    }

    written = snprintf(g_root_path, sizeof(g_root_path),
                       "%s\\MiniSO\\VirtualDisk", local_app_data);
    if (written < 0 || (size_t)written >= sizeof(g_root_path)) {
        g_root_path[0] = '\0';
        return fail(ERROR_FILENAME_EXCED_RANGE);
    }

    written = snprintf(local_app_data + length,
                       sizeof(local_app_data) - length,
                       "%sMiniSO", local_app_data[length - 1] == '\\' ||
                                   local_app_data[length - 1] == '/' ? "" : "\\");
    if (written < 0 || (size_t)written >= sizeof(local_app_data) - length) {
        g_root_path[0] = '\0';
        return fail(ERROR_FILENAME_EXCED_RANGE);
    }
    if (!ensure_directory(local_app_data) ||
        !ensure_directory(g_root_path)) {
        g_root_path[0] = '\0';
        return 0;
    }

    g_current_directory[0] = '\0';
    g_last_error = ERROR_SUCCESS;
    return 1;
}

const char *miniso_vfs_root(void)
{
    if (!miniso_vfs_initialize()) {
        return NULL;
    }
    return g_root_path;
}

uint32_t miniso_vfs_last_error(void)
{
    return g_last_error;
}

static int build_path(const char *relative_path, char *absolute_path,
                      size_t capacity, char *normalized)
{
    size_t root_length;
    size_t relative_length;
    DWORD attributes;
    char current[MAX_PATH];
    const char *cursor;

    if (!miniso_vfs_initialize()) {
        return 0;
    }
    if (absolute_path == NULL || capacity == 0) {
        return fail(ERROR_INVALID_PARAMETER);
    }
    if (!normalize_path(relative_path, NULL, 0, normalized)) {
        return 0;
    }

    root_length = strlen(g_root_path);
    relative_length = strlen(normalized);
    if (root_length + (relative_length == 0 ? 1 : relative_length + 1) >= MAX_PATH ||
        root_length + (relative_length == 0 ? 1 : relative_length + 1) >= capacity) {
        return fail(ERROR_FILENAME_EXCED_RANGE);
    }
    memcpy(absolute_path, g_root_path, root_length + 1);
    if (relative_length != 0) {
        if (absolute_path[root_length - 1] != '\\' &&
            absolute_path[root_length - 1] != '/') {
            absolute_path[root_length++] = '\\';
            absolute_path[root_length] = '\0';
        }
        memcpy(absolute_path + root_length, normalized, relative_length + 1);
    }

    attributes = GetFileAttributesA(g_root_path);
    if (attributes == INVALID_FILE_ATTRIBUTES ||
        (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        return fail(attributes == INVALID_FILE_ATTRIBUTES ?
                    GetLastError() : ERROR_ACCESS_DENIED);
    }
    strcpy(current, g_root_path);
    cursor = normalized;
    while (*cursor != '\0') {
        const char *separator = strchr(cursor, '\\');
        const size_t component_length =
            separator == NULL ? strlen(cursor) : (size_t)(separator - cursor);
        const size_t current_length = strlen(current);
        DWORD component_attributes;
        if (current_length + component_length + 2 >= sizeof(current)) {
            return fail(ERROR_FILENAME_EXCED_RANGE);
        }
        if (current[current_length - 1] != '\\') {
            current[current_length] = '\\';
            current[current_length + 1] = '\0';
        }
        strncat(current, cursor, component_length);
        component_attributes = GetFileAttributesA(current);
        if (component_attributes != INVALID_FILE_ATTRIBUTES) {
            if ((component_attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
                return fail(ERROR_ACCESS_DENIED);
            }
            if (separator != NULL &&
                (component_attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                return fail(ERROR_DIRECTORY);
            }
        } else if (separator != NULL) {
            return fail(GetLastError());
        }
        if (separator == NULL) {
            break;
        }
        cursor = separator + 1;
    }
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_resolve(const char *relative_path, char *absolute_path,
                       size_t capacity)
{
    char normalized[MAX_PATH];
    return build_path(relative_path, absolute_path, capacity, normalized);
}

int miniso_vfs_list(const char *relative_path, MinisoVfsEntry *entries,
                    size_t capacity, size_t *count)
{
    char absolute_path[MAX_PATH];
    char normalized[MAX_PATH];
    char pattern[MAX_PATH];
    WIN32_FIND_DATAA data;
    HANDLE search;
    DWORD error;
    DWORD attributes;
    BTreeNode *root = NULL;
    size_t total = 0;
    int written;

    if (count == NULL) {
        return fail(ERROR_INVALID_PARAMETER);
    }
    *count = 0;
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    attributes = GetFileAttributesA(absolute_path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return fail(GetLastError());
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return fail(ERROR_DIRECTORY);
    }
    if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        return fail(ERROR_ACCESS_DENIED);
    }

    written = snprintf(pattern, sizeof(pattern), "%s\\*", absolute_path);
    if (written < 0 || (size_t)written >= sizeof(pattern)) {
        return fail(ERROR_FILENAME_EXCED_RANGE);
    }
    search = FindFirstFileA(pattern, &data);
    if (search == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND) {
            g_last_error = ERROR_SUCCESS;
            return 1;
        }
        return fail(error);
    }

    do {
        MinisoVfsEntry entry;
        if (strcmp(data.cFileName, ".") == 0 ||
            strcmp(data.cFileName, "..") == 0) {
            continue;
        }
        if (strlen(data.cFileName) >= sizeof(entry.name)) {
            FindClose(search);
            btree_destroy(root);
            return fail(ERROR_FILENAME_EXCED_RANGE);
        }
        memset(&entry, 0, sizeof(entry));
        strcpy(entry.name, data.cFileName);
        entry.attributes = data.dwFileAttributes;
        entry.size = ((unsigned long long)data.nFileSizeHigh << 32) |
                     data.nFileSizeLow;
        if (!btree_insert(&root, &entry)) {
            FindClose(search);
            btree_destroy(root);
            return fail(ERROR_NOT_ENOUGH_MEMORY);
        }
    } while (FindNextFileA(search, &data));

    error = GetLastError();
    FindClose(search);
    if (error != ERROR_NO_MORE_FILES) {
        btree_destroy(root);
        return fail(error);
    }

    if (!btree_copy_in_order(root, entries, capacity, &total)) {
        btree_destroy(root);
        return fail(ERROR_INVALID_DATA);
    }
    btree_destroy(root);
    *count = total;
    if (entries != NULL && capacity < total) {
        return fail(ERROR_INSUFFICIENT_BUFFER);
    }
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_getcwd(char *path, size_t capacity)
{
    size_t length;
    if (!miniso_vfs_initialize()) {
        return 0;
    }
    length = strlen(g_current_directory);
    if (path == NULL || capacity <= length) {
        return fail(ERROR_INSUFFICIENT_BUFFER);
    }
    memcpy(path, g_current_directory, length + 1);
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_chdir(const char *path)
{
    char normalized[MAX_PATH];
    char resolved_normalized[MAX_PATH];
    char absolute_path[MAX_PATH];
    DWORD attributes;

    if (!miniso_vfs_initialize()) {
        return 0;
    }
    if (!normalize_path(path, g_current_directory, 1, normalized)) {
        return 0;
    }
    if (!build_path(normalized, absolute_path, sizeof(absolute_path),
                    resolved_normalized)) {
        return 0;
    }
    attributes = GetFileAttributesA(absolute_path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return fail(GetLastError());
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return fail(ERROR_DIRECTORY);
    }
    memcpy(g_current_directory, normalized, strlen(normalized) + 1);
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_mkdir(const char *relative_path)
{
    char absolute_path[MAX_PATH];
    char normalized[MAX_PATH];
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    if (normalized[0] == '\0') {
        return fail(ERROR_ACCESS_DENIED);
    }
    if (!CreateDirectoryA(absolute_path, NULL)) {
        return fail(GetLastError());
    }
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_create_file(const char *relative_path)
{
    char absolute_path[MAX_PATH];
    char normalized[MAX_PATH];
    HANDLE file;
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    if (normalized[0] == '\0') {
        return fail(ERROR_ACCESS_DENIED);
    }
    file = CreateFileA(absolute_path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return fail(GetLastError());
    }
    if (!CloseHandle(file)) {
        return fail(GetLastError());
    }
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_rename(const char *relative_path, const char *new_name)
{
    char normalized[MAX_PATH];
    char destination[MAX_PATH];
    char parent[MAX_PATH];
    char source_absolute[MAX_PATH];
    char destination_absolute[MAX_PATH];
    char source_normalized[MAX_PATH];
    char destination_normalized[MAX_PATH];
    char *separator;
    int written;

    if (!normalize_path(relative_path, NULL, 0, normalized)) {
        return 0;
    }
    if (new_name == NULL) {
        return fail(ERROR_INVALID_PARAMETER);
    }
    if (normalized[0] == '\0') {
        return fail(ERROR_ACCESS_DENIED);
    }
    if (!valid_component(new_name, strlen(new_name))) {
        return fail(ERROR_INVALID_NAME);
    }
    strcpy(parent, normalized);
    separator = strrchr(parent, '\\');
    if (separator == NULL) {
        parent[0] = '\0';
    } else {
        *separator = '\0';
    }
    written = parent[0] == '\0' ?
        snprintf(destination, sizeof(destination), "%s", new_name) :
        snprintf(destination, sizeof(destination), "%s\\%s", parent, new_name);
    if (written < 0 || (size_t)written >= sizeof(destination)) {
        return fail(ERROR_FILENAME_EXCED_RANGE);
    }
    if (!build_path(normalized, source_absolute, sizeof(source_absolute),
                    source_normalized) ||
        !build_path(destination, destination_absolute,
                    sizeof(destination_absolute), destination_normalized)) {
        return 0;
    }
    if (!MoveFileA(source_absolute, destination_absolute)) {
        return fail(GetLastError());
    }
    g_last_error = ERROR_SUCCESS;
    return 1;
}

static int delete_tree(const char *path, DWORD *error)
{
    DWORD attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        *error = GetLastError();
        return 0;
    }
    if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 ||
        (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        BOOL removed = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ?
            RemoveDirectoryA(path) : DeleteFileA(path);
        if (!removed) {
            *error = GetLastError();
            return 0;
        }
        return 1;
    }

    {
        char pattern[MAX_PATH];
        WIN32_FIND_DATAA data;
        HANDLE search;
        int written = snprintf(pattern, sizeof(pattern), "%s\\*", path);
        if (written < 0 || (size_t)written >= sizeof(pattern)) {
            *error = ERROR_FILENAME_EXCED_RANGE;
            return 0;
        }
        search = FindFirstFileA(pattern, &data);
        if (search == INVALID_HANDLE_VALUE) {
            *error = GetLastError();
            return 0;
        }
        do {
            char child[MAX_PATH];
            if (strcmp(data.cFileName, ".") == 0 ||
                strcmp(data.cFileName, "..") == 0) {
                continue;
            }
            written = snprintf(child, sizeof(child), "%s\\%s",
                               path, data.cFileName);
            if (written < 0 || (size_t)written >= sizeof(child)) {
                *error = ERROR_FILENAME_EXCED_RANGE;
                FindClose(search);
                return 0;
            }
            if (!delete_tree(child, error)) {
                FindClose(search);
                return 0;
            }
        } while (FindNextFileA(search, &data));

        *error = GetLastError();
        FindClose(search);
        if (*error != ERROR_NO_MORE_FILES) {
            return 0;
        }
    }

    if (!RemoveDirectoryA(path)) {
        *error = GetLastError();
        return 0;
    }
    return 1;
}

int miniso_vfs_delete(const char *relative_path, int recursive)
{
    char absolute_path[MAX_PATH];
    char normalized[MAX_PATH];
    DWORD attributes;
    DWORD error;

    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    if (normalized[0] == '\0') {
        return fail(ERROR_ACCESS_DENIED);
    }
    attributes = GetFileAttributesA(absolute_path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return fail(GetLastError());
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        if (recursive) {
            if (!delete_tree(absolute_path, &error)) {
                return fail(error);
            }
        } else if (!RemoveDirectoryA(absolute_path)) {
            return fail(GetLastError());
        }
    } else if (!DeleteFileA(absolute_path)) {
        return fail(GetLastError());
    }
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_copy(const char *source, const char *destination)
{
    char source_path[MAX_PATH];
    char destination_path[MAX_PATH];
    char normalized[MAX_PATH];
    if (!build_path(source, source_path, sizeof(source_path), normalized) ||
        !build_path(destination, destination_path, sizeof(destination_path),
                    normalized)) {
        return 0;
    }
    if (!CopyFileA(source_path, destination_path, TRUE)) {
        return fail(GetLastError());
    }
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_move(const char *source, const char *destination)
{
    char source_path[MAX_PATH];
    char destination_path[MAX_PATH];
    char normalized[MAX_PATH];
    if (!build_path(source, source_path, sizeof(source_path), normalized) ||
        !build_path(destination, destination_path, sizeof(destination_path),
                    normalized)) {
        return 0;
    }
    if (!MoveFileA(source_path, destination_path)) {
        return fail(GetLastError());
    }
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_read(const char *relative_path, void *buffer, size_t capacity,
                    size_t *bytes_read)
{
    char absolute_path[MAX_PATH];
    char normalized[MAX_PATH];
    LARGE_INTEGER size;
    HANDLE file;
    DWORD read_count = 0;

    if (bytes_read == NULL || (buffer == NULL && capacity != 0)) {
        return fail(ERROR_INVALID_PARAMETER);
    }
    *bytes_read = 0;
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    file = CreateFileA(absolute_path, GENERIC_READ, FILE_SHARE_READ, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return fail(GetLastError());
    }
    if (!GetFileSizeEx(file, &size)) {
        DWORD error = GetLastError();
        CloseHandle(file);
        return fail(error);
    }
    if (size.QuadPart < 0 || (unsigned long long)size.QuadPart > capacity ||
        (unsigned long long)size.QuadPart > MAXDWORD) {
        CloseHandle(file);
        return fail(ERROR_INSUFFICIENT_BUFFER);
    }
    if (size.QuadPart != 0 &&
        !ReadFile(file, buffer, (DWORD)size.QuadPart, &read_count, NULL)) {
        DWORD error = GetLastError();
        CloseHandle(file);
        return fail(error);
    }
    if (!CloseHandle(file)) {
        return fail(GetLastError());
    }
    *bytes_read = read_count;
    g_last_error = ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_write(const char *relative_path, const void *buffer, size_t size)
{
    char absolute_path[MAX_PATH];
    char normalized[MAX_PATH];
    HANDLE file;
    const unsigned char *data = (const unsigned char *)buffer;
    size_t written_total = 0;

    if ((buffer == NULL && size != 0) || size > (size_t)MAXDWORD) {
        return fail(ERROR_INVALID_PARAMETER);
    }
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    if (normalized[0] == '\0') {
        return fail(ERROR_ACCESS_DENIED);
    }
    file = CreateFileA(absolute_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return fail(GetLastError());
    }
    while (written_total < size) {
        DWORD chunk = (DWORD)((size - written_total) > MAXDWORD ?
                                  MAXDWORD : (size - written_total));
        DWORD written = 0;
        if (!WriteFile(file, data + written_total, chunk, &written, NULL) ||
            written == 0) {
            DWORD error = GetLastError();
            CloseHandle(file);
            return fail(error == ERROR_SUCCESS ? ERROR_WRITE_FAULT : error);
        }
        written_total += written;
    }
    if (!FlushFileBuffers(file)) {
        DWORD error = GetLastError();
        CloseHandle(file);
        return fail(error);
    }
    if (!CloseHandle(file)) {
        return fail(GetLastError());
    }
    g_last_error = ERROR_SUCCESS;
    return 1;
}
#else

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static char g_root_path[MINISO_VFS_PATH_MAX];
static char g_current_directory[MINISO_VFS_PATH_MAX];
static uint32_t g_last_error = MINISO_VFS_ERROR_SUCCESS;

static int fail(uint32_t error)
{
    g_last_error = error == MINISO_VFS_ERROR_SUCCESS ?
        MINISO_VFS_ERROR_GEN_FAILURE : error;
    return 0;
}

static uint32_t error_from_errno(int error)
{
    switch (error) {
    case EACCES:
    case EPERM:
        return MINISO_VFS_ERROR_ACCESS_DENIED;
    case EEXIST:
        return MINISO_VFS_ERROR_ALREADY_EXISTS;
    case EINVAL:
        return MINISO_VFS_ERROR_INVALID_PARAMETER;
    case EISDIR:
    case ENOTDIR:
        return MINISO_VFS_ERROR_DIRECTORY;
    case ENAMETOOLONG:
        return MINISO_VFS_ERROR_FILENAME_EXCED_RANGE;
    case ENOENT:
        return MINISO_VFS_ERROR_PATH_NOT_FOUND;
    case ENOMEM:
    case ENOSPC:
        return MINISO_VFS_ERROR_NOT_ENOUGH_MEMORY;
    case ENOTEMPTY:
        return MINISO_VFS_ERROR_DIR_NOT_EMPTY;
    default:
        return MINISO_VFS_ERROR_GEN_FAILURE;
    }
}

static int ensure_directory(const char *path)
{
    struct stat status;
    if (mkdir(path, 0700) == 0) {
        return 1;
    }
    if (errno != EEXIST) {
        return fail(error_from_errno(errno));
    }
    if (lstat(path, &status) != 0) {
        return fail(error_from_errno(errno));
    }
    if (!S_ISDIR(status.st_mode) || S_ISLNK(status.st_mode)) {
        return fail(MINISO_VFS_ERROR_ACCESS_DENIED);
    }
    return 1;
}

static int make_directories(const char *path)
{
    char partial[MINISO_VFS_PATH_MAX];
    size_t length;
    size_t i;

    length = strlen(path);
    if (length == 0 || length >= sizeof(partial)) {
        return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
    }
    memcpy(partial, path, length + 1);
    for (i = 1; i <= length; ++i) {
        if (partial[i] == '/' || partial[i] == '\0') {
            char saved = partial[i];
            partial[i] = '\0';
            if (partial[0] != '\0' && !ensure_directory(partial)) {
                return 0;
            }
            partial[i] = saved;
        }
    }
    return 1;
}

static int valid_component(const char *component, size_t length)
{
    size_t i;
    if (length == 0 || length >= MINISO_VFS_PATH_MAX ||
        component[length - 1] == '.' || component[length - 1] == ' ') {
        return 0;
    }
    for (i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)component[i];
        if (c < 32 || c == 127 || c == ':' || c == '*' || c == '?' ||
            c == '"' || c == '<' || c == '>' || c == '|') {
            return 0;
        }
    }
    return 1;
}

static int normalize_path(const char *path, const char *base, int allow_parent,
                         char *normalized)
{
    size_t out_length = 0;
    const char *cursor;
    char component[MINISO_VFS_PATH_MAX];

    normalized[0] = '\0';
    if (path == NULL) {
        return fail(MINISO_VFS_ERROR_INVALID_PARAMETER);
    }
    if (path[0] != '\\' && path[0] != '/' && base != NULL && *base != '\0') {
        size_t base_length = strlen(base);
        if (base_length >= MINISO_VFS_PATH_MAX) {
            return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
        }
        memcpy(normalized, base, base_length + 1);
        out_length = base_length;
    }
    cursor = path;
    if (((cursor[0] >= 'A' && cursor[0] <= 'Z') ||
         (cursor[0] >= 'a' && cursor[0] <= 'z')) &&
        cursor[1] == ':') {
        return fail(MINISO_VFS_ERROR_ACCESS_DENIED);
    }

    while (*cursor != '\0') {
        size_t length = 0;
        while (*cursor == '\\' || *cursor == '/') {
            ++cursor;
        }
        if (*cursor == '\0') {
            break;
        }
        while (cursor[length] != '\0' &&
               cursor[length] != '\\' && cursor[length] != '/') {
            if (length + 1 >= sizeof(component)) {
                return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
            }
            component[length] = cursor[length];
            ++length;
        }
        component[length] = '\0';
        cursor += length;

        if (strcmp(component, ".") == 0) {
            continue;
        }
        if (strcmp(component, "..") == 0) {
            char *last_separator;
            if (!allow_parent) {
                return fail(MINISO_VFS_ERROR_ACCESS_DENIED);
            }
            last_separator = strrchr(normalized, '\\');
            if (last_separator != NULL) {
                *last_separator = '\0';
                out_length = (size_t)(last_separator - normalized);
            } else {
                normalized[0] = '\0';
                out_length = 0;
            }
            continue;
        }
        if (!valid_component(component, length)) {
            return fail(MINISO_VFS_ERROR_INVALID_NAME);
        }
        if (out_length != 0) {
            if (out_length + 1 >= MINISO_VFS_PATH_MAX) {
                return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
            }
            normalized[out_length++] = '\\';
        }
        if (out_length + length >= MINISO_VFS_PATH_MAX) {
            return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
        }
        memcpy(normalized + out_length, component, length);
        out_length += length;
        normalized[out_length] = '\0';
    }
    return 1;
}

int miniso_vfs_initialize(void)
{
    char configured_root[MINISO_VFS_PATH_MAX];
    char absolute_root[MINISO_VFS_PATH_MAX];
    char canonical_root[PATH_MAX];
    const char *configured = getenv("MINISO_VFS_ROOT");
    const char *xdg_data_home = getenv("XDG_DATA_HOME");
    const char *home = getenv("HOME");
    int written;

    if (g_root_path[0] != '\0') {
        g_last_error = MINISO_VFS_ERROR_SUCCESS;
        return 1;
    }
    if (configured != NULL && configured[0] != '\0') {
        written = snprintf(configured_root, sizeof(configured_root), "%s",
                           configured);
    } else if (xdg_data_home != NULL && xdg_data_home[0] == '/') {
        written = snprintf(configured_root, sizeof(configured_root),
                           "%s/MiniSO/VirtualDisk", xdg_data_home);
    } else if (home != NULL && home[0] == '/') {
        written = snprintf(configured_root, sizeof(configured_root),
                           "%s/.local/share/MiniSO/VirtualDisk", home);
    } else {
        return fail(MINISO_VFS_ERROR_PATH_NOT_FOUND);
    }
    if (written < 0 || (size_t)written >= sizeof(configured_root)) {
        return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
    }

    if (configured_root[0] == '/') {
        written = snprintf(absolute_root, sizeof(absolute_root), "%s",
                           configured_root);
    } else {
        char working_directory[MINISO_VFS_PATH_MAX];
        if (getcwd(working_directory, sizeof(working_directory)) == NULL) {
            return fail(error_from_errno(errno));
        }
        written = snprintf(absolute_root, sizeof(absolute_root), "%s/%s",
                           working_directory, configured_root);
    }
    if (written < 0 || (size_t)written >= sizeof(absolute_root)) {
        return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
    }
    if (!make_directories(absolute_root)) {
        return 0;
    }
    if (realpath(absolute_root, canonical_root) == NULL) {
        return fail(error_from_errno(errno));
    }
    if (strlen(canonical_root) >= sizeof(g_root_path)) {
        return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
    }
    strcpy(g_root_path, canonical_root);
    g_current_directory[0] = '\0';
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

const char *miniso_vfs_root(void)
{
    if (!miniso_vfs_initialize()) {
        return NULL;
    }
    return g_root_path;
}

uint32_t miniso_vfs_last_error(void)
{
    return g_last_error;
}

static int build_path(const char *relative_path, char *absolute_path,
                      size_t capacity, char *normalized)
{
    size_t root_length;
    size_t relative_length;
    size_t current_length;
    const char *cursor;

    if (!miniso_vfs_initialize()) {
        return 0;
    }
    if (absolute_path == NULL || capacity == 0 || normalized == NULL) {
        return fail(MINISO_VFS_ERROR_INVALID_PARAMETER);
    }
    if (!normalize_path(relative_path, NULL, 0, normalized)) {
        return 0;
    }

    root_length = strlen(g_root_path);
    relative_length = strlen(normalized);
    if (root_length + (relative_length == 0 ? 1 : relative_length + 1) >=
            MINISO_VFS_PATH_MAX ||
        root_length + (relative_length == 0 ? 1 : relative_length + 1) >=
            capacity) {
        return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
    }
    memcpy(absolute_path, g_root_path, root_length + 1);
    current_length = root_length;
    cursor = normalized;
    while (*cursor != '\0') {
        const char *separator = strchr(cursor, '\\');
        size_t component_length = separator == NULL ?
            strlen(cursor) : (size_t)(separator - cursor);
        struct stat status;
        int written = snprintf(absolute_path + current_length,
                               capacity - current_length, "/%.*s",
                               (int)component_length, cursor);
        if (written < 0 || (size_t)written >= capacity - current_length) {
            return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
        }
        current_length += (size_t)written;
        if (lstat(absolute_path, &status) == 0) {
            if (S_ISLNK(status.st_mode)) {
                return fail(MINISO_VFS_ERROR_ACCESS_DENIED);
            }
            if (separator != NULL && !S_ISDIR(status.st_mode)) {
                return fail(MINISO_VFS_ERROR_DIRECTORY);
            }
        } else if (errno != ENOENT) {
            return fail(error_from_errno(errno));
        } else if (separator != NULL) {
            return fail(MINISO_VFS_ERROR_PATH_NOT_FOUND);
        }
        if (separator == NULL) {
            break;
        }
        cursor = separator + 1;
    }
    if (relative_length == 0) {
        absolute_path[root_length] = '\0';
    }
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_resolve(const char *relative_path, char *absolute_path,
                       size_t capacity)
{
    char normalized[MINISO_VFS_PATH_MAX];
    return build_path(relative_path, absolute_path, capacity, normalized);
}

static int compare_entries(const void *left, const void *right)
{
    const MinisoVfsEntry *a = (const MinisoVfsEntry *)left;
    const MinisoVfsEntry *b = (const MinisoVfsEntry *)right;
    return strcasecmp(a->name, b->name);
}

int miniso_vfs_list(const char *relative_path, MinisoVfsEntry *entries,
                    size_t capacity, size_t *count)
{
    char absolute_path[MINISO_VFS_PATH_MAX];
    char normalized[MINISO_VFS_PATH_MAX];
    DIR *directory;
    struct dirent *item;
    MinisoVfsEntry *collected = NULL;
    size_t total = 0;
    size_t allocated = 0;

    if (count == NULL) {
        return fail(MINISO_VFS_ERROR_INVALID_PARAMETER);
    }
    *count = 0;
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    directory = opendir(absolute_path);
    if (directory == NULL) {
        return fail(error_from_errno(errno));
    }
    errno = 0;
    while ((item = readdir(directory)) != NULL) {
        MinisoVfsEntry entry;
        struct stat status;
        char child_path[MINISO_VFS_PATH_MAX];
        int written;
        MinisoVfsEntry *resized;

        if (strcmp(item->d_name, ".") == 0 ||
            strcmp(item->d_name, "..") == 0) {
            errno = 0;
            continue;
        }
        if (strlen(item->d_name) >= sizeof(entry.name)) {
            closedir(directory);
            free(collected);
            return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
        }
        written = snprintf(child_path, sizeof(child_path), "%s/%s",
                           absolute_path, item->d_name);
        if (written < 0 || (size_t)written >= sizeof(child_path)) {
            closedir(directory);
            free(collected);
            return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
        }
        if (lstat(child_path, &status) != 0) {
            int error = errno;
            closedir(directory);
            free(collected);
            return fail(error_from_errno(error));
        }
        memset(&entry, 0, sizeof(entry));
        strcpy(entry.name, item->d_name);
        if (S_ISDIR(status.st_mode)) {
            entry.attributes |= MINISO_VFS_ATTRIBUTE_DIRECTORY;
        }
        if (S_ISLNK(status.st_mode)) {
            entry.attributes |= MINISO_VFS_ATTRIBUTE_REPARSE_POINT;
        }
        if (status.st_size > 0) {
            entry.size = (unsigned long long)status.st_size;
        }
        if (total == allocated) {
            size_t new_capacity = allocated == 0 ? 16 : allocated * 2;
            if (new_capacity < allocated ||
                new_capacity > SIZE_MAX / sizeof(*collected)) {
                closedir(directory);
                free(collected);
                return fail(MINISO_VFS_ERROR_NOT_ENOUGH_MEMORY);
            }
            resized = (MinisoVfsEntry *)realloc(
                collected, new_capacity * sizeof(*collected));
            if (resized == NULL) {
                closedir(directory);
                free(collected);
                return fail(MINISO_VFS_ERROR_NOT_ENOUGH_MEMORY);
            }
            collected = resized;
            allocated = new_capacity;
        }
        collected[total++] = entry;
        errno = 0;
    }
    if (errno != 0) {
        int error = errno;
        closedir(directory);
        free(collected);
        return fail(error_from_errno(error));
    }
    if (closedir(directory) != 0) {
        int error = errno;
        free(collected);
        return fail(error_from_errno(error));
    }
    if (total > 1) {
        qsort(collected, total, sizeof(*collected), compare_entries);
    }
    if (entries != NULL) {
        size_t copied = capacity < total ? capacity : total;
        memcpy(entries, collected, copied * sizeof(*entries));
    }
    free(collected);
    *count = total;
    if (entries != NULL && capacity < total) {
        return fail(MINISO_VFS_ERROR_INSUFFICIENT_BUFFER);
    }
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_getcwd(char *path, size_t capacity)
{
    size_t length;
    if (!miniso_vfs_initialize()) {
        return 0;
    }
    length = strlen(g_current_directory);
    if (path == NULL || capacity <= length) {
        return fail(MINISO_VFS_ERROR_INSUFFICIENT_BUFFER);
    }
    memcpy(path, g_current_directory, length + 1);
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_chdir(const char *path)
{
    char normalized[MINISO_VFS_PATH_MAX];
    char resolved_normalized[MINISO_VFS_PATH_MAX];
    char absolute_path[MINISO_VFS_PATH_MAX];
    struct stat status;

    if (!miniso_vfs_initialize() ||
        !normalize_path(path, g_current_directory, 1, normalized) ||
        !build_path(normalized, absolute_path, sizeof(absolute_path),
                    resolved_normalized)) {
        return 0;
    }
    if (stat(absolute_path, &status) != 0) {
        return fail(error_from_errno(errno));
    }
    if (!S_ISDIR(status.st_mode)) {
        return fail(MINISO_VFS_ERROR_DIRECTORY);
    }
    memcpy(g_current_directory, normalized, strlen(normalized) + 1);
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_mkdir(const char *relative_path)
{
    char absolute_path[MINISO_VFS_PATH_MAX];
    char normalized[MINISO_VFS_PATH_MAX];
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    if (normalized[0] == '\0') {
        return fail(MINISO_VFS_ERROR_ACCESS_DENIED);
    }
    if (mkdir(absolute_path, 0775) != 0) {
        return fail(error_from_errno(errno));
    }
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_create_file(const char *relative_path)
{
    char absolute_path[MINISO_VFS_PATH_MAX];
    char normalized[MINISO_VFS_PATH_MAX];
    int file;
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    if (normalized[0] == '\0') {
        return fail(MINISO_VFS_ERROR_ACCESS_DENIED);
    }
    file = open(absolute_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0666);
    if (file < 0) {
        return fail(error_from_errno(errno));
    }
    if (close(file) != 0) {
        return fail(error_from_errno(errno));
    }
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_rename(const char *relative_path, const char *new_name)
{
    char normalized[MINISO_VFS_PATH_MAX];
    char destination[MINISO_VFS_PATH_MAX];
    char parent[MINISO_VFS_PATH_MAX];
    char source_absolute[MINISO_VFS_PATH_MAX];
    char destination_absolute[MINISO_VFS_PATH_MAX];
    char source_normalized[MINISO_VFS_PATH_MAX];
    char destination_normalized[MINISO_VFS_PATH_MAX];
    char *separator;
    struct stat status;
    int written;

    if (!normalize_path(relative_path, NULL, 0, normalized)) {
        return 0;
    }
    if (new_name == NULL) {
        return fail(MINISO_VFS_ERROR_INVALID_PARAMETER);
    }
    if (normalized[0] == '\0') {
        return fail(MINISO_VFS_ERROR_ACCESS_DENIED);
    }
    if (!valid_component(new_name, strlen(new_name))) {
        return fail(MINISO_VFS_ERROR_INVALID_NAME);
    }
    strcpy(parent, normalized);
    separator = strrchr(parent, '\\');
    if (separator == NULL) {
        parent[0] = '\0';
    } else {
        *separator = '\0';
    }
    written = parent[0] == '\0' ?
        snprintf(destination, sizeof(destination), "%s", new_name) :
        snprintf(destination, sizeof(destination), "%s\\%s", parent, new_name);
    if (written < 0 || (size_t)written >= sizeof(destination)) {
        return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
    }
    if (!build_path(normalized, source_absolute, sizeof(source_absolute),
                    source_normalized) ||
        !build_path(destination, destination_absolute,
                    sizeof(destination_absolute), destination_normalized)) {
        return 0;
    }
    if (lstat(destination_absolute, &status) == 0) {
        return fail(MINISO_VFS_ERROR_ALREADY_EXISTS);
    }
    if (errno != ENOENT) {
        return fail(error_from_errno(errno));
    }
    if (rename(source_absolute, destination_absolute) != 0) {
        return fail(error_from_errno(errno));
    }
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

static int delete_tree(const char *path)
{
    struct stat status;
    if (lstat(path, &status) != 0) {
        return fail(error_from_errno(errno));
    }
    if (!S_ISDIR(status.st_mode) || S_ISLNK(status.st_mode)) {
        if (unlink(path) != 0) {
            return fail(error_from_errno(errno));
        }
        return 1;
    }
    {
        DIR *directory = opendir(path);
        struct dirent *item;
        if (directory == NULL) {
            return fail(error_from_errno(errno));
        }
        errno = 0;
        while ((item = readdir(directory)) != NULL) {
            char child[MINISO_VFS_PATH_MAX];
            int written;
            if (strcmp(item->d_name, ".") == 0 ||
                strcmp(item->d_name, "..") == 0) {
                errno = 0;
                continue;
            }
            written = snprintf(child, sizeof(child), "%s/%s", path,
                               item->d_name);
            if (written < 0 || (size_t)written >= sizeof(child)) {
                closedir(directory);
                return fail(MINISO_VFS_ERROR_FILENAME_EXCED_RANGE);
            }
            if (!delete_tree(child)) {
                closedir(directory);
                return 0;
            }
            errno = 0;
        }
        if (errno != 0) {
            int error = errno;
            closedir(directory);
            return fail(error_from_errno(error));
        }
        if (closedir(directory) != 0) {
            return fail(error_from_errno(errno));
        }
    }
    if (rmdir(path) != 0) {
        return fail(error_from_errno(errno));
    }
    return 1;
}

int miniso_vfs_delete(const char *relative_path, int recursive)
{
    char absolute_path[MINISO_VFS_PATH_MAX];
    char normalized[MINISO_VFS_PATH_MAX];
    struct stat status;
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    if (normalized[0] == '\0') {
        return fail(MINISO_VFS_ERROR_ACCESS_DENIED);
    }
    if (lstat(absolute_path, &status) != 0) {
        return fail(error_from_errno(errno));
    }
    if (recursive) {
        if (!delete_tree(absolute_path)) {
            return 0;
        }
    } else if (S_ISDIR(status.st_mode) && !S_ISLNK(status.st_mode)) {
        if (rmdir(absolute_path) != 0) {
            return fail(error_from_errno(errno));
        }
    } else if (unlink(absolute_path) != 0) {
        return fail(error_from_errno(errno));
    }
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

static int copy_file_data(const char *source, const char *destination)
{
    unsigned char buffer[8192];
    int input = -1;
    int output = -1;
    int success = 0;
    int saved_error = 0;

    input = open(source, O_RDONLY | O_NOFOLLOW);
    if (input < 0) {
        return fail(error_from_errno(errno));
    }
    output = open(destination, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0666);
    if (output < 0) {
        saved_error = errno;
        close(input);
        return fail(error_from_errno(saved_error));
    }
    for (;;) {
        ssize_t bytes_read = read(input, buffer, sizeof(buffer));
        if (bytes_read == 0) {
            break;
        }
        if (bytes_read < 0) {
            if (errno == EINTR) {
                continue;
            }
            saved_error = errno;
            goto cleanup;
        }
        {
            ssize_t offset = 0;
            while (offset < bytes_read) {
                ssize_t bytes_written = write(
                    output, buffer + offset, (size_t)(bytes_read - offset));
                if (bytes_written < 0 && errno == EINTR) {
                    continue;
                }
                if (bytes_written <= 0) {
                    saved_error = bytes_written == 0 ? EIO : errno;
                    goto cleanup;
                }
                offset += bytes_written;
            }
        }
    }
    success = 1;

cleanup:
    if (close(input) != 0 && success) {
        success = 0;
        saved_error = errno;
    }
    if (close(output) != 0 && success) {
        success = 0;
        saved_error = errno;
    }
    if (!success) {
        unlink(destination);
        return fail(error_from_errno(saved_error));
    }
    return 1;
}

int miniso_vfs_copy(const char *source, const char *destination)
{
    char source_path[MINISO_VFS_PATH_MAX];
    char destination_path[MINISO_VFS_PATH_MAX];
    char normalized[MINISO_VFS_PATH_MAX];
    if (!build_path(source, source_path, sizeof(source_path), normalized) ||
        !build_path(destination, destination_path, sizeof(destination_path),
                    normalized)) {
        return 0;
    }
    if (!copy_file_data(source_path, destination_path)) {
        return 0;
    }
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_move(const char *source, const char *destination)
{
    char source_path[MINISO_VFS_PATH_MAX];
    char destination_path[MINISO_VFS_PATH_MAX];
    char normalized[MINISO_VFS_PATH_MAX];
    struct stat status;
    if (!build_path(source, source_path, sizeof(source_path), normalized) ||
        !build_path(destination, destination_path, sizeof(destination_path),
                    normalized)) {
        return 0;
    }
    if (lstat(destination_path, &status) == 0) {
        return fail(MINISO_VFS_ERROR_ALREADY_EXISTS);
    }
    if (errno != ENOENT) {
        return fail(error_from_errno(errno));
    }
    if (rename(source_path, destination_path) != 0) {
        return fail(error_from_errno(errno));
    }
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_read(const char *relative_path, void *buffer, size_t capacity,
                    size_t *bytes_read)
{
    char absolute_path[MINISO_VFS_PATH_MAX];
    char normalized[MINISO_VFS_PATH_MAX];
    struct stat status;
    size_t offset = 0;
    int file;

    if (bytes_read == NULL || (buffer == NULL && capacity != 0)) {
        return fail(MINISO_VFS_ERROR_INVALID_PARAMETER);
    }
    *bytes_read = 0;
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    file = open(absolute_path, O_RDONLY | O_NOFOLLOW);
    if (file < 0) {
        return fail(error_from_errno(errno));
    }
    if (fstat(file, &status) != 0) {
        int error = errno;
        close(file);
        return fail(error_from_errno(error));
    }
    if (status.st_size < 0 || (uintmax_t)status.st_size > capacity) {
        close(file);
        return fail(MINISO_VFS_ERROR_INSUFFICIENT_BUFFER);
    }
    while (offset < (size_t)status.st_size) {
        ssize_t result = read(file, (unsigned char *)buffer + offset,
                              (size_t)status.st_size - offset);
        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result <= 0) {
            int error = result == 0 ? EIO : errno;
            close(file);
            return fail(error_from_errno(error));
        }
        offset += (size_t)result;
    }
    if (close(file) != 0) {
        return fail(error_from_errno(errno));
    }
    *bytes_read = offset;
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

int miniso_vfs_write(const char *relative_path, const void *buffer, size_t size)
{
    char absolute_path[MINISO_VFS_PATH_MAX];
    char normalized[MINISO_VFS_PATH_MAX];
    size_t offset = 0;
    int file;

    if (buffer == NULL && size != 0) {
        return fail(MINISO_VFS_ERROR_INVALID_PARAMETER);
    }
    if (!build_path(relative_path, absolute_path, sizeof(absolute_path),
                    normalized)) {
        return 0;
    }
    if (normalized[0] == '\0') {
        return fail(MINISO_VFS_ERROR_ACCESS_DENIED);
    }
    file = open(absolute_path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0666);
    if (file < 0) {
        return fail(error_from_errno(errno));
    }
    while (offset < size) {
        ssize_t result = write(file, (const unsigned char *)buffer + offset,
                               size - offset);
        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result <= 0) {
            int error = result == 0 ? EIO : errno;
            close(file);
            return fail(error_from_errno(error));
        }
        offset += (size_t)result;
    }
    if (fsync(file) != 0) {
        int error = errno;
        close(file);
        return fail(error_from_errno(error));
    }
    if (close(file) != 0) {
        return fail(error_from_errno(errno));
    }
    g_last_error = MINISO_VFS_ERROR_SUCCESS;
    return 1;
}

#endif
