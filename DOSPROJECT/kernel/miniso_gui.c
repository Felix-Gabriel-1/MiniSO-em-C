#include "miniso_gui.h"
#include "physical_memory.h"
#include "user_apps.h"

#define TASKBAR_HEIGHT 32
#define START_MENU_WIDTH 220
#define START_SUBMENU_WIDTH 220
#define START_ITEM_HEIGHT 26
#define START_ITEM_COUNT 7
#define PROGRAM_ITEM_COUNT 5
#define ACCESSORY_ITEM_COUNT 6
#define GAME_ITEM_COUNT 5
#define DOCUMENT_ITEM_COUNT 2
#define SETTINGS_ITEM_COUNT 2
#define FIND_ITEM_COUNT 1
#define DESKTOP_ICON_COUNT 8
#define DOS_OUTPUT_LINES 10
#define DOS_LINE_LENGTH 72
#define DOS_INPUT_LENGTH 64
#define TASKBAR_QUICK_LAUNCH_COUNT 3
#define TASKBAR_FIRST_WINDOW_X 202
#define TASKBAR_WINDOW_WIDTH 124
#define TASKBAR_WINDOW_STEP 128
#define TASKBAR_MAX_WINDOW_BUTTONS 4

static const GuiColor COLOR_DESKTOP = {0, 128, 128, 255};
static const GuiColor COLOR_BUTTON = {192, 192, 192, 255};
static const GuiColor COLOR_LIGHT = {223, 223, 223, 255};
static const GuiColor COLOR_DARK = {128, 128, 128, 255};
static const GuiColor COLOR_BLACK = {0, 0, 0, 255};
static const GuiColor COLOR_WHITE = {255, 255, 255, 255};
static const GuiColor COLOR_NAVY = {0, 0, 128, 255};
static const GuiColor COLOR_BLUE = {16, 132, 208, 255};
static const GuiColor COLOR_RED = {192, 0, 0, 255};
static const GuiColor COLOR_GREEN = {0, 128, 0, 255};
static const GuiColor COLOR_YELLOW = {255, 255, 0, 255};
static const GuiColor COLOR_TERMINAL = {0, 255, 0, 255};

static const char *const kStartItems[START_ITEM_COUNT] = {
    "PROGRAMAS",
    "DOCUMENTOS",
    "CONFIGURACOES",
    "LOCALIZAR",
    "AJUDA",
    "EXECUTAR...",
    "DESLIGAR..."
};

static const char *const kProgramItems[PROGRAM_ITEM_COUNT] = {
    "ACESSORIOS", "JOGOS", "INICIALIZAR", "PROMPT MS-DOS",
    "MEU COMPUTADOR"
};

static const char *const kAccessoryItems[ACCESSORY_ITEM_COUNT] = {
    "CALCULADORA", "EDITOR DE TEXTO", "MEMORIA DO SISTEMA",
    "DESFRAGMENTADOR", "GERENCIADOR DE TAREFAS", "PROGRAMAS ELF"
};

static const char *const kGameItems[GAME_ITEM_COUNT] = {
    "ADIVINHACAO", "COBRA", "CAMPO MINADO", "PONG", "TETRIS"
};

static const char *const kDocumentItems[DOCUMENT_ITEM_COUNT] = {
    "MEU COMPUTADOR", "EDITOR DE TEXTO"
};

static const char *const kSettingsItems[SETTINGS_ITEM_COUNT] = {
    "PAINEL DE CONTROLE", "PLANO DE FUNDO"
};

static const char *const kFindItems[FIND_ITEM_COUNT] = {
    "ARQUIVOS OU PASTAS..."
};

static GuiAppWindow app_windows[MAX_APP_WINDOWS];
static u32 app_window_count;
static i32 active_window;
static int start_menu_open;
static i32 start_submenu;
static int gui_initialized;
static char desktop_notice[40];
static u32 desktop_notice_until;
static u32 gui_current_directory;
static int explorer_computer_view;
static i32 explorer_computer_selection;
static MinisoFsEntry app_manager_entries[MAX_EXPLORER_FILES];
static u32 app_manager_entry_count;
static i32 app_manager_selection;
static int app_manager_install_mode;
static MinisoFsEntry explorer_entries[MAX_EXPLORER_FILES];
static u32 explorer_entry_count;
static i32 explorer_selection;
static char explorer_input[MINISO_FS_NAME_LENGTH];
static u32 explorer_input_length;
static int explorer_input_mode;
static char editor_buffer[MAX_EDITOR_BYTES];
static u32 editor_length;
static u32 editor_cursor;
static char editor_filename[MINISO_FS_NAME_LENGTH];
static u32 editor_parent;
static int editor_dirty;
static int editor_has_file;
static char calculator_expression[48];
static u32 calculator_length;
static char calculator_result[24];
static u32 calculator_result_until;
static char dos_output[DOS_OUTPUT_LINES][DOS_LINE_LENGTH];
static u32 dos_output_count;
static char dos_input[DOS_INPUT_LENGTH];
static u32 dos_input_length;
static MinisoFsEntry dos_entries[MAX_EXPLORER_FILES];
static u32 desktop_wallpaper;
static int desktop_context_open;
static i32 desktop_context_x;
static i32 desktop_context_y;
static i32 desktop_icon_x[DESKTOP_ICON_COUNT];
static i32 desktop_icon_y[DESKTOP_ICON_COUNT];
static i32 desktop_selected_icon;
static u8 mines_grid[9][9];
static u8 mines_revealed[9][9];
static u8 mines_flagged[9][9];
static int mines_started;
static int mines_game_over;
static int mines_won;
static u32 mines_revealed_count;
static u32 game_random_state;
static i32 snake_x[80];
static i32 snake_y[80];
static u32 snake_length;
static i32 snake_food_x;
static i32 snake_food_y;
static char snake_direction;
static int snake_game_over;
static u32 snake_last_tick;
static u32 guess_target;
static char guess_input[4];
static u32 guess_length;
static char guess_message[32];
static i32 pong_ball_x;
static i32 pong_ball_y;
static i32 pong_ball_dx;
static i32 pong_ball_dy;
static i32 pong_player_y;
static i32 pong_cpu_y;
static u32 pong_player_score;
static u32 pong_cpu_score;
static u32 pong_last_tick;
static int pong_game_over;
static u16 tetris_board[16];
static u32 tetris_piece;
static u32 tetris_rotation;
static i32 tetris_piece_x;
static i32 tetris_piece_y;
static u32 tetris_score;
static u32 tetris_last_tick;
static int tetris_game_over;
static u8 defrag_blocks[64];

static const u16 tetris_shapes[7][4] = {
    {0x0, 0xF, 0x0, 0x0},
    {0x6, 0x6, 0x0, 0x0},
    {0x2, 0x7, 0x0, 0x0},
    {0x6, 0x3, 0x0, 0x0},
    {0x3, 0x6, 0x0, 0x0},
    {0x1, 0x7, 0x0, 0x0},
    {0x4, 0x7, 0x0, 0x0}
};

static void copy_text(char *destination, const char *source, u32 capacity)
{
    u32 index = 0;
    if (capacity == 0)
    {
        return;
    }
    while (index + 1 < capacity && source[index] != '\0')
    {
        destination[index] = source[index];
        ++index;
    }
    destination[index] = '\0';
}

static int point_in_rect(i32 x, i32 y, i32 left, i32 top, i32 width, i32 height)
{
    return x >= left && y >= top && x < left + width && y < top + height;
}

static const char *screen_title(GuiScreen screen)
{
    switch (screen)
    {
    case SCREEN_EXPLORER: return "MEU COMPUTADOR";
    case SCREEN_DOS_PROMPT: return "PROMPT MS-DOS";
    case SCREEN_CALCULATOR: return "CALCULADORA";
    case SCREEN_EDITOR: return "EDITOR DE TEXTO";
    case SCREEN_MEMORY: return "VISUALIZAR MEMORIA";
    case SCREEN_GUESS_GAME: return "JOGO DE ADIVINHACAO";
    case SCREEN_SNAKE_GAME: return "JOGO DA COBRA";
    case SCREEN_MINESWEEPER: return "CAMPO MINADO";
    case SCREEN_PONG: return "PONG";
    case SCREEN_TETRIS: return "TETRIS";
    case SCREEN_DEFRAGMENTER: return "DESFRAGMENTADOR";
    case SCREEN_TASK_MANAGER: return "GERENCIADOR DE TAREFAS";
    case SCREEN_HELP: return "AJUDA DO MINISO";
    case SCREEN_PROGRAM_MANAGER: return "PROGRAMAS DO MINISO";
    case SCREEN_EXTERNAL_APP: return "APLICATIVO";
    default: return "MINISO";
    }
}

static const char *window_title(const GuiAppWindow *window)
{
    if (window->screen == SCREEN_EXTERNAL_APP &&
        window->external_name[0] != '\0')
        return window->external_name;
    return screen_title(window->screen);
}

static void set_notice(const char *text)
{
    copy_text(desktop_notice, text, sizeof(desktop_notice));
    desktop_notice_until = gui_get_ticks_ms() + 2200u;
}

static void focus_window(u32 index)
{
    GuiAppWindow selected;
    u32 i;

    if (index >= app_window_count || index == app_window_count - 1)
    {
        active_window = index < app_window_count ? (i32)index : -1;
        return;
    }
    selected = app_windows[index];
    for (i = index; i + 1 < app_window_count; ++i)
    {
        app_windows[i] = app_windows[i + 1];
    }
    app_windows[app_window_count - 1] = selected;
    active_window = (i32)(app_window_count - 1);
}

static void focus_top_window(void)
{
    u32 index = app_window_count;
    active_window = -1;
    while (index > 0)
    {
        --index;
        if (!app_windows[index].minimized)
        {
            active_window = (i32)index;
            return;
        }
    }
}

static void open_window(GuiScreen screen)
{
    u32 i;
    GuiAppWindow *window;

    for (i = 0; i < app_window_count; ++i)
    {
        if (app_windows[i].screen == screen &&
            screen != SCREEN_EXTERNAL_APP)
        {
            app_windows[i].minimized = 0;
            focus_window(i);
            return;
        }
    }
    if (app_window_count >= MAX_APP_WINDOWS)
    {
        set_notice("LIMITE DE JANELAS ATINGIDO");
        return;
    }
    window = &app_windows[app_window_count];
    window->screen = screen;
    window->id = app_window_count + 1;
    window->x = 110 + (i32)(app_window_count % 5) * 24;
    window->y = 75 + (i32)(app_window_count % 5) * 22;
    window->width = 470;
    window->height = 310;
    window->saved_x = window->x;
    window->saved_y = window->y;
    window->saved_w = window->width;
    window->saved_h = window->height;
    window->ram_bytes = 0;
    window->minimized = 0;
    window->maximized = 0;
    window->dragging = 0;
    window->resizing = 0;
    window->resize_edges = 0;
    window->drag_offset_x = 0;
    window->drag_offset_y = 0;
    window->external_pid = 0;
    window->external_name[0] = '\0';
    window->external_output[0] = '\0';
    window->external_output_length = 0;
    ++app_window_count;
    active_window = (i32)(app_window_count - 1);
    gui_sound_window_open();
}

static void close_window(u32 index)
{
    u32 i;
    if (index >= app_window_count)
    {
        return;
    }
    if (app_windows[index].screen == SCREEN_EXTERNAL_APP)
        user_apps_kill(app_windows[index].external_pid);
    for (i = index; i + 1 < app_window_count; ++i)
    {
        app_windows[i] = app_windows[i + 1];
    }
    --app_window_count;
    focus_top_window();
    gui_sound_window_close();
}

int miniso_gui_external_open(u32 pid, const char *name)
{
    GuiAppWindow *window;
    if (app_window_count >= MAX_APP_WINDOWS)
    {
        return 0;
    }
    open_window(SCREEN_EXTERNAL_APP);
    window = &app_windows[app_window_count - 1];
    window->external_pid = pid;
    window->ram_bytes = user_apps_memory_bytes(pid);
    copy_text(window->external_name, name, sizeof(window->external_name));
    window->external_output_length = 0;
    window->external_output[0] = '\0';
    return 1;
}

void miniso_gui_external_close(u32 pid)
{
    u32 index;
    for (index = 0; index < app_window_count; ++index)
    {
        if (app_windows[index].screen == SCREEN_EXTERNAL_APP &&
            app_windows[index].external_pid == pid)
        {
            close_window(index);
            return;
        }
    }
}

void miniso_gui_external_write(u32 pid, const char *text, u32 length)
{
    u32 index, offset;
    for (index = 0; index < app_window_count; ++index)
    {
        GuiAppWindow *window = &app_windows[index];
        if (window->screen != SCREEN_EXTERNAL_APP ||
            window->external_pid != pid)
            continue;
        if (length >= sizeof(window->external_output))
            length = sizeof(window->external_output) - 1u;
        if (length >= sizeof(window->external_output) -
                      window->external_output_length)
        {
            window->external_output_length = 0;
            window->external_output[0] = '\0';
        }
        offset = window->external_output_length;
        while (length-- != 0)
        {
            char character = text[0];
            ++text;
            if (character >= 32 || character == '\n' || character == '\t')
                window->external_output[offset++] =
                    character == '\t' ? ' ' : character;
        }
        window->external_output[offset] = '\0';
        window->external_output_length = offset;
        return;
    }
}

void miniso_gui_external_clear(u32 pid)
{
    u32 index;
    for (index = 0; index < app_window_count; ++index)
    {
        if (app_windows[index].screen == SCREEN_EXTERNAL_APP &&
            app_windows[index].external_pid == pid)
        {
            app_windows[index].external_output_length = 0;
            app_windows[index].external_output[0] = '\0';
            return;
        }
    }
}

static void draw_icon_computer(i32 x, i32 y)
{
    gui_fill_rect(x + 4, y + 2, 31, 22, COLOR_BLACK);
    gui_fill_rect(x + 5, y + 3, 29, 19, COLOR_LIGHT);
    gui_fill_rect(x + 8, y + 6, 23, 13, COLOR_NAVY);
    gui_fill_rect(x + 10, y + 8, 19, 9, COLOR_BLUE);
    gui_fill_rect(x + 17, y + 24, 5, 5, COLOR_DARK);
    gui_fill_rect(x + 12, y + 29, 15, 2, COLOR_BLACK);
    gui_fill_rect(x + 11, y + 31, 17, 2, COLOR_LIGHT);
}

static void draw_icon_folder(i32 x, i32 y)
{
    gui_fill_rect(x + 5, y + 8, 30, 21, COLOR_DARK);
    gui_fill_rect(x + 6, y + 7, 13, 5, COLOR_LIGHT);
    gui_fill_rect(x + 7, y + 10, 26, 17, (GuiColor){240, 190, 32, 255});
    gui_fill_rect(x + 7, y + 10, 26, 2, (GuiColor){255, 231, 112, 255});
}

static void draw_icon_trash(i32 x, i32 y)
{
    gui_fill_rect(x + 10, y + 8, 20, 3, COLOR_LIGHT);
    gui_fill_rect(x + 14, y + 5, 12, 3, COLOR_WHITE);
    gui_fill_rect(x + 11, y + 12, 18, 19, COLOR_DARK);
    gui_fill_rect(x + 13, y + 13, 14, 16, COLOR_LIGHT);
    gui_fill_rect(x + 16, y + 15, 2, 12, COLOR_DARK);
    gui_fill_rect(x + 22, y + 15, 2, 12, COLOR_DARK);
}

static void draw_icon_dos(i32 x, i32 y)
{
    gui_fill_rect(x + 4, y + 4, 33, 25, COLOR_BLACK);
    gui_fill_rect(x + 5, y + 5, 31, 22, COLOR_WHITE);
    gui_fill_rect(x + 7, y + 7, 27, 18, COLOR_NAVY);
    gui_draw_text("C>", x + 10, y + 11, 1, COLOR_WHITE);
    gui_fill_rect(x + 23, y + 12, 4, 1, COLOR_WHITE);
}

static void draw_icon_calculator(i32 x, i32 y)
{
    gui_fill_rect(x + 9, y + 3, 25, 30, COLOR_DARK);
    gui_fill_rect(x + 12, y + 6, 19, 24, COLOR_BUTTON);
    gui_fill_rect(x + 14, y + 8, 15, 5, COLOR_WHITE);
    gui_fill_rect(x + 14, y + 16, 4, 3, COLOR_NAVY);
    gui_fill_rect(x + 20, y + 16, 4, 3, COLOR_NAVY);
    gui_fill_rect(x + 26, y + 16, 3, 3, COLOR_NAVY);
    gui_fill_rect(x + 14, y + 22, 4, 3, COLOR_NAVY);
    gui_fill_rect(x + 20, y + 22, 4, 3, COLOR_NAVY);
    gui_fill_rect(x + 26, y + 22, 3, 3, COLOR_NAVY);
}

