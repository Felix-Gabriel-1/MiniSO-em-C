#include "gui_platform.h"

extern volatile u32 timer_ticks;

static u32 *lfb_ptr = 0;
static u32 lfb_pitch_pixels = 0;
static u32 lfb_w = 0;
static u32 lfb_h = 0;
static int platform_ok = 0;
static int mouse_ok = 0;
static u8 mouse_error_stage = 0;

/* Backbuffer em RAM para renderizacao sem flicker */
static u32 backbuffer[GUI_WIDTH * GUI_HEIGHT];

/* Estado do Mouse PS/2 */
static volatile u8 mouse_cycle = 0;
static volatile u8 mouse_packet[3];
static volatile i32 mouse_x = GUI_WIDTH / 2;
static volatile i32 mouse_y = GUI_HEIGHT / 2;
static volatile u8 mouse_buttons = 0;
static u8 prev_buttons = 0;
static u32 last_left_click_ms = 0;
static i32 last_left_click_x = 0;
static i32 last_left_click_y = 0;

/* Fila de eventos de teclado estendido */
#define KEY_QUEUE_SIZE 64
static GuiKeyEvent key_queue[KEY_QUEUE_SIZE];
static u32 key_head = 0;
static u32 key_tail = 0;
static u8 ext_prefix = 0;
static u8 mod_shift = 0;
static u8 mod_ctrl = 0;
static u8 mod_alt = 0;

static inline void outb(u16 port, u8 val)
{
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline u8 inb(u16 port)
{
    u8 val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static inline u32 pack_rgb(GuiColor c)
{
    return ((u32)c.r << 16) | ((u32)c.g << 8) | (u32)c.b;
}

static inline u32 blend_pixel(u32 dst, GuiColor src)
{
    if (src.a == 255) return pack_rgb(src);
    if (src.a == 0) return dst;
    u32 inv = 255u - src.a;
    u32 r = (((dst >> 16) & 0xFFu) * inv + (u32)src.r * src.a) / 255u;
    u32 g = (((dst >> 8) & 0xFFu) * inv + (u32)src.g * src.a) / 255u;
    u32 b = ((dst & 0xFFu) * inv + (u32)src.b * src.a) / 255u;
    return (r << 16) | (g << 8) | b;
}

static int ps2_wait_write(void)
{
    u32 timeout = 100000;
    while ((inb(0x64) & 0x02) != 0)
    {
        if (--timeout == 0)
        {
            return 0;
        }
    }
    return 1;
}

static void ps2_drain_output(void)
{
    u32 timeout = 100000;
    while (timeout != 0)
    {
        u8 status = inb(0x64);
        if ((status & 0x01) == 0)
        {
            return;
        }
        (void)inb(0x60);
        --timeout;
    }
}

static int ps2_read_controller_byte(u8 *data)
{
    u32 timeout = 100000;
    while (timeout != 0)
    {
        u8 status = inb(0x64);
        if ((status & 0x01) != 0 && (status & 0x20) == 0)
        {
            *data = inb(0x60);
            return 1;
        }
        --timeout;
    }
    return 0;
}

static int mouse_write(u8 data)
{
    if (!ps2_wait_write())
    {
        return 0;
    }
    outb(0x64, 0xD4);
    if (!ps2_wait_write())
    {
        return 0;
    }
    outb(0x60, data);
    return 1;
}

static int mouse_read_ack(void)
{
    u32 timeout = 100000;
    while (timeout != 0)
    {
        u8 status = inb(0x64);
        if ((status & 0x01) != 0 && (status & 0x20) != 0)
        {
            return inb(0x60) == 0xFA;
        }
        --timeout;
    }
    return 0;
}

static int mouse_initialize(void)
{
    u8 status;
    u8 master_mask = inb(0x21);
    u8 slave_mask = inb(0xA1);

    mouse_cycle = 0;
    mouse_packet[0] = 0;
    mouse_packet[1] = 0;
    mouse_packet[2] = 0;
    mouse_buttons = 0;
    prev_buttons = 0;
    mouse_error_stage = 0;

    ps2_drain_output();
    outb(0x21, master_mask | 0x02);
    mouse_error_stage = 1;
    outb(0xA1, slave_mask | 0x10);
    if (!ps2_wait_write())
    {
        goto done;
    }
    outb(0x64, 0xA8); /* Habilita dispositivo auxiliar PS/2 */

    mouse_error_stage = 2;
    if (!ps2_wait_write())
    {
        goto done;
    }
    outb(0x64, 0x20); /* Le byte de configuracao do controlador */
    mouse_error_stage = 3;
    if (!ps2_read_controller_byte(&status))
    {
        goto done;
    }
    status |= 0x02;    /* Habilita IRQ12 */
    status &= ~0x20;   /* Habilita clock do mouse */

    mouse_error_stage = 4;
    if (!ps2_wait_write())
    {
        goto done;
    }
    outb(0x64, 0x60);
    mouse_error_stage = 5;
    if (!ps2_wait_write())
    {
        goto done;
    }
    outb(0x60, status);

    mouse_error_stage = 6;
    if (!mouse_write(0xF6))
    {
        goto done;
    }
    mouse_error_stage = 7;
    if (!mouse_read_ack())
    {
        goto done;
    }
    mouse_error_stage = 8;
    if (!mouse_write(0xF4))
    {
        goto done;
    }
    mouse_error_stage = 9;
    if (!mouse_read_ack())
    {
        goto done;
    }

done:
    outb(0x21, master_mask);
    outb(0xA1, slave_mask);
    if (mouse_error_stage == 9)
    {
        mouse_error_stage = 0;
        return 1;
    }
    return 0;
}

static void mouse_process_byte(u8 data)
{
    if (mouse_cycle == 0)
    {
        if ((data & 0x08) == 0 || (data & 0xC0) != 0)
        {
            return;
        }
        mouse_packet[0] = data;
        mouse_cycle = 1;
        return;
    }

    mouse_packet[mouse_cycle++] = data;
    if (mouse_cycle < 3) return;

    mouse_buttons = mouse_packet[0] & 0x07;
    if ((mouse_packet[0] & 0x40) == 0)
    {
        i32 dx = (i32)(signed char)mouse_packet[1];
        i32 dy = (i32)(signed char)mouse_packet[2];
        mouse_x += dx;
        mouse_y -= dy;
    }
    if (mouse_x < 0) mouse_x = 0;
    if (mouse_x >= GUI_WIDTH) mouse_x = GUI_WIDTH - 1;
    if (mouse_y < 0) mouse_y = 0;
    if (mouse_y >= GUI_HEIGHT) mouse_y = GUI_HEIGHT - 1;
    mouse_cycle = 0;
}

static void mouse_poll_pending_byte(void)
{
    u32 flags;
    u8 status;

    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) : : "memory");
    status = inb(0x64);
    if ((status & 0x21) == 0x21)
    {
        mouse_process_byte(inb(0x60));
    }
    if ((flags & 0x200u) != 0)
    {
        __asm__ volatile ("sti" : : : "memory");
    }
}

