#include "storage.h"

#define ATA_DATA 0x1F0
#define ATA_ERROR 0x1F1
#define ATA_SECTOR_COUNT 0x1F2
#define ATA_LBA_LOW 0x1F3
#define ATA_LBA_MID 0x1F4
#define ATA_LBA_HIGH 0x1F5
#define ATA_DRIVE 0x1F6
#define ATA_STATUS 0x1F7
#define ATA_COMMAND 0x1F7
#define ATA_CONTROL 0x3F6
#define ATA_SECTOR_SIZE 512
#define ATA_DRIVE_SECTORS 8192
#define FS_METADATA_LBA 1
#define FS_METADATA_SECTORS 8
#define FS_DATA_START (FS_METADATA_LBA + FS_METADATA_SECTORS)
#define FS_MAGIC "MINISOF1"
#define FS_VERSION 1
#define FS_FLAG_DIRECTORY 1

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

typedef struct __attribute__((packed))
{
    char magic[8];
    u32 version;
    u32 sectors;
    u32 entry_count;
    u32 data_start;
    u8 reserved[488];
} FsSuperblock;

typedef struct __attribute__((packed))
{
    u32 id;
    u32 parent;
    u32 first_sector;
    u32 size;
    u8 flags;
    char name[MINISO_FS_NAME_LENGTH];
    u8 reserved[3];
} FsDiskEntry;

typedef char FsSuperblockMustBe512Bytes[
    sizeof(FsSuperblock) == ATA_SECTOR_SIZE ? 1 : -1];
typedef char FsDiskEntryMustBe64Bytes[
    sizeof(FsDiskEntry) == 64 ? 1 : -1];
typedef char FsMetadataMustFitDiskSectors[
    sizeof(FsDiskEntry) * MINISO_FS_ENTRY_COUNT ==
            ATA_SECTOR_SIZE * FS_METADATA_SECTORS ? 1 : -1];

static FsDiskEntry fs_entries[MINISO_FS_ENTRY_COUNT];
static int fs_ready;
static u32 fs_error;

static FsDiskEntry *entry_by_id(u32 id);
static u32 file_sector_count(u32 size);
static int extent_is_free(u32 first, u32 count, const FsDiskEntry *ignore);
static int valid_name(const char *name);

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

static inline void outw(u16 port, u16 value)
{
    __asm__ volatile ("outw %0, %1" : : "a"(value), "Nd"(port));
}

