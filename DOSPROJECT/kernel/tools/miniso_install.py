#!/usr/bin/env python3
import argparse
import os
import struct
import tempfile
from pathlib import Path


SECTOR_SIZE = 512
SECTOR_COUNT = 8192
METADATA_SECTOR = 1
METADATA_SECTORS = 8
DATA_START = METADATA_SECTOR + METADATA_SECTORS
ENTRY_COUNT = 64
ENTRY_SIZE = 64
NAME_SIZE = 44
IMAGE_LIMIT = 256 * 1024
APP_BASE = 0x40000000
APP_END = 0x40400000
APP_STACK_BOTTOM = 0x403F0000
FS_MAGIC = b"MINISOF1"
SUPERBLOCK = struct.Struct("<8sIIII488s")
ENTRY = struct.Struct("<IIIIB44s3s")


def fail(message):
    raise SystemExit("miniso_install: " + message)


def validate_name(name):
    try:
        encoded = name.encode("ascii", "strict")
    except UnicodeEncodeError:
        fail("MiniSOFS names must contain only ASCII characters")
    if (not encoded or len(encoded) >= NAME_SIZE or name in (".", "..") or
            "/" in name or "\\" in name or
            any(ord(character) < 32 for character in name)):
        fail("MiniSOFS name must be 1 to 43 valid ASCII characters")
    return encoded


def validate_elf(image):
    if len(image) < 52 or len(image) > IMAGE_LIMIT:
        fail("ELF file size must be between 52 bytes and 256 KiB")
    header = struct.unpack_from("<16sHHIIIIIHHHHHH", image)
    ident, elf_type, machine, version = header[:4]
    entry, phoff = header[4], header[5]
    ehsize, phentsize, phnum = header[8], header[9], header[10]
    if (ident[:4] != b"\x7fELF" or ident[4:6] != b"\x01\x01" or
            elf_type != 2 or machine != 3 or version != 1 or
            ehsize != 52 or phentsize != 32 or not 1 <= phnum <= 32):
        fail("expected a little-endian, static ELF32/i386 executable")
    if phoff + phnum * phentsize > len(image):
        fail("ELF program-header table is truncated")
    executable_entry = False
    for index in range(phnum):
        p_type, p_offset, p_vaddr, _paddr, filesz, memsz, flags, _align = (
            struct.unpack_from("<IIIIIIII", image, phoff + index * phentsize)
        )
        if p_type in (2, 3):
            fail("dynamic linking and ELF interpreters are not supported")
        if p_type != 1:
            continue
        end = p_vaddr + memsz
        file_end = p_offset + filesz
        if (memsz == 0 or end > 0xFFFFFFFF or p_vaddr < APP_BASE or
                end > APP_STACK_BOTTOM or filesz > memsz or
                file_end > len(image)):
            fail("ELF loadable segment is outside the MiniSO user address space")
        if flags & 1 and p_vaddr <= entry < end:
            executable_entry = True
    if not APP_BASE <= entry < APP_END or not executable_entry:
        fail("ELF entry point is not inside an executable loadable segment")


def decode_entry(image, index):
    offset = METADATA_SECTOR * SECTOR_SIZE + index * ENTRY_SIZE
    values = ENTRY.unpack_from(image, offset)
    entry_id, parent, first_sector, size, flags, raw_name, _reserved = values
    if entry_id == 0:
        return None
    if entry_id != index + 1 or parent > ENTRY_COUNT:
        fail("MiniSOFS metadata has an invalid entry ID or parent")
    name_bytes = raw_name.split(b"\0", 1)[0]
    if not name_bytes or len(name_bytes) >= NAME_SIZE:
        fail("MiniSOFS metadata contains an invalid name")
    try:
        name = name_bytes.decode("ascii")
    except UnicodeDecodeError:
        fail("MiniSOFS names must be ASCII")
    if (name in (".", "..") or "/" in name or "\\" in name or
            any(ord(character) < 32 for character in name)):
        fail("MiniSOFS metadata contains an invalid name")
    is_directory = bool(flags & 1)
    sectors = (size + SECTOR_SIZE - 1) // SECTOR_SIZE
    if is_directory and (size != 0 or first_sector != 0):
        fail("MiniSOFS directory entry has file data")
    if first_sector >= SECTOR_COUNT:
        fail("MiniSOFS entry points outside the disk image")
    if (not is_directory and sectors and
            (first_sector < DATA_START or
             first_sector + sectors > SECTOR_COUNT)):
        fail("MiniSOFS file extent is outside the data area")
    return {
        "id": entry_id,
        "parent": parent,
        "first_sector": first_sector,
        "size": size,
        "flags": flags,
        "name": name,
        "directory": is_directory,
    }


def write_entry(image, index, entry):
    encoded_name = validate_name(entry["name"])
    offset = METADATA_SECTOR * SECTOR_SIZE + index * ENTRY_SIZE
    ENTRY.pack_into(
        image, offset, index + 1, entry["parent"], entry["first_sector"],
        entry["size"], entry["flags"], encoded_name + b"\0" * (NAME_SIZE - len(encoded_name)),
        b"\0" * 3,
    )