void mouse_irq_handler(void)
{
    u8 status = inb(0x64);
    if ((status & 0x21) == 0x21)
    {
        mouse_process_byte(inb(0x60));
    }
    outb(0xA0, 0x20);
    outb(0x20, 0x20);
}

void gui_platform_init(u32 fb_addr, u32 fb_pitch, u32 fb_w, u32 fb_h, u8 fb_bpp)
{
    if (fb_addr == 0 || fb_bpp != 32 || fb_w < GUI_WIDTH || fb_h < GUI_HEIGHT ||
        fb_pitch < GUI_WIDTH * 4u || fb_pitch % 4u != 0)
    {
        platform_ok = 0;
        return;
    }
    lfb_ptr = (u32 *)fb_addr;
    lfb_pitch_pixels = fb_pitch / 4u;
    lfb_w = fb_w;
    lfb_h = fb_h;
    mouse_ok = mouse_initialize();
    platform_ok = 1;
}

int gui_platform_ready(void)
{
    return platform_ok;
}

int gui_mouse_ready(void)
{
    return mouse_ok;
}

u8 gui_mouse_error_stage(void)
{
    return mouse_error_stage;
}

u32 gui_get_ticks_ms(void)
{
    return timer_ticks * 10u;
}

void gui_read_rtc_time(char out_hhmm[6])
{
    u8 status, hours, minutes;
    outb(0x70, 0x0B);
    status = inb(0x71);
    outb(0x70, 0x04);
    hours = inb(0x71);
    outb(0x70, 0x02);
    minutes = inb(0x71);

    if ((status & 0x04) == 0)
    {
        hours = (u8)((hours & 0x0F) + ((hours >> 4) * 10));
        minutes = (u8)((minutes & 0x0F) + ((minutes >> 4) * 10));
    }
    out_hhmm[0] = (char)('0' + (hours / 10) % 10);
    out_hhmm[1] = (char)('0' + (hours % 10));
    out_hhmm[2] = ':';
    out_hhmm[3] = (char)('0' + (minutes / 10) % 10);
    out_hhmm[4] = (char)('0' + (minutes % 10));
    out_hhmm[5] = '\0';
}

