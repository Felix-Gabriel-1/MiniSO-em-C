CC = clang
CFLAGS ?= -std=c11 -Wall -Wextra -Werror
TEST_BINARY ?= /tmp/miniso-vfs-posix-test

.PHONY: test clean

test: $(TEST_BINARY)
	@set -e; \
	test_root=$$(mktemp -d); \
	MINISO_VFS_ROOT="$$test_root" $(TEST_BINARY); \
	rmdir "$$test_root"

$(TEST_BINARY): ../src/miniso_vfs.c miniso_vfs_posix_test.c ../include/miniso_vfs.h
	$(CC) $(CFLAGS) ../src/miniso_vfs.c miniso_vfs_posix_test.c -o $@

clean:
	rm -f $(TEST_BINARY)