static void draw_icon_editor(i32 x, i32 y)
{
    gui_fill_rect(x + 9, y + 3, 25, 30, COLOR_DARK);
    gui_fill_rect(x + 7, y + 2, 24, 29, COLOR_WHITE);
    gui_fill_rect(x + 11, y + 8, 15, 2, COLOR_NAVY);
    gui_fill_rect(x + 11, y + 13, 15, 1, COLOR_DARK);
    gui_fill_rect(x + 11, y + 17, 15, 1, COLOR_DARK);
    gui_fill_rect(x + 11, y + 21, 12, 1, COLOR_DARK);
    gui_fill_rect(x + 11, y + 25, 14, 1, COLOR_DARK);
}

static void draw_icon_games(i32 x, i32 y)
{
    gui_fill_rect(x + 6, y + 9, 31, 18, COLOR_DARK);
    gui_fill_rect(x + 9, y + 7, 25, 19, COLOR_BUTTON);
    gui_fill_rect(x + 14, y + 12, 3, 11, COLOR_NAVY);
    gui_fill_rect(x + 10, y + 16, 11, 3, COLOR_NAVY);
    gui_fill_rect(x + 26, y + 13, 3, 3, COLOR_RED);
    gui_fill_rect(x + 30, y + 18, 3, 3, COLOR_GREEN);
}

static void draw_icon_programs(i32 x, i32 y)
{
    gui_fill_rect(x + 5, y + 7, 28, 22, COLOR_DARK);
    gui_fill_rect(x + 8, y + 5, 28, 22, COLOR_BUTTON);
    gui_draw_bevel(x + 8, y + 5, 28, 22, 0);
    gui_fill_rect(x + 12, y + 10, 20, 2, COLOR_NAVY);
    gui_fill_rect(x + 12, y + 15, 16, 2, COLOR_DARK);
    gui_fill_rect(x + 12, y + 20, 18, 2, COLOR_DARK);
}

static void draw_windows_logo(i32 x, i32 y, i32 size)
{
    const i32 gap = size / 8;
    const i32 pane = (size - gap) / 2;
    gui_fill_rect(x, y, pane, pane, COLOR_RED);
    gui_fill_rect(x + pane + gap, y, pane, pane, COLOR_GREEN);
    gui_fill_rect(x, y + pane + gap, pane, pane, COLOR_BLUE);
    gui_fill_rect(x + pane + gap, y + pane + gap, pane, pane, COLOR_YELLOW);
}

static void draw_quick_launch_icon(u32 index, i32 x, i32 y)
{
    if (index == 0)
    {
        gui_fill_rect(x + 5, y + 5, 18, 12, COLOR_DARK);
        gui_fill_rect(x + 7, y + 7, 14, 8, COLOR_BLUE);
        gui_fill_rect(x + 12, y + 17, 4, 3, COLOR_DARK);
        gui_fill_rect(x + 9, y + 20, 10, 2, COLOR_DARK);
    }
    else if (index == 1)
    {
        gui_fill_rect(x + 7, y + 4, 14, 18, COLOR_DARK);
        gui_fill_rect(x + 9, y + 6, 10, 14, COLOR_BUTTON);
        gui_fill_rect(x + 11, y + 8, 6, 3, COLOR_WHITE);
        gui_fill_rect(x + 11, y + 13, 2, 2, COLOR_NAVY);
        gui_fill_rect(x + 15, y + 13, 2, 2, COLOR_NAVY);
        gui_fill_rect(x + 11, y + 17, 2, 2, COLOR_NAVY);
        gui_fill_rect(x + 15, y + 17, 2, 2, COLOR_NAVY);
    }
    else
    {
        gui_fill_rect(x + 4, y + 5, 20, 15, COLOR_BLACK);
        gui_fill_rect(x + 5, y + 6, 18, 13, COLOR_NAVY);
        gui_draw_text("C>", x + 7, y + 10, 1, COLOR_WHITE);
        gui_fill_rect(x + 19, y + 11, 2, 1, COLOR_WHITE);
    }
}

static void draw_desktop_icon(i32 index, i32 x, i32 y, const char *label)
{
    GuiColor shadow = {0, 0, 0, 255};
    i32 text_width = gui_text_width(label, 1);
    i32 text_x = x + 22 - text_width / 2;

    switch (index)
    {
    case 0: draw_icon_computer(x, y); break;
    case 1: draw_icon_folder(x, y); break;
    case 2: draw_icon_trash(x, y); break;
    case 3: draw_icon_dos(x, y); break;
    case 4: draw_icon_calculator(x, y); break;
    case 5: draw_icon_editor(x, y); break;
    case 6: draw_icon_games(x, y); break;
    default: draw_icon_programs(x, y); break;
    }
    gui_draw_text(label, text_x + 1, y + 39, 1, shadow);
    gui_draw_text(label, text_x, y + 38, 1, COLOR_WHITE);
    if (desktop_selected_icon == index)
        gui_draw_dotted_rect(x - 3, y - 2, 49, 56, COLOR_WHITE);
}

static void draw_desktop_icons(void)
{
    static const char *const labels[DESKTOP_ICON_COUNT] = {
        "MEU COMPUTADOR", "DOCUMENTOS", "LIXEIRA", "MS-DOS",
        "CALCULADORA", "EDITOR DE TEXTO", "JOGOS", "PROGRAMAS ELF"
    };
    i32 index;
    for (index = 0; index < DESKTOP_ICON_COUNT; ++index)
        draw_desktop_icon(index, desktop_icon_x[index],
                          desktop_icon_y[index], labels[index]);
}

static void draw_caption_button(i32 x, i32 y, char symbol)
{
    gui_fill_rect(x, y, 16, 14, COLOR_BUTTON);
    gui_draw_bevel(x, y, 16, 14, 0);
    if (symbol == '-')
    {
        gui_fill_rect(x + 4, y + 10, 7, 2, COLOR_BLACK);
    }
    else if (symbol == '+')
    {
        gui_draw_rect(x + 4, y + 3, 8, 8, COLOR_BLACK);
        gui_fill_rect(x + 5, y + 4, 6, 1, COLOR_BLACK);
    }
    else
    {
        gui_draw_text("X", x + 5, y + 3, 1, COLOR_BLACK);
    }
}