void gui_beep(u32 frequency_hz, u32 duration_ms)
{
    u32 divisor;
    u8 speaker;
    u32 start_ticks;
    u32 wait_ticks = (duration_ms + 9u) / 10u;

    if (frequency_hz == 0) return;
    divisor = 1193180u / frequency_hz;
    outb(0x43, 0xB6);
    outb(0x42, (u8)(divisor & 0xFF));
    outb(0x42, (u8)((divisor >> 8) & 0xFF));

    speaker = inb(0x61);
    outb(0x61, speaker | 0x03);

    start_ticks = timer_ticks;
    while ((u32)(timer_ticks - start_ticks) < wait_ticks)
    {
        __asm__ volatile ("pause");
    }
    outb(0x61, speaker & ~0x03);
}

void gui_sound_startup(void)
{
    gui_beep(523, 85);
    gui_beep(659, 85);
    gui_beep(784, 110);
    gui_beep(1047, 160);
}

void gui_sound_post(void) { gui_beep(880, 70); }
void gui_sound_window_open(void)  { gui_beep(660, 35); gui_beep(880, 45); }
void gui_sound_window_close(void) { gui_beep(784, 35); gui_beep(523, 45); }
void gui_sound_error(void)        { gui_beep(220, 140); }

void gui_mouse_poll(GuiMouseState *state)
{
    u8 cur;
    u32 now = gui_get_ticks_ms();

    mouse_poll_pending_byte();
    cur = mouse_buttons;
    state->x = mouse_x;
    state->y = mouse_y;
    state->left_down = (cur & 0x01) != 0;
    state->right_down = (cur & 0x02) != 0;
    state->middle_down = (cur & 0x04) != 0;
    state->left_pressed = ((cur & 0x01) != 0) && ((prev_buttons & 0x01) == 0);
    state->right_pressed = ((cur & 0x02) != 0) && ((prev_buttons & 0x02) == 0);
    state->middle_pressed = ((cur & 0x04) != 0) && ((prev_buttons & 0x04) == 0);
    state->left_released = ((cur & 0x01) == 0) && ((prev_buttons & 0x01) != 0);
    state->right_released = ((cur & 0x02) == 0) && ((prev_buttons & 0x02) != 0);
    state->middle_released = ((cur & 0x04) == 0) && ((prev_buttons & 0x04) != 0);
    state->double_click = 0;

    if (state->left_pressed)
    {
        i32 dx = state->x - last_left_click_x;
        i32 dy = state->y - last_left_click_y;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if ((now - last_left_click_ms) <= 420u && dx <= 6 && dy <= 6)
        {
            state->double_click = 1;
            last_left_click_ms = 0;
        }
        else
        {
            last_left_click_ms = now;
            last_left_click_x = state->x;
            last_left_click_y = state->y;
        }
    }
    prev_buttons = cur;
}

static void push_key(int code, char ch)
{
    u32 next = (key_head + 1u) % KEY_QUEUE_SIZE;
    if (next == key_tail) return;
    key_queue[key_head].code = code;
    key_queue[key_head].ch = ch;
    key_queue[key_head].shift = mod_shift;
    key_queue[key_head].ctrl = mod_ctrl;
    key_queue[key_head].alt = mod_alt;
    key_head = next;
}