static inline u16 inw(u16 port)
{
    u16 value;
    __asm__ volatile ("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void bytes_zero(void *buffer, u32 size)
{
    u8 *bytes = (u8 *)buffer;
    u32 index;
    for (index = 0; index < size; ++index)
    {
        bytes[index] = 0;
    }
}

static void bytes_copy(void *destination, const void *source, u32 size)
{
    u8 *to = (u8 *)destination;
    const u8 *from = (const u8 *)source;
    u32 index;
    for (index = 0; index < size; ++index)
    {
        to[index] = from[index];
    }
}

static int strings_equal(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0')
    {
        char a = *left;
        char b = *right;
        if (a >= 'A' && a <= 'Z')
        {
            a = (char)(a - 'A' + 'a');
        }
        if (b >= 'A' && b <= 'Z')
        {
            b = (char)(b - 'A' + 'a');
        }
        if (a != b)
        {
            return 0;
        }
        ++left;
        ++right;
    }
    return *left == *right;
}

static int bytes_equal(const void *left, const void *right, u32 size)
{
    const u8 *a = (const u8 *)left;
    const u8 *b = (const u8 *)right;
    u32 index;
    for (index = 0; index < size; ++index)
    {
        if (a[index] != b[index])
        {
            return 0;
        }
    }
    return 1;
}

static void ata_delay(void)
{
    (void)inb(ATA_CONTROL);
    (void)inb(ATA_CONTROL);
    (void)inb(ATA_CONTROL);
    (void)inb(ATA_CONTROL);
}

static int ata_wait(int data_ready)
{
    u32 timeout = 10000000;
    u8 status;

    while (timeout-- != 0)
    {
        status = inb(ATA_STATUS);
        if (status == 0xFF || status == 0)
        {
            fs_error = status;
            return 0;
        }
        if ((status & 0x80) != 0)
        {
            continue;
        }
        if ((status & 0x21) != 0)
        {
            fs_error = inb(ATA_ERROR);
            return 0;
        }
        if (!data_ready || (status & 0x08) != 0)
        {
            return 1;
        }
    }
    fs_error = 0x100;
    return 0;
}

static int ata_select_sector(u32 sector)
{
    if (sector >= ATA_DRIVE_SECTORS)
    {
        fs_error = 0x101;
        return 0;
    }
    outb(ATA_DRIVE, (u8)(0xE0 | ((sector >> 24) & 0x0F)));
    ata_delay();
    outb(ATA_SECTOR_COUNT, 1);
    outb(ATA_LBA_LOW, (u8)sector);
    outb(ATA_LBA_MID, (u8)(sector >> 8));
    outb(ATA_LBA_HIGH, (u8)(sector >> 16));
    return 1;
}

static int ata_read_sector(u32 sector, void *buffer)
{
    u16 *words = (u16 *)buffer;
    u32 index;

    if (!ata_select_sector(sector) || !ata_wait(0))
    {
        return 0;
    }
    outb(ATA_COMMAND, 0x20);
    if (!ata_wait(1))
    {
        return 0;
    }
    for (index = 0; index < ATA_SECTOR_SIZE / 2; ++index)
    {
        words[index] = inw(ATA_DATA);
    }
    return 1;
}

static int ata_write_sector(u32 sector, const void *buffer)
{
    const u16 *words = (const u16 *)buffer;
    u32 index;

    if (!ata_select_sector(sector) || !ata_wait(0))
    {
        return 0;
    }
    outb(ATA_COMMAND, 0x30);
    if (!ata_wait(1))
    {
        return 0;
    }
    for (index = 0; index < ATA_SECTOR_SIZE / 2; ++index)
    {
        outw(ATA_DATA, words[index]);
    }
    outb(ATA_COMMAND, 0xE7);
    return ata_wait(0);
}

static int fs_save_metadata(void)
{
    u32 sector;
    const u8 *bytes = (const u8 *)fs_entries;
    for (sector = 0; sector < FS_METADATA_SECTORS; ++sector)
    {
        if (!ata_write_sector(FS_METADATA_LBA + sector,
                              bytes + sector * ATA_SECTOR_SIZE))
        {
            return 0;
        }
    }
    return 1;
}

static int fs_format_blank_disk(void)
{
    FsSuperblock superblock;
    u8 sector[ATA_SECTOR_SIZE];
    u32 index;

    if (!ata_read_sector(0, sector))
    {
        return 0;
    }
    for (index = 0; index < ATA_SECTOR_SIZE; ++index)
    {
        if (sector[index] != 0)
        {
            fs_error = 0x102;
            return 0;
        }
    }

    bytes_zero(&superblock, sizeof(superblock));
    bytes_copy(superblock.magic, FS_MAGIC, 8);
    superblock.version = FS_VERSION;
    superblock.sectors = ATA_DRIVE_SECTORS;
    superblock.entry_count = MINISO_FS_ENTRY_COUNT;
    superblock.data_start = FS_DATA_START;
    bytes_zero(fs_entries, sizeof(fs_entries));
    if (!ata_write_sector(0, &superblock) || !fs_save_metadata())
    {
        return 0;
    }
    return 1;
}

int miniso_storage_initialize(void)
{
    FsSuperblock superblock;
    u32 sector;
    u8 *bytes = (u8 *)fs_entries;

    fs_ready = 0;
    fs_error = 0;
    if (!ata_read_sector(0, &superblock))
    {
        return 0;
    }
    if (!bytes_equal(superblock.magic, FS_MAGIC, 8))
    {
        if (!fs_format_blank_disk() ||
            !ata_read_sector(0, &superblock))
        {
            return 0;
        }
    }
    if (superblock.version != FS_VERSION ||
        superblock.sectors != ATA_DRIVE_SECTORS ||
        superblock.sectors < FS_DATA_START ||
        superblock.entry_count != MINISO_FS_ENTRY_COUNT ||
        superblock.data_start != FS_DATA_START)
    {
        fs_error = 0x103;
        return 0;
    }

    for (sector = 0; sector < FS_METADATA_SECTORS; ++sector)
    {
        if (!ata_read_sector(FS_METADATA_LBA + sector,
                             bytes + sector * ATA_SECTOR_SIZE))
        {
            return 0;
        }
    }
    for (sector = 0; sector < MINISO_FS_ENTRY_COUNT; ++sector)
    {
        FsDiskEntry *entry = &fs_entries[sector];
        u32 name_index;
        if (entry->id != 0 && entry->id != sector + 1)
        {
            fs_error = 0x104;
            return 0;
        }
        if (entry->id != 0 &&
            (entry->parent > MINISO_FS_ENTRY_COUNT ||
             entry->first_sector >= ATA_DRIVE_SECTORS ||
             entry->size > ATA_DRIVE_SECTORS * ATA_SECTOR_SIZE))
        {
            fs_error = 0x105;
            return 0;
        }
        if (entry->id == 0)
        {
            continue;
        }
        for (name_index = 0; name_index < MINISO_FS_NAME_LENGTH; ++name_index)
        {
            if (entry->name[name_index] == '\0')
            {
                break;
            }
        }
        if (name_index == MINISO_FS_NAME_LENGTH ||
            !valid_name(entry->name) ||
            entry->id == entry->parent ||
            (entry->parent != 0 &&
             (entry_by_id(entry->parent) == 0 ||
              (entry_by_id(entry->parent)->flags & FS_FLAG_DIRECTORY) == 0)) ||
            ((entry->flags & FS_FLAG_DIRECTORY) != 0 &&
             (entry->size != 0 || entry->first_sector != 0)) ||
            (file_sector_count(entry->size) != 0 &&
             entry->first_sector < FS_DATA_START) ||
            file_sector_count(entry->size) >
                ATA_DRIVE_SECTORS - entry->first_sector)
        {
            fs_error = 0x111;
            return 0;
        }
        if ((entry->flags & FS_FLAG_DIRECTORY) == 0 &&
            !extent_is_free(entry->first_sector,
                            file_sector_count(entry->size), entry))
        {
            fs_error = 0x112;
            return 0;
        }
    }
    fs_ready = 1;
    return 1;
}

int miniso_storage_ready(void)
{
    return fs_ready;
}

storage_u32 miniso_storage_error(void)
{
    return fs_error;
}

static int valid_name(const char *name)
{
    u32 length = 0;
    if (name == 0 || name[0] == '\0' ||
        (name[0] == '.' && name[1] == '\0') ||
        (name[0] == '.' && name[1] == '.' && name[2] == '\0'))
    {
        return 0;
    }
    while (name[length] != '\0')
    {
        if (name[length] == '/' || name[length] == '\\' ||
            (u8)name[length] < 32 || length >= MINISO_FS_NAME_LENGTH - 1)
        {
            return 0;
        }
        ++length;
    }
    return 1;
}

static FsDiskEntry *find_entry(storage_u32 parent, const char *name)
{
    u32 index;
    for (index = 0; index < MINISO_FS_ENTRY_COUNT; ++index)
    {
        FsDiskEntry *entry = &fs_entries[index];
        if (entry->id != 0 && entry->parent == parent &&
            strings_equal(entry->name, name))
        {
            return entry;
        }
    }
    return 0;
}

static FsDiskEntry *entry_by_id(u32 id)
{
    if (id == 0 || id > MINISO_FS_ENTRY_COUNT ||
        fs_entries[id - 1].id != id)
    {
        return 0;
    }
    return &fs_entries[id - 1];
}

int miniso_storage_find(storage_u32 parent, const char *name,
                        MinisoFsEntry *entry)
{
    FsDiskEntry *found;
    u32 index;
    if (!fs_ready || name == 0 || entry == 0)
    {
        return 0;
    }
    if (strings_equal(name, ".."))
    {
        entry->id = parent == 0 ? 0 :
                        (entry_by_id(parent) != 0 ?
                             entry_by_id(parent)->parent : 0);
        entry->parent = 0;
        entry->size = 0;
        entry->directory = 1;
        entry->name[0] = '\0';
        return parent == 0 || entry_by_id(parent) != 0;
    }
    found = find_entry(parent, name);
    if (found == 0)
    {
        return 0;
    }
    entry->id = found->id;
    entry->parent = found->parent;
    entry->size = found->size;
    entry->directory = (found->flags & FS_FLAG_DIRECTORY) != 0;
    for (index = 0; index < MINISO_FS_NAME_LENGTH; ++index)
    {
        entry->name[index] = found->name[index];
    }
    return 1;
}

int miniso_storage_list(storage_u32 parent, MinisoFsEntry *entries,
                        storage_u32 capacity, storage_u32 *count)
{
    u32 index;
    u32 total = 0;
    if (!fs_ready || count == 0)
    {
        return 0;
    }
    for (index = 0; index < MINISO_FS_ENTRY_COUNT; ++index)
    {
        FsDiskEntry *source = &fs_entries[index];
        MinisoFsEntry *destination;
        u32 name_index;
        if (source->id == 0 || source->parent != parent)
        {
            continue;
        }
        if (entries != 0 && total < capacity)
        {
            destination = &entries[total];
            destination->id = source->id;
            destination->parent = source->parent;
            destination->size = source->size;
            destination->directory = (source->flags & FS_FLAG_DIRECTORY) != 0;
            for (name_index = 0; name_index < MINISO_FS_NAME_LENGTH;
                 ++name_index)
            {
                destination->name[name_index] = source->name[name_index];
            }
        }
        ++total;
    }
    *count = total;
    return entries == 0 || capacity >= total;
}

int miniso_storage_change_directory(storage_u32 current, const char *name,
                                    storage_u32 *next)
{
    MinisoFsEntry entry;
    if (next == 0 || !miniso_storage_find(current, name, &entry) ||
        !entry.directory)
    {
        return 0;
    }
    *next = entry.id;
    return 1;
}

int miniso_storage_create(storage_u32 parent, const char *name, int directory)
{
    u32 index;
    FsDiskEntry *entry = 0;
    FsDiskEntry *parent_entry;

    if (!fs_ready || !valid_name(name) ||
        find_entry(parent, name) != 0 ||
        (parent != 0 &&
         ((parent_entry = entry_by_id(parent)) == 0 ||
          (parent_entry->flags & FS_FLAG_DIRECTORY) == 0)))
    {
        fs_error = 0x106;
        return 0;
    }
    for (index = 0; index < MINISO_FS_ENTRY_COUNT; ++index)
    {
        if (fs_entries[index].id == 0)
        {
            entry = &fs_entries[index];
            break;
        }
    }
    if (entry == 0)
    {
        fs_error = 0x107;
        return 0;
    }
    bytes_zero(entry, sizeof(*entry));
    entry->id = index + 1;
    entry->parent = parent;
    entry->flags = directory ? FS_FLAG_DIRECTORY : 0;
    {
        u32 name_length = 0;
        while (name[name_length] != '\0')
        {
            entry->name[name_length] = name[name_length];
            ++name_length;
        }
    }
    if (!fs_save_metadata())
    {
        bytes_zero(entry, sizeof(*entry));
        return 0;
    }
    return 1;
}

int miniso_storage_rename(storage_u32 parent, const char *name,
                          const char *new_name)
{
    FsDiskEntry *entry;
    u32 length = 0;
    char old_name[MINISO_FS_NAME_LENGTH];

    if (!fs_ready || !valid_name(new_name) ||
        (entry = find_entry(parent, name)) == 0 ||
        (find_entry(parent, new_name) != 0 &&
         !strings_equal(name, new_name)))
    {
        fs_error = 0x108;
        return 0;
    }
    while (length < MINISO_FS_NAME_LENGTH)
    {
        old_name[length] = entry->name[length];
        ++length;
    }
    bytes_zero(entry->name, sizeof(entry->name));
    length = 0;
    while (new_name[length] != '\0')
    {
        entry->name[length] = new_name[length];
        ++length;
    }
    if (!fs_save_metadata())
    {
        bytes_copy(entry->name, old_name, sizeof(old_name));
        return 0;
    }
    return 1;
}

static int entry_has_children(u32 id)
{
    u32 index;
    for (index = 0; index < MINISO_FS_ENTRY_COUNT; ++index)
    {
        if (fs_entries[index].id != 0 && fs_entries[index].parent == id)
        {
            return 1;
        }
    }
    return 0;
}

static void delete_entry(FsDiskEntry *entry)
{
    bytes_zero(entry, sizeof(*entry));
}

int miniso_storage_delete(storage_u32 parent, const char *name,
                          int recursive)
{
    FsDiskEntry *entry;
    u32 index;
    if (!fs_ready || (entry = find_entry(parent, name)) == 0)
    {
        fs_error = 0x109;
        return 0;
    }
    if ((entry->flags & FS_FLAG_DIRECTORY) != 0 && entry_has_children(entry->id))
    {
        if (!recursive)
        {
            fs_error = 0x10A;
            return 0;
        }
        for (index = 0; index < MINISO_FS_ENTRY_COUNT; ++index)
        {
            if (fs_entries[index].id != 0 &&
                fs_entries[index].parent == entry->id)
            {
                if (!miniso_storage_delete(entry->id, fs_entries[index].name, 1))
                {
                    return 0;
                }
            }
        }
        entry = find_entry(parent, name);
        if (entry == 0)
        {
            return 0;
        }
    }
    delete_entry(entry);
    if (!fs_save_metadata())
    {
        return 0;
    }
    return 1;
}

static u32 file_sector_count(u32 size)
{
    return size == 0 ? 0 : (size + ATA_SECTOR_SIZE - 1) / ATA_SECTOR_SIZE;
}

static int extent_is_free(u32 first, u32 count, const FsDiskEntry *ignore)
{
    u32 index;
    for (index = 0; index < MINISO_FS_ENTRY_COUNT; ++index)
    {
        const FsDiskEntry *entry = &fs_entries[index];
        u32 other_count;
        if (entry->id == 0 || entry == ignore ||
            (entry->flags & FS_FLAG_DIRECTORY) != 0)
        {
            continue;
        }
        other_count = file_sector_count(entry->size);
        if (count != 0 && other_count != 0 &&
            first < entry->first_sector + other_count &&
            entry->first_sector < first + count)
        {
            return 0;
        }
    }
    return 1;
}

static int allocate_extent(u32 count, const FsDiskEntry *ignore, u32 *first)
{
    u32 sector;
    if (count == 0)
    {
        *first = 0;
        return 1;
    }
    for (sector = FS_DATA_START; sector <= ATA_DRIVE_SECTORS - count;
         ++sector)
    {
        if (extent_is_free(sector, count, ignore))
        {
            *first = sector;
            return 1;
        }
    }
    fs_error = 0x10B;
    return 0;
}

int miniso_storage_read(storage_u32 parent, const char *name, void *buffer,
                        storage_u32 capacity, storage_u32 *size)
{
    FsDiskEntry *entry;
    if (!fs_ready || buffer == 0 || size == 0 ||
        (entry = find_entry(parent, name)) == 0 ||
        (entry->flags & FS_FLAG_DIRECTORY) != 0 ||
        entry->size > capacity)
    {
        fs_error = 0x10C;
        return 0;
    }
    if (!miniso_storage_read_range(parent, name, 0, buffer, entry->size, size))
    {
        return 0;
    }
    return 1;
}

int miniso_storage_read_range(storage_u32 parent, const char *name,
                             storage_u32 offset, void *buffer,
                             storage_u32 capacity, storage_u32 *bytes_read)
{
    FsDiskEntry *entry;
    u32 remaining;
    u32 copied = 0;
    u8 temporary[ATA_SECTOR_SIZE];

    if (!fs_ready || buffer == 0 || bytes_read == 0 ||
        (entry = find_entry(parent, name)) == 0 ||
        (entry->flags & FS_FLAG_DIRECTORY) != 0 || offset > entry->size)
    {
        fs_error = 0x10C;
        return 0;
    }
    remaining = entry->size - offset;
    if (remaining > capacity)
    {
        remaining = capacity;
    }
    while (copied < remaining)
    {
        u32 absolute_offset = offset + copied;
        u32 sector_index = absolute_offset / ATA_SECTOR_SIZE;
        u32 sector_offset = absolute_offset % ATA_SECTOR_SIZE;
        u32 chunk = ATA_SECTOR_SIZE - sector_offset;
        if (chunk > remaining - copied)
        {
            chunk = remaining - copied;
        }
        if (!ata_read_sector(entry->first_sector + sector_index, temporary))
        {
            return 0;
        }
        bytes_copy((u8 *)buffer + copied, temporary + sector_offset, chunk);
        copied += chunk;
    }
    *bytes_read = copied;
    return 1;
}

int miniso_storage_write(storage_u32 parent, const char *name,
                         const void *buffer, storage_u32 size)
{
    FsDiskEntry *entry;
    u32 index;
    u32 sector_count;
    u32 first_sector;
    u32 written = 0;
    u8 temporary[ATA_SECTOR_SIZE];
    int newly_created = 0;

    if (!fs_ready || !valid_name(name) ||
        (buffer == 0 && size != 0) || size > ATA_DRIVE_SECTORS * ATA_SECTOR_SIZE)
    {
        fs_error = 0x10D;
        return 0;
    }
    entry = find_entry(parent, name);
    if (entry != 0 && (entry->flags & FS_FLAG_DIRECTORY) != 0)
    {
        fs_error = 0x10E;
        return 0;
    }
    if (entry == 0)
    {
        if (!miniso_storage_create(parent, name, 0))
        {
            return 0;
        }
        entry = find_entry(parent, name);
        newly_created = 1;
    }
    sector_count = file_sector_count(size);
    if (!allocate_extent(sector_count, entry, &first_sector))
    {
        if (newly_created)
        {
            delete_entry(entry);
            fs_save_metadata();
        }
        return 0;
    }
    for (index = 0; index < sector_count; ++index)
    {
        u32 remaining = size - written;
        u32 chunk = remaining < ATA_SECTOR_SIZE ? remaining : ATA_SECTOR_SIZE;
        bytes_zero(temporary, sizeof(temporary));
        if (chunk != 0)
        {
            bytes_copy(temporary, (const u8 *)buffer + written, chunk);
        }
        if (!ata_write_sector(first_sector + index, temporary))
        {
            return 0;
        }
        written += chunk;
    }
    entry->first_sector = first_sector;
    entry->size = size;
    return fs_save_metadata();
}

int miniso_storage_copy(storage_u32 parent, const char *source,
                        const char *destination)
{
    FsDiskEntry *source_entry;
    FsDiskEntry *destination_entry;
    u32 count;
    u32 first;
    u32 index;
    u8 sector_buffer[ATA_SECTOR_SIZE];
    int newly_created = 0;

    if (!fs_ready || (source_entry = find_entry(parent, source)) == 0 ||
        (source_entry->flags & FS_FLAG_DIRECTORY) != 0 ||
        !valid_name(destination))
    {
        fs_error = 0x10F;
        return 0;
    }
    destination_entry = find_entry(parent, destination);
    if (destination_entry == source_entry)
    {
        return 1;
    }
    if (destination_entry != 0 &&
        (destination_entry->flags & FS_FLAG_DIRECTORY) != 0)
    {
        fs_error = 0x110;
        return 0;
    }
    if (destination_entry == 0)
    {
        if (!miniso_storage_create(parent, destination, 0))
        {
            return 0;
        }
        destination_entry = find_entry(parent, destination);
        newly_created = 1;
    }
    count = file_sector_count(source_entry->size);
    if (!allocate_extent(count, destination_entry, &first))
    {
        if (newly_created)
        {
            delete_entry(destination_entry);
            fs_save_metadata();
        }
        return 0;
    }
    for (index = 0; index < count; ++index)
    {
        if (!ata_read_sector(source_entry->first_sector + index, sector_buffer) ||
            !ata_write_sector(first + index, sector_buffer))
        {
            if (newly_created)
            {
                delete_entry(destination_entry);
                fs_save_metadata();
            }
            return 0;
        }
    }
    destination_entry->first_sector = first;
    destination_entry->size = source_entry->size;
    return fs_save_metadata();
}

int miniso_storage_move(storage_u32 parent, const char *source,
                        const char *destination)
{
    if (!miniso_storage_rename(parent, source, destination))
    {
        return 0;
    }
    return 1;
}
