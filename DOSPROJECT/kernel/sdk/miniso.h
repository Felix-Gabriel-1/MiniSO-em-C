#ifndef MINISO_SDK_H
#define MINISO_SDK_H

#include "miniso_abi.h"

static inline miniso_u32 miniso_syscall2(miniso_u32 number,
                                         miniso_u32 argument0,
                                         miniso_u32 argument1)
{
    register miniso_u32 eax __asm__("eax") = number;
    register miniso_u32 ebx __asm__("ebx") = argument0;
    register miniso_u32 ecx __asm__("ecx") = argument1;
    __asm__ volatile ("int $0x80"
                      : "+a"(eax)
                      : "b"(ebx), "c"(ecx)
                      : "memory", "cc");
    return eax;
}

static inline miniso_u32 miniso_write(const char *text, miniso_u32 length)
{
    return miniso_syscall2(MINISO_SYS_WRITE, (miniso_u32)text, length);
}

static inline miniso_u32 miniso_puts(const char *text)
{
    miniso_u32 length = 0;
    while (text[length] != '\0' && length < 1024)
        ++length;
    return miniso_write(text, length);
}

static inline void miniso_clear(void)
{
    (void)miniso_syscall2(MINISO_SYS_CLEAR, 0, 0);
}

static inline int miniso_poll_event(MinisoAppEvent *event)
{
    return (int)miniso_syscall2(MINISO_SYS_POLL_EVENT,
                                (miniso_u32)event, 0);
}

static inline miniso_u32 miniso_ticks(void)
{
    return miniso_syscall2(MINISO_SYS_TICKS, 0, 0);
}

__attribute__((noreturn)) static inline void miniso_exit(int status)
{
    (void)miniso_syscall2(MINISO_SYS_EXIT, (miniso_u32)status, 0);
    for (;;)
        __asm__ volatile ("int $0x81");
}

#endif