static void unsigned_to_text(u32 value, char *text, u32 capacity)
{
    char reversed[10];
    u32 count = 0;
    u32 index;
    if (capacity == 0) return;
    do
    {
        reversed[count++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0 && count < sizeof(reversed));
    if (count >= capacity) count = capacity - 1;
    for (index = 0; index < count; ++index)
    {
        text[index] = reversed[count - index - 1];
    }
    text[count] = '\0';
}

static void dos_append_text(char *destination, u32 capacity,
                            const char *text)
{
    u32 length = 0;
    if (capacity == 0) return;
    while (length + 1 < capacity && destination[length] != '\0')
        ++length;
    while (length + 1 < capacity && *text != '\0')
        destination[length++] = *text++;
    destination[length] = '\0';
}

static void dos_write_line(const char *text)
{
    u32 index;
    if (dos_output_count == DOS_OUTPUT_LINES)
    {
        for (index = 1; index < DOS_OUTPUT_LINES; ++index)
            copy_text(dos_output[index - 1], dos_output[index],
                      DOS_LINE_LENGTH);
        --dos_output_count;
    }
    copy_text(dos_output[dos_output_count++], text, DOS_LINE_LENGTH);
}

static char dos_uppercase(char character)
{
    if (character >= 'a' && character <= 'z')
        return (char)(character - 'a' + 'A');
    return character;
}

static int dos_text_equal(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0')
    {
        if (dos_uppercase(*left) != dos_uppercase(*right))
            return 0;
        ++left;
        ++right;
    }
    return *left == '\0' && *right == '\0';
}

static void dos_reset(void)
{
    dos_output_count = 0;
    dos_input_length = 0;
    dos_input[0] = '\0';
    dos_write_line("MINISO MS-DOS - PROMPT DE COMANDOS");
    dos_write_line("Digite HELP para ver os comandos.");
}

static void dos_list_directory(u32 directory)
{
    u32 count = 0;
    u32 index;
    if (!miniso_storage_ready() ||
        !miniso_storage_list(directory, dos_entries, MAX_EXPLORER_FILES,
                             &count))
    {
        dos_write_line("ERRO: DISCO OU PASTA INDISPONIVEL.");
        return;
    }
    if (count == 0)
    {
        dos_write_line("PASTA VAZIA.");
        return;
    }
    for (index = 0; index < count; ++index)
    {
        char line[DOS_LINE_LENGTH];
        copy_text(line, dos_entries[index].directory ? "[DIR] " : "[FILE] ",
                  sizeof(line));
        dos_append_text(line, sizeof(line), dos_entries[index].name);
        dos_write_line(line);
    }
}

static void dos_run_program(const char *name)
{
    u32 directory = user_apps_program_directory();
    u32 count = 0;
    u32 index;
    if (name[0] == '\0')
    {
        dos_write_line("USO: RUN NOME.ELF");
        return;
    }
    if (directory == 0 ||
        !user_apps_list(directory, dos_entries, MAX_EXPLORER_FILES, &count))
    {
        dos_write_line("ERRO: NAO FOI POSSIVEL LISTAR /PROGRAMS.");
        return;
    }
    for (index = 0; index < count; ++index)
    {
        if (!dos_entries[index].directory &&
            dos_text_equal(dos_entries[index].name, name))
        {
            if (user_apps_spawn(dos_entries[index].name))
                dos_write_line("APLICATIVO INICIADO.");
            else
                dos_write_line("FALHA AO EXECUTAR O APLICATIVO.");
            return;
        }
    }
    dos_write_line("APLICATIVO NAO ENCONTRADO EM /PROGRAMS.");
}

static void dos_execute_command(void)
{
    char command[DOS_INPUT_LENGTH];
    char echo[DOS_LINE_LENGTH];
    u32 source = 0;
    u32 length = 0;
    while (dos_input[source] == ' ') ++source;
    while (dos_input[source] != '\0' && dos_input[source] != ' ' &&
           length + 1 < sizeof(command))
        command[length++] = dos_uppercase(dos_input[source++]);
    command[length] = '\0';
    while (dos_input[source] == ' ') ++source;

    copy_text(echo, "C:\\>", sizeof(echo));
    dos_append_text(echo, sizeof(echo), dos_input);
    dos_write_line(echo);

    if (dos_text_equal(command, "HELP"))
    {
        dos_write_line("HELP  VER  CLS  DIR  APPS  MEM  TIME");
        dos_write_line("RUN NOME.ELF executa um app de /PROGRAMS.");
        dos_write_line("EXIT fecha o prompt.");
    }
    else if (dos_text_equal(command, "VER"))
        dos_write_line("MiniSO 0.1 - ambiente de comandos");
    else if (dos_text_equal(command, "CLS"))
        dos_output_count = 0;
    else if (dos_text_equal(command, "DIR"))
        dos_list_directory(0);
    else if (dos_text_equal(command, "APPS"))
    {
        u32 directory = user_apps_program_directory();
        if (directory == 0)
            dos_write_line("DIRETORIO /PROGRAMS INDISPONIVEL.");
        else
            dos_list_directory(directory);
    }
    else if (dos_text_equal(command, "MEM"))
    {
        char total_text[12], free_text[12];
        unsigned_to_text(physical_memory_total_kib(), total_text,
                         sizeof(total_text));
        unsigned_to_text(physical_memory_free_pages() * 4u, free_text,
                         sizeof(free_text));
        dos_write_line("RAM DETECTADA (KiB):");
        dos_write_line(total_text);
        dos_write_line("RAM LIVRE GERENCIAVEL (KiB):");
        dos_write_line(free_text);
    }
    else if (dos_text_equal(command, "TIME"))
    {
        char time_text[6];
        gui_read_rtc_time(time_text);
        dos_write_line(time_text);
    }
    else if (dos_text_equal(command, "RUN"))
        dos_run_program(dos_input + source);
    else if (dos_text_equal(command, "EXIT"))
    {
        if (active_window >= 0)
            close_window((u32)active_window);
        return;
    }
    else if (command[0] != '\0')
        dos_write_line("COMANDO DESCONHECIDO. DIGITE HELP.");

    dos_input_length = 0;
    dos_input[0] = '\0';
}

static void signed_to_text(i32 value, char *text, u32 capacity)
{
    u32 magnitude;
    if (capacity == 0) return;
    if (value < 0)
    {
        text[0] = '-';
        magnitude = (u32)(-(value + 1)) + 1u;
        unsigned_to_text(magnitude, text + 1, capacity - 1);
    }
    else
    {
        unsigned_to_text((u32)value, text, capacity);
    }
}

static void refresh_explorer(void)
{
    explorer_entry_count = 0;
    explorer_selection = -1;
    if (!miniso_storage_ready() ||
        !miniso_storage_list(gui_current_directory, explorer_entries,
                             MAX_EXPLORER_FILES, &explorer_entry_count))
    {
        set_notice("DISCO INDISPONIVEL OU ERRO AO LER PASTA");
        explorer_entry_count = 0;
    }
}

static int refresh_app_manager(void)
{
    u32 directory = app_manager_install_mode ?
                        user_apps_install_directory() :
                        user_apps_program_directory();
    app_manager_entry_count = 0;
    app_manager_selection = -1;
    if (directory == 0 ||
        !user_apps_list(directory, app_manager_entries, MAX_EXPLORER_FILES,
                        &app_manager_entry_count))
    {
        app_manager_entry_count = 0;
        set_notice("NAO FOI POSSIVEL LISTAR OS PROGRAMAS");
        return 0;
    }
    return 1;
}

static void app_manager_activate_selection(void)
{
    const char *name;
    if (app_manager_selection < 0 ||
        (u32)app_manager_selection >= app_manager_entry_count)
    {
        set_notice("SELECIONE UM APLICATIVO");
        return;
    }
    name = app_manager_entries[app_manager_selection].name;
    if (app_manager_install_mode)
    {
        if (user_apps_install(name))
        {
            app_manager_install_mode = 0;
            if (refresh_app_manager())
                set_notice("APLICATIVO INSTALADO");
        }
        else
            set_notice("PACOTE ELF INVALIDO OU ERRO AO INSTALAR");
    }
    else if (user_apps_spawn(name))
        set_notice("APLICATIVO INICIADO");
    else
        set_notice("NAO FOI POSSIVEL INICIAR O APLICATIVO");
}

static void editor_new_file(void)
{
    editor_parent = gui_current_directory;
    editor_filename[0] = '\0';
    editor_length = 0;
    editor_cursor = 0;
    editor_dirty = 0;
    editor_has_file = 0;
    editor_buffer[0] = '\0';
}

static int editor_open_file(u32 parent, const char *filename)
{
    u32 size = 0;
    if (!miniso_storage_ready() ||
        !miniso_storage_read(parent, filename, editor_buffer,
                             MAX_EDITOR_BYTES, &size))
    {
        set_notice("NAO FOI POSSIVEL ABRIR O ARQUIVO");
        return 0;
    }
    editor_parent = parent;
    copy_text(editor_filename, filename, sizeof(editor_filename));
    editor_length = size;
    editor_cursor = size;
    editor_dirty = 0;
    editor_has_file = 1;
    return 1;
}

static void editor_save_file(void)
{
    if (!miniso_storage_ready())
    {
        set_notice("DISCO MINISOFS INDISPONIVEL");
        return;
    }
    if (!editor_has_file)
    {
        copy_text(editor_filename, "NOVO.TXT", sizeof(editor_filename));
    }
    if (!miniso_storage_write(editor_parent, editor_filename,
                              editor_buffer, editor_length))
    {
        set_notice("ERRO AO SALVAR; VERIFIQUE O ESPACO NO DISCO");
        return;
    }
    editor_has_file = 1;
    editor_dirty = 0;
    set_notice("ARQUIVO SALVO NO MINISOFS");
    refresh_explorer();
}

static void calculator_evaluate_input(void)
{
    long long value;
    if (calculator_length == 0)
    {
        return;
    }
    calculator_expression[calculator_length] = '\0';
    if (!calculator_evaluate(calculator_expression, &value))
    {
        copy_text(calculator_result, "ERRO", sizeof(calculator_result));
        calculator_result_until = gui_get_ticks_ms() + 3000u;
        gui_sound_error();
        return;
    }
    signed_to_text((i32)value, calculator_result, sizeof(calculator_result));
    calculator_result_until = gui_get_ticks_ms() + 5000u;
}

static void calculator_append(char character)
{
    if (calculator_length + 1 >= sizeof(calculator_expression)) return;
    calculator_expression[calculator_length++] = character;
    calculator_expression[calculator_length] = '\0';
}

static u32 game_random(void)
{
    game_random_state = game_random_state * 1664525u + 1013904223u;
    return game_random_state;
}

static void mines_reset(void)
{
    u32 row, column;
    for (row = 0; row < 9; ++row)
    {
        for (column = 0; column < 9; ++column)
        {
            mines_grid[row][column] = 0;
            mines_revealed[row][column] = 0;
            mines_flagged[row][column] = 0;
        }
    }
    mines_started = 0;
    mines_game_over = 0;
    mines_won = 0;
    mines_revealed_count = 0;
    game_random_state = gui_get_ticks_ms() ^ 0x95A17E5Du;
}

static void mines_place(u32 safe_row, u32 safe_column)
{
    u32 placed = 0;
    while (placed < 10)
    {
        u32 row = game_random() % 9u;
        u32 column = game_random() % 9u;
        if ((row == safe_row && column == safe_column) ||
            mines_grid[row][column])
        {
            continue;
        }
        mines_grid[row][column] = 1;
        ++placed;
    }
    mines_started = 1;
}

static u32 mines_adjacent(u32 row, u32 column)
{
    i32 dy, dx;
    u32 count = 0;
    for (dy = -1; dy <= 1; ++dy)
    {
        for (dx = -1; dx <= 1; ++dx)
        {
            i32 adjacent_y = (i32)row + dy;
            i32 adjacent_x = (i32)column + dx;
            if ((dx != 0 || dy != 0) && adjacent_x >= 0 &&
                adjacent_x < 9 && adjacent_y >= 0 && adjacent_y < 9 &&
                mines_grid[adjacent_y][adjacent_x])
            {
                ++count;
            }
        }
    }
    return count;
}

static void mines_reveal(u32 row, u32 column)
{
    i32 dy, dx;
    if (row >= 9 || column >= 9 || mines_revealed[row][column] ||
        mines_flagged[row][column] || mines_game_over)
    {
        return;
    }
    mines_revealed[row][column] = 1;
    if (mines_grid[row][column])
    {
        mines_game_over = 1;
        mines_won = 0;
        return;
    }
    ++mines_revealed_count;
    if (mines_revealed_count == 71)
    {
        mines_game_over = 1;
        mines_won = 1;
        return;
    }
    if (mines_adjacent(row, column) != 0)
    {
        return;
    }
    for (dy = -1; dy <= 1; ++dy)
    {
        for (dx = -1; dx <= 1; ++dx)
        {
            i32 next_y = (i32)row + dy;
            i32 next_x = (i32)column + dx;
            if ((dx != 0 || dy != 0) && next_x >= 0 &&
                next_x < 9 && next_y >= 0 && next_y < 9)
            {
                mines_reveal((u32)next_y, (u32)next_x);
            }
        }
    }
}

static void snake_place_food(void)
{
    u32 tries = 0;
    int occupied;
    do
    {
        u32 index;
        occupied = 0;
        snake_food_x = 1 + (i32)(game_random() % 18u);
        snake_food_y = 1 + (i32)(game_random() % 10u);
        for (index = 0; index < snake_length; ++index)
        {
            if (snake_x[index] == snake_food_x &&
                snake_y[index] == snake_food_y)
            {
                occupied = 1;
                break;
            }
        }
    } while (occupied && ++tries < 100);
}

static void snake_reset(void)
{
    snake_length = 3;
    snake_x[0] = 5; snake_y[0] = 5;
    snake_x[1] = 4; snake_y[1] = 5;
    snake_x[2] = 3; snake_y[2] = 5;
    snake_direction = 'd';
    snake_game_over = 0;
    game_random_state = gui_get_ticks_ms() ^ 0x51A7E95Du;
    snake_place_food();
    snake_last_tick = gui_get_ticks_ms();
}

static void snake_update(void)
{
    i32 next_x, next_y;
    u32 index;
    int eating;
    if (snake_game_over ||
        (u32)(gui_get_ticks_ms() - snake_last_tick) < 140u)
    {
        return;
    }
    snake_last_tick = gui_get_ticks_ms();
    next_x = snake_x[0];
    next_y = snake_y[0];
    if (snake_direction == 'w') --next_y;
    else if (snake_direction == 's') ++next_y;
    else if (snake_direction == 'a') --next_x;
    else ++next_x;
    eating = next_x == snake_food_x && next_y == snake_food_y;
    if (next_x <= 0 || next_x >= 19 || next_y <= 0 || next_y >= 11)
    {
        snake_game_over = 1;
        return;
    }
    for (index = 0; index < snake_length - (eating ? 0u : 1u); ++index)
    {
        if (snake_x[index] == next_x && snake_y[index] == next_y)
        {
            snake_game_over = 1;
            return;
        }
    }
    if (eating && snake_length < 79) ++snake_length;
    for (index = snake_length - 1; index > 0; --index)
    {
        snake_x[index] = snake_x[index - 1];
        snake_y[index] = snake_y[index - 1];
    }
    snake_x[0] = next_x;
    snake_y[0] = next_y;
    if (eating) snake_place_food();
}

static void guess_reset(void)
{
    game_random_state = gui_get_ticks_ms() ^ 0xAD1A95u;
    guess_target = 1u + game_random() % 100u;
    guess_input[0] = '\0';
    guess_length = 0;
    copy_text(guess_message, "ESCOLHA UM NUMERO DE 1 A 100", sizeof(guess_message));
}

static void pong_reset_ball(i32 direction)
{
    pong_ball_x = 15;
    pong_ball_y = 7;
    pong_ball_dx = direction;
    pong_ball_dy = 1;
    pong_last_tick = gui_get_ticks_ms();
}

static void pong_reset(void)
{
    pong_player_score = 0;
    pong_cpu_score = 0;
    pong_game_over = 0;
    pong_player_y = 5;
    pong_cpu_y = 5;
    pong_reset_ball(1);
}

static void pong_update(void)
{
    if (pong_game_over ||
        (u32)(gui_get_ticks_ms() - pong_last_tick) < 70u) return;
    pong_last_tick = gui_get_ticks_ms();
    pong_ball_x += pong_ball_dx;
    pong_ball_y += pong_ball_dy;
    if (pong_ball_y <= 0 || pong_ball_y >= 13)
    {
        pong_ball_dy = -pong_ball_dy;
        pong_ball_y += pong_ball_dy;
    }
    if (pong_ball_dx < 0 && pong_ball_x == 2 &&
        pong_ball_y >= pong_player_y &&
        pong_ball_y < pong_player_y + 4)
    {
        pong_ball_dx = 1;
        pong_ball_dy = pong_ball_y < pong_player_y + 2 ? -1 : 1;
    }
    else if (pong_ball_dx > 0 && pong_ball_x == 27 &&
             pong_ball_y >= pong_cpu_y &&
             pong_ball_y < pong_cpu_y + 4)
    {
        pong_ball_dx = -1;
        pong_ball_dy = pong_ball_y < pong_cpu_y + 2 ? -1 : 1;
    }
    if (pong_ball_x < 0)
    {
        ++pong_cpu_score;
        pong_reset_ball(1);
    }
    else if (pong_ball_x > 29)
    {
        ++pong_player_score;
        pong_reset_ball(-1);
    }
    if (pong_player_score >= 5 || pong_cpu_score >= 5)
        pong_game_over = 1;
    if (pong_cpu_y + 1 < pong_ball_y && pong_cpu_y < 10) ++pong_cpu_y;
    else if (pong_cpu_y + 2 > pong_ball_y && pong_cpu_y > 0) --pong_cpu_y;
}

static void tetris_shape_rows(u32 piece, u32 rotation, u16 rows[4])
{
    u32 turn, row, column;
    for (row = 0; row < 4; ++row) rows[row] = tetris_shapes[piece][row];
    for (turn = 0; turn < rotation; ++turn)
    {
        u16 rotated[4] = {0, 0, 0, 0};
        for (row = 0; row < 4; ++row)
        {
            for (column = 0; column < 4; ++column)
            {
                if (rows[row] & (1u << column))
                    rotated[column] |= (u16)(1u << (3u - row));
            }
        }
        for (row = 0; row < 4; ++row) rows[row] = rotated[row];
    }
}

static int tetris_can_place(i32 piece_x, i32 piece_y, u32 rotation)
{
    u16 rows[4];
    u32 row, column;
    tetris_shape_rows(tetris_piece, rotation, rows);
    for (row = 0; row < 4; ++row)
    {
        for (column = 0; column < 4; ++column)
        {
            i32 board_x, board_y;
            if (!(rows[row] & (1u << column))) continue;
            board_x = piece_x + (i32)column;
            board_y = piece_y + (i32)row;
            if (board_x < 0 || board_x >= 10 || board_y >= 16)
                return 0;
            if (board_y >= 0 &&
                (tetris_board[board_y] & (1u << (u32)board_x)))
                return 0;
        }
    }
    return 1;
}

static void tetris_spawn(void)
{
    tetris_piece = game_random() % 7u;
    tetris_rotation = 0;
    tetris_piece_x = 3;
    tetris_piece_y = 0;
    if (!tetris_can_place(tetris_piece_x, tetris_piece_y, tetris_rotation))
        tetris_game_over = 1;
}

static void tetris_reset(void)
{
    u32 row;
    for (row = 0; row < 16; ++row) tetris_board[row] = 0;
    tetris_score = 0;
    tetris_game_over = 0;
    game_random_state = gui_get_ticks_ms() ^ 0x7E71595Du;
    tetris_spawn();
    tetris_last_tick = gui_get_ticks_ms();
}

static void tetris_lock_piece(void)
{
    u16 rows[4];
    u32 row, column;
    int board_row;
    tetris_shape_rows(tetris_piece, tetris_rotation, rows);
    for (row = 0; row < 4; ++row)
    {
        for (column = 0; column < 4; ++column)
        {
            if (rows[row] & (1u << column))
            {
                board_row = tetris_piece_y + (i32)row;
                if (board_row >= 0 && board_row < 16)
                    tetris_board[board_row] |=
                        (u16)(1u << (tetris_piece_x + (i32)column));
            }
        }
    }
    for (board_row = 15; board_row >= 0; --board_row)
    {
        if (tetris_board[board_row] == 0x3FFu)
        {
            i32 above;
            for (above = board_row; above > 0; --above)
                tetris_board[above] = tetris_board[above - 1];
            tetris_board[0] = 0;
            tetris_score += 100;
            ++board_row;
        }
    }
    tetris_spawn();
}

static void tetris_step(void)
{
    if (tetris_game_over ||
        (u32)(gui_get_ticks_ms() - tetris_last_tick) < 450u)
        return;
    tetris_last_tick = gui_get_ticks_ms();
    if (tetris_can_place(tetris_piece_x, tetris_piece_y + 1,
                         tetris_rotation))
        ++tetris_piece_y;
    else
        tetris_lock_piece();
}

static void defrag_reset(void)
{
    u32 index;
    for (index = 0; index < 64; ++index)
        defrag_blocks[index] = index < 48 && index % 5u != 2u;
}

static void defrag_compact(void)
{
    u32 index, used = 0;
    for (index = 0; index < 64; ++index)
        if (defrag_blocks[index]) ++used;
    for (index = 0; index < 64; ++index)
        defrag_blocks[index] = index < used;
}

static void open_screen(GuiScreen screen)
{
    u32 index;
    const char *user_app_name = 0;
    if (screen == SCREEN_CALCULATOR)
        user_app_name = "calculator.elf";
    else if (screen == SCREEN_GUESS_GAME)
        user_app_name = "guess.elf";
    if (user_app_name != 0)
    {
        for (index = 0; index < app_window_count; ++index)
        {
            if (app_windows[index].screen == SCREEN_EXTERNAL_APP &&
                dos_text_equal(app_windows[index].external_name,
                               user_app_name))
            {
                app_windows[index].minimized = 0;
                focus_window(index);
                return;
            }
        }
        if (user_apps_spawn(user_app_name))
            return;
    }
    for (index = 0; index < app_window_count; ++index)
    {
        if (app_windows[index].screen == screen)
        {
            app_windows[index].minimized = 0;
            focus_window(index);
            return;
        }
    }
    if (screen == SCREEN_EXPLORER) refresh_explorer();
    if (screen == SCREEN_PROGRAM_MANAGER)
    {
        app_manager_install_mode = 0;
        refresh_app_manager();
    }
    if (screen == SCREEN_EDITOR) editor_new_file();
    if (screen == SCREEN_CALCULATOR)
    {
        calculator_length = 0;
        calculator_expression[0] = '\0';
        calculator_result[0] = '\0';
        calculator_result_until = 0;
    }
    if (screen == SCREEN_MINESWEEPER) mines_reset();
    if (screen == SCREEN_SNAKE_GAME) snake_reset();
    if (screen == SCREEN_GUESS_GAME) guess_reset();
    if (screen == SCREEN_PONG) pong_reset();
    if (screen == SCREEN_TETRIS) tetris_reset();
    if (screen == SCREEN_DEFRAGMENTER) defrag_reset();
    if (screen == SCREEN_DOS_PROMPT) dos_reset();
    open_window(screen);
}

static void explorer_begin_input(int mode)
{
    explorer_input_mode = mode;
    explorer_input_length = 0;
    explorer_input[0] = '\0';
}

static void explorer_commit_input(void)
{
    int ok = 0;
    if (explorer_input_length == 0)
    {
        explorer_input_mode = 0;
        return;
    }
    if (explorer_input_mode == 1)
    {
        ok = miniso_storage_create(gui_current_directory,
                                   explorer_input, 1);
    }
    else if (explorer_input_mode == 2)
    {
        ok = miniso_storage_create(gui_current_directory,
                                   explorer_input, 0);
        if (ok)
        {
            editor_open_file(gui_current_directory, explorer_input);
            open_window(SCREEN_EDITOR);
        }
    }
    else if (explorer_input_mode == 3 && explorer_selection >= 0 &&
             (u32)explorer_selection < explorer_entry_count)
    {
        ok = miniso_storage_rename(gui_current_directory,
                                   explorer_entries[explorer_selection].name,
                                   explorer_input);
    }
    if (ok)
    {
        set_notice("OPERACAO CONCLUIDA");
        refresh_explorer();
    }
    else
    {
        set_notice("OPERACAO FALHOU; VERIFIQUE O NOME OU O DISCO");
        gui_sound_error();
    }
    explorer_input_mode = 0;
}

static void editor_insert(char character)
{
    u32 index;
    if (editor_length >= MAX_EDITOR_BYTES - 1)
    {
        set_notice("EDITOR CHEIO: LIMITE DE 4 KIB");
        return;
    }
    for (index = editor_length; index > editor_cursor; --index)
    {
        editor_buffer[index] = editor_buffer[index - 1];
    }
    editor_buffer[editor_cursor++] = character;
    ++editor_length;
    editor_buffer[editor_length] = '\0';
    editor_dirty = 1;
}

static void editor_backspace(void)
{
    u32 index;
    if (editor_cursor == 0) return;
    for (index = editor_cursor - 1; index + 1 < editor_length; ++index)
    {
        editor_buffer[index] = editor_buffer[index + 1];
    }
    --editor_cursor;
    --editor_length;
    editor_buffer[editor_length] = '\0';
    editor_dirty = 1;
}

static void handle_editor_key(const GuiKeyEvent *key)
{
    if (key->ctrl && (key->ch == 's' || key->ch == 'S'))
    {
        editor_save_file();
        return;
    }
    if (key->ctrl && (key->ch == 'n' || key->ch == 'N'))
    {
        editor_new_file();
        return;
    }
    if (key->code == GUI_KEY_LEFT)
    {
        if (editor_cursor > 0) --editor_cursor;
    }
    else if (key->code == GUI_KEY_RIGHT)
    {
        if (editor_cursor < editor_length) ++editor_cursor;
    }
    else if (key->code == GUI_KEY_HOME)
    {
        while (editor_cursor > 0 &&
               editor_buffer[editor_cursor - 1] != '\n')
            --editor_cursor;
    }
    else if (key->code == GUI_KEY_END)
    {
        while (editor_cursor < editor_length &&
               editor_buffer[editor_cursor] != '\n')
            ++editor_cursor;
    }
    else if (key->ch == '\b')
    {
        editor_backspace();
    }
    else if (key->ch == '\n')
    {
        editor_insert('\n');
    }
    else if (key->ch >= 32 && key->ch <= 126)
    {
        editor_insert(key->ch);
    }
}

static void handle_calculator_key(const GuiKeyEvent *key)
{
    if (key->ch == '\b')
    {
        if (calculator_length != 0)
        {
            calculator_expression[--calculator_length] = '\0';
        }
        return;
    }
    if (key->ch == '\n' || key->ch == '=')
    {
        calculator_evaluate_input();
        return;
    }
    if (key->ch == 'c' || key->ch == 'C')
    {
        calculator_length = 0;
        calculator_expression[0] = '\0';
        calculator_result[0] = '\0';
        return;
    }
    if ((key->ch >= '0' && key->ch <= '9') ||
        key->ch == '+' || key->ch == '-' || key->ch == '*' ||
        key->ch == '/' || key->ch == '(' || key->ch == ')')
    {
        calculator_append(key->ch);
    }
}

static void handle_explorer_key(const GuiKeyEvent *key)
{
    if (explorer_input_mode != 0)
    {
        if (key->code == 27)
        {
            explorer_input_mode = 0;
        }
        else if (key->ch == '\n')
        {
            explorer_commit_input();
        }
        else if (key->ch == '\b' && explorer_input_length != 0)
        {
            explorer_input[--explorer_input_length] = '\0';
        }
        else if (key->ch >= 32 && key->ch <= 126 &&
                 explorer_input_length + 1 < sizeof(explorer_input))
        {
            explorer_input[explorer_input_length++] = key->ch;
            explorer_input[explorer_input_length] = '\0';
        }
        return;
    }
    if (key->code == GUI_KEY_F5)
    {
        refresh_explorer();
    }
    else if (key->code == GUI_KEY_UP && explorer_selection > 0)
    {
        --explorer_selection;
    }
    else if (key->code == GUI_KEY_DOWN &&
             (u32)(explorer_selection + 1) < explorer_entry_count)
    {
        ++explorer_selection;
    }
    else if (key->code == GUI_KEY_F2 && explorer_selection >= 0)
    {
        explorer_begin_input(3);
    }
    else if (key->code == GUI_KEY_DELETE && explorer_selection >= 0 &&
             (u32)explorer_selection < explorer_entry_count)
    {
        if (miniso_storage_delete(gui_current_directory,
                                  explorer_entries[explorer_selection].name, 1))
        {
            set_notice("ITEM EXCLUIDO");
            refresh_explorer();
        }
        else
        {
            set_notice("NAO FOI POSSIVEL EXCLUIR");
        }
    }
    else if (key->ch == '\n' && explorer_selection >= 0 &&
             (u32)explorer_selection < explorer_entry_count)
    {
        MinisoFsEntry *entry = &explorer_entries[explorer_selection];
        if (entry->directory)
        {
            gui_current_directory = entry->id;
            refresh_explorer();
        }
        else if (editor_open_file(gui_current_directory, entry->name))
        {
            open_window(SCREEN_EDITOR);
        }
    }
    else if (key->ch == '\b' && gui_current_directory != 0)
    {
        MinisoFsEntry parent;
        if (miniso_storage_find(gui_current_directory, "..", &parent))
        {
            gui_current_directory = parent.id;
            refresh_explorer();
        }
    }
}

static void handle_dos_key(const GuiKeyEvent *key)
{
    if (key->ch == '\n')
    {
        dos_execute_command();
    }
    else if (key->ch == '\b' && dos_input_length != 0)
    {
        dos_input[--dos_input_length] = '\0';
    }
    else if (key->ch >= 32 && key->ch <= 126 &&
             dos_input_length + 1 < sizeof(dos_input))
    {
        dos_input[dos_input_length++] = key->ch;
        dos_input[dos_input_length] = '\0';
    }
}

static void handle_app_key(const GuiKeyEvent *key)
{
    GuiScreen screen;
    if (active_window < 0 || (u32)active_window >= app_window_count) return;
    screen = app_windows[active_window].screen;
    if (screen == SCREEN_EXTERNAL_APP)
        user_apps_post_key(app_windows[active_window].external_pid, key);
    else if (screen == SCREEN_DOS_PROMPT) handle_dos_key(key);
    else if (screen == SCREEN_EDITOR) handle_editor_key(key);
    else if (screen == SCREEN_CALCULATOR) handle_calculator_key(key);
    else if (screen == SCREEN_EXPLORER) handle_explorer_key(key);
    else if (screen == SCREEN_SNAKE_GAME)
    {
        char next = snake_direction;
        if (key->code == GUI_KEY_UP || key->ch == 'w' || key->ch == 'W')
            next = 'w';
        else if (key->code == GUI_KEY_DOWN || key->ch == 's' || key->ch == 'S')
            next = 's';
        else if (key->code == GUI_KEY_LEFT || key->ch == 'a' || key->ch == 'A')
            next = 'a';
        else if (key->code == GUI_KEY_RIGHT || key->ch == 'd' || key->ch == 'D')
            next = 'd';
        else if (key->ch == 'r' || key->ch == 'R')
        {
            snake_reset();
            return;
        }
        if (!((snake_direction == 'w' && next == 's') ||
              (snake_direction == 's' && next == 'w') ||
              (snake_direction == 'a' && next == 'd') ||
              (snake_direction == 'd' && next == 'a')))
            snake_direction = next;
    }
    else if (screen == SCREEN_MINESWEEPER &&
             (key->ch == 'r' || key->ch == 'R'))
    {
        mines_reset();
    }
    else if (screen == SCREEN_TETRIS)
    {
        if (key->ch == 'r' || key->ch == 'R')
        {
            tetris_reset();
        }
        else if (!tetris_game_over)
        {
            if (key->code == GUI_KEY_LEFT &&
                tetris_can_place(tetris_piece_x - 1, tetris_piece_y,
                                 tetris_rotation))
                --tetris_piece_x;
            else if (key->code == GUI_KEY_RIGHT &&
                     tetris_can_place(tetris_piece_x + 1, tetris_piece_y,
                                      tetris_rotation))
                ++tetris_piece_x;
            else if (key->code == GUI_KEY_UP)
            {
                u32 rotation = (tetris_rotation + 1u) % 4u;
                if (tetris_can_place(tetris_piece_x, tetris_piece_y, rotation))
                    tetris_rotation = rotation;
            }
            else if (key->code == GUI_KEY_DOWN)
            {
                if (tetris_can_place(tetris_piece_x, tetris_piece_y + 1,
                                     tetris_rotation))
                    ++tetris_piece_y;
                else
                    tetris_lock_piece();
                tetris_last_tick = gui_get_ticks_ms();
            }
        }
    }
    else if (screen == SCREEN_DEFRAGMENTER && key->ch == '\n')
    {
        defrag_compact();
    }
    else if (screen == SCREEN_GUESS_GAME)
    {
        if (key->ch == 'r' || key->ch == 'R')
        {
            guess_reset();
        }
        else if (key->ch >= '0' && key->ch <= '9' && guess_length < 3)
        {
            guess_input[guess_length++] = key->ch;
            guess_input[guess_length] = '\0';
        }
        else if (key->code == GUI_KEY_DELETE || key->ch == '\b')
        {
            if (guess_length != 0)
                guess_input[--guess_length] = '\0';
        }
        else if (key->ch == '\n' && guess_length != 0)
        {
            u32 guess = 0, index;
            for (index = 0; index < guess_length; ++index)
                guess = guess * 10u + (u32)(guess_input[index] - '0');
            if (guess == 0 || guess > 100)
                copy_text(guess_message, "VALOR INVALIDO (1 A 100)",
                          sizeof(guess_message));
            else if (guess < guess_target)
                copy_text(guess_message, "MAIOR!", sizeof(guess_message));
            else if (guess > guess_target)
                copy_text(guess_message, "MENOR!", sizeof(guess_message));
            else
                copy_text(guess_message, "ACERTOU! R JOGA DE NOVO",
                          sizeof(guess_message));
            guess_length = 0;
            guess_input[0] = '\0';
        }
    }
    else if (screen == SCREEN_PONG)
    {
        if ((key->ch == 'w' || key->ch == 'W' ||
             key->code == GUI_KEY_UP) && pong_player_y > 0)
            --pong_player_y;
        else if ((key->ch == 's' || key->ch == 'S' ||
                  key->code == GUI_KEY_DOWN) && pong_player_y < 10)
            ++pong_player_y;
        else if (key->ch == 'r' || key->ch == 'R')
            pong_reset();
    }
}

static void draw_computer_icon(i32 index, i32 center_x, i32 top_y,
                               const char *label, int selected)
{
    const i32 x = center_x - 20;
    if (selected)
        gui_draw_dotted_rect(center_x - 46, top_y - 2, 92, 48, COLOR_NAVY);
    if (index == 0)
    {
        gui_fill_rect(x + 2, top_y + 4, 36, 24, COLOR_DARK);
        gui_fill_rect(x + 5, top_y + 7, 30, 17, COLOR_LIGHT);
        gui_fill_rect(x + 8, top_y + 10, 24, 10, COLOR_BUTTON);
        gui_fill_rect(x + 14, top_y + 29, 12, 3, COLOR_DARK);
    }
    else if (index >= 1 && index <= 2)
    {
        gui_fill_rect(x + 1, top_y + 8, 38, 21, COLOR_DARK);
        gui_fill_rect(x + 4, top_y + 10, 32, 13, COLOR_BUTTON);
        gui_fill_rect(x + 7, top_y + 24, 5, 2, COLOR_GREEN);
        gui_fill_rect(x + 30, top_y + 24, 5, 2, COLOR_RED);
    }
    else if (index == 3)
    {
        draw_icon_computer(x, top_y);
    }
    else if (index == 4)
    {
        gui_fill_rect(x + 3, top_y + 9, 34, 20, COLOR_DARK);
        gui_fill_rect(x + 6, top_y + 12, 28, 12, COLOR_WHITE);
        gui_fill_rect(x + 9, top_y + 24, 22, 3, COLOR_LIGHT);
        gui_fill_rect(x + 14, top_y + 27, 12, 3, COLOR_DARK);
    }
    else if (index == 5)
    {
        gui_fill_rect(x + 4, top_y + 8, 28, 21, COLOR_BUTTON);
        gui_draw_bevel(x + 4, top_y + 8, 28, 21, 0);
        gui_fill_rect(x + 10, top_y + 13, 16, 3, COLOR_DARK);
        gui_fill_rect(x + 10, top_y + 19, 16, 3, COLOR_DARK);
        gui_fill_rect(x + 16, top_y + 25, 4, 2, COLOR_DARK);
    }
    else if (index == 6)
    {
        draw_icon_folder(x, top_y);
    }
    else
    {
        draw_icon_dos(x, top_y);
    }
    gui_draw_centered_text(label, center_x, top_y + 38, 1,
                           selected ? COLOR_NAVY : COLOR_BLACK);
}

static void draw_computer_view(i32 x, i32 y, i32 width, i32 height)
{
    static const char *const labels[8] = {
        "DISQUETE (A:)", "MINISOFS (C:)", "REMOVIVEL (D:)", "SISTEMA",
        "PAINEL DE CONTROLE", "IMPRESSORAS", "DOCUMENTOS", "PROMPT MS-DOS"
    };
    const i32 toolbar_y = y + 20;
    const i32 address_y = y + 44;
    const i32 grid_y = y + 70;
    const i32 slot_width = (width - 16) / 4;
    i32 index;
    gui_fill_rect(x + 2, y + 2, width - 4, 17, COLOR_BUTTON);
    gui_draw_text("ARQUIVO   EDITAR   EXIBIR   IR   FAVORITOS   AJUDA",
                  x + 7, y + 7, 1, COLOR_BLACK);
    gui_fill_rect(x + 2, toolbar_y, width - 4, 22, COLOR_BUTTON);
    for (index = 0; index < 6; ++index)
    {
        i32 button_x = x + 5 + index * 29;
        gui_fill_rect(button_x, toolbar_y + 2, 25, 18, COLOR_BUTTON);
        gui_draw_bevel(button_x, toolbar_y + 2, 25, 18, 0);
        gui_draw_centered_text(index == 0 ? "<" : index == 1 ? ">" :
                               index == 2 ? "^" : index == 3 ? "X" :
                               index == 4 ? "C" : "?",
                               button_x + 12, toolbar_y + 7, 1, COLOR_NAVY);
    }
    gui_fill_rect(x + 2, address_y, width - 4, 20, COLOR_BUTTON);
    gui_draw_text("ENDERECO:", x + 7, address_y + 7, 1, COLOR_BLACK);
    gui_fill_rect(x + 62, address_y + 2, width - 72, 16, COLOR_WHITE);
    gui_draw_bevel(x + 62, address_y + 2, width - 72, 16, 1);
    gui_draw_text("Meu Computador", x + 68, address_y + 7,
                  1, COLOR_BLACK);

    for (index = 0; index < 8; ++index)
    {
        const i32 column = index % 4;
        const i32 row = index / 4;
        const i32 center_x = x + 8 + column * slot_width + slot_width / 2;
        const i32 icon_y = grid_y + row * 78;
        draw_computer_icon(index, center_x, icon_y, labels[index],
                           explorer_computer_selection == index);
    }
    gui_fill_rect(x + 2, y + height - 18, width - 4, 16, COLOR_BUTTON);
    gui_draw_thin_bevel(x + 2, y + height - 18, width - 4, 16, 1);
    gui_draw_text("8 objeto(s)", x + 8, y + height - 13, 1, COLOR_BLACK);
    gui_draw_text("MINISOFS", x + width - 72, y + height - 13,
                  1, COLOR_NAVY);
}

static void draw_window_content(const GuiAppWindow *window)
{
    const i32 x = window->x + 8;
    const i32 y = window->y + 48;
    const i32 width = window->width - 16;
    const i32 height = window->height - 56;
    gui_fill_rect(x, y, width, height, COLOR_WHITE);
    gui_draw_bevel(x, y, width, height, 1);

    switch (window->screen)
    {
    case SCREEN_DOS_PROMPT:
        {
            u32 index;
            char prompt[DOS_LINE_LENGTH];
            gui_fill_rect(x + 2, y + 2, width - 4, height - 4, COLOR_BLACK);
            for (index = 0; index < dos_output_count; ++index)
                gui_draw_text(dos_output[index], x + 10,
                              y + 10 + (i32)index * 18, 1, COLOR_TERMINAL);
            gui_draw_text("C:\\>", x + 10, y + height - 22,
                          1, COLOR_TERMINAL);
            copy_text(prompt, "C:\\>", sizeof(prompt));
            dos_append_text(prompt, sizeof(prompt), dos_input);
            gui_draw_text(prompt, x + 34, y + height - 22,
                          1, COLOR_TERMINAL);
            if ((gui_get_ticks_ms() / 500u) % 2u == 0)
                gui_fill_rect(x + 34 + (i32)dos_input_length * 6,
                              y + height - 21, 5, 1, COLOR_TERMINAL);
        }
        break;
    case SCREEN_EXPLORER:
        if (explorer_computer_view)
        {
            draw_computer_view(x, y, width, height);
            break;
        }
        {
            u32 row;
            char size_text[12];
            gui_fill_rect(x + 2, y + 2, width - 4, 23, COLOR_BUTTON);
            gui_draw_text("SUBIR", x + 8, y + 10, 1, COLOR_BLACK);
            gui_draw_text("NOVA PASTA", x + 72, y + 10, 1, COLOR_BLACK);
            gui_draw_text("NOVO ARQUIVO", x + 166, y + 10, 1, COLOR_BLACK);
            gui_draw_text("RENOMEAR", x + 286, y + 10, 1, COLOR_BLACK);
            for (row = 0; row < explorer_entry_count &&
                          row < (u32)((height - 66) / 18); ++row)
            {
                const i32 row_y = y + 31 + (i32)row * 18;
                GuiColor row_color = row == (u32)explorer_selection ?
                                         COLOR_NAVY : COLOR_WHITE;
                GuiColor text_color = row == (u32)explorer_selection ?
                                          COLOR_WHITE : COLOR_BLACK;
                gui_fill_rect(x + 4, row_y, width - 8, 17, row_color);
                gui_draw_text(explorer_entries[row].directory ? "[DIR]" : "FILE",
                              x + 10, row_y + 5, 1,
                              row == (u32)explorer_selection ?
                                  COLOR_WHITE : COLOR_NAVY);
                gui_draw_text(explorer_entries[row].name, x + 52,
                              row_y + 5, 1, text_color);
                unsigned_to_text(explorer_entries[row].size, size_text,
                                 sizeof(size_text));
                gui_draw_text(size_text, x + width - 55, row_y + 5, 1,
                              row_color.r == COLOR_NAVY.r ? COLOR_WHITE :
                                                            COLOR_DARK);
            }
            if (explorer_entry_count == 0)
            {
                gui_draw_text("ESTA PASTA ESTA VAZIA", x + 14, y + 43,
                              1, COLOR_DARK);
            }
            if (explorer_input_mode != 0)
            {
                gui_fill_rect(x + 20, y + height / 2 - 30,
                              width - 40, 74, COLOR_BUTTON);
                gui_draw_bevel(x + 20, y + height / 2 - 30,
                               width - 40, 74, 0);
                gui_draw_text(explorer_input_mode == 1 ?
                                  "NOME DA NOVA PASTA:" :
                                  explorer_input_mode == 2 ?
                                      "NOME DO NOVO ARQUIVO:" :
                                      "NOVO NOME:",
                              x + 30, y + height / 2 - 16, 1, COLOR_BLACK);
                gui_fill_rect(x + 28, y + height / 2 + 1,
                              width - 56, 20, COLOR_WHITE);
                gui_draw_bevel(x + 28, y + height / 2 + 1,
                               width - 56, 20, 1);
                gui_draw_text(explorer_input, x + 34,
                              y + height / 2 + 8, 1, COLOR_BLACK);
                gui_draw_text("ENTER CONFIRMA  ESC CANCELA",
                              x + 30, y + height / 2 + 29, 1, COLOR_DARK);
            }
            gui_draw_text(miniso_storage_ready() ? "MINISOFS - DISCO PRONTO" :
                                                   "DISCO NAO DISPONIVEL",
                          x + 10, y + height - 16, 1, COLOR_DARK);
        }
        break;
    case SCREEN_CALCULATOR:
        {
            static const char *const keys[4][4] = {
                {"7", "8", "9", "/"},
                {"4", "5", "6", "*"},
                {"1", "2", "3", "-"},
                {"0", "C", "=", "+"}
            };
            i32 row, column;
            gui_fill_rect(x + 12, y + 12, width - 24, 34, COLOR_WHITE);
            gui_draw_bevel(x + 12, y + 12, width - 24, 34, 1);
            gui_draw_text(calculator_expression, x + 20, y + 20,
                          1, COLOR_BLACK);
            if (calculator_result[0] != '\0' &&
                (i32)(calculator_result_until - gui_get_ticks_ms()) > 0)
            {
                gui_draw_text(calculator_result, x + width - 75,
                              y + 20, 1, COLOR_NAVY);
            }
            for (row = 0; row < 4; ++row)
            {
                for (column = 0; column < 4; ++column)
                {
                    i32 key_x = x + 12 + column * ((width - 24) / 4);
                    i32 key_y = y + 57 + row * 36;
                    gui_fill_rect(key_x + 2, key_y, (width - 24) / 4 - 4,
                                  30, COLOR_BUTTON);
                    gui_draw_bevel(key_x + 2, key_y,
                                   (width - 24) / 4 - 4, 30, 0);
                    gui_draw_centered_text(keys[row][column],
                                           key_x + (width - 24) / 8,
                                           key_y + 11, 1, COLOR_BLACK);
                }
            }
            gui_draw_text("TECLADO: NUMEROS, + - * / ( ) ENTER",
                          x + 12, y + height - 18, 1, COLOR_DARK);
        }
        break;
    case SCREEN_EDITOR:
        {
            u32 row = 0;
            u32 column = 0;
            u32 cursor_column = 0;
            u32 cursor_row = 0;
            u32 index;
            gui_fill_rect(x + 2, y + 2, width - 4, 20, COLOR_BUTTON);
            gui_draw_text("CTRL+S SALVA   CTRL+N NOVO   F1 AJUDA",
                          x + 8, y + 8, 1, COLOR_BLACK);
            gui_fill_rect(x + 3, y + 24, width - 6, height - 46,
                          COLOR_WHITE);
            gui_draw_bevel(x + 3, y + 24, width - 6, height - 46, 1);
            for (index = 0; index < editor_length; ++index)
            {
                if (index == editor_cursor)
                {
                    cursor_column = column;
                    cursor_row = row;
                }
                if (editor_buffer[index] == '\n')
                {
                    ++row;
                    column = 0;
                }
                else if (column >= (u32)((width - 24) / 6))
                {
                    ++row;
                    column = 0;
                }
                if (row < (u32)((height - 60) / 9))
                {
                    char glyph[2];
                    glyph[0] = editor_buffer[index] == '\t' ? ' ' :
                               editor_buffer[index];
                    glyph[1] = '\0';
                    gui_draw_text(glyph, x + 10 + (i32)column * 6,
                                  y + 31 + (i32)row * 9, 1, COLOR_BLACK);
                }
                if (editor_buffer[index] != '\n')
                {
                    ++column;
                }
            }
            if (editor_cursor == editor_length)
            {
                cursor_column = column;
                cursor_row = row;
            }
            if (editor_cursor <= editor_length &&
                cursor_row < (u32)((height - 60) / 9))
            {
                gui_fill_rect(x + 10 + (i32)cursor_column * 6,
                              y + 31 + (i32)cursor_row * 9,
                              5, 1, COLOR_NAVY);
            }
            gui_fill_rect(x + 3, y + height - 18, width - 6, 14,
                          COLOR_BUTTON);
            gui_draw_text(editor_has_file ? editor_filename : "NOVO ARQUIVO",
                          x + 9, y + height - 14, 1, COLOR_BLACK);
            if (editor_dirty)
                gui_draw_text("ALTERADO", x + width - 68,
                              y + height - 14, 1, COLOR_NAVY);
        }
        break;
    case SCREEN_MEMORY:
        {
            u32 total_pages = physical_memory_managed_pages();
            u32 free_pages = physical_memory_free_pages();
            char installed_text[12], managed_text[12];
            char free_text[12], used_text[12];
            unsigned_to_text(physical_memory_total_kib(), installed_text,
                             sizeof(installed_text));
            unsigned_to_text(total_pages * 4u, managed_text,
                             sizeof(managed_text));
            unsigned_to_text(free_pages * 4u, free_text, sizeof(free_text));
            unsigned_to_text((total_pages - free_pages) * 4u,
                             used_text, sizeof(used_text));
            gui_draw_text("MEMORIA FISICA DO SISTEMA", x + 14, y + 14,
                          1, COLOR_BLACK);
            gui_draw_text("RAM DETECTADA: ", x + 14, y + 42,
                          1, COLOR_BLACK);
            gui_draw_text(installed_text, x + 104, y + 42, 1, COLOR_NAVY);
            gui_draw_text("KiB", x + 146, y + 42, 1, COLOR_BLACK);
            gui_draw_text("GERENCIAVEL: ", x + 14, y + 66, 1, COLOR_BLACK);
            gui_draw_text(managed_text, x + 96, y + 66, 1, COLOR_NAVY);
            gui_draw_text("KiB", x + 138, y + 66, 1, COLOR_BLACK);
            gui_draw_text("LIVRE: ", x + 14, y + 90, 1, COLOR_BLACK);
            gui_draw_text(free_text, x + 58, y + 90, 1, COLOR_NAVY);
            gui_draw_text("KiB", x + 96, y + 90, 1, COLOR_BLACK);
            gui_draw_text("EM USO: ", x + 14, y + 114, 1, COLOR_BLACK);
            gui_draw_text(used_text, x + 68, y + 114, 1, COLOR_NAVY);
            gui_draw_text("KiB", x + 106, y + 114, 1, COLOR_BLACK);
            gui_fill_rect(x + 14, y + 145, width - 28, 22, COLOR_BUTTON);
            gui_draw_bevel(x + 14, y + 145, width - 28, 22, 1);
            if (total_pages != 0)
            {
                gui_fill_rect(x + 16, y + 147,
                              (width - 32) * (i32)(total_pages - free_pages) /
                                  (i32)total_pages,
                              18, COLOR_BLUE);
            }
            gui_draw_text("MEMORIA GERENCIAVEL EM USO",
                          x + 14, y + 178, 1, COLOR_DARK);
        }
        break;
    case SCREEN_TASK_MANAGER:
        {
            u32 index;
            gui_draw_text("APLICATIVO", x + 12, y + 14, 1, COLOR_NAVY);
            gui_draw_text("RAM", x + 275, y + 14, 1, COLOR_NAVY);
            gui_draw_text("ESTADO", x + width - 66, y + 14, 1, COLOR_NAVY);
            for (index = 0; index < app_window_count &&
                            index < (u32)((height - 50) / 20); ++index)
            {
                i32 row_y = y + 38 + (i32)index * 20;
                char title[40];
                char ram_text[12];
                const GuiAppWindow *app = &app_windows[index];
                copy_text(title, window_title(app), sizeof(title));
                gui_draw_text(title, x + 12, row_y, 1, COLOR_BLACK);
                if (app->screen == SCREEN_EXTERNAL_APP)
                {
                    u32 ram_kib =
                        (user_apps_memory_bytes(app->external_pid) + 1023u) /
                        1024u;
                    unsigned_to_text(ram_kib, ram_text, sizeof(ram_text));
                    gui_draw_text(ram_text, x + 275, row_y,
                                  1, COLOR_NAVY);
                    gui_draw_text("KiB", x + 305, row_y,
                                  1, COLOR_DARK);
                }
                else
                {
                    gui_draw_text("--", x + 275, row_y, 1, COLOR_DARK);
                }
                gui_draw_text(app_windows[index].minimized ?
                                  "MINIMIZADO" : "ATIVO",
                              x + width - 66, row_y, 1, COLOR_DARK);
            }
            {
                char count_text[12], free_text[12];
                unsigned_to_text(app_window_count, count_text,
                                 sizeof(count_text));
                unsigned_to_text(physical_memory_free_pages() * 4u,
                                 free_text, sizeof(free_text));
                gui_draw_text("JANELAS:", x + 12, y + height - 14,
                              1, COLOR_BLACK);
                gui_draw_text(count_text, x + 68, y + height - 14,
                              1, COLOR_NAVY);
                gui_draw_text("RAM LIVRE:", x + 150, y + height - 14,
                              1, COLOR_BLACK);
                gui_draw_text(free_text, x + 216, y + height - 14,
                              1, COLOR_NAVY);
                gui_draw_text("KiB", x + 258, y + height - 14,
                              1, COLOR_BLACK);
            }
        }
        break;
    case SCREEN_PROGRAM_MANAGER:
        {
            u32 row, visible_rows = (u32)((height - 72) / 18);
            gui_fill_rect(x + 2, y + 2, width - 4, 23, COLOR_BUTTON);
            gui_draw_bevel(x + 2, y + 2, 112, 20, app_manager_install_mode);
            gui_draw_text("INSTALADOS", x + 10, y + 8, 1, COLOR_BLACK);
            gui_draw_bevel(x + 118, y + 2, 102, 20, !app_manager_install_mode);
            gui_draw_text("INSTALAR", x + 128, y + 8, 1, COLOR_BLACK);
            gui_draw_bevel(x + 226, y + 2, 94, 20, 0);
            gui_draw_centered_text(app_manager_install_mode ?
                                       "INSTALAR" : "EXECUTAR",
                                   x + 273, y + 8, 1, COLOR_BLACK);
            gui_draw_text(app_manager_install_mode ?
                              "PACOTES EM /INSTALL - SELECIONE E INSTALE" :
                              "APLICATIVOS EM /PROGRAMS - SELECIONE E EXECUTE",
                          x + 10, y + 34, 1, COLOR_DARK);
            for (row = 0; row < app_manager_entry_count &&
                           row < visible_rows; ++row)
            {
                i32 row_y = y + 50 + (i32)row * 18;
                GuiColor background =
                    row == (u32)app_manager_selection ? COLOR_NAVY : COLOR_WHITE;
                gui_fill_rect(x + 5, row_y, width - 10, 17, background);
                gui_draw_text("[ELF]", x + 12, row_y + 5, 1,
                              row == (u32)app_manager_selection ?
                                  COLOR_WHITE : COLOR_NAVY);
                gui_draw_text(app_manager_entries[row].name, x + 48,
                              row_y + 5, 1,
                              row == (u32)app_manager_selection ?
                                  COLOR_WHITE : COLOR_BLACK);
            }
            if (app_manager_entry_count == 0)
            {
                gui_draw_text(app_manager_install_mode ?
                                  "NENHUM PACOTE DISPONIVEL" :
                                  "NENHUM PROGRAMA INSTALADO",
                              x + 14, y + 62, 1, COLOR_DARK);
            }
            gui_draw_text(app_manager_install_mode ?
                              "SELECIONE UM PACOTE E CLIQUE EM INSTALAR" :
                              "SELECIONE UM APP E CLIQUE EXECUTAR; DUPLO CLIQUE TAMBEM",
                          x + 10, y + height - 15, 1, COLOR_DARK);
        }
        break;
    case SCREEN_EXTERNAL_APP:
        {
            u32 index, row = 0, column = 0;
            u32 max_columns = (u32)((width - 20) / 6);
            u32 max_rows = (u32)((height - 24) / 9);
            gui_draw_text("APP ELF32 EM RING 3 - MINISO.H",
                          x + 10, y + 8, 1, COLOR_NAVY);
            for (index = 0; index < window->external_output_length; ++index)
            {
                char glyph[2];
                if (window->external_output[index] == '\n' ||
                    column >= max_columns)
                {
                    ++row;
                    column = 0;
                    if (window->external_output[index] == '\n') continue;
                }
                if (row >= max_rows) break;
                glyph[0] = window->external_output[index];
                glyph[1] = '\0';
                gui_draw_text(glyph, x + 10 + (i32)column * 6,
                              y + 25 + (i32)row * 9, 1, COLOR_BLACK);
                ++column;
            }
        }
        break;
    case SCREEN_SNAKE_GAME:
        {
            const i32 cell = 16;
            const i32 board_x = x + (width - 20 * cell) / 2;
            const i32 board_y = y + 29;
            i32 column, row;
            snake_update();
            gui_draw_centered_text("WASD / FLECHAS - ESC PARA CERRAR",
                                   x + width / 2, y + 8, 1, COLOR_DARK);
            gui_fill_rect(board_x, board_y, 20 * cell, 12 * cell,
                          (GuiColor){0, 0, 0, 255});
            gui_draw_rect(board_x, board_y, 20 * cell, 12 * cell, COLOR_DARK);
            for (row = 0; row < 12; ++row)
            {
                for (column = 0; column < 20; ++column)
                {
                    if (row == 0 || row == 11 || column == 0 || column == 19)
                    {
                        gui_fill_rect(board_x + column * cell + 1,
                                      board_y + row * cell + 1,
                                      cell - 2, cell - 2, COLOR_DARK);
                    }
                }
            }
            gui_fill_rect(board_x + snake_food_x * cell + 3,
                          board_y + snake_food_y * cell + 3,
                          cell - 6, cell - 6, COLOR_RED);
            for (row = 0; row < (i32)snake_length; ++row)
            {
                gui_fill_rect(board_x + snake_x[row] * cell + 2,
                              board_y + snake_y[row] * cell + 2,
                              cell - 4, cell - 4,
                              row == 0 ? COLOR_YELLOW : COLOR_GREEN);
            }
            if (snake_game_over)
            {
                gui_fill_rect(board_x + 60, board_y + 75, 200, 36,
                              COLOR_BUTTON);
                gui_draw_bevel(board_x + 60, board_y + 75, 200, 36, 0);
                gui_draw_centered_text("FIM DE JOGO - R REINICIA",
                                       board_x + 160, board_y + 89,
                                       1, COLOR_BLACK);
            }
        }
        break;
    case SCREEN_MINESWEEPER:
        {
            const i32 cell = 22;
            const i32 board_x = x + (width - 9 * cell) / 2;
            const i32 board_y = y + 30;
            u32 row, column;
            char count_text[12];
            unsigned_to_text(mines_revealed_count, count_text,
                             sizeof(count_text));
            gui_draw_text(mines_game_over ?
                              (mines_won ? "VOCE VENCEU! R NOVO JOGO" :
                                           "EXPLODIU! R NOVO JOGO") :
                              "CAMPO MINADO - CLIQUE DIREITO MARCA",
                          x + 12, y + 8, 1,
                          mines_game_over && mines_won ? COLOR_GREEN :
                                                        COLOR_BLACK);
            gui_fill_rect(board_x, board_y, 9 * cell, 9 * cell, COLOR_DARK);
            for (row = 0; row < 9; ++row)
            {
                for (column = 0; column < 9; ++column)
                {
                    const i32 cell_x = board_x + (i32)column * cell;
                    const i32 cell_y = board_y + (i32)row * cell;
                    if (mines_revealed[row][column])
                    {
                        gui_fill_rect(cell_x + 1, cell_y + 1,
                                      cell - 2, cell - 2,
                                      mines_grid[row][column] ?
                                          COLOR_RED : COLOR_BUTTON);
                        if (mines_grid[row][column])
                        {
                            gui_draw_centered_text("*", cell_x + cell / 2,
                                                   cell_y + 7, 1, COLOR_BLACK);
                        }
                        else
                        {
                            u32 adjacent = mines_adjacent(row, column);
                            if (adjacent != 0)
                            {
                                char digit[2];
                                digit[0] = (char)('0' + adjacent);
                                digit[1] = '\0';
                                gui_draw_centered_text(digit,
                                                       cell_x + cell / 2,
                                                       cell_y + 7, 1,
                                                       COLOR_NAVY);
                            }
                        }
                    }
                    else
                    {
                        gui_fill_rect(cell_x + 1, cell_y + 1,
                                      cell - 2, cell - 2, COLOR_BUTTON);
                        gui_draw_bevel(cell_x + 1, cell_y + 1,
                                       cell - 2, cell - 2, 0);
                        if (mines_flagged[row][column])
                        {
                            gui_draw_centered_text("F", cell_x + cell / 2,
                                                   cell_y + 7, 1, COLOR_RED);
                        }
                        else if (mines_game_over && mines_grid[row][column])
                        {
                            gui_draw_centered_text("*", cell_x + cell / 2,
                                                   cell_y + 7, 1, COLOR_RED);
                        }
                    }
                }
            }
            gui_draw_text("ABERTAS:", x + 12, y + height - 14,
                          1, COLOR_DARK);
            gui_draw_text(count_text, x + 66, y + height - 14,
                          1, COLOR_NAVY);
        }
        break;
    case SCREEN_PONG:
        {
            const i32 cell = 13;
            const i32 board_x = x + (width - 30 * cell) / 2;
            const i32 board_y = y + 30;
            i32 paddle;
            pong_update();
            gui_draw_centered_text("W / S PARA MOVER - PRIMEIRO A 5 VENCE",
                                   x + width / 2, y + 8, 1, COLOR_DARK);
            gui_fill_rect(board_x, board_y, 30 * cell, 14 * cell,
                          (GuiColor){0, 0, 0, 255});
            gui_draw_rect(board_x, board_y, 30 * cell, 14 * cell, COLOR_DARK);
            for (paddle = 0; paddle < 14; paddle += 2)
            {
                gui_fill_rect(board_x + 15 * cell, board_y + paddle * cell,
                              1, cell, COLOR_DARK);
            }
            gui_fill_rect(board_x + 2 * cell, board_y + pong_player_y * cell,
                          5, 3 * cell, COLOR_WHITE);
            gui_fill_rect(board_x + 27 * cell, board_y + pong_cpu_y * cell,
                          5, 3 * cell, COLOR_WHITE);
            gui_fill_rect(board_x + pong_ball_x * cell + 4,
                          board_y + pong_ball_y * cell + 4,
                          5, 5, COLOR_YELLOW);
            {
                char score[16];
                unsigned_to_text(pong_player_score, score, sizeof(score));
                gui_draw_text(score, board_x + 150, board_y + 8,
                              1, COLOR_WHITE);
                unsigned_to_text(pong_cpu_score, score, sizeof(score));
                gui_draw_text(score, board_x + 225, board_y + 8,
                              1, COLOR_WHITE);
            }
            if (pong_game_over)
            {
                gui_fill_rect(board_x + 95, board_y + 70, 200, 36,
                              COLOR_BUTTON);
                gui_draw_bevel(board_x + 95, board_y + 70, 200, 36, 0);
                gui_draw_centered_text(
                    pong_player_score >= 5 ? "VOCE VENCEU - R REINICIA" :
                                             "COMPUTADOR VENCEU - R REINICIA",
                    board_x + 195, board_y + 84, 1, COLOR_BLACK);
            }
        }
        break;
    case SCREEN_TETRIS:
        {
            const i32 cell = 12;
            const i32 board_x = x + (width - 10 * cell) / 2;
            const i32 board_y = y + 28;
            u16 active_rows[4];
            u32 row, column;
            char score[12];
            tetris_step();
            tetris_shape_rows(tetris_piece, tetris_rotation, active_rows);
            unsigned_to_text(tetris_score, score, sizeof(score));
            gui_draw_text("PONTOS:", x + 12, y + 8, 1, COLOR_BLACK);
            gui_draw_text(score, x + 60, y + 8, 1, COLOR_NAVY);
            gui_draw_text("SETAS: MOVER/GIRAR", x + width - 150, y + 8,
                          1, COLOR_DARK);
            gui_fill_rect(board_x, board_y, 10 * cell, 16 * cell,
                          COLOR_BLACK);
            gui_draw_rect(board_x, board_y, 10 * cell, 16 * cell, COLOR_DARK);
            for (row = 0; row < 16; ++row)
            {
                for (column = 0; column < 10; ++column)
                {
                    int occupied =
                        (tetris_board[row] & (1u << column)) != 0;
                    u32 shape_row, shape_column;
                    for (shape_row = 0; shape_row < 4; ++shape_row)
                    {
                        for (shape_column = 0; shape_column < 4; ++shape_column)
                        {
                            if ((active_rows[shape_row] &
                                 (1u << shape_column)) &&
                                (i32)column == tetris_piece_x +
                                                  (i32)shape_column &&
                                (i32)row == tetris_piece_y +
                                               (i32)shape_row)
                                occupied = 1;
                        }
                    }
                    if (occupied)
                    {
                        gui_fill_rect(board_x + (i32)column * cell + 1,
                                      board_y + (i32)row * cell + 1,
                                      cell - 2, cell - 2, COLOR_BLUE);
                    }
                }
            }
            if (tetris_game_over)
            {
                gui_fill_rect(board_x - 8, board_y + 75, 136, 34,
                              COLOR_BUTTON);
                gui_draw_bevel(board_x - 8, board_y + 75, 136, 34, 0);
                gui_draw_centered_text("FIM - R REINICIA",
                                       board_x + 60, board_y + 88,
                                       1, COLOR_BLACK);
            }
        }
        break;
    case SCREEN_DEFRAGMENTER:
        {
            u32 index, used = 0;
            const i32 cell = 22;
            const i32 grid_x = x + (width - 8 * cell) / 2;
            const i32 grid_y = y + 32;
            char used_text[12];
            for (index = 0; index < 64; ++index)
                if (defrag_blocks[index]) ++used;
            unsigned_to_text(used, used_text, sizeof(used_text));
            gui_draw_text("SIMULACAO DE BLOCOS (NAO ALTERA O DISCO)",
                          x + 12, y + 8, 1, COLOR_DARK);
            for (index = 0; index < 64; ++index)
            {
                i32 column = (i32)(index % 8u);
                i32 row = (i32)(index / 8u);
                GuiColor color = defrag_blocks[index] ? COLOR_BLUE :
                                                          COLOR_BUTTON;
                gui_fill_rect(grid_x + column * cell,
                              grid_y + row * cell, cell - 2, cell - 2, color);
                gui_draw_bevel(grid_x + column * cell,
                               grid_y + row * cell, cell - 2, cell - 2, 1);
            }
            gui_draw_text("BLOCOS ALOCADOS:", x + 12,
                          y + height - 15, 1, COLOR_BLACK);
            gui_draw_text(used_text, x + 112, y + height - 15,
                          1, COLOR_NAVY);
            gui_fill_rect(x + width - 116, y + height - 23,
                          102, 20, COLOR_BUTTON);
            gui_draw_bevel(x + width - 116, y + height - 23,
                           102, 20, 0);
            gui_draw_centered_text("OTIMIZAR",
                                   x + width - 65, y + height - 16,
                                   1, COLOR_BLACK);
        }
        break;
    case SCREEN_GUESS_GAME:
        gui_draw_centered_text("ADIVINHE UM NUMERO ENTRE 1 E 100",
                               x + width / 2, y + 35, 1, COLOR_BLACK);
        gui_draw_centered_text(guess_message, x + width / 2, y + 70,
                               1, COLOR_NAVY);
        gui_fill_rect(x + 70, y + 95, width - 140, 38, COLOR_WHITE);
        gui_draw_bevel(x + 70, y + 95, width - 140, 38, 1);
        gui_draw_centered_text(guess_input, x + width / 2, y + 109,
                               1, COLOR_BLACK);
        gui_draw_centered_text("DIGITE E PRESSIONE ENTER - R REINICIA",
                               x + width / 2, y + 156, 1, COLOR_DARK);
        break;
    default:
        gui_draw_text("MINISO PARA QEMU", x + 14, y + 14, 1, COLOR_BLACK);
        gui_draw_text("INTERFACE GRAFICA ESTILO WINDOWS 95", x + 14,
                      y + 38, 1, COLOR_BLACK);
        gui_draw_text("USE O MENU INICIAR PARA ABRIR APLICATIVOS.", x + 14,
                      y + 62, 1, COLOR_BLACK);
        gui_draw_text("A GUI ESTA SEPARADA DO KERNEL.", x + 14,
                      y + 86, 1, COLOR_BLACK);
        break;
    }
}

static void draw_window(const GuiAppWindow *window, int active)
{
    i32 title_x;
    GuiColor title_color = active ? COLOR_NAVY : COLOR_DARK;
    if (window->minimized)
    {
        return;
    }

    gui_fill_rect(window->x + 4, window->y + 4,
                  window->width, window->height, COLOR_BLACK);
    gui_fill_rect(window->x, window->y, window->width, window->height,
                  COLOR_BUTTON);
    gui_draw_bevel(window->x, window->y, window->width, window->height, 0);
    gui_fill_rect(window->x + 4, window->y + 4,
                  window->width - 8, 18, title_color);
    if (active)
    {
        gui_fill_rect(window->x + 5, window->y + 5,
                      window->width - 10, 2, COLOR_BLUE);
    }
    gui_draw_text(window_title(window), window->x + 10,
                  window->y + 10, 1, COLOR_WHITE);

    title_x = window->x + window->width - 58;
    draw_caption_button(title_x, window->y + 6, '-');
    draw_caption_button(title_x + 19, window->y + 6, '+');
    draw_caption_button(title_x + 38, window->y + 6, 'x');
    draw_window_content(window);
}

static int handle_window_content_click(GuiAppWindow *window,
                                       const GuiMouseState *mouse)
{
    const i32 x = window->x + 8;
    const i32 y = window->y + 48;
    const i32 width = window->width - 16;
    const i32 height = window->height - 56;

    if (window->screen == SCREEN_EXTERNAL_APP)
    {
        user_apps_post_mouse(window->external_pid, mouse->x - x, mouse->y - y);
        return 1;
    }

    if (window->screen == SCREEN_PROGRAM_MANAGER)
    {
        u32 row, visible_rows = (u32)((height - 72) / 18);
        if (point_in_rect(mouse->x, mouse->y, x + 2, y + 2, 112, 23))
        {
            app_manager_install_mode = 0;
            refresh_app_manager();
            return 1;
        }
        if (point_in_rect(mouse->x, mouse->y, x + 118, y + 2, 102, 23))
        {
            app_manager_install_mode = 1;
            refresh_app_manager();
            return 1;
        }
        if (point_in_rect(mouse->x, mouse->y, x + 226, y + 2, 94, 23))
        {
            app_manager_activate_selection();
            return 1;
        }
        for (row = 0; row < app_manager_entry_count &&
                       row < visible_rows; ++row)
        {
            i32 row_y = y + 50 + (i32)row * 18;
            if (!point_in_rect(mouse->x, mouse->y, x + 5, row_y,
                               width - 10, 17))
                continue;
            app_manager_selection = (i32)row;
            if (mouse->double_click)
                app_manager_activate_selection();
            return 1;
        }
        return 1;
    }

    if (window->screen == SCREEN_EXPLORER)
    {
        u32 row;
        if (explorer_computer_view)
        {
            const i32 grid_y = y + 70;
            const i32 slot_width = (width - 16) / 4;
            i32 column, grid_row;
            if (mouse->x < x + 8 || mouse->x >= x + 8 + 4 * slot_width ||
                mouse->y < grid_y || mouse->y >= grid_y + 2 * 78)
                return 1;
            column = (mouse->x - x - 8) / slot_width;
            grid_row = (mouse->y - grid_y) / 78;
            if (column < 0 || column >= 4 || grid_row < 0 || grid_row > 1)
                return 1;
            explorer_computer_selection = grid_row * 4 + column;
            if (mouse->double_click)
            {
                switch (explorer_computer_selection)
                {
                case 1:
                case 6:
                    explorer_computer_view = 0;
                    gui_current_directory = 0;
                    refresh_explorer();
                    break;
                case 3:
                case 4:
                    open_window(SCREEN_MEMORY);
                    break;
                case 7:
                    open_screen(SCREEN_DOS_PROMPT);
                    break;
                case 0:
                case 2:
                    set_notice("UNIDADE NAO DISPONIVEL");
                    break;
                case 5:
                    set_notice("NAO HA IMPRESSORA CONFIGURADA");
                    break;
                }
            }
            return 1;
        }
        if (explorer_input_mode != 0)
        {
            return 1;
        }
        if (point_in_rect(mouse->x, mouse->y, x + 2, y + 2, 60, 23))
        {
            MinisoFsEntry parent;
            if (gui_current_directory != 0 &&
                miniso_storage_find(gui_current_directory, "..", &parent))
            {
                gui_current_directory = parent.id;
                refresh_explorer();
            }
            return 1;
        }
        if (point_in_rect(mouse->x, mouse->y, x + 65, y + 2, 90, 23))
        {
            explorer_begin_input(1);
            return 1;
        }
        if (point_in_rect(mouse->x, mouse->y, x + 158, y + 2, 115, 23))
        {
            explorer_begin_input(2);
            return 1;
        }
        if (point_in_rect(mouse->x, mouse->y, x + 276, y + 2, 95, 23) &&
            explorer_selection >= 0)
        {
            explorer_begin_input(3);
            return 1;
        }
        for (row = 0; row < explorer_entry_count &&
                      row < (u32)((height - 66) / 18); ++row)
        {
            i32 row_y = y + 31 + (i32)row * 18;
            if (point_in_rect(mouse->x, mouse->y, x + 4, row_y,
                              width - 8, 17))
            {
                explorer_selection = (i32)row;
                if (mouse->double_click)
                {
                    MinisoFsEntry *entry = &explorer_entries[row];
                    if (entry->directory)
                    {
                        gui_current_directory = entry->id;
                        refresh_explorer();
                    }
                    else if (editor_open_file(gui_current_directory,
                                              entry->name))
                    {
                        open_window(SCREEN_EDITOR);
                    }
                }
                return 1;
            }
        }
        return 1;
    }

    if (window->screen == SCREEN_CALCULATOR)
    {
        static const char keys[4][4] = {
            {'7','8','9','/'}, {'4','5','6','*'},
            {'1','2','3','-'}, {'0','C','=','+'}
        };
        i32 row, column;
        for (row = 0; row < 4; ++row)
        {
            for (column = 0; column < 4; ++column)
            {
                i32 key_x = x + 12 + column * ((width - 24) / 4);
                i32 key_y = y + 57 + row * 36;
                if (!point_in_rect(mouse->x, mouse->y, key_x + 2, key_y,
                                   (width - 24) / 4 - 4, 30))
                    continue;
                if (keys[row][column] == 'C')
                {
                    calculator_length = 0;
                    calculator_expression[0] = '\0';
                    calculator_result[0] = '\0';
                }
                else
                {
                    GuiKeyEvent key;
                    key.code = keys[row][column];
                    key.ch = keys[row][column];
                    key.shift = key.ctrl = key.alt = 0;
                    handle_calculator_key(&key);
                }
                return 1;
            }
        }
        return 1;
    }

    if (window->screen == SCREEN_EDITOR)
    {
        u32 target_row = mouse->y > y + 31 ?
                             (u32)(mouse->y - y - 31) / 9u : 0;
        u32 target_column = mouse->x > x + 10 ?
                                (u32)(mouse->x - x - 10) / 6u : 0;
        u32 row = 0, column = 0, index;
        if (mouse->y >= y + 24 && mouse->y < y + height - 20)
        {
            for (index = 0; index < editor_length; ++index)
            {
                if (row == target_row && column >= target_column) break;
                if (editor_buffer[index] == '\n')
                {
                    ++row;
                    column = 0;
                }
                else
                {
                    ++column;
                }
            }
            editor_cursor = index;
        }
        return 1;
    }
    if (window->screen == SCREEN_MINESWEEPER)
    {
        const i32 cell = 22;
        const i32 board_x = x + (width - 9 * cell) / 2;
        const i32 board_y = y + 30;
        if (mouse->x >= board_x && mouse->x < board_x + 9 * cell &&
            mouse->y >= board_y && mouse->y < board_y + 9 * cell)
        {
            u32 row = (u32)(mouse->y - board_y) / (u32)cell;
            u32 column = (u32)(mouse->x - board_x) / (u32)cell;
            if (!mines_game_over && row < 9 && column < 9)
            {
                if (!mines_started) mines_place(row, column);
                mines_reveal(row, column);
            }
        }
        return 1;
    }
    if (window->screen == SCREEN_SNAKE_GAME ||
        window->screen == SCREEN_PONG ||
        window->screen == SCREEN_GUESS_GAME ||
        window->screen == SCREEN_TETRIS)
    {
        return 1;
    }
    if (window->screen == SCREEN_DEFRAGMENTER)
    {
        if (point_in_rect(mouse->x, mouse->y,
                          x + width - 116, y + height - 23, 102, 20))
            defrag_compact();
        return 1;
    }
    return 0;
}

static void draw_desktop_context_menu(void)
{
    static const char *const items[3] = {
        "ATUALIZAR", "ORGANIZAR ICONES", "ALTERAR PLANO DE FUNDO"
    };
    i32 item;
    gui_fill_rect(desktop_context_x, desktop_context_y, 190, 68, COLOR_BUTTON);
    gui_draw_bevel(desktop_context_x, desktop_context_y, 190, 68, 0);
    for (item = 0; item < 3; ++item)
    {
        gui_draw_text(items[item], desktop_context_x + 10,
                      desktop_context_y + 9 + item * 20, 1, COLOR_BLACK);
        if (item < 2)
        {
            gui_fill_rect(desktop_context_x + 5,
                          desktop_context_y + 21 + item * 20,
                          180, 1, COLOR_WHITE);
        }
    }
}

static void draw_taskbar(void)
{
    const i32 y = GUI_HEIGHT - TASKBAR_HEIGHT;
    u32 first_window;
    char time_text[6];
    u32 i;

    gui_fill_rect(0, y, GUI_WIDTH, TASKBAR_HEIGHT, COLOR_BUTTON);
    gui_fill_rect(0, y, GUI_WIDTH, 1, COLOR_WHITE);
    gui_fill_rect(0, y + 1, GUI_WIDTH, 1, COLOR_LIGHT);

    gui_fill_rect(4, y + 4, 82, 24, COLOR_BUTTON);
    gui_draw_bevel(4, y + 4, 82, 24, start_menu_open);
    draw_windows_logo(9, y + 9, 14);
    gui_draw_bold_text("Iniciar", 29, y + 11, 1, COLOR_BLACK);

    for (i = 0; i < TASKBAR_QUICK_LAUNCH_COUNT; ++i)
    {
        i32 x = 100 + (i32)i * 32;
        gui_fill_rect(x, y + 4, 28, 24, COLOR_BUTTON);
        gui_draw_bevel(x, y + 4, 28, 24, 0);
        draw_quick_launch_icon(i, x + 2, y + 4);
    }

    gui_fill_rect(196, y + 5, 1, 21, COLOR_DARK);
    gui_fill_rect(197, y + 5, 1, 21, COLOR_WHITE);
    first_window = app_window_count > TASKBAR_MAX_WINDOW_BUTTONS ?
                       app_window_count - TASKBAR_MAX_WINDOW_BUTTONS : 0;
    for (i = first_window; i < app_window_count; ++i)
    {
        i32 slot = (i32)(i - first_window);
        i32 x = TASKBAR_FIRST_WINDOW_X + slot * TASKBAR_WINDOW_STEP;
        char title[20];
        if (x + TASKBAR_WINDOW_WIDTH > GUI_WIDTH - 88)
            break;
        copy_text(title, window_title(&app_windows[i]), sizeof(title));
        gui_fill_rect(x, y + 4, TASKBAR_WINDOW_WIDTH, 24, COLOR_BUTTON);
        gui_draw_bevel(x, y + 4, TASKBAR_WINDOW_WIDTH, 24,
                       app_windows[i].minimized || active_window != (i32)i);
        gui_draw_text(title, x + 5, y + 12, 1, COLOR_BLACK);
    }

    gui_fill_rect(GUI_WIDTH - 86, y + 4, 82, 24, COLOR_BUTTON);
    gui_draw_thin_bevel(GUI_WIDTH - 86, y + 4, 82, 24, 1);
    gui_read_rtc_time(time_text);
    gui_draw_text(time_text, GUI_WIDTH - 52, y + 12, 1, COLOR_BLACK);
}

static i32 start_menu_y(void)
{
    return GUI_HEIGHT - TASKBAR_HEIGHT - START_ITEM_COUNT * START_ITEM_HEIGHT - 8;
}

static const char *const *start_submenu_items(i32 submenu, i32 *count,
                                               i32 *x, i32 *y)
{
    *x = 4 + START_MENU_WIDTH - 1;
    *y = start_menu_y() + 4;
    switch (submenu)
    {
    case 1:
        *count = PROGRAM_ITEM_COUNT;
        return kProgramItems;
    case 2:
        *count = ACCESSORY_ITEM_COUNT;
        *x += START_SUBMENU_WIDTH - 1;
        return kAccessoryItems;
    case 3:
        *count = GAME_ITEM_COUNT;
        *x += START_SUBMENU_WIDTH - 1;
        *y += START_ITEM_HEIGHT;
        return kGameItems;
    case 4:
        *count = DOCUMENT_ITEM_COUNT;
        *y += START_ITEM_HEIGHT;
        return kDocumentItems;
    case 5:
        *count = SETTINGS_ITEM_COUNT;
        *y += START_ITEM_HEIGHT * 2;
        return kSettingsItems;
    case 6:
        *count = FIND_ITEM_COUNT;
        *y += START_ITEM_HEIGHT * 3;
        return kFindItems;
    default:
        *count = 0;
        return 0;
    }
}

static void draw_menu_panel(i32 x, i32 y, i32 width,
                            const char *const *items, i32 count,
                            i32 mouse_x, i32 mouse_y, i32 arrows)
{
    i32 item;
    const i32 height = count * START_ITEM_HEIGHT + 8;
    gui_fill_rect(x, y, width, height, COLOR_BUTTON);
    gui_draw_bevel(x, y, width, height, 0);
    for (item = 0; item < count; ++item)
    {
        const i32 item_y = y + 4 + item * START_ITEM_HEIGHT;
        const int hovered = point_in_rect(mouse_x, mouse_y, x + 3, item_y,
                                          width - 6, START_ITEM_HEIGHT - 1);
        if (hovered)
            gui_fill_rect(x + 3, item_y, width - 6,
                          START_ITEM_HEIGHT - 1, COLOR_NAVY);
        gui_draw_text(items[item], x + 12, item_y + 8, 1,
                      hovered ? COLOR_WHITE : COLOR_BLACK);
        if (arrows & (1 << item))
            gui_draw_text(">", x + width - 17, item_y + 8, 1,
                          hovered ? COLOR_WHITE : COLOR_BLACK);
    }
}

static void update_start_submenu(i32 mouse_x, i32 mouse_y)
{
    const i32 root_x = 4;
    const i32 root_y = start_menu_y();
    i32 x, y, count, row;
    if (point_in_rect(mouse_x, mouse_y, root_x, root_y,
                      START_MENU_WIDTH,
                      START_ITEM_COUNT * START_ITEM_HEIGHT + 8))
    {
        row = (mouse_y - root_y - 4) / START_ITEM_HEIGHT;
        if (row == 0) start_submenu = 1;
        else if (row == 1) start_submenu = 4;
        else if (row == 2) start_submenu = 5;
        else if (row == 3) start_submenu = 6;
        else start_submenu = 0;
        return;
    }
    if (start_submenu == 0) return;

    if (start_submenu == 2 || start_submenu == 3)
    {
        (void)start_submenu_items(start_submenu, &count, &x, &y);
        if (point_in_rect(mouse_x, mouse_y, x, y,
                          START_SUBMENU_WIDTH, count * START_ITEM_HEIGHT + 8))
            return;
    }
    if (start_submenu == 1 || start_submenu == 2 ||
        start_submenu == 3)
    {
        const char *const *programs = start_submenu_items(1, &count, &x, &y);
        (void)programs;
        if (point_in_rect(mouse_x, mouse_y, x, y,
                          START_SUBMENU_WIDTH, count * START_ITEM_HEIGHT + 8))
        {
            row = (mouse_y - y - 4) / START_ITEM_HEIGHT;
            start_submenu = row == 0 ? 2 : row == 1 ? 3 : 1;
            return;
        }
    }
    if (start_submenu == 4 || start_submenu == 5 ||
        start_submenu == 6)
    {
        const char *const *items =
            start_submenu_items(start_submenu, &count, &x, &y);
        (void)items;
        if (point_in_rect(mouse_x, mouse_y, x, y,
                          START_SUBMENU_WIDTH, count * START_ITEM_HEIGHT + 8))
            return;
    }
}

static int start_menu_contains(i32 mouse_x, i32 mouse_y)
{
    i32 x, y, count, submenu;
    if (point_in_rect(mouse_x, mouse_y, 4, start_menu_y(),
                      START_MENU_WIDTH,
                      START_ITEM_COUNT * START_ITEM_HEIGHT + 8))
        return 1;
    if (start_submenu == 0) return 0;
    for (submenu = 1; submenu <= 6; ++submenu)
    {
        int visible = submenu == start_submenu ||
                      ((start_submenu == 2 || start_submenu == 3) &&
                       submenu == 1);
        if (!visible) continue;
        start_submenu_items(submenu, &count, &x, &y);
        if (point_in_rect(mouse_x, mouse_y, x, y,
                          START_SUBMENU_WIDTH, count * START_ITEM_HEIGHT + 8))
            return 1;
    }
    return 0;
}

static void draw_vertical_label(const char *text, i32 x, i32 bottom_y,
                                GuiColor color)
{
    u32 index = 0;
    while (text[index] != '\0')
    {
        char character[2];
        character[0] = text[index];
        character[1] = '\0';
        gui_draw_text(character, x, bottom_y - (i32)(index + 1) * 16,
                      2, color);
        ++index;
    }
}

static void draw_start_menu(i32 mouse_x, i32 mouse_y)
{
    const i32 x = 4;
    const i32 y = start_menu_y();
    const i32 height = START_ITEM_COUNT * START_ITEM_HEIGHT + 8;
    const i32 banner_width = 28;
    i32 submenu, submenu_x, submenu_y, submenu_count;
    i32 item;

    gui_fill_rect(x, y, START_MENU_WIDTH, height, COLOR_BUTTON);
    gui_draw_bevel(x, y, START_MENU_WIDTH, height, 0);
    gui_fill_rect(x + 3, y + 3, banner_width, height - 6, COLOR_DARK);
    draw_vertical_label("Windows 95", x + 7, y + height - 8, COLOR_BUTTON);

    for (item = 0; item < START_ITEM_COUNT; ++item)
    {
        const i32 item_y = y + 4 + item * START_ITEM_HEIGHT;
        const i32 content_x = x + banner_width + 5;
        const i32 content_width = START_MENU_WIDTH - banner_width - 10;
        const int hovered = point_in_rect(mouse_x, mouse_y, content_x, item_y,
                                          content_width, START_ITEM_HEIGHT - 1);
        int has_arrow = item < 4;
        if (item == START_ITEM_COUNT - 1)
        {
            gui_fill_rect(content_x + 4, item_y - 2,
                          content_width - 8, 1, COLOR_DARK);
            gui_fill_rect(content_x + 4, item_y - 1,
                          content_width - 8, 1, COLOR_WHITE);
        }
        if (hovered)
        {
            gui_fill_rect(content_x, item_y, content_width,
                          START_ITEM_HEIGHT - 1, COLOR_NAVY);
        }
        gui_draw_text(item == 0 ? "P" : item == 1 ? "D" :
                      item == 2 ? "S" : item == 3 ? "F" :
                      item == 4 ? "?" : item == 5 ? "R" : "X",
                      content_x + 5, item_y + 8, 1,
                      hovered ? COLOR_WHITE : COLOR_NAVY);
        gui_draw_text(kStartItems[item], content_x + 22, item_y + 8, 1,
                      hovered ? COLOR_WHITE : COLOR_BLACK);
        if (has_arrow)
            gui_draw_text(">", content_x + content_width - 14,
                          item_y + 8, 1,
                          hovered ? COLOR_WHITE : COLOR_BLACK);
    }
    for (submenu = 1; submenu <= 6; ++submenu)
    {
        const char *const *items;
        int visible = submenu == start_submenu ||
                      ((start_submenu == 2 || start_submenu == 3) &&
                       submenu == 1);
        int arrows = submenu == 1 ? 3 : 0;
        if (!visible) continue;
        items = start_submenu_items(submenu, &submenu_count,
                                    &submenu_x, &submenu_y);
        draw_menu_panel(submenu_x, submenu_y, START_SUBMENU_WIDTH,
                        items, submenu_count, mouse_x, mouse_y, arrows);
    }
}

static void open_start_app(GuiScreen screen, int computer_view)
{
    start_menu_open = 0;
    start_submenu = 0;
    if (screen == SCREEN_EXPLORER)
    {
        explorer_computer_view = computer_view;
        if (computer_view) gui_current_directory = 0;
    }
    open_screen(screen);
}

static void handle_start_item(i32 mouse_x, i32 mouse_y)
{
    i32 x, y, count, row;
    if (point_in_rect(mouse_x, mouse_y, 4, start_menu_y(),
                      START_MENU_WIDTH,
                      START_ITEM_COUNT * START_ITEM_HEIGHT + 8))
    {
        row = (mouse_y - start_menu_y() - 4) / START_ITEM_HEIGHT;
        if (row == 0) start_submenu = 1;
        else if (row == 1) start_submenu = 4;
        else if (row == 2) start_submenu = 5;
        else if (row == 3) start_submenu = 6;
        else if (row == 4) open_start_app(SCREEN_HELP, 0);
        else if (row == 5)
        {
            start_menu_open = 0;
            start_submenu = 0;
            set_notice("EXECUTAR: USE O PROMPT EM PROGRAMAS");
        }
        else if (row == 6)
        {
            start_menu_open = 0;
            start_submenu = 0;
            set_notice("FECHE O QEMU PARA DESLIGAR O MINISO");
        }
        return;
    }

    if (start_submenu == 0) return;
    if (start_submenu == 1 || start_submenu == 2 ||
        start_submenu == 3)
    {
        start_submenu_items(1, &count, &x, &y);
        if (point_in_rect(mouse_x, mouse_y, x, y,
                          START_SUBMENU_WIDTH,
                          count * START_ITEM_HEIGHT + 8))
        {
            row = (mouse_y - y - 4) / START_ITEM_HEIGHT;
            if (row == 0)
                start_submenu = 2;
            else if (row == 1)
                start_submenu = 3;
            else if (row == 2)
            {
                start_menu_open = 0;
                start_submenu = 0;
                set_notice("PASTA INICIALIZAR VAZIA");
            }
            else if (row == 3) open_start_app(SCREEN_DOS_PROMPT, 0);
            else if (row == 4) open_start_app(SCREEN_EXPLORER, 1);
            return;
        }
        if (start_submenu == 2 || start_submenu == 3)
        {
            start_submenu_items(start_submenu, &count, &x, &y);
            if (point_in_rect(mouse_x, mouse_y, x, y,
                              START_SUBMENU_WIDTH,
                              count * START_ITEM_HEIGHT + 8))
            {
                row = (mouse_y - y - 4) / START_ITEM_HEIGHT;
                if (start_submenu == 2)
                {
                    static const GuiScreen apps[ACCESSORY_ITEM_COUNT] = {
                        SCREEN_CALCULATOR, SCREEN_EDITOR, SCREEN_MEMORY,
                        SCREEN_DEFRAGMENTER, SCREEN_TASK_MANAGER,
                        SCREEN_PROGRAM_MANAGER
                    };
                    open_start_app(apps[row], 0);
                }
                else
                {
                    static const GuiScreen games[GAME_ITEM_COUNT] = {
                        SCREEN_GUESS_GAME, SCREEN_SNAKE_GAME,
                        SCREEN_MINESWEEPER, SCREEN_PONG, SCREEN_TETRIS
                    };
                    open_start_app(games[row], 0);
                }
            }
        }
        return;
    }
    if (start_submenu == 4 || start_submenu == 5 ||
        start_submenu == 6)
    {
        i32 submenu = start_submenu;
        start_submenu_items(submenu, &count, &x, &y);
        if (!point_in_rect(mouse_x, mouse_y, x, y,
                           START_SUBMENU_WIDTH, count * START_ITEM_HEIGHT + 8))
            return;
        row = (mouse_y - y - 4) / START_ITEM_HEIGHT;
        if (submenu == 4)
            open_start_app(row == 0 ? SCREEN_EXPLORER : SCREEN_EDITOR,
                           row == 0);
        else if (submenu == 5)
        {
            if (row == 0) open_start_app(SCREEN_MEMORY, 0);
            else
            {
                desktop_wallpaper = (desktop_wallpaper + 1u) % 4u;
                start_menu_open = 0;
                start_submenu = 0;
            }
        }
        else
            open_start_app(SCREEN_EXPLORER, 0);
    }
}

static void maximize_window(GuiAppWindow *window)
{
    if (!window->maximized)
    {
        window->saved_x = window->x;
        window->saved_y = window->y;
        window->saved_w = window->width;
        window->saved_h = window->height;
        window->x = 3;
        window->y = 3;
        window->width = GUI_WIDTH - 6;
        window->height = GUI_HEIGHT - TASKBAR_HEIGHT - 6;
        window->maximized = 1;
    }
    else
    {
        window->x = window->saved_x;
        window->y = window->saved_y;
        window->width = window->saved_w;
        window->height = window->saved_h;
        window->maximized = 0;
    }
}

static void handle_mouse(const GuiMouseState *mouse)
{
    const i32 taskbar_y = GUI_HEIGHT - TASKBAR_HEIGHT;
    u32 index;

    if (start_menu_open)
        update_start_submenu(mouse->x, mouse->y);
    if (mouse->right_pressed)
    {
        for (index = app_window_count; index > 0; --index)
        {
            GuiAppWindow *window = &app_windows[index - 1];
            if (window->minimized ||
                !point_in_rect(mouse->x, mouse->y, window->x, window->y,
                               window->width, window->height))
                continue;
            if (window->screen == SCREEN_MINESWEEPER)
            {
                const i32 content_x = window->x + 8;
                const i32 content_y = window->y + 48;
                const i32 content_width = window->width - 16;
                const i32 cell = 22;
                const i32 board_x = content_x + (content_width - 9 * cell) / 2;
                const i32 board_y = content_y + 30;
                if (!mines_game_over &&
                    mouse->x >= board_x && mouse->x < board_x + 9 * cell &&
                    mouse->y >= board_y && mouse->y < board_y + 9 * cell)
                {
                    u32 row = (u32)(mouse->y - board_y) / (u32)cell;
                    u32 column = (u32)(mouse->x - board_x) / (u32)cell;
                    if (row < 9 && column < 9 &&
                        !mines_revealed[row][column])
                    {
                        mines_flagged[row][column] =
                            !mines_flagged[row][column];
                    }
                }
            }
            return;
        }
        if (mouse->y < taskbar_y)
        {
            desktop_context_open = 1;
            desktop_context_x = mouse->x;
            desktop_context_y = mouse->y;
            if (desktop_context_x + 190 > GUI_WIDTH)
                desktop_context_x = GUI_WIDTH - 190;
            if (desktop_context_y + 68 > taskbar_y)
                desktop_context_y = taskbar_y - 68;
            start_menu_open = 0;
            start_submenu = 0;
            start_menu_open = 0;
        }
        return;
    }

    if (!mouse->left_down)
    {
        for (index = 0; index < app_window_count; ++index)
        {
            app_windows[index].dragging = 0;
            app_windows[index].resizing = 0;
        }
    }
    if (!mouse->left_pressed)
    {
        if (mouse->left_down)
        {
            for (index = 0; index < app_window_count; ++index)
            {
                GuiAppWindow *window = &app_windows[index];
                if (window->dragging && !window->maximized)
                {
                    window->x = mouse->x - window->drag_offset_x;
                    window->y = mouse->y - window->drag_offset_y;
                    if (window->x < 0) window->x = 0;
                    if (window->y < 0) window->y = 0;
                    if (window->x + window->width > GUI_WIDTH)
                        window->x = GUI_WIDTH - window->width;
                    if (window->y + 28 > taskbar_y)
                        window->y = taskbar_y - 28;
                }
                if (window->resizing)
                {
                    window->width = mouse->x - window->x;
                    window->height = mouse->y - window->y;
                    if (window->width < 260) window->width = 260;
                    if (window->height < 160) window->height = 160;
                    if (window->x + window->width > GUI_WIDTH)
                        window->width = GUI_WIDTH - window->x;
                    if (window->y + window->height > taskbar_y)
                        window->height = taskbar_y - window->y;
                }
            }
        }
        return;
    }

    if (mouse->y >= taskbar_y)
    {
        u32 first_window;
        desktop_context_open = 0;
        if (mouse->x < 90)
        {
            start_menu_open = !start_menu_open;
            start_submenu = 0;
            return;
        }
        for (index = 0; index < TASKBAR_QUICK_LAUNCH_COUNT; ++index)
        {
            i32 x = 100 + (i32)index * 32;
            if (!point_in_rect(mouse->x, mouse->y, x, taskbar_y + 4, 28, 24))
                continue;
            if (index == 0) open_start_app(SCREEN_EXPLORER, 1);
            else if (index == 1) open_start_app(SCREEN_CALCULATOR, 0);
            else open_start_app(SCREEN_DOS_PROMPT, 0);
            return;
        }
        first_window = app_window_count > TASKBAR_MAX_WINDOW_BUTTONS ?
                           app_window_count - TASKBAR_MAX_WINDOW_BUTTONS : 0;
        for (index = first_window; index < app_window_count; ++index)
        {
            i32 slot = (i32)(index - first_window);
            i32 x = TASKBAR_FIRST_WINDOW_X + slot * TASKBAR_WINDOW_STEP;
            if (point_in_rect(mouse->x, mouse->y, x, taskbar_y + 4,
                              TASKBAR_WINDOW_WIDTH, 24))
            {
                if (active_window == (i32)index && !app_windows[index].minimized)
                {
                    app_windows[index].minimized = 1;
                    focus_top_window();
                }
                else
                {
                    app_windows[index].minimized = 0;
                    focus_window(index);
                }
                return;
            }
        }
        start_menu_open = 0;
        return;
    }

    if (start_menu_open)
    {
        if (start_menu_contains(mouse->x, mouse->y))
        {
            handle_start_item(mouse->x, mouse->y);
            return;
        }
        start_menu_open = 0;
        start_submenu = 0;
    }

    if (desktop_context_open)
    {
        if (point_in_rect(mouse->x, mouse->y, desktop_context_x,
                          desktop_context_y, 190, 68))
        {
            i32 item = (mouse->y - desktop_context_y) / 20;
            if (item == 0)
            {
                refresh_explorer();
                set_notice("AREA DE TRABALHO ATUALIZADA");
            }
            else if (item == 1)
            {
                i32 icon;
                for (icon = 0; icon < DESKTOP_ICON_COUNT; ++icon)
                {
                    desktop_icon_x[icon] = 20 + (icon / 4) * 110;
                    desktop_icon_y[icon] = 14 + (icon % 4) * 70;
                }
                set_notice("ICONES ORGANIZADOS");
            }
            else if (item == 2)
            {
                desktop_wallpaper = (desktop_wallpaper + 1u) % 4u;
                set_notice("PLANO DE FUNDO ALTERADO");
            }
        }
        desktop_context_open = 0;
        return;
    }

    for (index = app_window_count; index > 0; --index)
    {
        const u32 window_index = index - 1;
        GuiAppWindow *window = &app_windows[window_index];
        i32 button_x;
        if (window->minimized ||
            !point_in_rect(mouse->x, mouse->y, window->x, window->y,
                           window->width, window->height))
        {
            continue;
        }
        focus_window(window_index);
        window = &app_windows[app_window_count - 1];
        if (point_in_rect(mouse->x, mouse->y, window->x + 4,
                          window->y + 24, window->width - 8,
                          window->height - 28) &&
            handle_window_content_click(window, mouse))
        {
            return;
        }
        button_x = window->x + window->width - 58;
        if (point_in_rect(mouse->x, mouse->y, button_x + 38,
                          window->y + 6, 16, 14))
        {
            close_window(app_window_count - 1);
            return;
        }
        if (point_in_rect(mouse->x, mouse->y, button_x + 19,
                          window->y + 6, 16, 14))
        {
            maximize_window(window);
            return;
        }
        if (point_in_rect(mouse->x, mouse->y, button_x,
                          window->y + 6, 16, 14))
        {
            window->minimized = 1;
            focus_top_window();
            return;
        }
        if (point_in_rect(mouse->x, mouse->y, window->x + window->width - 12,
                          window->y + window->height - 12, 12, 12) &&
            !window->maximized)
        {
            window->resizing = 1;
            return;
        }
        if (point_in_rect(mouse->x, mouse->y, window->x + 4, window->y + 4,
                          window->width - 8, 20))
        {
            if (!window->maximized)
            {
                window->dragging = 1;
                window->drag_offset_x = mouse->x - window->x;
                window->drag_offset_y = mouse->y - window->y;
            }
            return;
        }
        return;
    }

    if (mouse->left_pressed)
    {
        i32 icon;
        desktop_selected_icon = -1;
        for (icon = 0; icon < DESKTOP_ICON_COUNT; ++icon)
        {
            if (point_in_rect(mouse->x, mouse->y,
                              desktop_icon_x[icon] - 28,
                              desktop_icon_y[icon] - 2,
                              105, 58))
            {
                desktop_selected_icon = icon;
                if (!mouse->double_click)
                    return;
                if (icon == 0 || icon == 1)
                {
                    explorer_computer_view = icon == 0;
                    gui_current_directory = 0;
                    open_start_app(SCREEN_EXPLORER, icon == 0);
                }
                else if (icon == 2)
                    set_notice("LIXEIRA VAZIA; EXCLUSAO DE ARQUIVOS E PERMANENTE");
                else if (icon == 3)
                    open_start_app(SCREEN_DOS_PROMPT, 0);
                else if (icon == 4)
                    open_start_app(SCREEN_CALCULATOR, 0);
                else if (icon == 5)
                    open_start_app(SCREEN_EDITOR, 0);
                else if (icon == 6)
                    open_start_app(SCREEN_GUESS_GAME, 0);
                else
                    open_start_app(SCREEN_PROGRAM_MANAGER, 0);
                return;
            }
        }
    }
}

static void handle_keys(void)
{
    GuiKeyEvent key;
    while (gui_pop_key(&key))
    {
        handle_app_key(&key);
        if (key.code == 27)
        {
            start_submenu = 0;
            if (active_window >= 0 &&
                ((u32)active_window < app_window_count) &&
                (app_windows[active_window].screen == SCREEN_SNAKE_GAME ||
                 app_windows[active_window].screen == SCREEN_MINESWEEPER ||
                 app_windows[active_window].screen == SCREEN_PONG ||
                 app_windows[active_window].screen == SCREEN_TETRIS ||
                 app_windows[active_window].screen == SCREEN_GUESS_GAME ||
                 app_windows[active_window].screen == SCREEN_DOS_PROMPT))
            {
                close_window((u32)active_window);
            }
            else
            {
                start_menu_open = 0;
                start_submenu = 0;
                desktop_context_open = 0;
            }
        }
        else if (key.code == GUI_KEY_F1)
        {
            open_window(SCREEN_HELP);
        }
        else if (key.code == GUI_KEY_F4 && key.alt && active_window >= 0)
        {
            close_window((u32)active_window);
        }
    }
}

void miniso_gui_init(void)
{
    u32 index;
    app_window_count = 0;
    active_window = -1;
    start_menu_open = 0;
    desktop_context_open = 0;
    desktop_selected_icon = -1;
    desktop_wallpaper = 0;
    for (index = 0; index < DESKTOP_ICON_COUNT; ++index)
    {
        desktop_icon_x[index] = 20 + (i32)(index / 4) * 110;
        desktop_icon_y[index] = 14 + (i32)(index % 4) * 70;
    }
    gui_current_directory = 0;
    explorer_computer_view = 0;
    explorer_computer_selection = -1;
    explorer_input_mode = 0;
    editor_new_file();
    calculator_length = 0;
    calculator_expression[0] = '\0';
    calculator_result[0] = '\0';
    refresh_explorer();
    desktop_notice[0] = '\0';
    for (index = 0; index < MAX_APP_WINDOWS; ++index)
    {
        app_windows[index].minimized = 1;
        app_windows[index].dragging = 0;
        app_windows[index].resizing = 0;
    }
    gui_initialized = 1;
}

static void draw_boot_memory_test(u32 counted_kib, u32 total_kib)
{
    const GuiColor background = {0, 0, 0, 255};
    const GuiColor text = {223, 223, 223, 255};
    const GuiColor success = {0, 255, 0, 255};
    const GuiColor bar = {0, 128, 0, 255};
    char counted_text[12];
    char extended_text[12];
    char line[48];
    u32 extended_kib = total_kib > 1024u ? total_kib - 1024u : 0;
    i32 bar_width = total_kib == 0 ? 0 :
                        (i32)(436u * counted_kib / total_kib);

    gui_clear(background);
    gui_draw_rect(126, 116, 548, 368, text);
    gui_draw_text("MINISO BIOS - POWER ON SELF TEST", 164, 146,
                  1, text);
    gui_draw_text("CPU: X86 PROTEGIDO    VIDEO: FRAMEBUFFER", 164, 174,
                  1, text);
    gui_draw_text("TESTANDO MEMORIA RAM", 164, 222, 1, text);
    gui_draw_text("BASE MEMORY: 640 KB", 164, 262, 1, text);
    unsigned_to_text(extended_kib, extended_text, sizeof(extended_text));
    copy_text(line, "EXTENDED MEMORY: ", sizeof(line));
    dos_append_text(line, sizeof(line), extended_text);
    dos_append_text(line, sizeof(line), " KB");
    gui_draw_text(line, 164, 282, 1, text);

    unsigned_to_text(counted_kib, counted_text, sizeof(counted_text));
    copy_text(line, "MEMORY TEST: ", sizeof(line));
    dos_append_text(line, sizeof(line), counted_text);
    dos_append_text(line, sizeof(line), " KB");
    gui_fill_rect(160, 310, 476, 24, background);
    gui_draw_text(line, 164, 318, 1, success);
    gui_fill_rect(164, 362, 440, 16, COLOR_DARK);
    gui_draw_bevel(164, 362, 440, 16, 1);
    if (bar_width > 0)
        gui_fill_rect(166, 364, bar_width, 12, bar);
    gui_draw_text(counted_kib == total_kib ?
                      "MEMORY TEST COMPLETE - OK" :
                      "PLEASE WAIT...",
                  164, 400, 1, text);
    gui_present(0);
}

void miniso_gui_boot(u32 detected_memory_kib)
{
    u32 counted_kib = 0;
    u32 step;

    if (!gui_initialized)
        return;
    gui_sound_post();
    step = detected_memory_kib / 48u;
    if (detected_memory_kib % 48u != 0)
        ++step;
    if (step == 0)
        step = 1;

    for (;;)
    {
        u32 frame_tick;
        draw_boot_memory_test(counted_kib, detected_memory_kib);
        if (counted_kib >= detected_memory_kib)
            break;
        frame_tick = gui_get_ticks_ms();
        while ((u32)(gui_get_ticks_ms() - frame_tick) < 20u)
            __asm__ volatile ("sti; hlt" : : : "memory");
        if (detected_memory_kib - counted_kib <= step)
            counted_kib = detected_memory_kib;
        else
            counted_kib += step;
    }

    gui_sound_startup();
}

void miniso_gui_run(void)
{
    if (!gui_initialized)
    {
        miniso_gui_init();
    }

    for (;;)
    {
        GuiMouseState mouse;
        GuiColor wallpaper = COLOR_DESKTOP;
        u32 index;

        user_apps_reap();
        gui_mouse_poll(&mouse);
        handle_keys();
        handle_mouse(&mouse);

        if (desktop_wallpaper == 1)
            wallpaper = (GuiColor){0, 96, 128, 255};
        else if (desktop_wallpaper == 2)
            wallpaper = (GuiColor){0, 96, 0, 255};
        else if (desktop_wallpaper == 3)
            wallpaper = (GuiColor){64, 64, 128, 255};
        gui_clear(wallpaper);
        draw_desktop_icons();
        for (index = 0; index < app_window_count; ++index)
        {
            draw_window(&app_windows[index],
                        (i32)index == active_window);
        }
        draw_taskbar();
        if (start_menu_open)
        {
            draw_start_menu(mouse.x, mouse.y);
        }
        if (desktop_context_open)
        {
            draw_desktop_context_menu();
        }
        if (desktop_notice[0] != '\0' &&
            (i32)(desktop_notice_until - gui_get_ticks_ms()) > 0)
        {
            gui_fill_rect(8, GUI_HEIGHT - TASKBAR_HEIGHT - 27,
                          gui_text_width(desktop_notice, 1) + 14, 20,
                          COLOR_BUTTON);
            gui_draw_bevel(8, GUI_HEIGHT - TASKBAR_HEIGHT - 27,
                           gui_text_width(desktop_notice, 1) + 14, 20, 0);
            gui_draw_text(desktop_notice, 15,
                          GUI_HEIGHT - TASKBAR_HEIGHT - 20, 1, COLOR_BLACK);
        }
        gui_present(0);
        __asm__ volatile ("sti; hlt" : : : "memory");
    }
}