void gui_feed_scancode(u8 scancode)
{
    static const char normal[128] = {
        [0x02]='1',[0x03]='2',[0x04]='3',[0x05]='4',[0x06]='5',[0x07]='6',
        [0x08]='7',[0x09]='8',[0x0A]='9',[0x0B]='0',[0x0C]='-',[0x0D]='=',
        [0x10]='q',[0x11]='w',[0x12]='e',[0x13]='r',[0x14]='t',[0x15]='y',
        [0x16]='u',[0x17]='i',[0x18]='o',[0x19]='p',[0x1A]='[',[0x1B]=']',
        [0x1E]='a',[0x1F]='s',[0x20]='d',[0x21]='f',[0x22]='g',[0x23]='h',
        [0x24]='j',[0x25]='k',[0x26]='l',[0x27]=';',[0x28]='\'',[0x29]='`',
        [0x2B]='\\',[0x2C]='z',[0x2D]='x',[0x2E]='c',[0x2F]='v',[0x30]='b',
        [0x31]='n',[0x32]='m',[0x33]=',',[0x34]='.',[0x35]='/',[0x39]=' '
    };
    static const char shifted[128] = {
        [0x02]='!',[0x03]='@',[0x04]='#',[0x05]='$',[0x06]='%',[0x07]='^',
        [0x08]='&',[0x09]='*',[0x0A]='(',[0x0B]=')',[0x0C]='_',[0x0D]='+',
        [0x10]='Q',[0x11]='W',[0x12]='E',[0x13]='R',[0x14]='T',[0x15]='Y',
        [0x16]='U',[0x17]='I',[0x18]='O',[0x19]='P',[0x1A]='{',[0x1B]='}',
        [0x1E]='A',[0x1F]='S',[0x20]='D',[0x21]='F',[0x22]='G',[0x23]='H',
        [0x24]='J',[0x25]='K',[0x26]='L',[0x27]=':',[0x28]='"',[0x29]='~',
        [0x2B]='|',[0x2C]='Z',[0x2D]='X',[0x2E]='C',[0x2F]='V',[0x30]='B',
        [0x31]='N',[0x32]='M',[0x33]='<',[0x34]='>',[0x35]='?',[0x39]=' '
    };

    if (scancode == 0xE0) { ext_prefix = 1; return; }
    if (ext_prefix)
    {
        ext_prefix = 0;
        if ((scancode & 0x80) != 0) return;
        switch (scancode)
        {
        case 0x48: push_key(GUI_KEY_UP, 0); break;
        case 0x50: push_key(GUI_KEY_DOWN, 0); break;
        case 0x4B: push_key(GUI_KEY_LEFT, 0); break;
        case 0x4D: push_key(GUI_KEY_RIGHT, 0); break;
        case 0x53: push_key(GUI_KEY_DELETE, 0); break;
        case 0x47: push_key(GUI_KEY_HOME, 0); break;
        case 0x4F: push_key(GUI_KEY_END, 0); break;
        case 0x1C: push_key('\n', '\n'); break;
        }
        return;
    }

    if (scancode == 0x2A || scancode == 0x36) { mod_shift = 1; return; }
    if (scancode == 0xAA || scancode == 0xB6) { mod_shift = 0; return; }
    if (scancode == 0x1D) { mod_ctrl = 1; return; }
    if (scancode == 0x9D) { mod_ctrl = 0; return; }
    if (scancode == 0x38) { mod_alt = 1; return; }
    if (scancode == 0xB8) { mod_alt = 0; return; }
    if ((scancode & 0x80) != 0) return;

    switch (scancode)
    {
    case 0x01: push_key(27, 27); return;
    case 0x0E: push_key('\b', '\b'); return;
    case 0x0F: push_key('\t', '\t'); return;
    case 0x1C: push_key('\n', '\n'); return;
    case 0x3B: push_key(GUI_KEY_F1, 0); return;
    case 0x3C: push_key(GUI_KEY_F2, 0); return;
    case 0x3D: push_key(GUI_KEY_F3, 0); return;
    case 0x3E: push_key(GUI_KEY_F4, 0); return;
    case 0x3F: push_key(GUI_KEY_F5, 0); return;
    }

    u8 idx = scancode & 0x7F;
    char c = mod_shift ? shifted[idx] : normal[idx];
    if (c != 0) push_key((unsigned char)c, c);
}

int gui_pop_key(GuiKeyEvent *event)
{
    if (key_tail == key_head) return 0;
    *event = key_queue[key_tail];
    key_tail = (key_tail + 1u) % KEY_QUEUE_SIZE;
    return 1;
}

void gui_clear(GuiColor color)
{
    u32 rgb = pack_rgb(color);
    for (u32 i = 0; i < GUI_WIDTH * GUI_HEIGHT; ++i)
    {
        backbuffer[i] = rgb;
    }
}

void gui_fill_rect(i32 x, i32 y, i32 w, i32 h, GuiColor color)
{
    if (w <= 0 || h <= 0 || color.a == 0) return;
    i32 x0 = x < 0 ? 0 : x;
    i32 y0 = y < 0 ? 0 : y;
    i32 x1 = x + w > GUI_WIDTH ? GUI_WIDTH : x + w;
    i32 y1 = y + h > GUI_HEIGHT ? GUI_HEIGHT : y + h;
    u32 rgb = pack_rgb(color);

    for (i32 py = y0; py < y1; ++py)
    {
        u32 *row = &backbuffer[py * GUI_WIDTH];
        if (color.a == 255)
        {
            for (i32 px = x0; px < x1; ++px) row[px] = rgb;
        }
        else
        {
            for (i32 px = x0; px < x1; ++px) row[px] = blend_pixel(row[px], color);
        }
    }
}