def load_or_format_disk(path):
    if not path.is_file():
        fail("disk image does not exist: " + str(path))
    image = bytearray(path.read_bytes())
    expected_size = SECTOR_COUNT * SECTOR_SIZE
    if len(image) != expected_size:
        fail("disk image must be exactly 4 MiB (8192 sectors)")
    if not any(image):
        image[:SECTOR_SIZE] = SUPERBLOCK.pack(
            FS_MAGIC, 1, SECTOR_COUNT, ENTRY_COUNT, DATA_START,
            b"\0" * 488,
        )
    fields = SUPERBLOCK.unpack_from(image)
    if fields[:5] != (FS_MAGIC, 1, SECTOR_COUNT, ENTRY_COUNT, DATA_START):
        fail("disk image is not a compatible MiniSOFS v1 disk")
    return image


def atomic_write(path, image):
    temporary_path = None
    try:
        with tempfile.NamedTemporaryFile(
                mode="wb", dir=str(path.parent), prefix=path.name + ".",
                suffix=".tmp", delete=False) as temporary:
            temporary_path = Path(temporary.name)
            temporary.write(image)
            temporary.flush()
            os.fsync(temporary.fileno())
        os.replace(str(temporary_path), str(path))
    finally:
        if temporary_path is not None and temporary_path.exists():
            temporary_path.unlink()


def main():
    parser = argparse.ArgumentParser(
        description="Import a MiniSO ELF32 app into a MiniSOFS disk image."
    )
    parser.add_argument("--disk", required=True, type=Path)
    parser.add_argument("--app", required=True, type=Path)
    parser.add_argument("--name")
    parser.add_argument("--target", choices=("INSTALL", "PROGRAMS"),
                        default="INSTALL")
    args = parser.parse_args()

    if not args.app.is_file():
        fail("app file does not exist: " + str(args.app))
    image = load_or_format_disk(args.disk)
    app_image = args.app.read_bytes()
    validate_elf(app_image)

    entries = [decode_entry(image, index) for index in range(ENTRY_COUNT)]
    for entry in entries:
        if entry is not None and entry["parent"] != 0:
            parent = entries[entry["parent"] - 1]
            if parent is None or not parent["directory"]:
                fail("MiniSOFS metadata refers to a missing/non-directory parent")
    occupied = []
    for entry in entries:
        if entry is not None and not entry["directory"] and entry["size"]:
            count = (entry["size"] + SECTOR_SIZE - 1) // SECTOR_SIZE
            occupied.append((entry["first_sector"],
                             entry["first_sector"] + count))
    occupied.sort()
    for previous, current in zip(occupied, occupied[1:]):
        if current[0] < previous[1]:
            fail("MiniSOFS file extents overlap")

    def find(parent, name):
        return next((entry for entry in entries
                     if entry is not None and entry["parent"] == parent and
                     entry["name"].casefold() == name.casefold()), None)

    def create_directory(name):
        existing = find(0, name)
        if existing is not None:
            if not existing["directory"]:
                fail(name + " exists but is not a directory")
            return existing["id"]
        slot = next((index for index, entry in enumerate(entries)
                     if entry is None), None)
        if slot is None:
            fail("MiniSOFS has no free metadata entry for " + name)
        entry = {
            "id": slot + 1, "parent": 0, "first_sector": 0,
            "size": 0, "flags": 1, "name": name, "directory": True,
        }
        write_entry(image, slot, entry)
        entries[slot] = entry
        return entry["id"]

    create_directory("PROGRAMS")
    install_id = create_directory("INSTALL")
    parent_id = install_id if args.target == "INSTALL" else find(0, "PROGRAMS")["id"]
    app_name = args.name or args.app.name
    validate_name(app_name)
    if find(parent_id, app_name) is not None:
        fail("an entry with that name already exists in the destination")

    free_slot = next((index for index, entry in enumerate(entries)
                      if entry is None), None)
    if free_slot is None:
        fail("MiniSOFS has no free metadata entries")
    sector_count = (len(app_image) + SECTOR_SIZE - 1) // SECTOR_SIZE
    candidates = sorted(occupied)
    first_sector = DATA_START
    for start, end in candidates:
        if first_sector + sector_count <= start:
            break
        first_sector = max(first_sector, end)
    if first_sector + sector_count > SECTOR_COUNT:
        fail("not enough contiguous free space in the MiniSOFS image")

    file_entry = {
        "id": free_slot + 1, "parent": parent_id,
        "first_sector": first_sector, "size": len(app_image),
        "flags": 0, "name": app_name, "directory": False,
    }
    data_offset = first_sector * SECTOR_SIZE
    padded_size = sector_count * SECTOR_SIZE
    image[data_offset:data_offset + padded_size] = (
        app_image + b"\0" * (padded_size - len(app_image))
    )
    write_entry(image, free_slot, file_entry)
    atomic_write(args.disk, image)
    print("Imported {} into {}/{} on {}".format(
        app_name, args.target, app_name, args.disk
    ))


if __name__ == "__main__":
    main()
