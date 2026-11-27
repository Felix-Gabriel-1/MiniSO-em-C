#ifndef GUI_PLATFORM_H
#define GUI_PLATFORM_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int i32;

#define GUI_WIDTH 800
#define GUI_HEIGHT 600

typedef struct
{
    u8 r;
    u8 g;
    u8 b;
    u8 a;
} GuiColor;

typedef struct
{
    i32 x;
    i32 y;
    u8 left_down;
    u8 right_down;
    u8 middle_down;
    u8 left_pressed;
    u8 right_pressed;
    u8 middle_pressed;
    u8 left_released;
    u8 right_released;
    u8 middle_released;
    u8 double_click;
} GuiMouseState;

enum GuiKeyCode
{
    GUI_KEY_NONE = 0,
    GUI_KEY_UP = 0x100,
    GUI_KEY_DOWN,
    GUI_KEY_LEFT,
    GUI_KEY_RIGHT,
    GUI_KEY_DELETE,
    GUI_KEY_HOME,
    GUI_KEY_END,
    GUI_KEY_F1,
    GUI_KEY_F2,
    GUI_KEY_F3,
    GUI_KEY_F4,
    GUI_KEY_F5
};

typedef struct
{
    int code;
    char ch;
    u8 shift;
    u8 ctrl;
    u8 alt;
} GuiKeyEvent;

void gui_platform_init(u32 fb_addr, u32 fb_pitch, u32 fb_w, u32 fb_h, u8 fb_bpp);
int gui_platform_ready(void);
int gui_mouse_ready(void);
u8 gui_mouse_error_stage(void);
u32 gui_get_ticks_ms(void);
void gui_read_rtc_time(char out_hhmm[6]);

void gui_beep(u32 frequency_hz, u32 duration_ms);
void gui_sound_post(void);
void gui_sound_startup(void);
void gui_sound_window_open(void);
void gui_sound_window_close(void);
void gui_sound_error(void);

void gui_mouse_poll(GuiMouseState *state);
void gui_feed_scancode(u8 scancode);
int gui_pop_key(GuiKeyEvent *event);

void gui_clear(GuiColor color);
void gui_fill_rect(i32 x, i32 y, i32 w, i32 h, GuiColor color);
void gui_draw_rect(i32 x, i32 y, i32 w, i32 h, GuiColor color);
void gui_draw_dotted_rect(i32 x, i32 y, i32 w, i32 h, GuiColor color);
void gui_fill_checkerboard(i32 x, i32 y, i32 w, i32 h, GuiColor a, GuiColor b);
void gui_draw_bevel(i32 x, i32 y, i32 w, i32 h, int sunken);
void gui_draw_thin_bevel(i32 x, i32 y, i32 w, i32 h, int sunken);
void gui_draw_sprite(const char *const *rows, i32 w, i32 h, i32 x, i32 y, int scale);
void gui_draw_text(const char *text, i32 x, i32 y, int scale, GuiColor color);
void gui_draw_bold_text(const char *text, i32 x, i32 y, int scale, GuiColor color);
i32 gui_text_width(const char *text, int scale);
void gui_draw_centered_text(const char *text, i32 center_x, i32 y, int scale, GuiColor color);
void gui_present(int vga_scanlines);

#endif