void gui_draw_rect(i32 x, i32 y, i32 w, i32 h, GuiColor color)
{
    if (w <= 0 || h <= 0) return;
    gui_fill_rect(x, y, w, 1, color);
    gui_fill_rect(x, y + h - 1, w, 1, color);
    gui_fill_rect(x, y, 1, h, color);
    gui_fill_rect(x + w - 1, y, 1, h, color);
}

void gui_draw_dotted_rect(i32 x, i32 y, i32 w, i32 h, GuiColor color)
{
    for (i32 i = 0; i < w; i += 2)
    {
        gui_fill_rect(x + i, y, 1, 1, color);
        gui_fill_rect(x + i, y + h - 1, 1, 1, color);
    }
    for (i32 j = 0; j < h; j += 2)
    {
        gui_fill_rect(x, y + j, 1, 1, color);
        gui_fill_rect(x + w - 1, y + j, 1, 1, color);
    }
}

void gui_fill_checkerboard(i32 x, i32 y, i32 w, i32 h, GuiColor a, GuiColor b)
{
    for (i32 py = 0; py < h; ++py)
    {
        for (i32 px = 0; px < w; ++px)
        {
            gui_fill_rect(x + px, y + py, 1, 1, ((px + py) & 1) ? b : a);
        }
    }
}

void gui_draw_bevel(i32 x, i32 y, i32 w, i32 h, int sunken)
{
    const GuiColor white = { 255, 255, 255, 255 };
    const GuiColor light = { 223, 223, 223, 255 };
    const GuiColor dark  = { 128, 128, 128, 255 };
    const GuiColor black = { 0, 0, 0, 255 };

    GuiColor tl1 = sunken ? dark : white;
    GuiColor tl2 = sunken ? black : light;
    GuiColor br1 = sunken ? white : black;
    GuiColor br2 = sunken ? light : dark;

    gui_fill_rect(x, y, w, 1, tl1);
    gui_fill_rect(x, y, 1, h, tl1);
    gui_fill_rect(x + 1, y + 1, w - 2, 1, tl2);
    gui_fill_rect(x + 1, y + 1, 1, h - 2, tl2);

    gui_fill_rect(x, y + h - 1, w, 1, br1);
    gui_fill_rect(x + w - 1, y, 1, h, br1);
    gui_fill_rect(x + 1, y + h - 2, w - 2, 1, br2);
    gui_fill_rect(x + w - 1 - 1, y + 1, 1, h - 2, br2);
}

void gui_draw_thin_bevel(i32 x, i32 y, i32 w, i32 h, int sunken)
{
    const GuiColor white = { 255, 255, 255, 255 };
    const GuiColor dark  = { 128, 128, 128, 255 };
    GuiColor tl = sunken ? dark : white;
    GuiColor br = sunken ? white : dark;

    gui_fill_rect(x, y, w, 1, tl);
    gui_fill_rect(x, y, 1, h, tl);
    gui_fill_rect(x, y + h - 1, w, 1, br);
    gui_fill_rect(x + w - 1, y, 1, h, br);
}

