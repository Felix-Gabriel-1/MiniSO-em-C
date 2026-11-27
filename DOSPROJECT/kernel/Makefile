CC = clang
LD = ld.lld
QEMU ?= qemu-system-i386
TARGET = --target=i686-elf
BUILD_DIR = build
ISO_ROOT = $(BUILD_DIR)/iso
KERNEL = $(BUILD_DIR)/miniso.elf
ISO = $(BUILD_DIR)/miniso.iso
DISK = $(BUILD_DIR)/miniso.disk

CFLAGS = $(TARGET) -m32 -std=gnu11 -ffreestanding -fno-builtin \
	-fno-stack-protector -fno-pic -fno-pie -fno-unwind-tables \
	-fno-asynchronous-unwind-tables -mno-sse -mno-mmx -Wall -Wextra -Werror \
	-O2
LDFLAGS = -m elf_i386 -T linker.ld --build-id=none

OBJS = $(BUILD_DIR)/boot.o \
	$(BUILD_DIR)/interrupts.o \
	$(BUILD_DIR)/rv16_program.o \
	$(BUILD_DIR)/kernel.o \
	$(BUILD_DIR)/storage.o \
	$(BUILD_DIR)/physical_memory.o \
	$(BUILD_DIR)/paging.o \
	$(BUILD_DIR)/user_mode.o \
	$(BUILD_DIR)/user_apps.o \
	$(BUILD_DIR)/gui_platform.o \
	$(BUILD_DIR)/miniso_gui.o

.PHONY: all kernel iso disk run clean

all: iso

kernel: $(KERNEL)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/boot.o: boot.S | $(BUILD_DIR)
	$(CC) $(TARGET) -m32 -ffreestanding -fno-pic -fno-pie -c $< -o $@

$(BUILD_DIR)/interrupts.o: interrupts.S | $(BUILD_DIR)
	$(CC) $(TARGET) -m32 -ffreestanding -fno-pic -fno-pie -c $< -o $@

$(BUILD_DIR)/rv16_program.o: rv16_program.S ../src/program.mif | $(BUILD_DIR)
	$(CC) $(TARGET) -m32 -ffreestanding -fno-pic -fno-pie -c $< -o $@

$(BUILD_DIR)/kernel.o: kernel.c storage.h physical_memory.h paging.h gui_platform.h miniso_gui.h user_mode.h user_apps.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/storage.o: storage.c storage.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/physical_memory.o: physical_memory.c physical_memory.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/paging.o: paging.c paging.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/user_mode.o: user_mode.c user_mode.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/user_apps.o: user_apps.c user_apps.h user_app_abi.h sdk/miniso_abi.h user_mode.h paging.h physical_memory.h miniso_gui.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/gui_platform.o: gui_platform.c gui_platform.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/miniso_gui.o: miniso_gui.c miniso_gui.h gui_platform.h storage.h user_apps.h user_app_abi.h sdk/miniso_abi.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL): $(OBJS) linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

iso: $(ISO)

disk: $(DISK)

$(DISK): | $(BUILD_DIR)
	dd if=/dev/zero of=$@ bs=1M count=4 status=none

$(ISO): $(KERNEL) grub.cfg
	mkdir -p $(ISO_ROOT)/boot/grub
	cp $(KERNEL) $(ISO_ROOT)/boot/miniso.elf
	cp grub.cfg $(ISO_ROOT)/boot/grub/grub.cfg
	grub-mkrescue -o $@ $(ISO_ROOT)

run: $(ISO) $(DISK)
	$(QEMU) -machine pc -m 32M -cdrom $(ISO) \
		-drive file=$(DISK),format=raw,if=ide,index=0

clean:
	rm -rf $(BUILD_DIR)