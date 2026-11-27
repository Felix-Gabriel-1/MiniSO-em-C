#ifndef MINISO_ABI_H
#define MINISO_ABI_H

typedef unsigned int miniso_u32;
typedef int miniso_i32;

enum
{
    MINISO_SYS_WRITE = 1,
    MINISO_SYS_CLEAR,
    MINISO_SYS_POLL_EVENT,
    MINISO_SYS_TICKS,
    MINISO_SYS_EXIT
};

enum
{
    MINISO_EVENT_KEY = 1,
    MINISO_EVENT_MOUSE
};

typedef struct
{
    miniso_u32 type;
    miniso_i32 x;
    miniso_i32 y;
    miniso_u32 key;
} MinisoAppEvent;

#endif