static const u8 kFontUpper[36][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
    {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
    {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
    {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14}
};

static void draw_glyph(char character, i32 x, i32 y, int scale, GuiColor color)
{
    const u8 *rows = 0;
    int row;
    int column;

    if (character >= 'a' && character <= 'z')
    {
        character = (char)(character - 'a' + 'A');
    }
    if (character >= 'A' && character <= 'Z')
    {
        rows = kFontUpper[(u8)character - 'A'];
    }
    else if (character >= '0' && character <= '9')
    {
        rows = kFontUpper[26 + (u8)character - '0'];
    }
    else
    {
        static const u8 colon[7] = {0,4,4,0,4,4,0};
        static const u8 period[7] = {0,0,0,0,0,6,6};
        static const u8 dash[7] = {0,0,0,31,0,0,0};
        static const u8 underscore[7] = {0,0,0,0,0,0,31};
        static const u8 slash[7] = {1,2,2,4,8,8,16};
        static const u8 question[7] = {14,17,1,2,4,0,4};
        static const u8 exclamation[7] = {4,4,4,4,4,0,4};
        static const u8 star[7] = {0,21,14,31,14,21,0};
        static const u8 plus[7] = {0,4,4,31,4,4,0};
        static const u8 equal[7] = {0,31,0,31,0,0,0};
        static const u8 greater[7] = {16,8,4,2,4,8,16};
        static const u8 less[7] = {1,2,4,8,4,2,1};
        switch (character)
        {
        case ':': rows = colon; break;
        case '.': rows = period; break;
        case '-': rows = dash; break;
        case '_': rows = underscore; break;
        case '/': rows = slash; break;
        case '?': rows = question; break;
        case '!': rows = exclamation; break;
        case '*': rows = star; break;
        case '+': rows = plus; break;
        case '=': rows = equal; break;
        case '>': rows = greater; break;
        case '<': rows = less; break;
        default: break;
        }
    }

    if (rows == 0 || scale <= 0)
    {
        return;
    }
    for (row = 0; row < 7; ++row)
    {
        for (column = 0; column < 5; ++column)
        {
            if ((rows[row] & (1u << (4 - column))) != 0)
            {
                gui_fill_rect(x + column * scale, y + row * scale,
                              scale, scale, color);
            }
        }
    }
}

void gui_draw_text(const char *text, i32 x, i32 y, int scale, GuiColor color)
{
    while (*text != '\0')
    {
        draw_glyph(*text++, x, y, scale, color);
        x += 6 * scale;
    }
}

void gui_draw_bold_text(const char *text, i32 x, i32 y, int scale, GuiColor color)
{
    while (*text != '\0')
    {
        draw_glyph(*text, x, y, scale, color);
        draw_glyph(*text++, x + 1, y, scale, color);
        x += 6 * scale;
    }
}

i32 gui_text_width(const char *text, int scale)
{
    i32 length = 0;
    while (text[length] != '\0')
    {
        ++length;
    }
    return length == 0 ? 0 : (length * 6 - 1) * scale;
}

void gui_draw_centered_text(const char *text, i32 center_x, i32 y, int scale,
                            GuiColor color)
{
    gui_draw_text(text, center_x - gui_text_width(text, scale) / 2,
                  y, scale, color);
}

/* Cursor seta classico Windows 95 (12x19) */
static const char *const kWin95Cursor[19] = {
    "K...........",
    "KK..........",
    "KWK.........",
    "KWWK........",
    "KWWWK.......",
    "KWWWWK......",
    "KWWWWWK.....",
    "KWWWWWWK....",
    "KWWWWWWWK...",
    "KWWWWWWWWK..",
    "KWWWWWWWWWK.",
    "KWWWWWWKKKKK",
    "KWWWKWWK....",
    "KWWK.KWWK...",
    "KWK..KWWK...",
    "KK....KWWK..",
    "K.....KWWK..",
    ".......KK...",
    "............"
};

void gui_present(int vga_scanlines)
{
    if (!platform_ok) return;

    if (vga_scanlines)
    {
        u32 phase = (gui_get_ticks_ms() / 35u) % 4u;
        GuiColor scan = { 0, 0, 0, 34 };
        for (i32 y = 0; y < GUI_HEIGHT; y += 4)
        {
            i32 sy = y - (i32)phase;
            if (sy < 0) sy += GUI_HEIGHT;
            gui_fill_rect(0, sy, GUI_WIDTH, 1, scan);
        }
    }

    /* Desenha o cursor por cima do frame composto */
    for (i32 r = 0; r < 19; ++r)
    {
        for (i32 c = 0; c < 12; ++c)
        {
            char p = kWin95Cursor[r][c];
            if (p == 'K') gui_fill_rect(mouse_x + c, mouse_y + r, 1, 1, (GuiColor){0, 0, 0, 255});
            else if (p == 'W') gui_fill_rect(mouse_x + c, mouse_y + r, 1, 1, (GuiColor){255, 255, 255, 255});
        }
    }

    /* Blit do backbuffer 800x600 para o Linear Framebuffer VBE */
    for (u32 y = 0; y < GUI_HEIGHT; ++y)
    {
        u32 *dst = lfb_ptr + y * lfb_pitch_pixels;
        const u32 *src = &backbuffer[y * GUI_WIDTH];
        for (u32 x = 0; x < GUI_WIDTH; ++x)
        {
            dst[x] = src[x];
        }
    }
}