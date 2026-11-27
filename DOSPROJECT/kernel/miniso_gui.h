#ifndef MINISO_GUI_H
#define MINISO_GUI_H

#include "gui_platform.h"
#include "storage.h"
#define MAX_APP_WINDOWS 12
#define MAX_EXPLORER_FILES MINISO_FS_ENTRY_COUNT
#define MAX_EDITOR_BYTES 4096

typedef enum
{
    BOOT_BIOS,
    BOOT_POST,
    BOOT_MEMORY_TEST,
    BOOT_DEVICES,
    BOOT_LOADING,
    BOOT_SPLASH
} BootStage;

typedef enum
{
    SCREEN_DESKTOP,
    SCREEN_EXPLORER,
    SCREEN_DOS_PROMPT,
    SCREEN_CALCULATOR,
    SCREEN_EDITOR,
    SCREEN_MEMORY,
    SCREEN_GUESS_GAME,
    SCREEN_SNAKE_GAME,
    SCREEN_MINESWEEPER,
    SCREEN_PONG,
    SCREEN_TETRIS,
    SCREEN_DEFRAGMENTER,
    SCREEN_TASK_MANAGER,
    SCREEN_HELP,
    SCREEN_PROGRAM_MANAGER,
    SCREEN_EXTERNAL_APP
} GuiScreen;

typedef struct
{
    GuiScreen screen;
    u32 id;
    i32 x, y, width, height;
    i32 saved_x, saved_y, saved_w, saved_h;
    u32 ram_bytes;
    u8 minimized;
    u8 maximized;
    u8 dragging;
    u8 resizing;
    i32 resize_edges;
    i32 drag_offset_x;
    i32 drag_offset_y;
    u32 external_pid;
    char external_name[MINISO_FS_NAME_LENGTH];
    char external_output[1024];
    u32 external_output_length;
} GuiAppWindow;

void miniso_gui_init(void);
void miniso_gui_boot(unsigned int detected_memory_kib);
void miniso_gui_run(void);
int calculator_evaluate(const char *expression, long long *result);
int miniso_gui_external_open(u32 pid, const char *name);
void miniso_gui_external_close(u32 pid);
void miniso_gui_external_write(u32 pid, const char *text, u32 length);
void miniso_gui_external_clear(u32 pid);

#endif