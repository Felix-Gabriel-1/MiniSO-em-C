CC = clang
LD = ld.lld
TARGET = --target=i686-elf
CFLAGS = $(TARGET) -m32 -std=gnu11 -ffreestanding -fno-builtin \
	-fno-stack-protector -fno-pic -fno-pie -fno-unwind-tables \
	-fno-asynchronous-unwind-tables -mno-sse -mno-mmx -Wall -Wextra \
	-Werror -O2
BUILD_DIR = build
APP = $(BUILD_DIR)/calculator.elf

.PHONY: all clean

all: $(APP)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/crt0.o: ../hello/crt0.S | $(BUILD_DIR)
	$(CC) $(TARGET) -m32 -ffreestanding -fno-pic -fno-pie -c $< -o $@

$(BUILD_DIR)/main.o: main.c ../../sdk/miniso.h ../../sdk/miniso_abi.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(APP): $(BUILD_DIR)/crt0.o $(BUILD_DIR)/main.o ../hello/linker.ld
	$(LD) -m elf_i386 -T ../hello/linker.ld --build-id=none -o $@ \
		$(BUILD_DIR)/crt0.o $(BUILD_DIR)/main.o

clean:
	rm -rf $(BUILD_DIR)
