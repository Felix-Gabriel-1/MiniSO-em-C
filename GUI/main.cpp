#include <SDL2/SDL.h>
#include "Sons.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <objbase.h>
#include <wincodec.h>
#define PROCESS_HANDLE_EMPTY NULL
#else
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <strings.h>
#include <errno.h>

typedef pid_t HANDLE;
typedef unsigned long DWORD;
typedef unsigned int UINT;
typedef int BOOL;
#define PROCESS_HANDLE_EMPTY 0
#define MAX_PATH PATH_MAX
#define TRUE 1
#define FALSE 0
#define CP_ACP 0
#define CP_UTF8 65001
#define MB_ERR_INVALID_CHARS 8
#define WC_NO_BEST_FIT_CHARS 1024
#define ERROR_SUCCESS 0
#define ERROR_INVALID_NAME 123
#define ERROR_FILENAME_EXCED_RANGE 206
#define ERROR_NO_UNICODE_TRANSLATION 1113
#define ERROR_ACCESS_DENIED 5
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_ALREADY_EXISTS 183
#define ERROR_GEN_FAILURE 31

DWORD g_platformError = ERROR_SUCCESS;

void SetLastError(DWORD error)
{
    g_platformError = error;
}

DWORD GetLastError()
{
    return g_platformError;
}

const DWORD WAIT_OBJECT_0 = 0;
const DWORD WAIT_TIMEOUT = 258;
const DWORD WAIT_FAILED = 0xffffffffUL;
const DWORD INFINITE = 0xffffffffUL;
pid_t gCompletedProcess = 0;
int gCompletedProcessStatus = 0;

DWORD WaitForSingleObject(HANDLE process, DWORD timeout)
{
    int status = 0;
    pid_t result;
    do
    {
        result = waitpid(process, &status,
                         timeout == INFINITE ? 0 : WNOHANG);
    }
    while (result < 0 && errno == EINTR);
    if (result == 0)
    {
        return WAIT_TIMEOUT;
    }
    if (result < 0)
    {
        SetLastError(static_cast<DWORD>(errno));
        return WAIT_FAILED;
    }
    gCompletedProcess = result;
    gCompletedProcessStatus = status;
    return WAIT_OBJECT_0;
}

BOOL GetExitCodeProcess(HANDLE process, DWORD* exitCode)
{
    if (exitCode == NULL || process != gCompletedProcess)
    {
        SetLastError(ERROR_GEN_FAILURE);
        return FALSE;
    }
    *exitCode = WIFEXITED(gCompletedProcessStatus) ?
        static_cast<DWORD>(WEXITSTATUS(gCompletedProcessStatus)) :
        static_cast<DWORD>(128 + WTERMSIG(gCompletedProcessStatus));
    return TRUE;
}

BOOL CloseHandle(HANDLE process)
{
    if (process == gCompletedProcess)
    {
        gCompletedProcess = 0;
    }
    return TRUE;
}

BOOL TerminateProcess(HANDLE process, UINT)
{
    if (kill(process, SIGKILL) != 0)
    {
        SetLastError(static_cast<DWORD>(errno));
        return FALSE;
    }
    return TRUE;
}
#endif

#include "../DOSPROJECT/include/miniso_vfs.h"
#include <algorithm>
#include <cerrno>
#include <climits>
#include <codecvt>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <dirent.h>
#include <fstream>
#include <locale>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <utility>
#include <vector>

namespace
{
#if !defined(_WIN32)
Mix_Music* gMediaMusic = NULL;
bool gAudioReady = false;
#endif

const SDL_Color kDesktopColor = { 0, 128, 128, 255 };
const SDL_Color kButtonColor = { 192, 192, 192, 255 };
const SDL_Color kLightHighlight = { 223, 223, 223, 255 };
const SDL_Color kDarkShadow = { 128, 128, 128, 255 };
const SDL_Color kBlack = { 0, 0, 0, 255 };
const SDL_Color kWhite = { 255, 255, 255, 255 };
const SDL_Color kNavy = { 0, 0, 128, 255 };
const SDL_Color kActiveGradientEnd = { 16, 132, 208, 255 };
const SDL_Color kGreen = { 0, 255, 0, 255 };

const int kTaskbarHeight = 36;
const int kStartButtonWidth = 84;
const int kMenuItemHeight = 24;
const int kMenuWidth = 246;
const int kMenuItemCount = 17;
const int kDesktopIconCount = 14;
const int kDesktopContextMenuItemHeight = 22;
const int kDesktopContextMenuWidth = 194;
const int kDesktopContextMenuItemCount = 6;
const int kExplorerRowHeight = 22;
const int kExplorerListTop = 148;
const int kMineRows = 9;
const int kMineColumns = 9;
const int kMineCount = 10;
const int kTetrisRows = 20;
const int kTetrisColumns = 10;

int CompareCaseInsensitive(const char* left, const char* right)
{
#if defined(_WIN32)
    return _stricmp(left, right);
#else
    return strcasecmp(left, right);
#endif
}

const int kTetrominoCells[7][4][2] = {
    { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } },
    { { 1, 0 }, { 2, 0 }, { 1, 1 }, { 2, 1 } },
    { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } },
    { { 1, 0 }, { 2, 0 }, { 0, 1 }, { 1, 1 } },
    { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 2, 1 } },
    { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } },
    { { 2, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }
};
const unsigned int kGuiRamSize = 1024 * 1024;
const unsigned int kGuiSystemReserved = 20 * 1024;
const unsigned int kGuiConventionalRam = 620 * 1024;
const unsigned int kGuiUpperRam = 128 * 1024;
const unsigned int kGuiRomSize = 256 * 1024;
const unsigned int kGuiRamPageSize = 4 * 1024;
const char kManualMemoryOwner[] = "ALOCACAO MANUAL";
const char kDoomMemoryOwner[] = "CHOCOLATE DOOM";
const unsigned int kDoomRamBytes = 256 * 1024;

bool FindKernelExecutable(std::string& executablePath);
void ShowMessage(const char* title, const char* message, SDL_MessageBoxFlags flags);

enum BootStage
{
    BootBios,
    BootPost,
    BootMemoryTest,
    BootDevices,
    BootLoading,
    BootSplash
};

enum Screen
{
    ScreenDesktop,
    ScreenExplorer,
    ScreenCalculator,
    ScreenEditor,
    ScreenMemory,
    ScreenGuessGame,
    ScreenSnakeGame,
    ScreenMinesweeper,
    ScreenPong,
    ScreenTetris,
    ScreenMediaViewer,
    ScreenDefragmenter,
    ScreenTaskManager,
    ScreenHelp
};

enum ExplorerDialogMode
{
    ExplorerDialogNone,
    ExplorerDialogCreateFolder,
    ExplorerDialogCreateFile,
    ExplorerDialogRename,
    ExplorerDialogDelete
};

enum ExplorerMenu
{
    ExplorerMenuNone,
    ExplorerMenuFile,
    ExplorerMenuEdit,
    ExplorerMenuView,
    ExplorerMenuTools,
    ExplorerMenuHelp
};

enum ExplorerViewMode
{
    ExplorerViewLargeIcons,
    ExplorerViewSmallIcons,
    ExplorerViewList,
    ExplorerViewDetails
};

struct AppWindow
{
    SDL_Window* window;
    SDL_Renderer* renderer;
    Screen screen;
    Uint32 id;
    unsigned int ramBytes;
    bool dragging;
    bool resizing;
    int resizeEdges;
    int startMouseX;
    int startMouseY;
    int startWindowX;
    int startWindowY;
    int startWindowWidth;
    int startWindowHeight;
    SDL_Texture* mediaTexture;
    int mediaWidth;
    int mediaHeight;
};

struct FileEntry
{
    std::string name;
    bool directory;
    std::uint64_t size;
    bool drive;
    bool virtualDrive;
};

struct MemoryBlock
{
    unsigned int address;
    unsigned int size;
    int area;
    std::string owner;
    std::vector<unsigned char> backing;
};

struct Glyph
{
    unsigned char character;
    std::uint8_t rows[7];
};

// Caracteres ASCII + códigos Latin-1 em maiúsculo para suportar nomes de pastas em português.
const Glyph kFont[] = {
    { 'A', { 14, 17, 17, 31, 17, 17, 17 } },
    { 'B', { 30, 17, 17, 30, 17, 17, 30 } },
    { 'C', { 14, 17, 16, 16, 16, 17, 14 } },
    { 'D', { 30, 17, 17, 17, 17, 17, 30 } },
    { 'E', { 31, 16, 16, 30, 16, 16, 31 } },
    { 'F', { 31, 16, 16, 30, 16, 16, 16 } },
    { 'G', { 14, 17, 16, 23, 17, 17, 15 } },
    { 'H', { 17, 17, 17, 31, 17, 17, 17 } },
    { 'I', { 14, 4, 4, 4, 4, 4, 14 } },
    { 'J', { 7, 2, 2, 2, 18, 18, 12 } },
    { 'K', { 17, 18, 20, 24, 20, 18, 17 } },
    { 'L', { 16, 16, 16, 16, 16, 16, 31 } },
    { 'M', { 17, 27, 21, 21, 17, 17, 17 } },
    { 'N', { 17, 25, 21, 19, 17, 17, 17 } },
    { 'O', { 14, 17, 17, 17, 17, 17, 14 } },
    { 'P', { 30, 17, 17, 30, 16, 16, 16 } },
    { 'Q', { 14, 17, 17, 17, 21, 18, 13 } },
    { 'R', { 30, 17, 17, 30, 20, 18, 17 } },
    { 'S', { 15, 16, 16, 14, 1, 1, 30 } },
    { 'T', { 31, 4, 4, 4, 4, 4, 4 } },
    { 'U', { 17, 17, 17, 17, 17, 17, 14 } },
    { 'V', { 17, 17, 17, 17, 17, 10, 4 } },
    { 'W', { 17, 17, 17, 21, 21, 21, 10 } },
    { 'X', { 17, 17, 10, 4, 10, 17, 17 } },
    { 'Y', { 17, 17, 10, 4, 4, 4, 4 } },
    { 'Z', { 31, 1, 2, 4, 8, 16, 31 } },
    { 0xC1, { 2, 4, 14, 17, 31, 17, 17 } }, // Á
    { 0xC0, { 8, 4, 14, 17, 31, 17, 17 } }, // À
    { 0xC2, { 4, 10, 14, 17, 31, 17, 17 } }, // Â
    { 0xC3, { 13, 18, 14, 17, 31, 17, 17 } }, // Ã
    { 0xC7, { 14, 17, 16, 16, 17, 14, 4 } }, // Ç
    { 0xC9, { 2, 4, 31, 16, 30, 16, 31 } }, // É
    { 0xCA, { 4, 10, 31, 16, 30, 16, 31 } }, // Ê
    { 0xCD, { 2, 4, 14, 4, 4, 4, 14 } }, // Í
    { 0xD3, { 2, 4, 14, 17, 17, 17, 14 } }, // Ó
    { 0xD4, { 4, 10, 14, 17, 17, 17, 14 } }, // Ô
    { 0xD5, { 13, 18, 14, 17, 17, 17, 14 } }, // Õ
    { 0xDA, { 2, 4, 17, 17, 17, 17, 14 } }, // Ú
    { '0', { 14, 17, 19, 21, 25, 17, 14 } },
    { '1', { 4, 12, 4, 4, 4, 4, 14 } },
    { '2', { 14, 17, 1, 2, 4, 8, 31 } },
    { '3', { 30, 1, 1, 14, 1, 1, 30 } },
    { '4', { 2, 6, 10, 18, 31, 2, 2 } },
    { '5', { 31, 16, 16, 30, 1, 1, 30 } },
    { '6', { 14, 16, 16, 30, 17, 17, 14 } },
    { '7', { 31, 1, 2, 4, 8, 8, 8 } },
    { '8', { 14, 17, 17, 14, 17, 17, 14 } },
    { '9', { 14, 17, 17, 15, 1, 1, 14 } },
    { ':', { 0, 4, 4, 0, 4, 4, 0 } },
    { '.', { 0, 0, 0, 0, 0, 6, 6 } },
    { '-', { 0, 0, 0, 31, 0, 0, 0 } },
    { '+', { 0, 4, 4, 31, 4, 4, 0 } },
    { '*', { 0, 21, 14, 31, 14, 21, 0 } },
    { '=', { 0, 31, 0, 31, 0, 0, 0 } },
    { '_', { 0, 0, 0, 0, 0, 0, 31 } },
    { '\\', { 16, 8, 8, 4, 2, 2, 1 } },
    { '[', { 14, 8, 8, 8, 8, 8, 14 } },
    { ']', { 14, 2, 2, 2, 2, 2, 14 } },
    { '(', { 2, 4, 8, 8, 8, 4, 2 } },
    { ')', { 8, 4, 2, 2, 2, 4, 8 } },
    { ',', { 0, 0, 0, 0, 0, 4, 8 } },
    { '!', { 4, 4, 4, 4, 4, 0, 4 } },
    { '?', { 14, 17, 1, 2, 4, 0, 4 } },
    { '>', { 16, 8, 4, 2, 4, 8, 16 } },
    { '<', { 1, 2, 4, 8, 4, 2, 1 } },
    { '/', { 1, 2, 2, 4, 8, 8, 16 } },
    { '|', { 4, 4, 4, 4, 4, 4, 4 } },
    { ' ', { 0, 0, 0, 0, 0, 0, 0 } },
    { 'a', { 0, 0, 14, 1, 15, 17, 15 } },
    { 'b', { 16, 16, 30, 17, 17, 17, 30 } },
    { 'c', { 0, 0, 14, 17, 16, 17, 14 } },
    { 'd', { 1, 1, 15, 17, 17, 17, 15 } },
    { 'e', { 0, 0, 14, 17, 31, 16, 14 } },
    { 'f', { 6, 9, 8, 28, 8, 8, 8 } },
    { 'g', { 0, 0, 15, 17, 15, 1, 14 } },
    { 'h', { 16, 16, 30, 17, 17, 17, 17 } },
    { 'i', { 4, 0, 12, 4, 4, 4, 14 } },
    { 'j', { 2, 0, 6, 2, 2, 18, 12 } },
    { 'k', { 16, 16, 18, 20, 24, 20, 18 } },
    { 'l', { 12, 4, 4, 4, 4, 4, 14 } },
    { 'm', { 0, 0, 26, 21, 21, 21, 21 } },
    { 'n', { 0, 0, 30, 17, 17, 17, 17 } },
    { 'o', { 0, 0, 14, 17, 17, 17, 14 } },
    { 'p', { 0, 0, 30, 17, 30, 16, 16 } },
    { 'q', { 0, 0, 15, 17, 15, 1, 1 } },
    { 'r', { 0, 0, 22, 25, 16, 16, 16 } },
    { 's', { 0, 0, 15, 16, 14, 1, 30 } },
    { 't', { 8, 8, 28, 8, 8, 9, 6 } },
    { 'u', { 0, 0, 17, 17, 17, 19, 13 } },
    { 'v', { 0, 0, 17, 17, 17, 10, 4 } },
    { 'w', { 0, 0, 17, 17, 21, 21, 10 } },
    { 'x', { 0, 0, 17, 10, 4, 10, 17 } },
    { 'y', { 0, 0, 17, 17, 15, 1, 14 } },
    { 'z', { 0, 0, 31, 2, 4, 8, 31 } }
};

// ============================================================================
// ÍCONES PIXEL-ART DO WINDOWS 95 (16x16 e 32x32)
// ============================================================================

const char* const kSpriteWinFlag16[16] = {
    "................",
    "..........KKKK..",
    ".....KK..KFFFK..",
    "...KK..KKFFFFK..",
    "..K..KKFFKFFFK..",
    "...KKFFFFKGGGK..",
    "..K..KFFFKGGGK..",
    "...KKKFFFKGGGK..",
    "..K..KKKKKYYYK..",
    "...KKBBBBKYYYK..",
    "..K..KBBBKYYYK..",
    "...KKKBBBKYYYK..",
    "..K..KBBBKKKK...",
    "......KKKK......",
    "................",
    "................"
};

const char* const kSpriteComputer16[16] = {
    "..WWWWWWWWWW....",
    ".WLLLLLLLLLLD...",
    ".WLNNNNNNNNLD...",
    ".WLNCCCCCCCLD...",
    ".WLNCWWWWCCLD...",
    ".WLNCCCCCCCLD...",
    ".WLNNNNNNNNLD...",
    ".WLLLLLLLLGLD...",
    "..DDDDDDDDDD....",
    "....LLLLLL......",
    ".WWWWWWWWWWWWWW.",
    "WLLLLLLLLLLLLLLK",
    "WLLLLLLKKKKLLGGL",
    "WLLLLLLLLLLLLLLK",
    ".KKKKKKKKKKKKKK.",
    "................"
};

const char* const kSpriteDos16[16] = {
    "WWWWWWWWWWWWWWWW",
    "WNNNNNNNNNNNNNNK",
    "WNNNNNNNNNNNLWLK",
    "WLLLLLLLLLLLLLLK",
    "WKKKKKKKKKKKKKKK",
    "WKYYYKYYKKKKKKKL",
    "WKYKKKYYKKKKKKKL",
    "WKYYYKYYKKKKKKKL",
    "WKKKKKKKKKKKKKKL",
    "WKGGKGGGGKKKKKKL",
    "WKKKKKKKKKKKKKKL",
    "WLLLLLLLLLLLLLLK",
    ".KKKKKKKKKKKKKK.",
    "................",
    "................",
    "................"
};

const char* const kSpriteCalc16[16] = {
    "..WWWWWWWWWWW...",
    ".WLLLLLLLLLLLK..",
    ".WLDDDDDDDDDLK..",
    ".WLDGGGGGGGDLK..",
    ".WLDDDDDDDDDLK..",
    ".WLLLLLLLLLLLK..",
    ".WLWLWLWLWFFLK..",
    ".WLDDDDDDDRRLK..",
    ".WLWLWLWLWBBLK..",
    ".WLDDDDDDDNNLK..",
    ".WLWLWLWLWBBLK..",
    ".WLDDDDDDDNNLK..",
    ".WLLLLLLLLLLLK..",
    "..KKKKKKKKKKK...",
    "................",
    "................"
};

const char* const kSpriteNotepad16[16] = {
    "...K.K.K.K.K....",
    "..WCCCCCCCCCD...",
    "..WCCCCCCCCCD...",
    "..WCWWWWWWWCD...",
    "..WCWDDDDDWCD...",
    "..WCWWWWWWWCD...",
    "..WCWDDDDDWCD...",
    "..WCWWWWWWWCD...",
    "..WCWDDDDDWCD...",
    "..WCWWWWWWWCD...",
    "..WCWDDDDDWCD...",
    "..WCWWWWWWWCD...",
    "..WCCCCCCCCCD...",
    "...KKKKKKKKK....",
    "................",
    "................"
};

const char* const kSpriteMemory16[16] = {
    "................",
    "................",
    ".GGGGGGGGGGGGGG.",
    "GKKKKKKKKKKKKKKG",
    "GKLLKKKKLLKKKKLG",
    "GKLLKKKKLLKKKKLG",
    "GKKKKKKKKKKKKKKG",
    "GGGGGGGGGGGGGGGG",
    "GYYYYYYYYYYYYYYG",
    ".Y.Y.Y.Y.Y.Y.Y..",
    "................",
    "................",
    "................",
    "................",
    "................",
    "................"
};

const char* const kSpriteDefrag16[16] = {
    ".WWWWWWWWWWWWWW.",
    "WLLLLLLLLLLLLLLK",
    "WLBBBLFFFLYYYLWK",
    "WLBBBLFFFLYYYLWK",
    "WLLLLLLLLLLLLLLK",
    "WLGGGLBBBLFFFLWK",
    "WLGGGLBBBLFFFLWK",
    "WLLLLLLLLLLLLLLK",
    "WLYYYLGGGLWWWLWK",
    "WLYYYLGGGLWWWLWK",
    "WLLLLLLLLLLLLLLK",
    ".KKKKKKKKKKKKKK.",
    "................",
    "................",
    "................",
    "................"
};

const char* const kSpriteGuess16[16] = {
    "..WWWWWWWWWWW...",
    ".WYYYYYYYYYYYO..",
    ".WYYYYNNNYYYYO..",
    ".WYYYNNNNNYYYO..",
    ".WYYYNNYYNNYYO..",
    ".WYYYYYYYNNYYO..",
    ".WYYYYYYNNYYYO..",
    ".WYYYYYNNYYYYO..",
    ".WYYYYYNNYYYYO..",
    ".WYYYYYYYYYYYO..",
    ".WYYYYYNNYYYYO..",
    ".WYYYYYNNYYYYO..",
    ".WYYYYYYYYYYYO..",
    "..KKKKKKKKKKK...",
    "................",
    "................"
};

const char* const kSpriteSnake16[16] = {
    ".WWWWWWWWWWWWWW.",
    "WKKKKKKKKKKKKKKL",
    "WKKKKKKKKKKKKKKL",
    "WKKKKKKKKFFKKKKL",
    "WKKKKKKKFFFFKKKL",
    "WKKKKKKKKFFKKKKL",
    "WKKKKKKKKKKKKKKL",
    "WKKKGGGGGGGGKKKL",
    "WKKKGGGGGGGGKKKL",
    "WKKKGGKKKKKKKKKL",
    "WKKKGGGGGGKKKKKL",
    "WKKKKKKKKKKKKKKL",
    ".KKKKKKKKKKKKKK.",
    "................",
    "................",
    "................"
};

const char* const kSpriteVga16[16] = {
    ".WWWWWWWWWWWWWW.",
    "WLLLLLLLLLLLLLLK",
    "WLWWYYCCGGFFBBWK",
    "WLWWYYCCGGFFBBWK",
    "WLWWYYCCGGFFBBWK",
    "WLWWYYCCGGFFBBWK",
    "WLKKKKKKKKKKKKWK",
    "WLBBFFGGCCYYWWWK",
    "WLLLLLLLLLLLLLLK",
    ".DDDDDDDDDDDDDD.",
    ".....LLLLLL.....",
    "...KKKKKKKKKK...",
    "................",
    "................",
    "................",
    "................"
};

const char* const kSpriteHelp16[16] = {
    "...BBBBBBBBBB...",
    "..BWWWWWWWWWWK..",
    ".BBYYYYYYYYYYK..",
    ".BBYYYYNNNYYYK..",
    ".BBYYYNNYNNYYK..",
    ".BBYYYYYYNNYYK..",
    ".BBYYYYYNNYYYK..",
    ".BBYYYYNNYYYYK..",
    ".BBYYYYYYYYYYK..",
    ".BBYYYYNNYYYYK..",
    ".BBYYYYNNYYYYK..",
    ".BBYYYYYYYYYYK..",
    "..BKKKKKKKKKK...",
    "................",
    "................",
    "................"
};

const char* const kSpriteInfo16[16] = {
    "....BBBBBBBB....",
    "..BBWWWWWWWWBB..",
    ".BWWWWBBBBWWWWB.",
    ".BWWWWBBBBWWWWB.",
    "BWWWWWWWWWWWWWWB",
    "BWWWWWBBBBWWWWWB",
    "BWWWWWWBBBWWWWWB",
    "BWWWWWWBBBWWWWWB",
    "BWWWWWWBBBWWWWWB",
    "BWWWWWWBBBWWWWWB",
    ".BWWWWBBBBWWWWB.",
    ".BWWWWWWWWWWWWB.",
    "..BBWWWWWWWWBB..",
    "....BBBBBBBB....",
    "................",
    "................"
};

const char* const kSpriteShutdown16[16] = {
    "..WWWWWWWWWW....",
    ".WLLLLLLLLLLD...",
    ".WLFFFFFFFFLD...",
    ".WLFFWWWWFFLD...",
    ".WLFFWFFWFFLD...",
    ".WLFFWWWWFFLD...",
    ".WLFFFFFFFFLD...",
    ".WLLLLLLLLLLD...",
    "..DDDDDDDDDD....",
    "....LLLLLL......",
    ".WWWWWWWWWWWWWW.",
    "WLLLLLLLLLLLLLLK",
    "WLLLLLLLLLLLLLLK",
    ".KKKKKKKKKKKKKK.",
    "................",
    "................"
};

const char* const kSpriteVolume16[16] = {
    "................",
    ".......KK.......",
    "......KLK..B....",
    ".....KLLK...B...",
    "..KKKLLLK.B..B..",
    ".KLLLLLLK..B.B..",
    ".KLLLLLLK..B.B..",
    ".KLLLLLLK..B.B..",
    "..KKKLLLK.B..B..",
    ".....KLLK...B...",
    "......KLK..B....",
    ".......KK.......",
    "................",
    "................",
    "................",
    "................"
};

const char* const kSpriteFolder16[16] = {
    "................",
    "..OOOOO.........",
    ".OYYYYYOOOOOOO..",
    "OWWWWWWWWWWWWWK.",
    "OWYYYYYYYYYYYYK.",
    "OWYYYYYYYYYYYYK.",
    "OWYYYYYYYYYYYYK.",
    "OWYYYYYYYYYYYYK.",
    "OWYYYYYYYYYYYYK.",
    "OWYYYYYYYYYYYYK.",
    "OWYYYYYYYYYYYYK.",
    "OWYYYYYYYYYYYYK.",
    ".KKKKKKKKKKKKKK.",
    "................",
    "................",
    "................"
};

const char* const kSpriteFile16[16] = {
    "..DDDDDDDDD.....",
    "..DWWWWWWWDD....",
    "..DWDDDDWWLKD...",
    "..DWWWWWWKKKK...",
    "..DWDDDDDDWWK...",
    "..DWWWWWWWWWK...",
    "..DWDDDDDDDDK...",
    "..DWWWWWWWWWK...",
    "..DWDDDDDDDDK...",
    "..DWWWWWWWWWK...",
    "..DWDDDDDDWWK...",
    "..DWWWWWWWWWK...",
    "..DWWWWWWWWWK...",
    "..KKKKKKKKKKK...",
    "................",
    "................"
};

const char* const kSpriteDrive16[16] = {
    "................",
    "................",
    "...WWWWWWWWWW...",
    "..WLLLLLLLLLLD..",
    ".WLLLLLLLLLLLLD.",
    "WLLLLLLLLLLLLLLK",
    "WSSSSSSSSSSSSSSK",
    "WLLLLLLLLLLLLLLK",
    "WLLKKKKKKKKLLGGK",
    "WLLLLLLLLLLLLLLK",
    ".DDDDDDDDDDDDDK.",
    "..KKKKKKKKKKKK..",
    "................",
    "................",
    "................",
    "................"
};

const char* const kSpriteFloppy16[16] = {
    "...WWWWWWWWWW...",
    "..WLLLLLLLLLLD..",
    ".WLLLLLLLLLLLLD.",
    "WLLLLLLLLLLLLLLK",
    "WLLLLKKKKKKLLLLK",
    "WLLLKWWWWWWKLLLK",
    "WLLLKWWWWWWKLLLK",
    "WLLLKWWWWWWKLLLK",
    "WLLLLKKKKKKLLLLK",
    "WLLLLLLLLLLLLLLK",
    "WLLLLLLLLLLLLLLK",
    "WLLLKKKKKKKKLLLK",
    ".DDDDDDDDDDDDDK.",
    "..KKKKKKKKKKKK..",
    "................",
    "................"
};

const char* const kSpriteCdRom16[16] = {
    ".....WWWWWW.....",
    "...WWLLLLLLWW...",
    "..WLLLLLLLLLLW..",
    ".WLLLDDDDDDLLLW.",
    "WLLDDWWWWWWDDLLW",
    "WLDWWLLLLLLWWDLK",
    "WLWWLLLCCLLLWWLK",
    "WLWLLCCCCCCLLWLK",
    "WLWLLCCCCCCLLWLK",
    "WLWWLLLCCLLLWWLK",
    "WLDWWLLLLLLWWDLK",
    "WLLDDWWWWWWDDLLK",
    ".WLLLDDDDDDLLLK.",
    "..WLLLLLLLLLLK..",
    "...WWLLLLLLKK...",
    ".....KKKKKK....."
};

// Ícone 32x32 "Meu Computador" no estilo clássico do Windows 95
const char* const kSpriteComputer32[32] = {
    ".....WWWWWWWWWWWWWWWWWWWWWW.....",
    "....WLLLLLLLLLLLLLLLLLLLLLLD....",
    "...WLLLLLLLLLLLLLLLLLLLLLLLLD...",
    "...WLDDDDDDDDDDDDDDDDDDDDDDLD...",
    "...WLDNNNNNNNNNNNNNNNNNNNNWLD...",
    "...WLDNCCCCCCCCCCCCCCCCCCNWLD...",
    "...WLDNCWWWWWWCCCCCCCCCCCNWLD...",
    "...WLDNCWNNNNWCCCCCCCCCCCNWLD...",
    "...WLDNCWLLLLWCCWWWWCCCCCNWLD...",
    "...WLDNCWLLLLWCCWTTWCCCCCNWLD...",
    "...WLDNCWWWWWWCCWWWWCCCCCNWLD...",
    "...WLDNCCCCCCCCCCCCCCCCCCNWLD...",
    "...WLDNCCCCCCCCCCCCCCCCCCNWLD...",
    "...WLDNNNNNNNNNNNNNNNNNNNNWLD...",
    "...WLWWWWWWWWWWWWWWWWWWWWWWLD...",
    "...WLLLLLLLLLLLLLLLLLLLLLLGLD...",
    "....DDDDDDDDDDDDDDDDDDDDDDDK....",
    ".....KKKKKKKKKKKKKKKKKKKKKK.....",
    "..........WLLLLLLLLLLD..........",
    ".........WLLLLLLLLLLLLD.........",
    "........DDDDDDDDDDDDDDDD........",
    "..WWWWWWWWWWWWWWWWWWWWWWWWWWWW..",
    ".WLLLLLLLLLLLLLLLLLLLLLLLLLLLLD.",
    "WLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLK",
    "WLLDDDDDDDDDDDDDLLLKKKKKKKKLLGGK",
    "WLLWSSSSSSSSSSSLKLLLLLLLLLLLLLLK",
    "WLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLK",
    "WLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLK",
    ".DDDDDDDDDDDDDDDDDDDDDDDDDDDDDK.",
    "..KKKKKKKKKKKKKKKKKKKKKKKKKKKK..",
    "................................",
    "................................"
};

// Ícone 32x32 "Prompt do MS-DOS" no estilo clássico do Windows 95
const char* const kSpriteDos32[32] = {
    "................................",
    "..WWWWWWWWWWWWWWWWWWWWWWWWWWWW..",
    ".WLLLLLLLLLLLLLLLLLLLLLLLLLLLLK.",
    ".WLNNNNNNNNNNNNNNNNNNNNNNNNNNLK.",
    ".WLNNNNNNNNNNNNNNNNNNNNWLWLWLLK.",
    ".WLNNNNNNNNNNNNNNNNNNNNNNNNNNLK.",
    ".WLLLLLLLLLLLLLLLLLLLLLLLLLLLLK.",
    ".WLDDDDDDDDDDDDDDDDDDDDDDDDDDWK.",
    ".WLDKKKKKKKKKKKKKKKKKKKKKKKKWLK.",
    ".WLDKKKKKKKKKKKKKKKKKKKKKKKKWLK.",
    ".WLDKKYYYYYKKKYYYYYKKKKKKKKKWLK.",
    ".WLDKYYKKKYYKYYKKKYYKKKKKKKKWLK.",
    ".WLDKYYKKKKKKYYKKKKKKKKKKKKKWLK.",
    ".WLDKYYKKKKKKKYYYYYKKKKKKKKKWLK.",
    ".WLDKYYKKKKKKKKKKKYYKKKKKKKKWLK.",
    ".WLDKYYKKKYYKYYKKKYYKKKKKKKKWLK.",
    ".WLDKKYYYYYKKKYYYYYKKKKKKKKKWLK.",
    ".WLDKKKKKKKKKKKKKKKKKKKKKKKKWLK.",
    ".WLDKKKGGGKKKKGGGGGKKKKKKKKKWLK.",
    ".WLDKKGKKKKKKKKKKKKKKKKKKKKKWLK.",
    ".WLDKKKGGGKKKKKKKKKKKKKKKKKKWLK.",
    ".WLDKKKKKKKKKKKKKKKKKKKKKKKKWLK.",
    ".WLDKKKKKKKKKKKKKKKKKKKKKKKKWLK.",
    ".WLWWWWWWWWWWWWWWWWWWWWWWWWWWLK.",
    ".WLLLLLLLLLLLLLLLLLLLLLLLLLLLLK.",
    "..DDDDDDDDDDDDDDDDDDDDDDDDDDDK..",
    "...KKKKKKKKKKKKKKKKKKKKKKKKKK...",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................"
};

// Ícone 32x32 "Ajuda" (Livro amarelo com lombada azul e '?')
const char* const kSpriteHelp32[32] = {
    "........BBBBBBBBBBBBBBBB........",
    "......BBWWWWWWWWWWWWWWWWBB......",
    ".....BWWWWWWWWWWWWWWWWWWWWB.....",
    "....BWWDDDDDDDDDDDDDDDDDDWWB....",
    "....BWWYYYYYYYYYYYYYYYYYYWWB....",
    "...BBYYYYYYYYYYYYYYYYYYYYYYBK...",
    "...BBYYYYYYYYNNNNNNYYYYYYYYBK...",
    "...BBYYYYYYNNNNNNNNNNYYYYYYBK...",
    "...BBYYYYYNNNNYYYYNNNNYYYYYBK...",
    "...BBYYYYYNNNYYYYYYNNNYYYYYBK...",
    "...BBYYYYYYYYYYYYYNNNNYYYYYBK...",
    "...BBYYYYYYYYYYYYNNNNYYYYYYBK...",
    "...BBYYYYYYYYYYYNNNNYYYYYYYBK...",
    "...BBYYYYYYYYYYNNNNYYYYYYYYBK...",
    "...BBYYYYYYYYYYNNNNYYYYYYYYBK...",
    "...BBYYYYYYYYYYNNNNYYYYYYYYBK...",
    "...BBYYYYYYYYYYYYYYYYYYYYYYBK...",
    "...BBYYYYYYYYYYNNNNYYYYYYYYBK...",
    "...BBYYYYYYYYYYNNNNYYYYYYYYBK...",
    "...BBYYYYYYYYYYNNNNYYYYYYYYBK...",
    "...BBYYYYYYYYYYYYYYYYYYYYYYBK...",
    "...BBYYYYYYYYYYYYYYYYYYYYYYBK...",
    "...BBYYYYYYYYYYYYYYYYYYYYYYBK...",
    "...BBYYYYYYYYYYYYYYYYYYYYYYBK...",
    "....BBOOOOOOOOOOOOOOOOOOOOBK....",
    ".....BBBBBBBBBBBBBBBBBBBBBK.....",
    "......KKKKKKKKKKKKKKKKKKKK......",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................"
};

enum MenuCommand
{
    MenuNone,
    MenuDos,
    MenuComputer,
    MenuCalculator,
    MenuEditor,
    MenuMemory,
    MenuDefragmenter,
    MenuGuessGame,
    MenuSnakeGame,
    MenuMinesweeper,
    MenuPong,
    MenuTetris,
    MenuDoom,
    MenuTaskManager,
    MenuToggleVga,
    MenuHelp,
    MenuAbout,
    MenuShutdown
};

struct Desktop
{
    SDL_Window* window;
    SDL_Renderer* renderer;
    SDL_Renderer* desktopRenderer;
    bool menuOpen;
    bool running;
    bool vgaEffect;
    bool bsod;
    bool appWindowFocused;
    bool explorerDriveView;
    bool explorerVirtualView;
    ExplorerMenu explorerMenu;
    bool explorerContextMenuOpen;
    bool mediaIsAudio;
    bool mediaPlaying;
    bool editorUsesVfs;
    bool bootComplete;
    bool desktopContextMenuOpen;
    bool desktopIconDragging;
    bool desktopIconDragMoved;
    ExplorerDialogMode explorerDialogMode;
    BootStage bootStage;
    Uint32 bootStageStarted;
    unsigned int bootMemoryKb;
    unsigned int bootLoadPercent;
    HANDLE dosProcessHandle;
    DWORD dosProcessId;
    HANDLE doomProcessHandle;
    DWORD doomProcessId;
    Screen screen;
    int activeAppWindow;
    int selectedDesktopIcon;
    int desktopContextMenuTargetIcon;
    int desktopContextMenuSelection;
    int desktopContextMenuX;
    int desktopContextMenuY;
    int desktopDraggingIcon;
    int desktopIconDragOffsetX;
    int desktopIconDragOffsetY;
    int desktopIconDragStartX;
    int desktopIconDragStartY;
    int desktopIconGridRows;
    int desktopIconGridColumns;
    int desktopWallpaper;
    Uint32 selectedTaskWindowId;
    bool selectedDoomTask;
    int explorerContextMenuX;
    int explorerContextMenuY;
    ExplorerViewMode explorerViewMode;
    int explorerIconScrollOffset;
    int mediaWidth;
    int mediaHeight;
    std::string currentPath;
    std::string explorerDialogParentPath;
    std::string explorerDialogOriginalName;
    std::string explorerDialogInput;
    std::string mediaPath;
    std::string pathBeforeEditor;
    std::string status;
    std::string bsodMessage;
    std::string editorText;
    std::string editorFile;
    std::string calculatorExpression;
    std::string calculatorResult;
    std::string gameInput;
    std::string desktopNotice;
    Uint32 desktopNoticeUntil;
    std::vector<FileEntry> files;
    std::vector<std::string> explorerHistory;
    std::vector<bool> explorerHistoryVirtual;
    std::vector<AppWindow> appWindows;
    std::vector<int> virtualDiskBlocks;
    std::vector<int> virtualDiskTarget;
    std::vector<std::string> virtualDiskFiles;
    std::vector<SDL_Point> desktopIconPositions;
    std::vector<MemoryBlock> memoryBlocks;
    std::vector<SDL_Point> snakeBody;
    bool mines[kMineRows][kMineColumns];
    bool mineRevealed[kMineRows][kMineColumns];
    bool mineFlagged[kMineRows][kMineColumns];
    int mineAdjacent[kMineRows][kMineColumns];
    int mineRevealedCount;
    bool mineFieldInitialized;
    bool mineGameOver;
    int pongPlayerY;
    int pongComputerY;
    int pongBallX;
    int pongBallY;
    int pongBallDx;
    int pongBallDy;
    int pongPlayerScore;
    int pongComputerScore;
    Uint32 pongLastStep;
    int tetrisBoard[kTetrisRows][kTetrisColumns];
    int tetrisPiece;
    int tetrisRotation;
    int tetrisX;
    int tetrisY;
    int tetrisScore;
    int tetrisLines;
    bool tetrisGameOver;
    Uint32 tetrisLastStep;
    int selectedFile;
    int fileScroll;
    int snakeX;
    int snakeY;
    int foodX;
    int foodY;
    int snakeDx;
    int snakeDy;
    int snakeScore;
    Uint32 snakeLastStep;
    int guessNumber;
    int guessCount;
    bool guessWon;
    int defragProgress;
    Uint32 defragLastStep;
    bool defragRunning;
};

bool OpenAppWindow(Desktop& desktop, Screen screen);
bool HasAppWindow(const Desktop& desktop, Screen screen);
bool LaunchDosMode(Desktop& desktop);
bool RefreshAppMemoryForScreen(Desktop& desktop, Screen screen);
void RefreshExplorer(Desktop& desktop);
void FocusDosConsole(DWORD processId);
const char* ScreenTitle(Screen screen);
std::string FileExtension(const std::string& path);
bool IsAudioFileExtension(const std::string& extension);
bool IsImageFileExtension(const std::string& extension);
void OpenMediaFile(Desktop& desktop, const std::string& path, bool audio);

// Converte sequências UTF-8 ou Latin-1 para os códigos usados pela fonte.
unsigned char NextGlyphCode(const std::string& text, std::size_t& index)
{
    const unsigned char c = static_cast<unsigned char>(text[index]);
    if (c == 0xC3 && index + 1 < text.size())
    {
        const unsigned char next = static_cast<unsigned char>(text[index + 1]);
        if (next >= 0x80 && next <= 0xBF)
        {
            index += 2;
            unsigned char latin1 = static_cast<unsigned char>(next + 0x40);
            if (latin1 >= 0xE0 && latin1 <= 0xFE && latin1 != 0xF7)
            {
                latin1 = static_cast<unsigned char>(latin1 - 0x20);
            }
            return latin1;
        }
    }
    ++index;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7)
    {
        return static_cast<unsigned char>(c - 0x20);
    }
    return c;
}

const Glyph* FindGlyph(unsigned char character)
{
    for (std::size_t i = 0; i < sizeof(kFont) / sizeof(kFont[0]); ++i)
    {
        if (kFont[i].character == character)
        {
            return &kFont[i];
        }
    }
    static const Glyph fallback = { '?', { 14, 17, 1, 2, 4, 0, 4 } };
    return &fallback;
}

void SetColor(SDL_Renderer* renderer, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

void FillRect(SDL_Renderer* renderer, int x, int y, int width, int height,
              SDL_Color color)
{
    if (width <= 0 || height <= 0)
    {
        return;
    }
    SDL_Rect rect = { x, y, width, height };
    SetColor(renderer, color);
    SDL_RenderFillRect(renderer, &rect);
}

void DrawRect(SDL_Renderer* renderer, int x, int y, int width, int height,
              SDL_Color color)
{
    if (width <= 0 || height <= 0)
    {
        return;
    }
    SDL_Rect rect = { x, y, width, height };
    SetColor(renderer, color);
    SDL_RenderDrawRect(renderer, &rect);
}

void DrawDottedRect(SDL_Renderer* renderer, int x, int y, int width, int height,
                    SDL_Color color)
{
    if (width <= 1 || height <= 1)
    {
        return;
    }
    SetColor(renderer, color);
    for (int px = x; px < x + width; px += 2)
    {
        SDL_RenderDrawPoint(renderer, px, y);
        SDL_RenderDrawPoint(renderer, px, y + height - 1);
    }
    for (int py = y; py < y + height; py += 2)
    {
        SDL_RenderDrawPoint(renderer, x, py);
        SDL_RenderDrawPoint(renderer, x + width - 1, py);
    }
}

void FillCheckerboard(SDL_Renderer* renderer, int x, int y, int width, int height,
                      SDL_Color colorA, SDL_Color colorB)
{
    for (int py = 0; py < height; ++py)
    {
        for (int px = 0; px < width; ++px)
        {
            SetColor(renderer, ((px + py) & 1) == 0 ? colorA : colorB);
            SDL_RenderDrawPoint(renderer, x + px, y + py);
        }
    }
}

void DrawBevel(SDL_Renderer* renderer, int x, int y, int width, int height,
               bool pressed)
{
    // Borda chanfrada autêntica do Windows 95: anel externo branco/preto e
    // anel interno cinza-claro/cinza-escuro, invertidos quando pressionado.
    const SDL_Color outerLight = pressed ? kBlack : kWhite;
    const SDL_Color outerDark = pressed ? kWhite : kBlack;
    SetColor(renderer, outerLight);
    SDL_RenderDrawLine(renderer, x, y, x + width - 1, y);
    SDL_RenderDrawLine(renderer, x, y, x, y + height - 1);
    SetColor(renderer, outerDark);
    SDL_RenderDrawLine(renderer, x, y + height - 1, x + width - 1, y + height - 1);
    SDL_RenderDrawLine(renderer, x + width - 1, y, x + width - 1, y + height - 1);

    if (width >= 4 && height >= 4)
    {
        const SDL_Color innerLight = pressed ? kDarkShadow : kLightHighlight;
        const SDL_Color innerDark = pressed ? kLightHighlight : kDarkShadow;
        SetColor(renderer, innerLight);
        SDL_RenderDrawLine(renderer, x + 1, y + 1, x + width - 2, y + 1);
        SDL_RenderDrawLine(renderer, x + 1, y + 1, x + 1, y + height - 2);
        SetColor(renderer, innerDark);
        SDL_RenderDrawLine(renderer, x + 1, y + height - 2, x + width - 2, y + height - 2);
        SDL_RenderDrawLine(renderer, x + width - 2, y + 1, x + width - 2, y + height - 2);
    }
}

void DrawThinBevel(SDL_Renderer* renderer, int x, int y, int width, int height,
                   bool pressed)
{
    const SDL_Color topLeft = pressed ? kDarkShadow : kWhite;
    const SDL_Color bottomRight = pressed ? kWhite : kDarkShadow;
    SetColor(renderer, topLeft);
    SDL_RenderDrawLine(renderer, x, y, x + width - 1, y);
    SDL_RenderDrawLine(renderer, x, y, x, y + height - 1);
    SetColor(renderer, bottomRight);
    SDL_RenderDrawLine(renderer, x, y + height - 1, x + width - 1, y + height - 1);
    SDL_RenderDrawLine(renderer, x + width - 1, y, x + width - 1, y + height - 1);
}

bool SpritePaletteColor(char code, SDL_Color& color)
{
    switch (code)
    {
    case 'K': color = SDL_Color{ 0, 0, 0, 255 }; return true;
    case 'D': color = SDL_Color{ 128, 128, 128, 255 }; return true;
    case 'L': color = SDL_Color{ 192, 192, 192, 255 }; return true;
    case 'S': color = SDL_Color{ 223, 223, 223, 255 }; return true;
    case 'W': color = SDL_Color{ 255, 255, 255, 255 }; return true;
    case 'N': color = SDL_Color{ 0, 0, 128, 255 }; return true;
    case 'B': color = SDL_Color{ 0, 0, 255, 255 }; return true;
    case 'T': color = SDL_Color{ 0, 128, 128, 255 }; return true;
    case 'C': color = SDL_Color{ 0, 255, 255, 255 }; return true;
    case 'G': color = SDL_Color{ 0, 128, 0, 255 }; return true;
    case 'E': color = SDL_Color{ 0, 255, 0, 255 }; return true;
    case 'O': color = SDL_Color{ 128, 128, 0, 255 }; return true;
    case 'Y': color = SDL_Color{ 255, 255, 0, 255 }; return true;
    case 'R': color = SDL_Color{ 128, 0, 0, 255 }; return true;
    case 'F': color = SDL_Color{ 255, 0, 0, 255 }; return true;
    case 'P': color = SDL_Color{ 128, 0, 128, 255 }; return true;
    default: return false;
    }
}

void DrawSprite(SDL_Renderer* renderer, const char* const* rows, int width,
                int height, int x, int y, bool selectedTint)
{
    for (int py = 0; py < height; ++py)
    {
        const char* row = rows[py];
        for (int px = 0; row[px] != '\0' && px < width; ++px)
        {
            SDL_Color color;
            if (!SpritePaletteColor(row[px], color))
            {
                continue;
            }
            if (selectedTint && ((px + py) & 1) == 0)
            {
                color = kNavy;
            }
            SetColor(renderer, color);
            SDL_RenderDrawPoint(renderer, x + px, y + py);
        }
    }
}

void DrawSpriteScaled(SDL_Renderer* renderer, const char* const* rows,
                      int width, int height, int x, int y, int scale,
                      bool selectedTint)
{
    for (int py = 0; py < height; ++py)
    {
        for (int px = 0; px < width && rows[py][px] != '\0'; ++px)
        {
            SDL_Color color;
            if (!SpritePaletteColor(rows[py][px], color))
            {
                continue;
            }
            if (selectedTint && ((px + py) & 1) == 0)
            {
                color = kNavy;
            }
            FillRect(renderer, x + px * scale, y + py * scale,
                     scale, scale, color);
        }
    }
}

void DrawDesktopSprite16(SDL_Renderer* renderer, const char* const* rows,
                         int x, int y, bool selectedTint)
{
    for (int py = 0; py < 16; ++py)
    {
        for (int px = 0; px < 16; ++px)
        {
            SDL_Color color;
            if (!SpritePaletteColor(rows[py][px], color))
            {
                continue;
            }
            if (selectedTint && ((px + py) & 1) == 0)
            {
                color = kNavy;
            }
            SetColor(renderer, color);
            SDL_Rect pixel = { x + px * 2, y + py * 2, 2, 2 };
            SDL_RenderFillRect(renderer, &pixel);
        }
    }
}

void DrawText(SDL_Renderer* renderer, const std::string& text, int x, int y,
              int scale, SDL_Color color)
{
    SetColor(renderer, color);
    std::size_t index = 0;
    int cursorX = x;
    while (index < text.size())
    {
        const unsigned char code = NextGlyphCode(text, index);
        const Glyph* glyph = FindGlyph(code);
        for (int row = 0; row < 7; ++row)
        {
            for (int column = 0; column < 5; ++column)
            {
                if ((glyph->rows[row] & (1u << (4 - column))) != 0)
                {
                    SDL_Rect pixel = {
                        cursorX + column * scale,
                        y + row * scale,
                        scale,
                        scale
                    };
                    SDL_RenderFillRect(renderer, &pixel);
                }
            }
        }
        cursorX += 6 * scale;
    }
}

void DrawBoldText(SDL_Renderer* renderer, const std::string& text, int x, int y,
                  int scale, SDL_Color color)
{
    DrawText(renderer, text, x, y, scale, color);
    DrawText(renderer, text, x + 1, y, scale, color);
}

int TextWidth(const std::string& text, int scale)
{
    std::size_t index = 0;
    int count = 0;
    while (index < text.size())
    {
        NextGlyphCode(text, index);
        ++count;
    }
    return count == 0 ? 0 : count * 6 * scale - scale;
}

void DrawCenteredText(SDL_Renderer* renderer, const std::string& text, int centerX,
                      int y, int scale, SDL_Color color)
{
    DrawText(renderer, text, centerX - TextWidth(text, scale) / 2, y, scale, color);
}

void DrawScreenMiniIcon(SDL_Renderer* renderer, Screen screen, int x, int y)
{
    switch (screen)
    {
    case ScreenExplorer:
        DrawSprite(renderer, kSpriteComputer16, 16, 16, x, y, false);
        break;
    case ScreenCalculator:
        DrawSprite(renderer, kSpriteCalc16, 16, 16, x, y, false);
        break;
    case ScreenEditor:
        DrawSprite(renderer, kSpriteNotepad16, 16, 16, x, y, false);
        break;
    case ScreenMemory:
        DrawSprite(renderer, kSpriteMemory16, 16, 16, x, y, false);
        break;
    case ScreenDefragmenter:
        DrawSprite(renderer, kSpriteDefrag16, 16, 16, x, y, false);
        break;
    case ScreenGuessGame:
        DrawSprite(renderer, kSpriteGuess16, 16, 16, x, y, false);
        break;
    case ScreenSnakeGame:
        DrawSprite(renderer, kSpriteSnake16, 16, 16, x, y, false);
        break;
    case ScreenMinesweeper:
    case ScreenTetris:
        DrawSprite(renderer, kSpriteGuess16, 16, 16, x, y, false);
        break;
    case ScreenPong:
        DrawSprite(renderer, kSpriteDefrag16, 16, 16, x, y, false);
        break;
    case ScreenMediaViewer:
        DrawSprite(renderer, kSpriteFile16, 16, 16, x, y, false);
        break;
    case ScreenHelp:
        DrawSprite(renderer, kSpriteHelp16, 16, 16, x, y, false);
        break;
    case ScreenTaskManager:
        DrawSprite(renderer, kSpriteMemory16, 16, 16, x, y, false);
        break;
    case ScreenDesktop:
        DrawSprite(renderer, kSpriteWinFlag16, 16, 16, x, y, false);
        break;
    }
}

void DrawDesktopIcon(SDL_Renderer* renderer, const std::string& label, int index,
                     int x, int y, bool selected, int mouseX, int mouseY)
{
    const bool hovered = mouseX >= x && mouseX < x + 88 &&
                         mouseY >= y && mouseY < y + 78;

    const int iconX = x + (88 - 32) / 2;
    const int iconY = y + 4;
    if (index == 0)
    {
        DrawSprite(renderer, kSpriteComputer32, 32, 32, iconX, iconY, selected);
    }
    else if (index == 1)
    {
        DrawSprite(renderer, kSpriteDos32, 32, 32, iconX, iconY, selected);
    }
    else if (index == 2)
    {
        DrawSprite(renderer, kSpriteHelp32, 32, 32, iconX, iconY, selected);
    }
    else
    {
        const char* const* icon = kSpriteFile16;
        switch (index)
        {
        case 3: icon = kSpriteCalc16; break;
        case 4: icon = kSpriteNotepad16; break;
        case 5: icon = kSpriteMemory16; break;
        case 6: icon = kSpriteSnake16; break;
        case 7:
        case 9:
        case 10: icon = kSpriteGuess16; break;
        case 8:
        case 11: icon = kSpriteDefrag16; break;
        case 12: icon = kSpriteMemory16; break;
        case 13: icon = kSpriteGuess16; break;
        }
        DrawDesktopSprite16(renderer, icon, iconX, iconY, selected);
    }

    const int textW = TextWidth(label, 1) + 6;
    const int labelX = x + (88 - textW) / 2;
    const int labelY = y + 40;
    if (selected)
    {
        FillRect(renderer, labelX, labelY, textW, 13, kNavy);
        DrawDottedRect(renderer, labelX, labelY, textW, 13, SDL_Color{ 255, 255, 128, 255 });
    }
    else if (hovered)
    {
        DrawDottedRect(renderer, labelX, labelY, textW, 13, kWhite);
    }

    // Sombra sutil no texto do ícone na área de trabalho como no Windows 95.
    if (!selected)
    {
        DrawCenteredText(renderer, label, x + 45, labelY + 4, 1, kBlack);
    }
    DrawCenteredText(renderer, label, x + 44, labelY + 3, 1, kWhite);
}

const char* DesktopIconLabel(int index)
{
    const char* const labels[] = {
        "Meu Computador", "MS-DOS", "Ajuda", "Calculadora",
        "Editor de Texto", "Memoria", "Jogo da Cobra", "Campo Minado",
        "Pong", "Tetris", "Jogo Adivinha", "Desfragmentador",
        "Gerenciador", "Doom"
    };
    return index >= 0 && index < kDesktopIconCount ? labels[index] : "";
}

int DesktopIconRows(int height)
{
    return std::max(1, (height - kTaskbarHeight - 24) / 86);
}

int DesktopIconColumns(int rows)
{
    return (kDesktopIconCount + rows - 1) / rows;
}

void EnsureDesktopIconPositions(Desktop& desktop, int width, int height)
{
    const int rows = DesktopIconRows(height);
    if (desktop.desktopIconPositions.size() != kDesktopIconCount ||
        desktop.desktopIconGridRows != rows)
    {
        desktop.desktopIconPositions.clear();
        desktop.desktopIconPositions.reserve(kDesktopIconCount);
        for (int icon = 0; icon < kDesktopIconCount; ++icon)
        {
            SDL_Point position = {
                12 + (icon / rows) * 104,
                12 + (icon % rows) * 86
            };
            desktop.desktopIconPositions.push_back(position);
        }
        desktop.desktopIconGridRows = rows;
        desktop.desktopIconGridColumns = DesktopIconColumns(rows);
    }

    const int maxX = std::max(12, width - 100);
    const int maxY = std::max(12, height - kTaskbarHeight - 80);
    for (std::size_t icon = 0; icon < desktop.desktopIconPositions.size(); ++icon)
    {
        SDL_Point& position = desktop.desktopIconPositions[icon];
        position.x = std::max(12, std::min(maxX, position.x));
        position.y = std::max(12, std::min(maxY, position.y));
    }
}

void DesktopIconPosition(const Desktop& desktop, int index, int& x, int& y)
{
    if (index < 0 || index >= static_cast<int>(desktop.desktopIconPositions.size()))
    {
        x = 12;
        y = 12;
        return;
    }
    x = desktop.desktopIconPositions[index].x;
    y = desktop.desktopIconPositions[index].y;
}

MenuCommand DesktopIconCommand(int index)
{
    const MenuCommand commands[] = {
        MenuComputer, MenuDos, MenuHelp, MenuCalculator, MenuEditor,
        MenuMemory, MenuSnakeGame, MenuMinesweeper, MenuPong, MenuTetris,
        MenuGuessGame, MenuDefragmenter, MenuTaskManager, MenuDoom
    };
    return index >= 0 && index < kDesktopIconCount ? commands[index] : MenuNone;
}

SDL_Color DesktopWallpaperColor(int wallpaper)
{
    const SDL_Color colors[] = {
        { 0, 128, 128, 255 },
        { 0, 0, 128, 255 },
        { 0, 96, 0, 255 },
        { 96, 0, 96, 255 }
    };
    return colors[wallpaper % 4];
}

int FindDesktopIconAt(const Desktop& desktop, int x, int y)
{
    for (int icon = 0; icon < kDesktopIconCount; ++icon)
    {
        int iconX = 0;
        int iconY = 0;
        DesktopIconPosition(desktop, icon, iconX, iconY);
        if (x >= iconX && x < iconX + 88 &&
            y >= iconY && y < iconY + 78)
        {
            return icon;
        }
    }
    return -1;
}

void OpenDesktopContextMenu(Desktop& desktop, int x, int y, int width, int height,
                            int targetIcon)
{
    const int menuHeight = kDesktopContextMenuItemCount *
                           kDesktopContextMenuItemHeight + 2;
    desktop.menuOpen = false;
    desktop.desktopContextMenuTargetIcon = targetIcon;
    desktop.desktopContextMenuSelection = targetIcon >= 0 ? 0 : 2;
    desktop.desktopContextMenuX =
        std::max(0, std::min(x, width - kDesktopContextMenuWidth - 2));
    desktop.desktopContextMenuY = std::max(
        0, std::min(y, height - kTaskbarHeight - menuHeight - 2));
    desktop.desktopContextMenuOpen = true;
}

int MoveDesktopContextMenuSelection(const Desktop& desktop, int direction)
{
    int item = desktop.desktopContextMenuSelection;
    if (item < 0)
    {
        item = direction > 0 ? -1 : kDesktopContextMenuItemCount;
    }
    for (int attempt = 0; attempt < kDesktopContextMenuItemCount; ++attempt)
    {
        item = (item + direction + kDesktopContextMenuItemCount) %
               kDesktopContextMenuItemCount;
        if (item != 1 &&
            (item != 0 || desktop.desktopContextMenuTargetIcon >= 0))
        {
            return item;
        }
    }
    return desktop.desktopContextMenuSelection;
}

void ArrangeDesktopIcons(Desktop& desktop, int width, int height)
{
    desktop.desktopIconPositions.clear();
    desktop.desktopIconGridRows = 0;
    EnsureDesktopIconPositions(desktop, width, height);
    desktop.selectedDesktopIcon = -1;
}

void SnapDesktopIconToGrid(Desktop& desktop, int icon, int x, int y,
                           int height)
{
    const int rows = DesktopIconRows(height);
    const int columns = std::max(1, desktop.desktopIconGridColumns);
    const int targetColumn = std::max(
        0, std::min(columns - 1, (x - 12 + 52) / 104));
    const int targetRow = std::max(
        0, std::min(rows - 1, (y - 12 + 43) / 86));
    std::vector<bool> occupied(columns * rows, false);

    for (int other = 0; other < kDesktopIconCount; ++other)
    {
        if (other == icon)
        {
            continue;
        }
        int otherX = 0;
        int otherY = 0;
        DesktopIconPosition(desktop, other, otherX, otherY);
        const int column = std::max(
            0, std::min(columns - 1, (otherX - 12 + 52) / 104));
        const int row = std::max(
            0, std::min(rows - 1, (otherY - 12 + 43) / 86));
        occupied[column * rows + row] = true;
    }

    int bestColumn = targetColumn;
    int bestRow = targetRow;
    int bestDistance = INT_MAX;
    for (int column = 0; column < columns; ++column)
    {
        for (int row = 0; row < rows; ++row)
        {
            if (occupied[column * rows + row])
            {
                continue;
            }
            const int dx = column - targetColumn;
            const int dy = row - targetRow;
            const int distance = dx * dx + dy * dy;
            if (distance < bestDistance)
            {
                bestColumn = column;
                bestRow = row;
                bestDistance = distance;
            }
        }
    }

    desktop.desktopIconPositions[icon].x = 12 + bestColumn * 104;
    desktop.desktopIconPositions[icon].y = 12 + bestRow * 86;
    desktop.selectedDesktopIcon = icon;
}

void SetDesktopNotice(Desktop& desktop, const std::string& message)
{
    desktop.desktopNotice = message;
    desktop.desktopNoticeUntil = SDL_GetTicks() + 1800;
}

void DrawDesktopContextMenu(Desktop& desktop, int mouseX, int mouseY)
{
    const int x = desktop.desktopContextMenuX;
    const int y = desktop.desktopContextMenuY;
    const int itemHeight = kDesktopContextMenuItemHeight;
    const int height = kDesktopContextMenuItemCount * itemHeight + 2;
    const char* const labels[] = {
        "Abrir", "", "Organizar icones", "Atualizar",
        "Cor do plano de fundo", "Propriedades"
    };
    FillRect(desktop.renderer, x, y, kDesktopContextMenuWidth, height, kButtonColor);
    DrawBevel(desktop.renderer, x, y, kDesktopContextMenuWidth, height, false);

    for (int item = 0; item < kDesktopContextMenuItemCount; ++item)
    {
        const int itemY = y + 1 + item * itemHeight;
        if (item == 1)
        {
            SetColor(desktop.renderer, kDarkShadow);
            SDL_RenderDrawLine(desktop.renderer, x + 5, itemY + itemHeight / 2,
                               x + kDesktopContextMenuWidth - 6,
                               itemY + itemHeight / 2);
            SetColor(desktop.renderer, kWhite);
            SDL_RenderDrawLine(desktop.renderer, x + 5, itemY + itemHeight / 2 + 1,
                               x + kDesktopContextMenuWidth - 6,
                               itemY + itemHeight / 2 + 1);
            continue;
        }

        const bool disabled = item == 0 &&
                              desktop.desktopContextMenuTargetIcon < 0;
        const bool hovered = !disabled &&
            ((mouseX >= x + 2 && mouseX < x + kDesktopContextMenuWidth - 2 &&
              mouseY >= itemY && mouseY < itemY + itemHeight) ||
             desktop.desktopContextMenuSelection == item);
        if (hovered)
        {
            FillRect(desktop.renderer, x + 2, itemY,
                     kDesktopContextMenuWidth - 4, itemHeight, kNavy);
        }
        DrawText(desktop.renderer, labels[item], x + 12, itemY + 7, 1,
                 disabled ? kDarkShadow : hovered ? kWhite : kBlack);
    }
}

void LaunchDesktopIcon(Desktop& desktop, int index);

void ExecuteDesktopContextAction(Desktop& desktop, int item)
{
    const int targetIcon = desktop.desktopContextMenuTargetIcon;
    desktop.desktopContextMenuOpen = false;
    desktop.desktopContextMenuTargetIcon = -1;
    desktop.desktopContextMenuSelection = -1;
    switch (item)
    {
    case 0:
        if (targetIcon >= 0)
        {
            LaunchDesktopIcon(desktop, targetIcon);
        }
        break;
    case 2:
    {
        int width = 0;
        int height = 0;
        SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
        ArrangeDesktopIcons(desktop, width, height);
        SetDesktopNotice(desktop, "ICONES ORGANIZADOS");
        break;
    }
    case 3:
        desktop.selectedDesktopIcon = -1;
        SetDesktopNotice(desktop, "AREA DE TRABALHO ATUALIZADA");
        break;
    case 4:
        desktop.desktopWallpaper = (desktop.desktopWallpaper + 1) % 4;
        SetDesktopNotice(desktop, "PLANO DE FUNDO ALTERADO");
        break;
    case 5:
        ShowMessage("Propriedades da area de trabalho",
                    "MiniSO 95 | 14 atalhos de aplicativos\n"
                    "Clique duplo: abrir | Arraste: mover e organizar\n"
                    "Botao direito: opcoes da area de trabalho\n"
                    "Setas e Enter: navegar e abrir atalhos.",
                    SDL_MESSAGEBOX_INFORMATION);
        break;
    default:
        break;
    }
}

void UpdateDesktopIconDrag(Desktop& desktop, int mouseX, int mouseY,
                           int width, int height)
{
    if (!desktop.desktopIconDragging ||
        desktop.desktopDraggingIcon < 0 ||
        desktop.desktopDraggingIcon >= kDesktopIconCount)
    {
        return;
    }
    if (std::abs(mouseX - desktop.desktopIconDragStartX) > 4 ||
        std::abs(mouseY - desktop.desktopIconDragStartY) > 4)
    {
        desktop.desktopIconDragMoved = true;
    }
    if (!desktop.desktopIconDragMoved)
    {
        return;
    }
    const int maxX = std::max(12, width - 100);
    const int maxY = std::max(12, height - kTaskbarHeight - 80);
    SDL_Point& position = desktop.desktopIconPositions[
        desktop.desktopDraggingIcon];
    position.x = std::max(12, std::min(maxX, mouseX - desktop.desktopIconDragOffsetX));
    position.y = std::max(12, std::min(maxY, mouseY - desktop.desktopIconDragOffsetY));
}

void FinishDesktopIconDrag(Desktop& desktop, int height)
{
    if (!desktop.desktopIconDragging)
    {
        return;
    }
    if (desktop.desktopIconDragMoved)
    {
        const int icon = desktop.desktopDraggingIcon;
        const SDL_Point position = desktop.desktopIconPositions[icon];
        SnapDesktopIconToGrid(desktop, icon, position.x, position.y, height);
    }
    desktop.desktopIconDragging = false;
    desktop.desktopIconDragMoved = false;
    desktop.desktopDraggingIcon = -1;
}

void DrawTaskbar(const Desktop& desktop, int width, int height, const char* timeText)
{
    SDL_Renderer* renderer = desktop.renderer;
    const int top = height - kTaskbarHeight;
    FillRect(renderer, 0, top, width, kTaskbarHeight, kButtonColor);
    SetColor(renderer, kLightHighlight);
    SDL_RenderDrawLine(renderer, 0, top, width - 1, top);
    SetColor(renderer, kWhite);
    SDL_RenderDrawLine(renderer, 0, top + 1, width - 1, top + 1);

    const bool startPressed = desktop.menuOpen;
    const int offset = startPressed ? 1 : 0;
    FillRect(renderer, 4, top + 5, kStartButtonWidth, kTaskbarHeight - 9, kButtonColor);
    DrawBevel(renderer, 4, top + 5, kStartButtonWidth, kTaskbarHeight - 9, startPressed);
    if (startPressed)
    {
        DrawDottedRect(renderer, 8, top + 8, kStartButtonWidth - 8,
                       kTaskbarHeight - 15, kBlack);
    }
    DrawSprite(renderer, kSpriteWinFlag16, 16, 16, 9 + offset, top + 10 + offset, false);
    DrawBoldText(renderer, "Iniciar", 29 + offset, top + 14 + offset, 1, kBlack);

    // Separador vertical gravado após o botão Iniciar
    SetColor(renderer, kDarkShadow);
    SDL_RenderDrawLine(renderer, 93, top + 6, 93, height - 6);
    SetColor(renderer, kWhite);
    SDL_RenderDrawLine(renderer, 94, top + 6, 94, height - 6);

    const int trayWidth = 84;
    const int trayX = width - trayWidth - 5;
    const int appButtonWidth = 132;
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        const int x = 99 + static_cast<int>(i) * (appButtonWidth + 4);
        if (x + appButtonWidth >= trayX - 6)
        {
            break;
        }
        const bool isFocused =
            (SDL_GetWindowFlags(desktop.appWindows[i].window) & SDL_WINDOW_INPUT_FOCUS) != 0 &&
            (SDL_GetWindowFlags(desktop.appWindows[i].window) & SDL_WINDOW_MINIMIZED) == 0;
        const int btnOffset = isFocused ? 1 : 0;
        if (isFocused)
        {
            FillCheckerboard(renderer, x + 2, top + 7, appButtonWidth - 4,
                             kTaskbarHeight - 13, kButtonColor, kWhite);
        }
        else
        {
            FillRect(renderer, x, top + 5, appButtonWidth, kTaskbarHeight - 9, kButtonColor);
        }
        DrawBevel(renderer, x, top + 5, appButtonWidth, kTaskbarHeight - 9, isFocused);
        DrawScreenMiniIcon(renderer, desktop.appWindows[i].screen,
                           x + 6 + btnOffset, top + 10 + btnOffset);
        std::string title = ScreenTitle(desktop.appWindows[i].screen);
        if (title.size() > 16)
        {
            title.resize(16);
        }
        if (isFocused)
        {
            DrawBoldText(renderer, title, x + 25 + btnOffset,
                         top + 14 + btnOffset, 1, kBlack);
        }
        else
        {
            DrawText(renderer, title, x + 25, top + 14, 1, kBlack);
        }
    }

    // Área de notificação (System Tray) afundada com ícone de volume + relógio
    FillRect(renderer, trayX, top + 5, trayWidth, kTaskbarHeight - 9, kButtonColor);
    DrawThinBevel(renderer, trayX, top + 5, trayWidth, kTaskbarHeight - 9, true);
    DrawSprite(renderer,
               desktop.dosProcessHandle != PROCESS_HANDLE_EMPTY ?
                   kSpriteDos16 : kSpriteVolume16,
               16, 16, trayX + 6, top + 10, false);
    const std::string clock(timeText);
    DrawText(renderer, clock, trayX + 28, top + 14, 1, kBlack);
}

void DrawMenuIcon(SDL_Renderer* renderer, int index, int x, int y)
{
    switch (index)
    {
    case 0: DrawSprite(renderer, kSpriteDos16, 16, 16, x, y, false); break;
    case 1: DrawSprite(renderer, kSpriteComputer16, 16, 16, x, y, false); break;
    case 2: DrawSprite(renderer, kSpriteCalc16, 16, 16, x, y, false); break;
    case 3: DrawSprite(renderer, kSpriteNotepad16, 16, 16, x, y, false); break;
    case 4: DrawSprite(renderer, kSpriteMemory16, 16, 16, x, y, false); break;
    case 5: DrawSprite(renderer, kSpriteDefrag16, 16, 16, x, y, false); break;
    case 6: DrawSprite(renderer, kSpriteGuess16, 16, 16, x, y, false); break;
    case 7: DrawSprite(renderer, kSpriteSnake16, 16, 16, x, y, false); break;
    case 8: DrawSprite(renderer, kSpriteGuess16, 16, 16, x, y, false); break;
    case 9: DrawSprite(renderer, kSpriteDefrag16, 16, 16, x, y, false); break;
    case 10: DrawSprite(renderer, kSpriteSnake16, 16, 16, x, y, false); break;
    case 11: DrawSprite(renderer, kSpriteGuess16, 16, 16, x, y, false); break;
    case 12: DrawSprite(renderer, kSpriteMemory16, 16, 16, x, y, false); break;
    case 13: DrawSprite(renderer, kSpriteVga16, 16, 16, x, y, false); break;
    case 14: DrawSprite(renderer, kSpriteHelp16, 16, 16, x, y, false); break;
    case 15: DrawSprite(renderer, kSpriteInfo16, 16, 16, x, y, false); break;
    case 16: DrawSprite(renderer, kSpriteShutdown16, 16, 16, x, y, false); break;
    default: break;
    }
}

// Desenha texto rotacionado 90 graus anti-horário para a barra lateral "MINISO 95".
void DrawVerticalSidebarText(SDL_Renderer* renderer, const std::string& text,
                             int x, int bottomY, int scale, SDL_Color color,
                             bool bold)
{
    SetColor(renderer, color);
    std::size_t index = 0;
    int cursorY = bottomY;
    while (index < text.size())
    {
        const unsigned char code = NextGlyphCode(text, index);
        const Glyph* glyph = FindGlyph(code);
        for (int row = 0; row < 7; ++row)
        {
            for (int column = 0; column < 5; ++column)
            {
                if ((glyph->rows[row] & (1u << (4 - column))) != 0)
                {
                    SDL_Rect pixel = {
                        x + row * scale,
                        cursorY - column * scale,
                        scale,
                        scale
                    };
                    SDL_RenderFillRect(renderer, &pixel);
                    if (bold)
                    {
                        pixel.y -= 1;
                        SDL_RenderFillRect(renderer, &pixel);
                    }
                }
            }
        }
        cursorY -= 6 * scale;
    }
}

void DrawStartMenu(SDL_Renderer* renderer, int height, bool vgaEffect,
                   int mouseX, int mouseY)
{
    const int menuHeight = kMenuItemCount * kMenuItemHeight + 12;
    const int menuX = 4;
    const int menuY = height - kTaskbarHeight - menuHeight;
    FillRect(renderer, menuX, menuY, kMenuWidth, menuHeight, kButtonColor);
    DrawBevel(renderer, menuX, menuY, kMenuWidth, menuHeight, false);

    // Faixa vertical clássica do Menu Iniciar do Windows 95
    const int bannerWidth = 26;
    FillRect(renderer, menuX + 3, menuY + 3, bannerWidth, menuHeight - 6, kDarkShadow);
    DrawVerticalSidebarText(renderer, "MINISO", menuX + 8,
                            menuY + menuHeight - 14, 2, kButtonColor, true);
    DrawVerticalSidebarText(renderer, "95", menuX + 8,
                            menuY + menuHeight - 92, 2, kWhite, true);

    const char* items[kMenuItemCount] = {
        "Modo MS-DOS",
        "Meu Computador",
        "Calculadora",
        "Editor de Texto",
        "Visualizar Memoria",
        "Desfrag. Virtual",
        "Jogo Adivinha",
        "Jogo da Cobra",
        "Campo Minado",
        "Pong",
        "Tetris",
        "Doom",
        "Gerenciador de Tarefas",
        "",
        "Ajuda",
        "Sobre o MiniSO",
        "Desligar..."
    };

    const int contentX = menuX + 3 + bannerWidth + 1;
    const int contentWidth = kMenuWidth - (3 + bannerWidth + 4);
    for (int i = 0; i < kMenuItemCount; ++i)
    {
        const int itemY = menuY + 4 + i * kMenuItemHeight;
        const bool hovered = mouseX >= contentX && mouseX < contentX + contentWidth &&
                             mouseY >= itemY && mouseY < itemY + kMenuItemHeight - 1;
        if (hovered)
        {
            FillRect(renderer, contentX, itemY, contentWidth, kMenuItemHeight - 1, kNavy);
        }

        DrawMenuIcon(renderer, i, contentX + 6, itemY + 4);
        const SDL_Color textColor = hovered ? kWhite : kBlack;
        if (i == 12)
        {
            DrawText(renderer, vgaEffect ? "Efeito VGA: Ligado" :
                                          "Efeito VGA: Desligado",
                     contentX + 28, itemY + 8, 1, textColor);
        }
        else
        {
            DrawText(renderer, items[i], contentX + 28, itemY + 8, 1, textColor);
        }

        // Seta lateral estilo submenu nos aplicativos
        if (i >= 1 && i <= 11)
        {
            DrawText(renderer, ">", contentX + contentWidth - 12, itemY + 8, 1, textColor);
        }

        // Separadores gravados 3D entre grupos de itens
        if (i == 0 || i == 11 || i == 13 || i == 15)
        {
            const int sepY = itemY + kMenuItemHeight - 1;
            SetColor(renderer, kDarkShadow);
            SDL_RenderDrawLine(renderer, contentX + 2, sepY,
                               contentX + contentWidth - 3, sepY);
            SetColor(renderer, kWhite);
            SDL_RenderDrawLine(renderer, contentX + 2, sepY + 1,
                               contentX + contentWidth - 3, sepY + 1);
        }
    }
}

std::string JoinPath(const std::string& directory, const std::string& name)
{
    if (directory.empty() || directory[directory.size() - 1] == '/' ||
        directory[directory.size() - 1] == '\\')
    {
        return directory + name;
    }
    return directory + "/" + name;
}

std::string DirectoryParent(const std::string& path)
{
    const std::string::size_type slash = path.find_last_of("/\\");
    if (slash == std::string::npos)
    {
        return path;
    }
    if (slash == 2 && path.size() >= 3 && path[1] == ':')
    {
        return path.substr(0, 3);
    }
    if (slash == 0)
    {
        return path.substr(0, 1);
    }
    return path.substr(0, slash);
}

bool IsDirectory(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0 && (info.st_mode & S_IFDIR) != 0;
}

bool ConvertPathToWide(const std::string& source, UINT codePage, std::wstring& result)
{
#if defined(_WIN32)
    if (source.empty())
    {
        SetLastError(ERROR_INVALID_NAME);
        return false;
    }
    if (source.size() >= MAX_PATH)
    {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return false;
    }

    wchar_t buffer[MAX_PATH] = {};
    const int converted = MultiByteToWideChar(
        codePage, codePage == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0,
        source.c_str(), -1, buffer, MAX_PATH);
    if (converted == 0)
    {
        SetLastError(codePage == CP_UTF8 ? ERROR_NO_UNICODE_TRANSLATION :
                                           ERROR_INVALID_NAME);
        return false;
    }
    result.assign(buffer);
    return true;
#else
    (void)codePage;
    if (source.empty() || source.size() >= MAX_PATH)
    {
        SetLastError(source.empty() ? ERROR_INVALID_NAME :
                                     ERROR_FILENAME_EXCED_RANGE);
        return false;
    }
    try
    {
        std::wstring_convert<std::codecvt_utf8<wchar_t> > converter;
        result = converter.from_bytes(source);
    }
    catch (const std::range_error&)
    {
        SetLastError(ERROR_NO_UNICODE_TRANSLATION);
        return false;
    }
    if (result.size() >= MAX_PATH)
    {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return false;
    }
    return true;
#endif
}

bool ConvertAnsiNameToUtf8(const std::string& source, std::string& result)
{
#if defined(_WIN32)
    std::wstring wide;
    if (!ConvertPathToWide(source, CP_ACP, wide))
    {
        return false;
    }

    char buffer[MAX_PATH * 4] = {};
    const int converted = WideCharToMultiByte(
        CP_UTF8, 0, wide.c_str(), -1, buffer, sizeof(buffer), NULL, NULL);
    if (converted == 0)
    {
        SetLastError(ERROR_NO_UNICODE_TRANSLATION);
        return false;
    }
    result.assign(buffer);
    return true;
#else
    std::wstring wide;
    if (!ConvertPathToWide(source, CP_UTF8, wide))
    {
        return false;
    }
    result = source;
    return true;
#endif
}

bool ConvertUtf8ToAnsi(const std::string& source, std::string& result)
{
#if defined(_WIN32)
    std::wstring wide;
    if (!ConvertPathToWide(source, CP_UTF8, wide))
    {
        return false;
    }

    char buffer[MAX_PATH] = {};
    BOOL usedDefaultCharacter = FALSE;
    const int converted = WideCharToMultiByte(
        CP_ACP, WC_NO_BEST_FIT_CHARS, wide.c_str(), -1, buffer,
        sizeof(buffer), NULL, &usedDefaultCharacter);
    if (converted == 0 || usedDefaultCharacter)
    {
        SetLastError(ERROR_NO_UNICODE_TRANSLATION);
        return false;
    }
    result.assign(buffer);
    return true;
#else
    std::wstring wide;
    if (!ConvertPathToWide(source, CP_UTF8, wide))
    {
        return false;
    }
    result = source;
    return true;
#endif
}

bool BuildExplorerWidePath(const std::string& parentPath,
                           const std::string& name,
                           UINT nameCodePage,
                           std::wstring& result)
{
    std::wstring parent;
    std::wstring wideName;
    if (!ConvertPathToWide(parentPath, CP_ACP, parent) ||
        !ConvertPathToWide(name, nameCodePage, wideName))
    {
        return false;
    }

    if (parent.empty() || wideName.empty())
    {
        return false;
    }
    if (parent[parent.size() - 1] != L'\\' && parent[parent.size() - 1] != L'/')
    {
        parent += L'\\';
    }
    if (parent.size() + wideName.size() >= MAX_PATH)
    {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return false;
    }
    result = parent + wideName;
    return true;
}

bool ValidateExplorerName(const std::string& name, const char*& reason)
{
    if (name.empty())
    {
        reason = "O nome nao pode ficar vazio.";
        return false;
    }
    if (name == "." || name == "..")
    {
        reason = "Esse nome e reservado.";
        return false;
    }
    if (name.size() > 240)
    {
        reason = "O nome e muito longo.";
        return false;
    }
    if (name[name.size() - 1] == '.' || name[name.size() - 1] == ' ')
    {
        reason = "O nome nao pode terminar com ponto ou espaco.";
        return false;
    }

    for (std::size_t i = 0; i < name.size(); ++i)
    {
        const unsigned char character = static_cast<unsigned char>(name[i]);
        if (character < 32 || character == 127 || character == '/' ||
            character == '\\' || character == ':' || character == '*' ||
            character == '?' || character == '"' || character == '<' ||
            character == '>' || character == '|')
        {
            reason = "O nome contem um caractere invalido.";
            return false;
        }
    }
    return true;
}

bool WidePathToUtf8(const std::wstring& path, std::string& converted)
{
    try
    {
        std::wstring_convert<std::codecvt_utf8<wchar_t> > converter;
        converted = converter.to_bytes(path);
    }
    catch (const std::range_error&)
    {
        SetLastError(ERROR_NO_UNICODE_TRANSLATION);
        return false;
    }
    std::replace(converted.begin(), converted.end(), '\\', '/');
    return true;
}

#if defined(_WIN32)
bool DeleteExplorerPath(const std::wstring& path, DWORD& error)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        error = GetLastError();
        return false;
    }

    const bool isDirectory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    const bool isReparsePoint = (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    if (!isDirectory || isReparsePoint)
    {
        const BOOL removed = isDirectory ? RemoveDirectoryW(path.c_str()) :
                                           DeleteFileW(path.c_str());
        if (!removed)
        {
            error = GetLastError();
            return false;
        }
        return true;
    }

    const std::wstring pattern = path + L"\\*";
    WIN32_FIND_DATAW entry = {};
    HANDLE search = FindFirstFileW(pattern.c_str(), &entry);
    if (search == INVALID_HANDLE_VALUE)
    {
        error = GetLastError();
        return false;
    }

    do
    {
        if (wcscmp(entry.cFileName, L".") == 0 ||
            wcscmp(entry.cFileName, L"..") == 0)
        {
            continue;
        }

        std::wstring child = path;
        if (child[child.size() - 1] != L'\\' && child[child.size() - 1] != L'/')
        {
            child += L'\\';
        }
        child += entry.cFileName;
        if (child.size() >= MAX_PATH)
        {
            error = ERROR_FILENAME_EXCED_RANGE;
            FindClose(search);
            return false;
        }

        if (!DeleteExplorerPath(child, error))
        {
            FindClose(search);
            return false;
        }
    }
    while (FindNextFileW(search, &entry));

    const DWORD searchError = GetLastError();
    FindClose(search);
    if (searchError != ERROR_NO_MORE_FILES)
    {
        error = searchError;
        return false;
    }
    if (!RemoveDirectoryW(path.c_str()))
    {
        error = GetLastError();
        return false;
    }
    return true;
}
#else
bool DeleteExplorerPathUtf8(const std::string& path, DWORD& error)
{
    struct stat status;
    if (lstat(path.c_str(), &status) != 0)
    {
        error = static_cast<DWORD>(errno);
        return false;
    }
    if (!S_ISDIR(status.st_mode) || S_ISLNK(status.st_mode))
    {
        if (unlink(path.c_str()) != 0)
        {
            error = static_cast<DWORD>(errno);
            return false;
        }
        return true;
    }

    DIR* directory = opendir(path.c_str());
    if (directory == NULL)
    {
        error = static_cast<DWORD>(errno);
        return false;
    }
    errno = 0;
    struct dirent* entry;
    while ((entry = readdir(directory)) != NULL)
    {
        if (std::strcmp(entry->d_name, ".") == 0 ||
            std::strcmp(entry->d_name, "..") == 0)
        {
            errno = 0;
            continue;
        }
        const std::string child = JoinPath(path, entry->d_name);
        if (!DeleteExplorerPathUtf8(child, error))
        {
            closedir(directory);
            return false;
        }
        errno = 0;
    }
    if (errno != 0)
    {
        error = static_cast<DWORD>(errno);
        closedir(directory);
        return false;
    }
    if (closedir(directory) != 0)
    {
        error = static_cast<DWORD>(errno);
        return false;
    }
    if (rmdir(path.c_str()) != 0)
    {
        error = static_cast<DWORD>(errno);
        return false;
    }
    return true;
}

bool DeleteExplorerPath(const std::wstring& path, DWORD& error)
{
    std::string utf8Path;
    if (!WidePathToUtf8(path, utf8Path))
    {
        error = GetLastError();
        return false;
    }
    return DeleteExplorerPathUtf8(utf8Path, error);
}
#endif

bool CreateExplorerDirectory(const std::wstring& path, DWORD& error)
{
#if defined(_WIN32)
    if (!CreateDirectoryW(path.c_str(), NULL))
    {
        error = GetLastError();
        return false;
    }
#else
    std::string utf8Path;
    if (!WidePathToUtf8(path, utf8Path))
    {
        error = GetLastError();
        return false;
    }
    if (mkdir(utf8Path.c_str(), 0775) != 0)
    {
        error = static_cast<DWORD>(errno);
        return false;
    }
#endif
    return true;
}

bool CreateExplorerFile(const std::wstring& path, DWORD& error)
{
#if defined(_WIN32)
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL,
                              CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        error = GetLastError();
        return false;
    }
    if (!CloseHandle(file))
    {
        error = GetLastError();
        return false;
    }
#else
    std::string utf8Path;
    if (!WidePathToUtf8(path, utf8Path))
    {
        error = GetLastError();
        return false;
    }
    const int file = open(utf8Path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (file < 0)
    {
        error = static_cast<DWORD>(errno);
        return false;
    }
    if (close(file) != 0)
    {
        error = static_cast<DWORD>(errno);
        return false;
    }
#endif
    return true;
}

bool MoveExplorerPath(const std::wstring& source, const std::wstring& target,
                      DWORD& error)
{
#if defined(_WIN32)
    if (!MoveFileW(source.c_str(), target.c_str()))
    {
        error = GetLastError();
        return false;
    }
#else
    std::string sourcePath;
    std::string targetPath;
    if (!WidePathToUtf8(source, sourcePath) ||
        !WidePathToUtf8(target, targetPath))
    {
        error = GetLastError();
        return false;
    }
    struct stat status;
    if (lstat(targetPath.c_str(), &status) == 0)
    {
        error = ERROR_ALREADY_EXISTS;
        return false;
    }
    if (errno != ENOENT || rename(sourcePath.c_str(), targetPath.c_str()) != 0)
    {
        error = static_cast<DWORD>(errno);
        return false;
    }
#endif
    return true;
}

void CloseExplorerDialog(Desktop& desktop)
{
    desktop.explorerDialogMode = ExplorerDialogNone;
    desktop.explorerMenu = ExplorerMenuNone;
    desktop.explorerContextMenuOpen = false;
    desktop.explorerDialogParentPath.clear();
    desktop.explorerDialogOriginalName.clear();
    desktop.explorerDialogInput.clear();
    SDL_StopTextInput();
}

void BeginExplorerDialog(Desktop& desktop, ExplorerDialogMode mode)
{
    desktop.explorerMenu = ExplorerMenuNone;
    desktop.explorerContextMenuOpen = false;
    desktop.explorerDialogMode = mode;
    desktop.explorerDialogParentPath = desktop.currentPath;
    desktop.explorerDialogOriginalName.clear();
    desktop.explorerDialogInput.clear();

    if (mode == ExplorerDialogRename || mode == ExplorerDialogDelete)
    {
        if (desktop.selectedFile < 0 ||
            desktop.selectedFile >= static_cast<int>(desktop.files.size()) ||
            desktop.files[desktop.selectedFile].drive)
        {
            CloseExplorerDialog(desktop);
            desktop.status = "SELECIONE UM ARQUIVO OU PASTA";
            return;
        }

        desktop.explorerDialogOriginalName =
            desktop.files[desktop.selectedFile].name;
        if (!ConvertAnsiNameToUtf8(desktop.explorerDialogOriginalName,
                                   desktop.explorerDialogInput))
        {
            CloseExplorerDialog(desktop);
            ShowMessage("Meu Computador",
                        "Nao foi possivel converter o nome selecionado.",
                        SDL_MESSAGEBOX_WARNING);
            return;
        }
    }

    if (mode == ExplorerDialogCreateFolder ||
        mode == ExplorerDialogCreateFile || mode == ExplorerDialogRename)
    {
        SDL_StartTextInput();
    }
}

void ShowExplorerOperationError(const char* operation, DWORD error)
{
    std::ostringstream message;
    message << "Nao foi possivel " << operation
            << ". Codigo de erro: " << static_cast<unsigned long>(error) << ".";
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s (erro %lu).",
                 operation, static_cast<unsigned long>(error));
    ShowMessage("Meu Computador", message.str().c_str(), SDL_MESSAGEBOX_ERROR);
}

void SubmitExplorerDialog(Desktop& desktop)
{
    const std::string sourcePath =
        JoinPath(desktop.explorerDialogParentPath,
                 desktop.explorerDialogOriginalName);
    if (desktop.explorerDialogMode == ExplorerDialogDelete)
    {
        if (desktop.explorerVirtualView)
        {
            if (!miniso_vfs_delete(sourcePath.c_str(), 1))
            {
                ShowExplorerOperationError("excluir o item",
                                           miniso_vfs_last_error());
                return;
            }
        }
        else
        {
            std::wstring target;
            if (!BuildExplorerWidePath(desktop.explorerDialogParentPath,
                                       desktop.explorerDialogOriginalName,
                                       CP_ACP, target))
            {
                const DWORD error = GetLastError() == ERROR_SUCCESS ?
                                        ERROR_FILENAME_EXCED_RANGE : GetLastError();
                ShowExplorerOperationError("localizar o item para exclusao", error);
                return;
            }

            DWORD error = ERROR_SUCCESS;
            if (!DeleteExplorerPath(target, error))
            {
                ShowExplorerOperationError("excluir o item", error);
                return;
            }
        }

        CloseExplorerDialog(desktop);
        RefreshExplorer(desktop);
        desktop.status = "ITEM EXCLUIDO";
        return;
    }

    const char* validationReason = NULL;
    if (!ValidateExplorerName(desktop.explorerDialogInput, validationReason))
    {
        ShowMessage("Meu Computador", validationReason, SDL_MESSAGEBOX_WARNING);
        return;
    }

    const bool creatingFolder =
        desktop.explorerDialogMode == ExplorerDialogCreateFolder;
    const bool creatingFile =
        desktop.explorerDialogMode == ExplorerDialogCreateFile;
    const std::string& name = desktop.explorerDialogInput;
    if (desktop.explorerVirtualView)
    {
        std::string ansiName;
        if (creatingFolder || creatingFile)
        {
            if (!ConvertUtf8ToAnsi(name, ansiName))
            {
                ShowExplorerOperationError("converter o nome", GetLastError());
                return;
            }
            const std::string path =
                JoinPath(desktop.explorerDialogParentPath, ansiName);
            const int created = creatingFolder ?
                miniso_vfs_mkdir(path.c_str()) :
                miniso_vfs_create_file(path.c_str());
            if (!created)
            {
                ShowExplorerOperationError(creatingFolder ? "criar a pasta" :
                                                            "criar o arquivo",
                                           miniso_vfs_last_error());
                return;
            }
        }
        else
        {
            if (!ConvertUtf8ToAnsi(name, ansiName))
            {
                ShowExplorerOperationError("converter o novo nome",
                                           GetLastError());
                return;
            }
            if (!miniso_vfs_rename(sourcePath.c_str(), ansiName.c_str()))
            {
                ShowExplorerOperationError("renomear o item",
                                           miniso_vfs_last_error());
                return;
            }
        }
    }
    else if (creatingFolder || creatingFile)
    {
        std::wstring target;
        if (!BuildExplorerWidePath(desktop.explorerDialogParentPath, name,
                                   CP_UTF8, target))
        {
            const DWORD error = GetLastError() == ERROR_SUCCESS ?
                                    ERROR_FILENAME_EXCED_RANGE : GetLastError();
            ShowExplorerOperationError(creatingFolder ? "criar a pasta" :
                                                        "criar o arquivo", error);
            return;
        }
        DWORD error = ERROR_SUCCESS;
        if (creatingFolder)
        {
            if (!CreateExplorerDirectory(target, error))
            {
                ShowExplorerOperationError("criar a pasta", error);
                return;
            }
        }
        else if (!CreateExplorerFile(target, error))
        {
            ShowExplorerOperationError("criar o arquivo", error);
            return;
        }
    }
    else
    {
        std::wstring source;
        std::wstring target;
        if (!BuildExplorerWidePath(desktop.explorerDialogParentPath,
                                   desktop.explorerDialogOriginalName,
                                   CP_ACP, source) ||
            !BuildExplorerWidePath(desktop.explorerDialogParentPath, name,
                                   CP_UTF8, target))
        {
            const DWORD error = GetLastError() == ERROR_SUCCESS ?
                                    ERROR_FILENAME_EXCED_RANGE : GetLastError();
            ShowExplorerOperationError("preparar a renomeacao", error);
            return;
        }
        DWORD error = ERROR_SUCCESS;
        if (source != target && !MoveExplorerPath(source, target, error))
        {
            ShowExplorerOperationError("renomear o item", error);
            return;
        }
    }

    CloseExplorerDialog(desktop);
    RefreshExplorer(desktop);
    desktop.status = creatingFolder ? "PASTA CRIADA" :
                     creatingFile ? "ARQUIVO CRIADO" : "ITEM RENOMEADO";
}

void RefreshExplorer(Desktop& desktop)
{
    desktop.explorerMenu = ExplorerMenuNone;
    desktop.explorerContextMenuOpen = false;
    desktop.files.clear();
    desktop.selectedFile = -1;
    desktop.fileScroll = 0;
    desktop.explorerIconScrollOffset = 0;

    if (desktop.explorerDriveView)
    {
        desktop.files.push_back(FileEntry{
            "Disco Virtual (V:)", true, 0, true, true
        });
#if defined(_WIN32)
        const DWORD drives = GetLogicalDrives();
        if (drives == 0)
        {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Nao foi possivel consultar as unidades locais (erro %lu).",
                        static_cast<unsigned long>(GetLastError()));
        }
        for (int drive = 0; drive < 26; ++drive)
        {
            if ((drives & (1u << drive)) == 0)
            {
                continue;
            }
            const char letter = static_cast<char>('A' + drive);
            const std::string name = std::string(1, letter) + ":";
            const std::string root = name + "\\";
            ULARGE_INTEGER totalBytes = {};
            if (!GetDiskFreeSpaceExA(root.c_str(), NULL, &totalBytes, NULL))
            {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "Nao foi possivel consultar a unidade %s (erro %lu).",
                            root.c_str(), static_cast<unsigned long>(GetLastError()));
            }
            desktop.files.push_back(FileEntry{
                name, true, static_cast<std::uint64_t>(totalBytes.QuadPart),
                true, false
            });
        }
#else
        struct statvfs filesystemInfo;
        std::uint64_t totalBytes = 0;
        if (statvfs("/", &filesystemInfo) == 0)
        {
            totalBytes = static_cast<std::uint64_t>(filesystemInfo.f_blocks) *
                         filesystemInfo.f_frsize;
        }
        else
        {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Nao foi possivel consultar a raiz do sistema: %s.",
                        std::strerror(errno));
        }
        desktop.files.push_back(FileEntry{ "/", true, totalBytes, true, false });
#endif
        desktop.status.clear();
        return;
    }

    if (desktop.explorerVirtualView)
    {
        size_t count = 0;
        if (!miniso_vfs_list(desktop.currentPath.c_str(), NULL, 0, &count))
        {
            desktop.status = "ERRO AO LER O DISCO VIRTUAL";
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Falha ao listar VFS (erro %lu).",
                         static_cast<unsigned long>(miniso_vfs_last_error()));
            return;
        }
        std::vector<MinisoVfsEntry> entries;
        try
        {
            entries.resize(count);
        }
        catch (const std::bad_alloc&)
        {
            desktop.status = "MEMORIA INSUFICIENTE PARA LISTAR O DISCO VIRTUAL";
            return;
        }
        if (count != 0 &&
            !miniso_vfs_list(desktop.currentPath.c_str(), entries.data(),
                             entries.size(), &count))
        {
            desktop.status = "ERRO AO LER O DISCO VIRTUAL";
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Falha ao indexar VFS (erro %lu).",
                         static_cast<unsigned long>(miniso_vfs_last_error()));
            return;
        }
        for (size_t i = 0; i < count; ++i)
        {
            const bool isDirectory =
                (entries[i].attributes &
                 MINISO_VFS_ATTRIBUTE_DIRECTORY) != 0;
            desktop.files.push_back(FileEntry{
                entries[i].name, isDirectory, entries[i].size, false, false
            });
        }
        std::sort(desktop.files.begin(), desktop.files.end(),
                  [](const FileEntry& left, const FileEntry& right)
                  {
                      if (left.directory != right.directory)
                      {
                          return left.directory;
                      }
                      return CompareCaseInsensitive(left.name.c_str(),
                                                    right.name.c_str()) < 0;
                  });
        desktop.status = desktop.files.empty() ? "DISCO VIRTUAL VAZIO" : "";
        return;
    }

    errno = 0;
    DIR* directory = opendir(desktop.currentPath.c_str());
    if (directory == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Nao foi possivel abrir %s: %s",
                     desktop.currentPath.c_str(), std::strerror(errno));
        desktop.status = "ERRO AO ABRIR A PASTA";
        return;
    }

    struct dirent* entry;
    while ((entry = readdir(directory)) != NULL)
    {
        const std::string name(entry->d_name);
        if (name == "." || name == "..")
        {
            continue;
        }
        const std::string path = JoinPath(desktop.currentPath, name);
        const bool isDirectory = IsDirectory(path);
        struct stat info;
        const std::uint64_t size = !isDirectory && stat(path.c_str(), &info) == 0 &&
                                           info.st_size > 0 ?
                                       static_cast<std::uint64_t>(info.st_size) : 0;
        desktop.files.push_back(FileEntry{ name, isDirectory, size, false, false });
    }
    closedir(directory);
    std::sort(desktop.files.begin(), desktop.files.end(),
              [](const FileEntry& left, const FileEntry& right)
              {
                  if (left.directory != right.directory)
                  {
                      return left.directory;
                  }
                  return left.name < right.name;
              });
    desktop.status = desktop.files.empty() ? "PASTA VAZIA" : "";
}

int ExplorerVisibleRows(int height)
{
    return std::max(0, (height - kExplorerListTop - 40) / kExplorerRowHeight);
}

struct ExplorerGridLayout
{
    SDL_Rect viewport;
    std::vector<SDL_Rect> itemRects;
    std::vector<std::pair<int, int> > sectionHeaders;
    int contentHeight;
};

int ExplorerDriveCategory(const FileEntry& entry)
{
    if (entry.virtualDrive)
    {
        return 1;
    }
#if defined(_WIN32)
    if (!entry.name.empty())
    {
        const std::string root = entry.name.substr(0, 1) + ":\\";
        const UINT driveType = GetDriveTypeA(root.c_str());
        if (driveType == DRIVE_REMOVABLE)
        {
            return 0;
        }
        if (driveType == DRIVE_CDROM)
        {
            return 2;
        }
        if (driveType == DRIVE_REMOTE)
        {
            return 3;
        }
    }
#endif
    return 1;
}

const char* ExplorerDriveCategoryLabel(int category)
{
    switch (category)
    {
    case 0: return "Unidades de disco removivel";
    case 1: return "Discos rigidos";
    case 2: return "Unidades de CD-ROM";
    case 3: return "Unidades de rede";
    default: return "";
    }
}

const char* const* ExplorerDriveSprite(const FileEntry& entry)
{
    if (entry.virtualDrive)
    {
        return kSpriteDrive16;
    }
    const int category = ExplorerDriveCategory(entry);
    if (category == 0)
    {
        return kSpriteFloppy16;
    }
    if (category == 2)
    {
        return kSpriteCdRom16;
    }
    return kSpriteDrive16;
}

std::string ExplorerDisplayName(const FileEntry& entry)
{
    if (!entry.drive)
    {
        return entry.name;
    }
    if (entry.virtualDrive)
    {
        return "Disco Virtual (V:)";
    }
#if defined(_WIN32)
    const std::string letter = entry.name.substr(0, 1);
    switch (ExplorerDriveCategory(entry))
    {
    case 0: return "Disquete 3.5 (" + letter + ":)";
    case 2: return "CD-ROM (" + letter + ":)";
    case 3: return "Unidade de rede (" + letter + ":)";
    default: return "Disco local (" + letter + ":)";
    }
#else
    return "Sistema de arquivos (/)";
#endif
}

std::string TruncateExplorerLabel(const std::string& text, int maxWidth)
{
    const int maxCharacters = std::max(0, maxWidth / 6);
    std::vector<std::size_t> starts;
    for (std::size_t index = 0; index < text.size();)
    {
        starts.push_back(index);
        NextGlyphCode(text, index);
    }
    if (static_cast<int>(starts.size()) <= maxCharacters)
    {
        return text;
    }
    if (maxCharacters <= 3)
    {
        return text.substr(0, static_cast<std::size_t>(maxCharacters));
    }
    return text.substr(0, starts[static_cast<std::size_t>(maxCharacters - 3)]) +
           "...";
}

ExplorerGridLayout BuildExplorerGridLayout(const Desktop& desktop, int width,
                                           int height)
{
    ExplorerGridLayout layout = {};
    const int clientY = 110;
    const int clientHeight = height - clientY - 28;
    layout.viewport.x = 9;
    layout.viewport.y = clientY + 3;
    layout.viewport.w = std::max(1, width - 18);
    layout.viewport.h = std::max(1, clientHeight - 6);
    layout.itemRects.resize(desktop.files.size(), SDL_Rect{ 0, 0, 0, 0 });

    const int contentX = layout.viewport.x + 5;
    const int contentWidth = std::max(1, layout.viewport.w - 10);
    int cursorY = layout.viewport.y + 4;
    if (desktop.explorerDriveView &&
        desktop.explorerViewMode == ExplorerViewLargeIcons)
    {
        const int cellWidth = 120;
        const int cellHeight = 88;
        const int columns = std::max(1, contentWidth / cellWidth);
        for (int category = 0; category < 4; ++category)
        {
            int count = 0;
            for (std::size_t i = 0; i < desktop.files.size(); ++i)
            {
                if (ExplorerDriveCategory(desktop.files[i]) == category)
                {
                    ++count;
                }
            }
            if (count == 0)
            {
                continue;
            }

            layout.sectionHeaders.push_back(
                std::make_pair(category, cursorY));
            cursorY += 20;
            int itemInGroup = 0;
            for (std::size_t i = 0; i < desktop.files.size(); ++i)
            {
                if (ExplorerDriveCategory(desktop.files[i]) != category)
                {
                    continue;
                }
                const int column = itemInGroup % columns;
                const int row = itemInGroup / columns;
                layout.itemRects[i] = SDL_Rect{
                    contentX + column * cellWidth,
                    cursorY + row * cellHeight,
                    cellWidth - 4,
                    cellHeight - 4
                };
                ++itemInGroup;
            }
            cursorY += ((count + columns - 1) / columns) * cellHeight + 8;
        }
    }
    else if (desktop.explorerViewMode == ExplorerViewLargeIcons)
    {
        const int cellWidth = 120;
        const int cellHeight = 88;
        const int columns = std::max(1, contentWidth / cellWidth);
        for (std::size_t i = 0; i < desktop.files.size(); ++i)
        {
            const int column = static_cast<int>(i) % columns;
            const int row = static_cast<int>(i) / columns;
            layout.itemRects[i] = SDL_Rect{
                contentX + column * cellWidth,
                cursorY + row * cellHeight,
                cellWidth - 4,
                cellHeight - 4
            };
        }
        cursorY += static_cast<int>(
            (desktop.files.size() + columns - 1) / columns) * cellHeight;
    }
    else if (desktop.explorerViewMode == ExplorerViewSmallIcons)
    {
        const int cellWidth = 200;
        const int cellHeight = 24;
        const int columns = std::max(1, contentWidth / cellWidth);
        for (std::size_t i = 0; i < desktop.files.size(); ++i)
        {
            const int column = static_cast<int>(i) % columns;
            const int row = static_cast<int>(i) / columns;
            layout.itemRects[i] = SDL_Rect{
                contentX + column * cellWidth,
                cursorY + row * cellHeight,
                cellWidth - 4,
                cellHeight
            };
        }
        cursorY += static_cast<int>(
            (desktop.files.size() + columns - 1) / columns) * cellHeight;
    }
    else
    {
        const int rowHeight = 22;
        for (std::size_t i = 0; i < desktop.files.size(); ++i)
        {
            layout.itemRects[i] = SDL_Rect{
                contentX,
                cursorY + static_cast<int>(i) * rowHeight,
                contentWidth - 4,
                rowHeight
            };
        }
        cursorY += static_cast<int>(desktop.files.size()) * rowHeight;
    }

    layout.contentHeight = std::max(0, cursorY - layout.viewport.y);
    const int maxScroll = std::max(0, layout.contentHeight - layout.viewport.h);
    const int scroll = std::max(0, std::min(maxScroll,
                                            desktop.explorerIconScrollOffset));
    for (std::size_t i = 0; i < layout.itemRects.size(); ++i)
    {
        if (layout.itemRects[i].w > 0)
        {
            layout.itemRects[i].y -= scroll;
        }
    }
    for (std::size_t i = 0; i < layout.sectionHeaders.size(); ++i)
    {
        layout.sectionHeaders[i].second -= scroll;
    }
    return layout;
}

int ExplorerIconHitTest(const Desktop& desktop, int x, int y, int width,
                        int height)
{
    const ExplorerGridLayout layout =
        BuildExplorerGridLayout(desktop, width, height);
    if (x < layout.viewport.x || x >= layout.viewport.x + layout.viewport.w ||
        y < layout.viewport.y || y >= layout.viewport.y + layout.viewport.h)
    {
        return -1;
    }
    if (layout.contentHeight > layout.viewport.h &&
        x >= layout.viewport.x + layout.viewport.w - 16)
    {
        return -1;
    }
    for (std::size_t i = 0; i < layout.itemRects.size(); ++i)
    {
        const SDL_Rect& rect = layout.itemRects[i];
        if (rect.w > 0 && x >= rect.x && x < rect.x + rect.w &&
            y >= rect.y && y < rect.y + rect.h)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void OpenExplorer(Desktop& desktop)
{
    desktop.explorerMenu = ExplorerMenuNone;
    desktop.explorerViewMode = ExplorerViewLargeIcons;
    desktop.explorerIconScrollOffset = 0;
    desktop.explorerDialogMode = ExplorerDialogNone;
    desktop.currentPath.clear();
    desktop.explorerDriveView = true;
    desktop.explorerVirtualView = false;
    desktop.explorerHistory.clear();
    desktop.explorerHistoryVirtual.clear();
    desktop.screen = ScreenExplorer;
    RefreshExplorer(desktop);
}

bool OpenEditorFile(Desktop& desktop, const std::string& path)
{
    if (desktop.explorerVirtualView)
    {
        char buffer[65536];
        size_t bytesRead = 0;
        if (!miniso_vfs_read(path.c_str(), buffer, sizeof(buffer), &bytesRead))
        {
            desktop.status = miniso_vfs_last_error() ==
                                     MINISO_VFS_ERROR_INSUFFICIENT_BUFFER ?
                "ARQUIVO MAIOR QUE O LIMITE DE 64 KB" :
                "NAO FOI POSSIVEL ABRIR O ARQUIVO VIRTUAL";
            return false;
        }
        desktop.editorText.assign(buffer, bytesRead);
    }
    else
    {
        std::ifstream file(path.c_str(), std::ios::binary);
        if (!file)
        {
            desktop.status = "NAO FOI POSSIVEL ABRIR O ARQUIVO";
            return false;
        }
        file.seekg(0, std::ios::end);
        const std::streamoff fileSize = file.tellg();
        if (fileSize < 0 || fileSize > 65536)
        {
            desktop.status = "ARQUIVO MAIOR QUE O LIMITE DE 64 KB";
            return false;
        }
        file.seekg(0, std::ios::beg);
        desktop.editorText.assign(std::istreambuf_iterator<char>(file),
                                  std::istreambuf_iterator<char>());
    }
    if (desktop.editorText.find('\0') != std::string::npos)
    {
        desktop.status = "ARQUIVO BINARIO NAO PODE SER EDITADO COMO TEXTO";
        return false;
    }
    desktop.status = "CTRL+S PARA SALVAR  |  ESC PARA FECHAR";
    desktop.editorFile = path;
    desktop.editorUsesVfs = desktop.explorerVirtualView;
    desktop.pathBeforeEditor = desktop.currentPath;
    desktop.screen = ScreenEditor;
    SDL_StartTextInput();
    return true;
}

void CloseMediaPlayback(Desktop& desktop)
{
    if (desktop.mediaIsAudio)
    {
#if defined(_WIN32)
        mciSendStringA("stop MiniSOMedia", NULL, 0, NULL);
        mciSendStringA("close MiniSOMedia", NULL, 0, NULL);
#else
        Mix_HaltMusic();
        if (gMediaMusic != NULL)
        {
            Mix_FreeMusic(gMediaMusic);
            gMediaMusic = NULL;
        }
#endif
    }
    desktop.mediaIsAudio = false;
    desktop.mediaPlaying = false;
    desktop.mediaPath.clear();
    desktop.mediaWidth = 0;
    desktop.mediaHeight = 0;
}

bool LoadImageTexture(AppWindow& app, const std::string& path)
{
#if defined(_WIN32)
    std::wstring widePath;
    if (!ConvertPathToWide(path, CP_ACP, widePath))
    {
        return false;
    }

    const HRESULT comResult = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    const bool uninitializeCom = comResult == S_OK || comResult == S_FALSE;
    if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE)
    {
        SetLastError(HRESULT_CODE(comResult));
        return false;
    }

    IWICImagingFactory* factory = NULL;
    IWICBitmapDecoder* decoder = NULL;
    IWICBitmapFrameDecode* frame = NULL;
    IWICFormatConverter* converter = NULL;
    SDL_Texture* texture = NULL;
    HRESULT result = CoCreateInstance(
        CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
        IID_IWICImagingFactory, reinterpret_cast<void**>(&factory));
    if (SUCCEEDED(result))
    {
        result = factory->CreateDecoderFromFilename(
            widePath.c_str(), NULL, GENERIC_READ, WICDecodeMetadataCacheOnLoad,
            &decoder);
    }
    if (SUCCEEDED(result))
    {
        result = decoder->GetFrame(0, &frame);
    }
    if (SUCCEEDED(result))
    {
        result = factory->CreateFormatConverter(&converter);
    }
    if (SUCCEEDED(result))
    {
        result = converter->Initialize(
            frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
            NULL, 0.0, WICBitmapPaletteTypeCustom);
    }

    UINT imageWidth = 0;
    UINT imageHeight = 0;
    if (SUCCEEDED(result))
    {
        result = converter->GetSize(&imageWidth, &imageHeight);
    }
    if (SUCCEEDED(result) &&
        (imageWidth == 0 || imageHeight == 0 || imageWidth > 8192 ||
         imageHeight > 8192 ||
         static_cast<unsigned long long>(imageWidth) * imageHeight * 4 >
             256ULL * 1024 * 1024))
    {
        result = E_OUTOFMEMORY;
    }

    std::vector<unsigned char> pixels;
    if (SUCCEEDED(result))
    {
        try
        {
            pixels.resize(static_cast<std::size_t>(imageWidth) *
                          imageHeight * 4);
        }
        catch (const std::bad_alloc&)
        {
            result = E_OUTOFMEMORY;
        }
    }
    if (SUCCEEDED(result))
    {
        result = converter->CopyPixels(
            NULL, imageWidth * 4, static_cast<UINT>(pixels.size()),
            pixels.data());
    }
    if (SUCCEEDED(result))
    {
        texture = SDL_CreateTexture(app.renderer, SDL_PIXELFORMAT_BGRA32,
                                    SDL_TEXTUREACCESS_STATIC,
                                    static_cast<int>(imageWidth),
                                    static_cast<int>(imageHeight));
        if (texture == NULL ||
            SDL_UpdateTexture(texture, NULL, pixels.data(),
                              static_cast<int>(imageWidth * 4)) != 0)
        {
            if (texture != NULL)
            {
                SDL_DestroyTexture(texture);
                texture = NULL;
            }
            result = E_FAIL;
        }
    }

    if (converter != NULL) converter->Release();
    if (frame != NULL) frame->Release();
    if (decoder != NULL) decoder->Release();
    if (factory != NULL) factory->Release();
    if (uninitializeCom) CoUninitialize();
    if (FAILED(result))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Falha ao carregar imagem %s (HRESULT 0x%08lx).",
                     path.c_str(), static_cast<unsigned long>(result));
        return false;
    }

    if (app.mediaTexture != NULL)
    {
        SDL_DestroyTexture(app.mediaTexture);
    }
    app.mediaTexture = texture;
    app.mediaWidth = static_cast<int>(imageWidth);
    app.mediaHeight = static_cast<int>(imageHeight);
    return true;
#else
    SDL_Surface* image = IMG_Load(path.c_str());
    if (image == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Falha ao carregar imagem %s: %s",
                     path.c_str(), IMG_GetError());
        return false;
    }

    const int imageWidth = image->w;
    const int imageHeight = image->h;
    const unsigned long long imageBytes =
        static_cast<unsigned long long>(imageWidth) * imageHeight * 4;
    if (imageWidth <= 0 || imageHeight <= 0 || imageWidth > 8192 ||
        imageHeight > 8192 || imageBytes > 256ULL * 1024 * 1024)
    {
        SDL_FreeSurface(image);
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Imagem fora dos limites suportados: %s", path.c_str());
        return false;
    }

    SDL_Texture* texture = SDL_CreateTextureFromSurface(app.renderer, image);
    SDL_FreeSurface(image);
    if (texture == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Falha ao criar textura de %s: %s",
                     path.c_str(), SDL_GetError());
        return false;
    }

    if (app.mediaTexture != NULL)
    {
        SDL_DestroyTexture(app.mediaTexture);
    }
    app.mediaTexture = texture;
    app.mediaWidth = imageWidth;
    app.mediaHeight = imageHeight;
    return true;
#endif
}

void OpenMediaFile(Desktop& desktop, const std::string& path, bool audio)
{
    CloseMediaPlayback(desktop);
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].screen == ScreenMediaViewer &&
            desktop.appWindows[i].mediaTexture != NULL)
        {
            SDL_DestroyTexture(desktop.appWindows[i].mediaTexture);
            desktop.appWindows[i].mediaTexture = NULL;
        }
    }
    if (!OpenAppWindow(desktop, ScreenMediaViewer))
    {
        return;
    }
    desktop.mediaPath = path;
    desktop.mediaIsAudio = audio;
    desktop.mediaPlaying = false;

    if (audio)
    {
#if defined(_WIN32)
        const std::string extension = FileExtension(path);
        char command[MAX_PATH + 96];
        const int length = std::snprintf(
            command, sizeof(command), "open \"%s\" type %s alias MiniSOMedia",
            path.c_str(), extension == "mp3" ? "mpegvideo" : "waveaudio");
        MCIERROR error = length < 0 ||
                                 static_cast<std::size_t>(length) >= sizeof(command) ?
                             MCIERR_INVALID_FILE : mciSendStringA(command, NULL, 0, NULL);
        if (error == 0)
        {
            desktop.mediaIsAudio = true;
            error = mciSendStringA("play MiniSOMedia", NULL, 0, NULL);
        }
        if (error != 0)
        {
            char errorText[256] = {};
            mciGetErrorStringA(error, errorText, sizeof(errorText));
            CloseMediaPlayback(desktop);
            desktop.status = "ERRO AO REPRODUZIR O AUDIO";
            ShowMessage("Visualizador de midia", errorText,
                        SDL_MESSAGEBOX_ERROR);
            return;
        }
        desktop.mediaPlaying = true;
        desktop.status = "REPRODUZINDO  |  ESPACO: PAUSAR/RETOMAR";
#else
        if (!gAudioReady)
        {
            desktop.mediaIsAudio = false;
            desktop.status = "AUDIO INDISPONIVEL NESTE SISTEMA";
            ShowMessage("Visualizador de midia",
                        "A saida de audio SDL nao foi inicializada.",
                        SDL_MESSAGEBOX_ERROR);
            return;
        }
        gMediaMusic = Mix_LoadMUS(path.c_str());
        if (gMediaMusic == NULL || Mix_PlayMusic(gMediaMusic, 1) != 0)
        {
            const std::string audioError = Mix_GetError();
            if (gMediaMusic != NULL)
            {
                Mix_FreeMusic(gMediaMusic);
                gMediaMusic = NULL;
            }
            desktop.mediaIsAudio = false;
            desktop.status = "ERRO AO REPRODUZIR O AUDIO";
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Falha ao reproduzir %s: %s", path.c_str(),
                         audioError.c_str());
            ShowMessage("Visualizador de midia", audioError.c_str(),
                        SDL_MESSAGEBOX_ERROR);
            return;
        }
        desktop.mediaPlaying = true;
        desktop.status = "REPRODUZINDO  |  ESPACO: PAUSAR/RETOMAR";
#endif
        return;
    }

    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].screen == ScreenMediaViewer)
        {
            if (!LoadImageTexture(desktop.appWindows[i], path))
            {
                desktop.status = "FORMATO DE IMAGEM INVALIDO OU INDISPONIVEL";
                ShowMessage("Visualizador de midia",
                            "Nao foi possivel decodificar a imagem BMP, PNG ou JPEG.",
                            SDL_MESSAGEBOX_WARNING);
            }
            else
            {
                desktop.mediaWidth = desktop.appWindows[i].mediaWidth;
                desktop.mediaHeight = desktop.appWindows[i].mediaHeight;
                if (!RefreshAppMemoryForScreen(desktop, ScreenMediaViewer))
                {
                    SDL_DestroyTexture(desktop.appWindows[i].mediaTexture);
                    desktop.appWindows[i].mediaTexture = NULL;
                    desktop.mediaWidth = 0;
                    desktop.mediaHeight = 0;
                    desktop.status = "RAM INSUFICIENTE PARA ABRIR A IMAGEM";
                }
                else
                {
                    desktop.status = "IMAGEM | ESC PARA FECHAR";
                }
            }
            return;
        }
    }
}

void OpenExplorerEntry(Desktop& desktop, int index)
{
    if (index < 0 || index >= static_cast<int>(desktop.files.size()))
    {
        return;
    }
    const FileEntry& entry = desktop.files[index];
    if (desktop.explorerDriveView && entry.drive)
    {
        desktop.explorerHistory.push_back(desktop.currentPath);
        desktop.explorerHistoryVirtual.push_back(desktop.explorerVirtualView);
        if (entry.virtualDrive)
        {
            desktop.currentPath.clear();
            desktop.explorerVirtualView = true;
        }
        else
        {
#if defined(_WIN32)
            desktop.currentPath = entry.name + "\\";
#else
            desktop.currentPath = entry.name;
#endif
            desktop.explorerVirtualView = false;
        }
        desktop.explorerDriveView = false;
        RefreshExplorer(desktop);
        return;
    }
    const std::string path = JoinPath(desktop.currentPath, entry.name);
    if (entry.directory)
    {
        desktop.explorerHistory.push_back(desktop.currentPath);
        desktop.explorerHistoryVirtual.push_back(desktop.explorerVirtualView);
        desktop.currentPath = path;
        RefreshExplorer(desktop);
        return;
    }
    const std::string extension = FileExtension(entry.name);
    if (IsAudioFileExtension(extension) || IsImageFileExtension(extension))
    {
        std::string mediaPath = path;
        if (desktop.explorerVirtualView)
        {
            char absolutePath[MAX_PATH];
            if (!miniso_vfs_resolve(path.c_str(), absolutePath,
                                    sizeof(absolutePath)))
            {
                ShowExplorerOperationError("localizar o arquivo virtual",
                                           miniso_vfs_last_error());
                return;
            }
            mediaPath = absolutePath;
        }
        OpenMediaFile(desktop, mediaPath, IsAudioFileExtension(extension));
        return;
    }
    if (!OpenEditorFile(desktop, path))
    {
        ShowMessage("Meu Computador", "Nao foi possivel abrir esse arquivo.",
                    SDL_MESSAGEBOX_WARNING);
    }
}

void GoExplorerBack(Desktop& desktop)
{
    if (desktop.explorerHistory.empty())
    {
        desktop.status = "NAO HA UMA PASTA ANTERIOR";
        return;
    }
    desktop.currentPath = desktop.explorerHistory.back();
    desktop.explorerVirtualView = desktop.explorerHistoryVirtual.back();
    desktop.explorerDriveView = desktop.currentPath.empty() &&
                                !desktop.explorerVirtualView;
    desktop.explorerHistory.pop_back();
    desktop.explorerHistoryVirtual.pop_back();
    RefreshExplorer(desktop);
}

void GoExplorerUp(Desktop& desktop)
{
    if (desktop.explorerDriveView)
    {
        desktop.status = "SELECIONE UMA UNIDADE";
        return;
    }
    if (desktop.explorerVirtualView && desktop.currentPath.empty())
    {
        desktop.explorerHistory.push_back(desktop.currentPath);
        desktop.explorerHistoryVirtual.push_back(true);
        desktop.explorerVirtualView = false;
        desktop.explorerDriveView = true;
        RefreshExplorer(desktop);
        return;
    }
    if (desktop.currentPath.size() == 3 && desktop.currentPath[1] == ':' &&
        (desktop.currentPath[2] == '\\' || desktop.currentPath[2] == '/'))
    {
        desktop.explorerHistory.push_back(desktop.currentPath);
        desktop.explorerHistoryVirtual.push_back(false);
        desktop.currentPath.clear();
        desktop.explorerVirtualView = false;
        desktop.explorerDriveView = true;
        RefreshExplorer(desktop);
        return;
    }
    const std::string parent =
        desktop.explorerVirtualView &&
                desktop.currentPath.find_first_of("/\\") == std::string::npos ?
            std::string() : DirectoryParent(desktop.currentPath);
    if (parent == desktop.currentPath)
    {
        desktop.status = "VOCE JA ESTA NA RAIZ";
        return;
    }
    desktop.explorerHistory.push_back(desktop.currentPath);
    desktop.explorerHistoryVirtual.push_back(desktop.explorerVirtualView);
    desktop.currentPath = parent;
    RefreshExplorer(desktop);
}

bool SaveEditor(Desktop& desktop)
{
    if (desktop.editorFile.empty())
    {
        desktop.status = "SEM ARQUIVO PARA SALVAR";
        return false;
    }
    if (desktop.editorUsesVfs)
    {
        if (!miniso_vfs_write(desktop.editorFile.c_str(),
                              desktop.editorText.data(),
                              desktop.editorText.size()))
        {
            desktop.status = "ERRO AO SALVAR NO DISCO VIRTUAL";
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Falha ao salvar arquivo VFS (erro %lu).",
                         static_cast<unsigned long>(miniso_vfs_last_error()));
            return false;
        }
        desktop.status = "ARQUIVO VIRTUAL SALVO";
        return true;
    }
    std::ofstream file(desktop.editorFile.c_str(), std::ios::binary | std::ios::trunc);
    if (!file)
    {
        desktop.status = "ERRO AO SALVAR O ARQUIVO";
        return false;
    }
    file.write(desktop.editorText.data(),
               static_cast<std::streamsize>(desktop.editorText.size()));
    if (!file)
    {
        desktop.status = "ERRO AO GRAVAR O ARQUIVO";
        return false;
    }
    desktop.status = "ARQUIVO SALVO";
    return true;
}

class ExpressionParser
{
public:
    explicit ExpressionParser(const std::string& source)
        : source_(source), position_(0), valid_(true)
    {
    }

    bool Evaluate(double& result)
    {
        result = ParseExpression();
        SkipSpaces();
        return valid_ && position_ == source_.size();
    }

private:
    void SkipSpaces()
    {
        while (position_ < source_.size() &&
               (source_[position_] == ' ' || source_[position_] == '\t'))
        {
            ++position_;
        }
    }

    double ParseExpression()
    {
        double value = ParseTerm();
        while (valid_)
        {
            SkipSpaces();
            if (position_ >= source_.size() ||
                (source_[position_] != '+' && source_[position_] != '-'))
            {
                break;
            }
            const char operation = source_[position_++];
            const double right = ParseTerm();
            value = operation == '+' ? value + right : value - right;
        }
        return value;
    }

    double ParseTerm()
    {
        double value = ParseValue();
        while (valid_)
        {
            SkipSpaces();
            if (position_ >= source_.size() ||
                (source_[position_] != '*' && source_[position_] != '/'))
            {
                break;
            }
            const char operation = source_[position_++];
            const double right = ParseValue();
            if (operation == '/' && right == 0.0)
            {
                valid_ = false;
                return 0.0;
            }
            value = operation == '*' ? value * right : value / right;
        }
        return value;
    }

    double ParseValue()
    {
        SkipSpaces();
        if (position_ < source_.size() && source_[position_] == '-')
        {
            ++position_;
            return -ParseValue();
        }
        if (position_ < source_.size() && source_[position_] == '+')
        {
            ++position_;
            return ParseValue();
        }
        if (position_ < source_.size() && source_[position_] == '(')
        {
            ++position_;
            const double value = ParseExpression();
            SkipSpaces();
            if (position_ >= source_.size() || source_[position_] != ')')
            {
                valid_ = false;
                return 0.0;
            }
            ++position_;
            return value;
        }
        if (position_ >= source_.size())
        {
            valid_ = false;
            return 0.0;
        }

        char* end = NULL;
        errno = 0;
        const double value = std::strtod(source_.c_str() + position_, &end);
        if (end == source_.c_str() + position_ || errno == ERANGE)
        {
            valid_ = false;
            return 0.0;
        }
        position_ = static_cast<std::size_t>(end - source_.c_str());
        return value;
    }

    const std::string& source_;
    std::size_t position_;
    bool valid_;
};

void Calculate(Desktop& desktop)
{
    double value = 0.0;
    ExpressionParser parser(desktop.calculatorExpression);
    if (!parser.Evaluate(value))
    {
        desktop.calculatorResult = "EXPRESSAO INVALIDA";
        return;
    }
    std::ostringstream result;
    result << value;
    desktop.calculatorResult = result.str();
}

bool AllocateGuiMemoryBlock(Desktop& desktop, unsigned int size,
                            const std::string& owner)
{
    if (size == 0)
    {
        desktop.status = "TAMANHO DE ALOCACAO DE RAM INVALIDO";
        return false;
    }
    const unsigned int starts[] = { 0x05000, 0xA0000, 0xC0000 };
    const unsigned int ends[] = { 0x9FFFF, 0xBFFFF, 0xFFFFF };
    for (int area = 0; area < 2; ++area)
    {
        unsigned int candidate = starts[area];
        for (std::size_t i = 0; i < desktop.memoryBlocks.size(); ++i)
        {
            const MemoryBlock& block = desktop.memoryBlocks[i];
            if (block.area != area || block.address < candidate)
            {
                continue;
            }
            if (block.address - candidate >= size)
            {
                break;
            }
            candidate = block.address + block.size;
        }
        if (candidate <= ends[area] && size - 1 <= ends[area] - candidate)
        {
            MemoryBlock block = {};
            block.address = candidate;
            block.size = size;
            block.area = area;
            try
            {
                block.owner = owner;
                block.backing.resize(size);
                desktop.memoryBlocks.push_back(std::move(block));
            }
            catch (const std::bad_alloc&)
            {
                desktop.status = "FALHA AO RESERVAR RAM PARA " + owner;
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s",
                             desktop.status.c_str());
                return false;
            }
            std::sort(desktop.memoryBlocks.begin(), desktop.memoryBlocks.end(),
                      [](const MemoryBlock& left, const MemoryBlock& right)
                      {
                          if (left.area != right.area)
                          {
                              return left.area < right.area;
                          }
                          return left.address < right.address;
                      });
            desktop.status = "RAM ALOCADA PARA " + owner;
            return true;
        }
    }
    desktop.status = "SEM RAM SIMULADA PARA " + owner;
    return false;
}

bool AllocateGuiMemory(Desktop& desktop, unsigned int size)
{
    if (AllocateGuiMemoryBlock(desktop, size, kManualMemoryOwner))
    {
        desktop.status = "BLOCO DE 16 KB ALOCADO";
        return true;
    }
    desktop.bsod = true;
    desktop.bsodMessage = "MEMORIA SIMULADA ESGOTADA";
    return false;
}

void ReleaseGuiMemoryOwner(Desktop& desktop, const std::string& owner)
{
    desktop.memoryBlocks.erase(
        std::remove_if(desktop.memoryBlocks.begin(), desktop.memoryBlocks.end(),
                       [&owner](const MemoryBlock& block)
                       {
                           return block.owner == owner;
                       }),
        desktop.memoryBlocks.end());
}

unsigned int MemoryUsedByOwner(const Desktop& desktop, const std::string& owner)
{
    unsigned int used = 0;
    for (std::size_t i = 0; i < desktop.memoryBlocks.size(); ++i)
    {
        if (desktop.memoryBlocks[i].owner == owner)
        {
            used += desktop.memoryBlocks[i].size;
        }
    }
    return used;
}

std::string GuiProcessOwner(const AppWindow& app)
{
    std::ostringstream owner;
    owner << "PID " << app.id << " - " << ScreenTitle(app.screen);
    return owner.str();
}

unsigned int RequiredAppMemory(const Desktop& desktop, Screen screen)
{
    unsigned long long required = 0;
    switch (screen)
    {
    case ScreenExplorer:
        required = 32 * 1024 + desktop.files.capacity() * sizeof(FileEntry);
        break;
    case ScreenCalculator:
        required = 8 * 1024 + desktop.calculatorExpression.capacity() + 1;
        break;
    case ScreenEditor:
        required = 64 * 1024 + desktop.editorText.capacity() + 1;
        break;
    case ScreenMemory:
        required = 4 * 1024 + desktop.memoryBlocks.capacity() * sizeof(MemoryBlock);
        break;
    case ScreenGuessGame:
        required = 16 * 1024 + desktop.gameInput.capacity() + 1;
        break;
    case ScreenSnakeGame:
        required = 48 * 1024 + desktop.snakeBody.capacity() * sizeof(SDL_Point);
        break;
    case ScreenMinesweeper:
        required = 12 * 1024 + sizeof(desktop.mines) +
                   sizeof(desktop.mineRevealed) + sizeof(desktop.mineFlagged) +
                   sizeof(desktop.mineAdjacent);
        break;
    case ScreenPong:
        required = 24 * 1024;
        break;
    case ScreenTetris:
        required = 24 * 1024 + sizeof(desktop.tetrisBoard);
        break;
    case ScreenMediaViewer:
        required = 32 * 1024 +
                   static_cast<unsigned long long>(desktop.mediaWidth) *
                       desktop.mediaHeight * 4;
        break;
    case ScreenDefragmenter:
        required = 32 * 1024 +
                   (desktop.virtualDiskBlocks.capacity() +
                    desktop.virtualDiskTarget.capacity()) * sizeof(int);
        break;
    case ScreenTaskManager:
        required = 4 * 1024 + desktop.appWindows.capacity() * sizeof(AppWindow);
        break;
    case ScreenHelp:
        required = 8 * 1024;
        break;
    case ScreenDesktop:
        return 0;
    }
    const unsigned long long rounded =
        ((required + kGuiRamPageSize - 1) / kGuiRamPageSize) * kGuiRamPageSize;
    return rounded > kGuiRamSize ? kGuiRamSize : static_cast<unsigned int>(rounded);
}

bool RefreshAppMemory(Desktop& desktop, AppWindow& app)
{
    const unsigned int required = RequiredAppMemory(desktop, app.screen);
    if (required <= app.ramBytes)
    {
        return true;
    }
    const unsigned int additional = required - app.ramBytes;
    if (!AllocateGuiMemoryBlock(desktop, additional, GuiProcessOwner(app)))
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s",
                    desktop.status.c_str());
        return false;
    }
    app.ramBytes += additional;
    return true;
}

bool RefreshAppMemoryForScreen(Desktop& desktop, Screen screen)
{
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].screen == screen)
        {
            return RefreshAppMemory(desktop, desktop.appWindows[i]);
        }
    }
    return false;
}

bool RefreshActiveAppMemory(Desktop& desktop)
{
    if (desktop.activeAppWindow < 0 ||
        desktop.activeAppWindow >= static_cast<int>(desktop.appWindows.size()))
    {
        return false;
    }
    return RefreshAppMemory(
        desktop, desktop.appWindows[desktop.activeAppWindow]);
}

void SaveGuiMemoryDump(Desktop& desktop)
{
    std::string directory = desktop.currentPath;
    if (directory.empty())
    {
        char* basePath = SDL_GetBasePath();
        if (basePath != NULL)
        {
            directory = basePath;
            SDL_free(basePath);
        }
    }
    const std::string dumpPath = JoinPath(directory, "gui-memory-dump.txt");
    std::ofstream file(dumpPath.c_str(), std::ios::trunc);
    if (!file)
    {
        desktop.status = "ERRO AO SALVAR O MAPA DE MEMORIA";
        return;
    }
    file << "MiniSO GUI - RAM simulada, 1 MiB; blocos de aplicacao possuem "
            "armazenamento de apoio real no processo.\n";
    for (std::size_t i = 0; i < desktop.memoryBlocks.size(); ++i)
    {
        file << "0x" << std::hex << desktop.memoryBlocks[i].address
             << "-0x" << desktop.memoryBlocks[i].address +
                desktop.memoryBlocks[i].size - 1 << std::dec
             << " " << desktop.memoryBlocks[i].size << " bytes"
             << " area=" << desktop.memoryBlocks[i].area
             << " proprietario=" << desktop.memoryBlocks[i].owner << '\n';
    }
    if (!file)
    {
        desktop.status = "ERRO AO GRAVAR O DUMP";
        return;
    }
    desktop.status = "DUMP SALVO EM GUI-MEMORY-DUMP.TXT";
}

void StartGuessGame(Desktop& desktop)
{
    desktop.guessNumber = std::rand() % 100 + 1;
    desktop.guessCount = 0;
    desktop.guessWon = false;
    desktop.gameInput.clear();
    desktop.status = "DIGITE UM NUMERO DE 1 A 100 E PRESSIONE ENTER";
    desktop.screen = ScreenGuessGame;
    SDL_StartTextInput();
}

void StartSnakeGame(Desktop& desktop)
{
    desktop.snakeX = 15;
    desktop.snakeY = 8;
    desktop.snakeDx = 1;
    desktop.snakeDy = 0;
    desktop.snakeScore = 0;
    desktop.foodX = 22;
    desktop.foodY = 8;
    desktop.snakeBody.clear();
    desktop.snakeBody.push_back(SDL_Point{ 15, 8 });
    desktop.snakeBody.push_back(SDL_Point{ 14, 8 });
    desktop.snakeBody.push_back(SDL_Point{ 13, 8 });
    desktop.snakeLastStep = SDL_GetTicks();
    desktop.status.clear();
    desktop.screen = ScreenSnakeGame;
}

void StartMinesweeper(Desktop& desktop)
{
    std::memset(desktop.mines, 0, sizeof(desktop.mines));
    std::memset(desktop.mineRevealed, 0, sizeof(desktop.mineRevealed));
    std::memset(desktop.mineFlagged, 0, sizeof(desktop.mineFlagged));
    std::memset(desktop.mineAdjacent, 0, sizeof(desktop.mineAdjacent));
    desktop.mineRevealedCount = 0;
    desktop.mineFieldInitialized = false;
    desktop.mineGameOver = false;
    desktop.status = "CLIQUE PARA REVELAR | BOTAO DIREITO PARA MARCAR";
    desktop.screen = ScreenMinesweeper;
}

void StartPong(Desktop& desktop)
{
    const int width = 900;
    const int height = 620;
    desktop.pongPlayerY = height / 2;
    desktop.pongComputerY = height / 2;
    desktop.pongBallX = width / 2;
    desktop.pongBallY = height / 2;
    desktop.pongBallDx = (std::rand() % 2 == 0) ? -5 : 5;
    desktop.pongBallDy = (std::rand() % 2 == 0) ? -3 : 3;
    desktop.pongPlayerScore = 0;
    desktop.pongComputerScore = 0;
    desktop.pongLastStep = SDL_GetTicks();
    desktop.status = "W/S PARA MOVER | PRIMEIRO A 5 PONTOS";
    desktop.screen = ScreenPong;
}

void StartTetris(Desktop& desktop)
{
    std::memset(desktop.tetrisBoard, 0, sizeof(desktop.tetrisBoard));
    desktop.tetrisScore = 0;
    desktop.tetrisLines = 0;
    desktop.tetrisGameOver = false;
    desktop.tetrisLastStep = SDL_GetTicks();
    desktop.status = "SETAS PARA MOVER | CIMA GIRA | ESPACO SOLTA";
    desktop.screen = ScreenTetris;
    desktop.tetrisPiece = std::rand() % 7;
    desktop.tetrisRotation = 0;
    desktop.tetrisX = kTetrisColumns / 2 - 2;
    desktop.tetrisY = 0;
}

void GetTetrisCell(int piece, int rotation, int cell, int& x, int& y)
{
    x = kTetrominoCells[piece][cell][0];
    y = kTetrominoCells[piece][cell][1];
    for (int turn = 0; turn < rotation; ++turn)
    {
        const int rotatedX = 3 - y;
        y = x;
        x = rotatedX;
    }
}

bool TetrisCanPlace(const Desktop& desktop, int x, int y, int rotation)
{
    for (int cell = 0; cell < 4; ++cell)
    {
        int offsetX = 0;
        int offsetY = 0;
        GetTetrisCell(desktop.tetrisPiece, rotation, cell, offsetX, offsetY);
        const int boardX = x + offsetX;
        const int boardY = y + offsetY;
        if (boardX < 0 || boardX >= kTetrisColumns || boardY >= kTetrisRows ||
            (boardY >= 0 && desktop.tetrisBoard[boardY][boardX] != 0))
        {
            return false;
        }
    }
    return true;
}

void SpawnTetrisPiece(Desktop& desktop)
{
    desktop.tetrisPiece = std::rand() % 7;
    desktop.tetrisRotation = 0;
    desktop.tetrisX = kTetrisColumns / 2 - 2;
    desktop.tetrisY = 0;
    if (!TetrisCanPlace(desktop, desktop.tetrisX, desktop.tetrisY,
                        desktop.tetrisRotation))
    {
        desktop.tetrisGameOver = true;
        desktop.status = "FIM DE JOGO | ENTER PARA REINICIAR";
    }
}

void LockTetrisPiece(Desktop& desktop)
{
    for (int cell = 0; cell < 4; ++cell)
    {
        int offsetX = 0;
        int offsetY = 0;
        GetTetrisCell(desktop.tetrisPiece, desktop.tetrisRotation,
                      cell, offsetX, offsetY);
        const int boardX = desktop.tetrisX + offsetX;
        const int boardY = desktop.tetrisY + offsetY;
        if (boardY < 0)
        {
            desktop.tetrisGameOver = true;
            desktop.status = "FIM DE JOGO | ENTER PARA REINICIAR";
            return;
        }
        desktop.tetrisBoard[boardY][boardX] = desktop.tetrisPiece + 1;
    }

    int cleared = 0;
    int row = kTetrisRows - 1;
    while (row >= 0)
    {
        bool full = true;
        for (int column = 0; column < kTetrisColumns; ++column)
        {
            if (desktop.tetrisBoard[row][column] == 0)
            {
                full = false;
                break;
            }
        }
        if (!full)
        {
            --row;
            continue;
        }
        for (int moveRow = row; moveRow > 0; --moveRow)
        {
            std::memcpy(desktop.tetrisBoard[moveRow],
                        desktop.tetrisBoard[moveRow - 1],
                        sizeof(desktop.tetrisBoard[moveRow]));
        }
        std::memset(desktop.tetrisBoard[0], 0,
                    sizeof(desktop.tetrisBoard[0]));
        ++cleared;
    }
    if (cleared != 0)
    {
        desktop.tetrisLines += cleared;
        desktop.tetrisScore += cleared * cleared * 100;
        desktop.status = "LINHAS: " + std::to_string(desktop.tetrisLines) +
                         " | PONTOS: " + std::to_string(desktop.tetrisScore);
    }
    SpawnTetrisPiece(desktop);
}

void UpdateTetris(Desktop& desktop)
{
    const Uint32 now = SDL_GetTicks();
    if (desktop.screen != ScreenTetris || desktop.tetrisGameOver ||
        now - desktop.tetrisLastStep < 500)
    {
        return;
    }
    desktop.tetrisLastStep = now;
    if (TetrisCanPlace(desktop, desktop.tetrisX, desktop.tetrisY + 1,
                       desktop.tetrisRotation))
    {
        ++desktop.tetrisY;
    }
    else
    {
        LockTetrisPiece(desktop);
    }
}

void UpdatePong(Desktop& desktop)
{
    const Uint32 now = SDL_GetTicks();
    if (desktop.screen != ScreenPong ||
        desktop.pongPlayerScore >= 5 || desktop.pongComputerScore >= 5 ||
        now - desktop.pongLastStep < 16)
    {
        return;
    }
    desktop.pongLastStep = now;
    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
    const int left = (width - 600) / 2;
    const int top = 84;
    const int bottom = height - 58;
    const int paddleHeight = 72;
    desktop.pongPlayerY = std::max(
        top + paddleHeight / 2,
        std::min(bottom - paddleHeight / 2, desktop.pongPlayerY));
    desktop.pongComputerY = std::max(
        top + paddleHeight / 2,
        std::min(bottom - paddleHeight / 2, desktop.pongComputerY));
    const int computerDelta = desktop.pongBallY - desktop.pongComputerY;
    desktop.pongComputerY += std::max(-4, std::min(4, computerDelta));

    desktop.pongBallX += desktop.pongBallDx;
    desktop.pongBallY += desktop.pongBallDy;
    if (desktop.pongBallY <= top + 8 || desktop.pongBallY >= bottom - 8)
    {
        desktop.pongBallDy = -desktop.pongBallDy;
    }
    if (desktop.pongBallDx < 0 &&
        desktop.pongBallX <= left + 36 &&
        desktop.pongBallX >= left + 20 &&
        std::abs(desktop.pongBallY - desktop.pongPlayerY) <=
            paddleHeight / 2 + 8)
    {
        desktop.pongBallDx = -desktop.pongBallDx;
        desktop.pongBallDy += (desktop.pongBallY < desktop.pongPlayerY) ? -1 : 1;
    }
    else if (desktop.pongBallDx > 0 &&
             desktop.pongBallX >= left + 564 &&
             desktop.pongBallX <= left + 580 &&
             std::abs(desktop.pongBallY - desktop.pongComputerY) <=
                 paddleHeight / 2 + 8)
    {
        desktop.pongBallDx = -desktop.pongBallDx;
        desktop.pongBallDy += (desktop.pongBallY < desktop.pongComputerY) ? -1 : 1;
    }
    desktop.pongBallDy = std::max(-6, std::min(6, desktop.pongBallDy));
    if (desktop.pongBallX < left)
    {
        ++desktop.pongComputerScore;
        desktop.pongBallX = width / 2;
        desktop.pongBallY = height / 2;
        desktop.pongBallDx = 5;
        desktop.pongBallDy = 3;
    }
    else if (desktop.pongBallX > left + 600)
    {
        ++desktop.pongPlayerScore;
        desktop.pongBallX = width / 2;
        desktop.pongBallY = height / 2;
        desktop.pongBallDx = -5;
        desktop.pongBallDy = -3;
    }
    if (desktop.pongPlayerScore >= 5 || desktop.pongComputerScore >= 5)
    {
        desktop.status = desktop.pongPlayerScore > desktop.pongComputerScore ?
            "VOCE VENCEU! ENTER PARA JOGAR NOVAMENTE" :
            "COMPUTADOR VENCEU! ENTER PARA JOGAR NOVAMENTE";
    }
}

void PlaceMines(Desktop& desktop, int safeRow, int safeColumn)
{
    int placed = 0;
    while (placed < kMineCount)
    {
        const int row = std::rand() % kMineRows;
        const int column = std::rand() % kMineColumns;
        if (desktop.mines[row][column] ||
            (std::abs(row - safeRow) <= 1 &&
             std::abs(column - safeColumn) <= 1))
        {
            continue;
        }
        desktop.mines[row][column] = true;
        ++placed;
    }
    for (int row = 0; row < kMineRows; ++row)
    {
        for (int column = 0; column < kMineColumns; ++column)
        {
            int adjacent = 0;
            for (int dy = -1; dy <= 1; ++dy)
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    const int nextRow = row + dy;
                    const int nextColumn = column + dx;
                    if (nextRow >= 0 && nextRow < kMineRows &&
                        nextColumn >= 0 && nextColumn < kMineColumns &&
                        desktop.mines[nextRow][nextColumn])
                    {
                        ++adjacent;
                    }
                }
            }
            desktop.mineAdjacent[row][column] = adjacent;
        }
    }
    desktop.mineFieldInitialized = true;
}

void RevealMineCell(Desktop& desktop, int row, int column)
{
    if (row < 0 || row >= kMineRows || column < 0 ||
        column >= kMineColumns || desktop.mineGameOver ||
        desktop.mineFlagged[row][column] ||
        desktop.mineRevealed[row][column])
    {
        return;
    }
    if (!desktop.mineFieldInitialized)
    {
        PlaceMines(desktop, row, column);
    }
    if (desktop.mines[row][column])
    {
        desktop.mineGameOver = true;
        desktop.status = "EXPLODIU! ENTER PARA NOVA PARTIDA";
        for (int mineRow = 0; mineRow < kMineRows; ++mineRow)
        {
            for (int mineColumn = 0; mineColumn < kMineColumns; ++mineColumn)
            {
                if (desktop.mines[mineRow][mineColumn])
                {
                    desktop.mineRevealed[mineRow][mineColumn] = true;
                }
            }
        }
        return;
    }

    SDL_Point queue[kMineRows * kMineColumns];
    int head = 0;
    int tail = 0;
    desktop.mineRevealed[row][column] = true;
    ++desktop.mineRevealedCount;
    if (desktop.mineAdjacent[row][column] == 0)
    {
        queue[tail++] = SDL_Point{ column, row };
    }
    while (head < tail)
    {
        const SDL_Point current = queue[head++];
        for (int dy = -1; dy <= 1; ++dy)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                const int nextRow = current.y + dy;
                const int nextColumn = current.x + dx;
                if (nextRow < 0 || nextRow >= kMineRows ||
                    nextColumn < 0 || nextColumn >= kMineColumns ||
                    desktop.mineRevealed[nextRow][nextColumn] ||
                    desktop.mineFlagged[nextRow][nextColumn] ||
                    desktop.mines[nextRow][nextColumn])
                {
                    continue;
                }
                desktop.mineRevealed[nextRow][nextColumn] = true;
                ++desktop.mineRevealedCount;
                if (desktop.mineAdjacent[nextRow][nextColumn] == 0)
                {
                    queue[tail++] = SDL_Point{ nextColumn, nextRow };
                }
            }
        }
    }
    if (desktop.mineRevealedCount == kMineRows * kMineColumns - kMineCount)
    {
        desktop.mineGameOver = true;
        desktop.status = "VOCE VENCEU! ENTER PARA NOVA PARTIDA";
    }
}

void ResetVirtualDisk(Desktop& desktop)
{
    const char* fileNames[] = {
        "COMMAND.SYS", "SYSTEM.DAT", "MINISO.EXE", "README.TXT",
        "GAMES.DAT", "LOG.SYS", "DRIVER.BIN", "NOTAS.TXT"
    };
    desktop.virtualDiskFiles.assign(fileNames, fileNames + 8);
    desktop.virtualDiskBlocks.assign(64, -1);
    const int runs[][3] = {
        { 0, 4, 0 }, { 5, 3, 1 }, { 8, 1, 2 }, { 10, 3, 0 },
        { 13, 3, 3 }, { 18, 4, 2 }, { 22, 1, 4 }, { 23, 1, 1 },
        { 25, 4, 5 }, { 29, 2, 4 }, { 31, 3, 6 }, { 35, 2, 3 },
        { 37, 4, 7 }, { 41, 4, 4 }, { 45, 4, 1 }, { 50, 3, 6 },
        { 53, 4, 0 }, { 57, 3, 5 }, { 60, 4, 4 }
    };
    for (std::size_t i = 0; i < sizeof(runs) / sizeof(runs[0]); ++i)
    {
        for (int block = runs[i][0]; block < runs[i][0] + runs[i][1]; ++block)
        {
            desktop.virtualDiskBlocks[block] = runs[i][2];
        }
    }

    desktop.virtualDiskTarget.assign(64, -1);
    int destination = 0;
    for (int file = 0; file < 8; ++file)
    {
        int fileBlocks = 0;
        for (std::size_t block = 0; block < desktop.virtualDiskBlocks.size(); ++block)
        {
            if (desktop.virtualDiskBlocks[block] == file)
            {
                ++fileBlocks;
            }
        }
        for (int block = 0; block < fileBlocks; ++block)
        {
            desktop.virtualDiskTarget[destination++] = file;
        }
    }
    desktop.defragProgress = 0;
    desktop.defragRunning = false;
    desktop.defragLastStep = SDL_GetTicks();
}

void StartVirtualDefragmenter(Desktop& desktop)
{
    if (!HasAppWindow(desktop, ScreenDefragmenter))
    {
        ResetVirtualDisk(desktop);
    }
    desktop.screen = ScreenDefragmenter;
    OpenAppWindow(desktop, ScreenDefragmenter);
}

void UpdateVirtualDefragmenter(Desktop& desktop)
{
    if (!desktop.defragRunning ||
        SDL_GetTicks() - desktop.defragLastStep < 55)
    {
        return;
    }
    desktop.defragLastStep = SDL_GetTicks();
    if (desktop.defragProgress < static_cast<int>(desktop.virtualDiskBlocks.size()))
    {
        desktop.virtualDiskBlocks[desktop.defragProgress] =
            desktop.virtualDiskTarget[desktop.defragProgress];
        ++desktop.defragProgress;
    }
    if (desktop.defragProgress >= static_cast<int>(desktop.virtualDiskBlocks.size()))
    {
        desktop.defragRunning = false;
    }
}

bool FileExists(const std::string& path)
{
    std::ifstream file(path.c_str(), std::ios::binary);
    return file.good();
}

std::string ParentDirectory(const std::string& path)
{
    const std::string::size_type slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

bool FindKernelExecutable(std::string& executablePath)
{
    char* basePath = SDL_GetBasePath();
    if (basePath == NULL)
    {
        return false;
    }

    std::string directory(basePath);
    SDL_free(basePath);
    while (!directory.empty() &&
           (directory[directory.size() - 1] == '\\' ||
            directory[directory.size() - 1] == '/'))
    {
        directory.erase(directory.size() - 1);
    }

    for (int level = 0; level < 6 && !directory.empty(); ++level)
    {
        const char* configurations[] = { "Debug", "Release" };
#if defined(_WIN32)
        const char* executableName = "DOSPROJECT.exe";
#else
        const char* executableName = "DOSPROJECT";
#endif
        for (int i = 0; i < 2; ++i)
        {
            const std::string candidate = JoinPath(
                JoinPath(JoinPath(JoinPath(directory, "DOSPROJECT"), "bin"),
                         configurations[i]),
                executableName);
            if (FileExists(candidate))
            {
                executablePath = candidate;
                return true;
            }
        }
        directory = ParentDirectory(directory);
    }
    return false;
}

bool FindDoomRuntime(std::string& executablePath, std::string& runtimeDirectory)
{
    char* basePath = SDL_GetBasePath();
    if (basePath == NULL)
    {
        return false;
    }

    const std::string baseDirectory(basePath);
    SDL_free(basePath);
    const std::string candidates[] = {
        JoinPath(baseDirectory, "Doom"),
        JoinPath(baseDirectory, "../../third_party/doom/runtime")
    };
#if defined(_WIN32)
    const char* executableName = "chocolate-doom.exe";
#else
    const char* executableName = "chocolate-doom";
#endif
    for (std::size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i)
    {
        const std::string candidateExecutable =
            JoinPath(candidates[i], executableName);
        const std::string candidateWad =
            JoinPath(candidates[i], "freedoom1.wad");
        if (FileExists(candidateExecutable) && FileExists(candidateWad))
        {
            executablePath = candidateExecutable;
            runtimeDirectory = candidates[i];
            return true;
        }
    }
#if !defined(_WIN32)
    const char* configuredDirectory = std::getenv("MINISO_DOOM_DIR");
    if (configuredDirectory != NULL && configuredDirectory[0] != '\0')
    {
        const std::string directory(configuredDirectory);
        const std::string executable =
            JoinPath(directory, "chocolate-doom");
        const std::string wad = JoinPath(directory, "freedoom1.wad");
        if (access(executable.c_str(), X_OK) == 0 && FileExists(wad))
        {
            executablePath = executable;
            runtimeDirectory = directory;
            return true;
        }
    }

    std::string systemExecutable;
    const char* pathEnvironment = std::getenv("PATH");
    if (pathEnvironment != NULL)
    {
        std::string searchPath(pathEnvironment);
        std::string::size_type start = 0;
        while (start <= searchPath.size())
        {
            const std::string::size_type separator =
                searchPath.find(':', start);
            const std::string directory = searchPath.substr(
                start, separator == std::string::npos ?
                           std::string::npos : separator - start);
            const std::string candidate =
                JoinPath(directory.empty() ? "." : directory,
                         "chocolate-doom");
            if (access(candidate.c_str(), X_OK) == 0)
            {
                char resolvedPath[PATH_MAX];
                if (realpath(candidate.c_str(), resolvedPath) != NULL)
                {
                    systemExecutable = resolvedPath;
                    break;
                }
            }
            if (separator == std::string::npos)
            {
                break;
            }
            start = separator + 1;
        }
    }
    if (systemExecutable.empty() &&
        access("/usr/games/chocolate-doom", X_OK) == 0)
    {
        systemExecutable = "/usr/games/chocolate-doom";
    }
    if (!systemExecutable.empty())
    {
        const char* wadDirectories[] = {
            "/usr/share/games/doom",
            "/usr/share/games/freedoom",
            "/usr/share/doom"
        };
        for (std::size_t i = 0;
             i < sizeof(wadDirectories) / sizeof(wadDirectories[0]); ++i)
        {
            const std::string wad =
                JoinPath(wadDirectories[i], "freedoom1.wad");
            if (FileExists(wad))
            {
                executablePath = systemExecutable;
                runtimeDirectory = wadDirectories[i];
                return true;
            }
        }
    }
#endif
    return false;
}

#if defined(_WIN32)
bool GetFullWindowsPath(const std::string& path, std::string& fullPath)
{
    char buffer[MAX_PATH];
    const DWORD length = GetFullPathNameA(path.c_str(), MAX_PATH, buffer, NULL);
    if (length == 0 || length >= MAX_PATH)
    {
        return false;
    }
    fullPath.assign(buffer, length);
    return true;
}

bool VerifyInstalledLaunch(std::string& failureReason)
{
    char localAppData[MAX_PATH];
    const DWORD localAppDataLength =
        GetEnvironmentVariableA("LOCALAPPDATA", localAppData, MAX_PATH);
    if (localAppDataLength == 0 || localAppDataLength >= MAX_PATH)
    {
        failureReason = "Nao foi possivel localizar a pasta LocalAppData.";
        return false;
    }

    char modulePath[MAX_PATH];
    const DWORD modulePathLength =
        GetModuleFileNameA(NULL, modulePath, MAX_PATH);
    if (modulePathLength == 0 || modulePathLength >= MAX_PATH)
    {
        failureReason = "Nao foi possivel validar o caminho do MiniSO.";
        return false;
    }

    const std::string installRoot = std::string(localAppData) + "\\MiniSO";
    const std::string programRoot = installRoot + "\\Program";
    const std::string expectedExecutable =
        programRoot + "\\GUI\\bin\\Debug-GUI\\MiniSO-GUI.exe";
    std::string expectedFullPath;
    std::string actualFullPath;
    if (!GetFullWindowsPath(expectedExecutable, expectedFullPath) ||
        !GetFullWindowsPath(modulePath, actualFullPath) ||
        CompareCaseInsensitive(expectedFullPath.c_str(),
                               actualFullPath.c_str()) != 0)
    {
        failureReason =
            "A GUI precisa ser iniciada pela instalacao em LocalAppData\\MiniSO.";
        return false;
    }

    std::ifstream manifest((installRoot + "\\installed.flag").c_str());
    std::string version;
    std::string recordedRoot;
    if (!manifest || !std::getline(manifest, version) ||
        !std::getline(manifest, recordedRoot) ||
        version != "MINISO_INSTALL_V1" ||
        recordedRoot != "LOCALAPPDATA\\MiniSO")
    {
        failureReason =
            "A instalacao nao foi concluida. Execute MiniSO-Installer.exe.";
        return false;
    }

    const std::string requiredFiles[] = {
        expectedExecutable,
        programRoot + "\\GUI\\bin\\Debug-GUI\\SDL2.dll",
        programRoot + "\\GUI\\bin\\Debug-GUI\\libwinpthread-1.dll",
        programRoot + "\\GUI\\sons\\windows95_startup.wav",
        programRoot + "\\DOSPROJECT\\bin\\Debug\\DOSPROJECT.exe",
        programRoot + "\\DOSPROJECT\\controle.txt",
        programRoot + "\\GUI\\bin\\Debug-GUI\\Doom\\chocolate-doom.exe",
        programRoot + "\\GUI\\bin\\Debug-GUI\\Doom\\freedoom1.wad",
        programRoot + "\\GUI\\bin\\Debug-GUI\\Doom\\SDL2.dll",
        programRoot + "\\GUI\\bin\\Debug-GUI\\Doom\\SDL2_mixer.dll",
        programRoot + "\\GUI\\bin\\Debug-GUI\\Doom\\SDL2_net.dll"
    };
    for (std::size_t i = 0; i < sizeof(requiredFiles) / sizeof(requiredFiles[0]); ++i)
    {
        if (!FileExists(requiredFiles[i]))
        {
            failureReason =
                "A instalacao esta incompleta. Execute novamente o instalador.";
            return false;
        }
    }
    return true;
}
#else
bool VerifyInstalledLaunch(std::string& failureReason)
{
    failureReason.clear();
    return true;
}
#endif

#if defined(_WIN32)
struct DosWindowSearch
{
    DWORD processId;
    HWND window;
};

BOOL CALLBACK FindDosConsoleWindow(HWND window, LPARAM parameter)
{
    DosWindowSearch* search = reinterpret_cast<DosWindowSearch*>(parameter);
    DWORD windowProcessId = 0;
    GetWindowThreadProcessId(window, &windowProcessId);
    if (windowProcessId == search->processId && IsWindowVisible(window) &&
        GetWindow(window, GW_OWNER) == NULL)
    {
        search->window = window;
        return FALSE;
    }
    return TRUE;
}

void FocusDosConsole(DWORD processId)
{
    DosWindowSearch search = { processId, NULL };
    EnumWindows(FindDosConsoleWindow, reinterpret_cast<LPARAM>(&search));
    HWND consoleWindow = search.window;
    if (consoleWindow == NULL)
    {
        consoleWindow = FindWindowA(NULL, "MiniSO 95 - MS-DOS");
    }
    if (consoleWindow == NULL)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Janela do processo MS-DOS ainda nao esta disponivel.");
        return;
    }

    ShowWindow(consoleWindow, SW_RESTORE);
    SetForegroundWindow(consoleWindow);
}

void FocusDoomWindow(DWORD processId)
{
    DosWindowSearch search = { processId, NULL };
    EnumWindows(FindDosConsoleWindow, reinterpret_cast<LPARAM>(&search));
    if (search.window == NULL)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "A janela do Chocolate Doom ainda nao esta disponivel.");
        return;
    }

    ShowWindow(search.window, SW_RESTORE);
    SetForegroundWindow(search.window);
}
#else
void FocusDosConsole(DWORD processId)
{
    (void)processId;
}

void FocusDoomWindow(DWORD processId)
{
    (void)processId;
}
#endif

void CloseDosProcessHandle(Desktop& desktop)
{
    if (desktop.dosProcessHandle != PROCESS_HANDLE_EMPTY)
    {
        CloseHandle(desktop.dosProcessHandle);
        desktop.dosProcessHandle = PROCESS_HANDLE_EMPTY;
    }
    desktop.dosProcessId = 0;
}

void PollDosProcess(Desktop& desktop)
{
    if (desktop.dosProcessHandle == PROCESS_HANDLE_EMPTY)
    {
        return;
    }

    const DWORD result = WaitForSingleObject(desktop.dosProcessHandle, 0);
    if (result == WAIT_TIMEOUT)
    {
        return;
    }
    if (result == WAIT_OBJECT_0)
    {
        DWORD exitCode = 0;
        if (GetExitCodeProcess(desktop.dosProcessHandle, &exitCode))
        {
            SDL_Log("Modo MS-DOS encerrado com codigo %lu.",
                    static_cast<unsigned long>(exitCode));
        }
        else
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Falha ao consultar o processo MS-DOS: erro %lu.",
                         static_cast<unsigned long>(GetLastError()));
        }
        CloseDosProcessHandle(desktop);
        SonsTocarEfeito(SomDosEncerrar);
        return;
    }

    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                 "Falha ao monitorar o processo MS-DOS: erro %lu.",
                 static_cast<unsigned long>(GetLastError()));
    CloseDosProcessHandle(desktop);
}

void CloseDoomProcessHandle(Desktop& desktop)
{
    if (desktop.doomProcessHandle != PROCESS_HANDLE_EMPTY)
    {
        CloseHandle(desktop.doomProcessHandle);
        desktop.doomProcessHandle = PROCESS_HANDLE_EMPTY;
    }
    if (desktop.selectedDoomTask)
    {
        desktop.selectedDoomTask = false;
        desktop.selectedTaskWindowId = 0;
    }
    desktop.doomProcessId = 0;
    ReleaseGuiMemoryOwner(desktop, kDoomMemoryOwner);
}

bool TerminateDoomProcess(Desktop& desktop)
{
    if (desktop.doomProcessHandle == PROCESS_HANDLE_EMPTY)
    {
        return false;
    }

    if (!TerminateProcess(desktop.doomProcessHandle, 0))
    {
        const DWORD terminateError = GetLastError();
        const DWORD processState =
            WaitForSingleObject(desktop.doomProcessHandle, 0);
        if (processState != WAIT_OBJECT_0)
        {
            const DWORD error = processState == WAIT_FAILED ?
                GetLastError() : terminateError;
            std::ostringstream message;
            message << "Nao foi possivel finalizar Chocolate Doom. Codigo de erro "
                    << static_cast<unsigned long>(error) << ".";
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.str().c_str());
            ShowMessage("Gerenciador de Tarefas", message.str().c_str(),
                        SDL_MESSAGEBOX_ERROR);
            return false;
        }
    }

    if (WaitForSingleObject(desktop.doomProcessHandle, INFINITE) != WAIT_OBJECT_0)
    {
        const DWORD error = GetLastError();
        std::ostringstream message;
        message << "Nao foi possivel confirmar o encerramento de Chocolate Doom. "
                << "Codigo de erro " << static_cast<unsigned long>(error) << ".";
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.str().c_str());
        ShowMessage("Gerenciador de Tarefas", message.str().c_str(),
                    SDL_MESSAGEBOX_ERROR);
        return false;
    }

    CloseDoomProcessHandle(desktop);
    desktop.status = "CHOCOLATE DOOM FINALIZADO - RAM SIMULADA LIBERADA";
    return true;
}

void PollDoomProcess(Desktop& desktop)
{
    if (desktop.doomProcessHandle == PROCESS_HANDLE_EMPTY)
    {
        return;
    }

    const DWORD result = WaitForSingleObject(desktop.doomProcessHandle, 0);
    if (result == WAIT_TIMEOUT)
    {
        return;
    }
    if (result == WAIT_OBJECT_0)
    {
        DWORD exitCode = 0;
        if (GetExitCodeProcess(desktop.doomProcessHandle, &exitCode))
        {
            SDL_Log("Chocolate Doom encerrado com codigo %lu.",
                    static_cast<unsigned long>(exitCode));
        }
        else
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Falha ao consultar Chocolate Doom: erro %lu.",
                         static_cast<unsigned long>(GetLastError()));
        }
        CloseDoomProcessHandle(desktop);
        return;
    }

    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                 "Falha ao monitorar Chocolate Doom: erro %lu.",
                 static_cast<unsigned long>(GetLastError()));
    CloseDoomProcessHandle(desktop);
}

#if !defined(_WIN32)
pid_t SpawnProcess(const std::vector<std::string>& arguments,
                  const std::string& workingDirectory, DWORD& error)
{
    if (arguments.empty())
    {
        error = static_cast<DWORD>(EINVAL);
        return -1;
    }
    std::vector<char*> argv;
    try
    {
        for (std::size_t i = 0; i < arguments.size(); ++i)
        {
            argv.push_back(const_cast<char*>(arguments[i].c_str()));
        }
        argv.push_back(NULL);
    }
    catch (const std::bad_alloc&)
    {
        error = static_cast<DWORD>(ENOMEM);
        return -1;
    }

    int errorPipe[2];
    if (pipe(errorPipe) != 0)
    {
        error = static_cast<DWORD>(errno);
        return -1;
    }
    const int descriptorFlags = fcntl(errorPipe[1], F_GETFD);
    if (descriptorFlags < 0 ||
        fcntl(errorPipe[1], F_SETFD, descriptorFlags | FD_CLOEXEC) < 0)
    {
        error = static_cast<DWORD>(errno);
        close(errorPipe[0]);
        close(errorPipe[1]);
        return -1;
    }

    const pid_t process = fork();
    if (process < 0)
    {
        error = static_cast<DWORD>(errno);
        close(errorPipe[0]);
        close(errorPipe[1]);
        return -1;
    }
    if (process == 0)
    {
        close(errorPipe[0]);
        if (!workingDirectory.empty() && chdir(workingDirectory.c_str()) != 0)
        {
            const int childError = errno;
            write(errorPipe[1], &childError, sizeof(childError));
            _exit(127);
        }
        execv(argv[0], argv.data());
        const int childError = errno;
        write(errorPipe[1], &childError, sizeof(childError));
        _exit(127);
    }

    close(errorPipe[1]);
    int childError = 0;
    char* errorBytes = reinterpret_cast<char*>(&childError);
    std::size_t received = 0;
    while (received < sizeof(childError))
    {
        const ssize_t count = read(errorPipe[0], errorBytes + received,
                                   sizeof(childError) - received);
        if (count < 0 && errno == EINTR)
        {
            continue;
        }
        if (count < 0)
        {
            error = static_cast<DWORD>(errno);
            close(errorPipe[0]);
            kill(process, SIGKILL);
            waitpid(process, NULL, 0);
            return -1;
        }
        if (count == 0)
        {
            break;
        }
        received += static_cast<std::size_t>(count);
    }
    close(errorPipe[0]);
    if (received != 0)
    {
        error = static_cast<DWORD>(childError);
        waitpid(process, NULL, 0);
        return -1;
    }
    return process;
}
#endif

bool LaunchDoom(Desktop& desktop)
{
    if (desktop.doomProcessHandle != PROCESS_HANDLE_EMPTY)
    {
        const DWORD result = WaitForSingleObject(desktop.doomProcessHandle, 0);
        if (result == WAIT_TIMEOUT)
        {
            FocusDoomWindow(desktop.doomProcessId);
            return true;
        }
        if (result == WAIT_FAILED)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Falha ao verificar Chocolate Doom: erro %lu.",
                         static_cast<unsigned long>(GetLastError()));
            return false;
        }
        PollDoomProcess(desktop);
    }

    std::string executable;
    std::string runtimeDirectory;
    if (!FindDoomRuntime(executable, runtimeDirectory))
    {
        SonsTocarEfeito(SomAviso);
#if defined(_WIN32)
        ShowMessage("Doom",
                    "Nao encontrei Chocolate Doom e Freedoom.\n"
                    "Compile pela tarefa do MiniSO ou use GUI/third_party/doom.",
                    SDL_MESSAGEBOX_WARNING);
#else
        ShowMessage("Doom",
                    "Nao encontrei Chocolate Doom e Freedoom. Instale os "
                    "pacotes do Linux ou defina MINISO_DOOM_DIR.",
                    SDL_MESSAGEBOX_WARNING);
#endif
        return false;
    }

    if (!AllocateGuiMemoryBlock(desktop, kDoomRamBytes, kDoomMemoryOwner))
    {
        const std::string message = desktop.status;
        SonsTocarEfeito(SomAviso);
        ShowMessage("Memoria insuficiente", message.c_str(),
                    SDL_MESSAGEBOX_WARNING);
        return false;
    }

#if defined(_WIN32)
    std::string commandLine =
        "\"" + executable + "\" -iwad \"freedoom1.wad\" -window";
    std::vector<char> mutableCommandLine(commandLine.begin(), commandLine.end());
    mutableCommandLine.push_back('\0');
    STARTUPINFOA startup = {};
    PROCESS_INFORMATION process = {};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_SHOWNORMAL;

    if (!CreateProcessA(executable.c_str(), &mutableCommandLine[0],
                        NULL, NULL, FALSE, CREATE_NEW_PROCESS_GROUP,
                        NULL, runtimeDirectory.c_str(), &startup, &process))
    {
        const DWORD error = GetLastError();
        ReleaseGuiMemoryOwner(desktop, kDoomMemoryOwner);
        std::ostringstream message;
        message << "Nao foi possivel iniciar Chocolate Doom. Codigo de erro "
                << static_cast<unsigned long>(error) << ".";
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.str().c_str());
        SonsTocarEfeito(SomAviso);
        ShowMessage("Doom", message.str().c_str(), SDL_MESSAGEBOX_ERROR);
        return false;
    }

    CloseHandle(process.hThread);
    desktop.doomProcessHandle = process.hProcess;
    desktop.doomProcessId = process.dwProcessId;
#else
    std::vector<std::string> arguments;
    arguments.push_back(executable);
    arguments.push_back("-iwad");
    arguments.push_back("freedoom1.wad");
    arguments.push_back("-window");
    DWORD error = ERROR_SUCCESS;
    const pid_t process = SpawnProcess(arguments, runtimeDirectory, error);
    if (process < 0)
    {
        ReleaseGuiMemoryOwner(desktop, kDoomMemoryOwner);
        std::ostringstream message;
        message << "Nao foi possivel iniciar Chocolate Doom. Codigo de erro "
                << static_cast<unsigned long>(error) << ".";
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.str().c_str());
        SonsTocarEfeito(SomAviso);
        ShowMessage("Doom", message.str().c_str(), SDL_MESSAGEBOX_ERROR);
        return false;
    }
    desktop.doomProcessHandle = process;
    desktop.doomProcessId = static_cast<DWORD>(process);
#endif
    std::ostringstream status;
    status << "CHOCOLATE DOOM USA " << kDoomRamBytes / 1024
           << " KB DE RAM SIMULADA";
    desktop.status = status.str();
    return true;
}

bool LaunchDosMode(Desktop& desktop)
{
    if (desktop.dosProcessHandle != PROCESS_HANDLE_EMPTY)
    {
        const DWORD result = WaitForSingleObject(desktop.dosProcessHandle, 0);
        if (result == WAIT_TIMEOUT)
        {
            FocusDosConsole(desktop.dosProcessId);
            return true;
        }
        if (result == WAIT_FAILED)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Falha ao verificar o processo MS-DOS: erro %lu.",
                         static_cast<unsigned long>(GetLastError()));
            return false;
        }
        PollDosProcess(desktop);
    }

    std::string executable;
    if (!FindKernelExecutable(executable))
    {
        SonsTocarEfeito(SomAviso);
        ShowMessage("Modo MS-DOS",
                    "Nao encontrei o executavel DOSPROJECT. Compile o projeto e mantenha "
                    "a pasta DOSPROJECT ao lado da pasta GUI.",
                    SDL_MESSAGEBOX_WARNING);
        return false;
    }

    const std::string directory = ParentDirectory(executable);
#if defined(_WIN32)
    std::string commandLine = "\"" + executable + "\"";
    std::vector<char> mutableCommandLine(commandLine.begin(), commandLine.end());
    mutableCommandLine.push_back('\0');
    STARTUPINFOA startup = {};
    PROCESS_INFORMATION process = {};
    char consoleTitle[] = "MiniSO 95 - MS-DOS";
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW | STARTF_USECOUNTCHARS |
                      STARTF_USEFILLATTRIBUTE;
    startup.wShowWindow = SW_SHOWNORMAL;
    startup.dwXCountChars = 80;
    startup.dwYCountChars = 25;
    startup.dwFillAttribute = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
    startup.lpTitle = consoleTitle;

    if (!CreateProcessA(executable.c_str(), &mutableCommandLine[0],
                        NULL, NULL, FALSE,
                        CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP,
                        NULL, directory.c_str(), &startup, &process))
    {
        const DWORD error = GetLastError();
        std::ostringstream message;
        message << "Nao foi possivel iniciar o kernel C. Codigo de erro "
                << static_cast<unsigned long>(error) << ".";
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.str().c_str());
        SonsTocarEfeito(SomAviso);
        ShowMessage("Modo MS-DOS", message.str().c_str(), SDL_MESSAGEBOX_ERROR);
        return false;
    }

    CloseHandle(process.hThread);
    desktop.dosProcessHandle = process.hProcess;
    desktop.dosProcessId = process.dwProcessId;
#else
    std::vector<std::string> arguments(1, executable);
    DWORD error = ERROR_SUCCESS;
    const pid_t process = SpawnProcess(arguments, directory, error);
    if (process < 0)
    {
        std::ostringstream message;
        message << "Nao foi possivel iniciar o kernel C. Codigo de erro "
                << static_cast<unsigned long>(error) << ".";
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.str().c_str());
        SonsTocarEfeito(SomAviso);
        ShowMessage("Modo MS-DOS", message.str().c_str(), SDL_MESSAGEBOX_ERROR);
        return false;
    }
    desktop.dosProcessHandle = process;
    desktop.dosProcessId = static_cast<DWORD>(process);
#endif
    SonsTocarEfeito(SomDosIniciar);
    return true;
}

void ShowMessage(const char* title, const char* message, SDL_MessageBoxFlags flags)
{
    if (SDL_ShowSimpleMessageBox(flags, title, message, NULL) != 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Falha ao mostrar mensagem: %s",
                     SDL_GetError());
    }
}

const char* ScreenTitle(Screen screen)
{
    switch (screen)
    {
    case ScreenExplorer: return "Meu Computador";
    case ScreenCalculator: return "Calculadora";
    case ScreenEditor: return "Bloco de Notas";
    case ScreenMemory: return "Mapa de Memoria";
    case ScreenGuessGame: return "Jogo Adivinha";
    case ScreenSnakeGame: return "Jogo da Cobra";
    case ScreenMinesweeper: return "Campo Minado";
    case ScreenPong: return "Pong";
    case ScreenTetris: return "Tetris";
    case ScreenMediaViewer: return "Visualizador de Midia";
    case ScreenDefragmenter: return "Desfragmentador de Disco";
    case ScreenTaskManager: return "Gerenciador de Tarefas";
    case ScreenHelp: return "Ajuda do MiniSO 95";
    case ScreenDesktop: return "MiniSO";
    }
    return "MiniSO";
}

bool HasAppWindow(const Desktop& desktop, Screen screen)
{
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].screen == screen)
        {
            return true;
        }
    }
    return false;
}

bool OpenAppWindow(Desktop& desktop, Screen screen)
{
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].screen == screen)
        {
            RefreshAppMemory(desktop, desktop.appWindows[i]);
            SDL_RestoreWindow(desktop.appWindows[i].window);
            SDL_RaiseWindow(desktop.appWindows[i].window);
            desktop.activeAppWindow = static_cast<int>(i);
            desktop.screen = screen;
            if (screen == ScreenEditor || screen == ScreenCalculator ||
                screen == ScreenGuessGame)
            {
                SDL_StartTextInput();
            }
            return true;
        }
    }

    SDL_Window* window = SDL_CreateWindow(
        ScreenTitle(screen), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        900, 620, SDL_WINDOW_RESIZABLE | SDL_WINDOW_BORDERLESS);
    if (window == NULL)
    {
        ShowMessage("MiniSO", SDL_GetError(), SDL_MESSAGEBOX_ERROR);
        return false;
    }
    SDL_SetWindowMinimumSize(window, 640, 480);

    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED);
    if (renderer == NULL)
    {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (renderer == NULL)
    {
        ShowMessage("MiniSO", SDL_GetError(), SDL_MESSAGEBOX_ERROR);
        SDL_DestroyWindow(window);
        return false;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    AppWindow app = {};
    app.window = window;
    app.renderer = renderer;
    app.screen = screen;
    app.id = SDL_GetWindowID(window);
    if (!RefreshAppMemory(desktop, app))
    {
        const std::string message = desktop.status;
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        ShowMessage("Memoria insuficiente", message.c_str(),
                    SDL_MESSAGEBOX_ERROR);
        return false;
    }
    try
    {
        desktop.appWindows.push_back(app);
    }
    catch (const std::bad_alloc&)
    {
        ReleaseGuiMemoryOwner(desktop, GuiProcessOwner(app));
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        ShowMessage("Memoria insuficiente",
                    "Nao foi possivel registrar o processo na tabela de tarefas.",
                    SDL_MESSAGEBOX_ERROR);
        return false;
    }
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].screen == ScreenTaskManager)
        {
            RefreshAppMemory(desktop, desktop.appWindows[i]);
            break;
        }
    }
    desktop.activeAppWindow = static_cast<int>(desktop.appWindows.size()) - 1;
    desktop.screen = screen;
    SDL_RaiseWindow(window);
    SonsTocarEfeito(SomAplicativoAbrir);
    if (screen == ScreenEditor || screen == ScreenCalculator ||
        screen == ScreenGuessGame)
    {
        SDL_StartTextInput();
    }
    return true;
}

void RemoveAppWindow(Desktop& desktop, int index)
{
    if (index < 0 || index >= static_cast<int>(desktop.appWindows.size()))
    {
        return;
    }
    if (desktop.appWindows[index].screen == ScreenMediaViewer)
    {
        CloseMediaPlayback(desktop);
        if (desktop.appWindows[index].mediaTexture != NULL)
        {
            SDL_DestroyTexture(desktop.appWindows[index].mediaTexture);
        }
    }
    ReleaseGuiMemoryOwner(desktop, GuiProcessOwner(desktop.appWindows[index]));
    SonsTocarEfeito(SomAplicativoFechar);
    SDL_DestroyRenderer(desktop.appWindows[index].renderer);
    SDL_DestroyWindow(desktop.appWindows[index].window);
    if (desktop.selectedTaskWindowId == desktop.appWindows[index].id)
    {
        desktop.selectedTaskWindowId = 0;
    }
    desktop.appWindows.erase(desktop.appWindows.begin() + index);
    if (desktop.activeAppWindow == index)
    {
        desktop.activeAppWindow = -1;
    }
    else if (desktop.activeAppWindow > index)
    {
        --desktop.activeAppWindow;
    }
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].screen == ScreenTaskManager)
        {
            RefreshAppMemory(desktop, desktop.appWindows[i]);
            break;
        }
    }
}

void PresentFrame(Desktop& desktop)
{
    if (desktop.vgaEffect)
    {
        int width = 0;
        int height = 0;
        SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
        const int spacing = 4;
        const int phase = static_cast<int>((SDL_GetTicks() / 35) % spacing);
        for (int y = 0; y < height; y += spacing)
        {
            int scanY = y - phase;
            if (scanY < 0)
            {
                scanY += height;
            }
            FillRect(desktop.renderer, 0, scanY, width, 1,
                     SDL_Color{ 0, 0, 0, 34 });
        }
    }
    SDL_RenderPresent(desktop.renderer);
}

void DrawBsod(Desktop& desktop, int width, int height)
{
    SDL_SetRenderDrawColor(desktop.renderer, kNavy.r, kNavy.g, kNavy.b, kNavy.a);
    SDL_RenderClear(desktop.renderer);
    const std::string badge = " MINISO ";
    const int badgeW = TextWidth(badge, 2) + 8;
    FillRect(desktop.renderer, (width - badgeW) / 2, height / 4 - 4, badgeW, 22, kButtonColor);
    DrawCenteredText(desktop.renderer, badge, width / 2, height / 4, 2, kNavy);

    DrawCenteredText(desktop.renderer, desktop.bsodMessage,
                     width / 2, height / 2 - 12, 2, kWhite);
    DrawCenteredText(desktop.renderer, "A MEMORIA SIMULADA FICOU SEM ESPACO.",
                     width / 2, height / 2 + 28, 1, kWhite);
    DrawCenteredText(desktop.renderer, "PRESSIONE ENTER OU F1 PARA REINICIAR O MINISO",
                     width / 2, height * 3 / 4, 1, kWhite);
    DrawCenteredText(desktop.renderer, "PRESSIONE ESC PARA FECHAR",
                     width / 2, height * 3 / 4 + 24, 1, kWhite);
    SDL_RenderPresent(desktop.renderer);
}

void EnterBootStage(Desktop& desktop, BootStage stage, Uint32 now)
{
    desktop.bootStage = stage;
    desktop.bootStageStarted = now;
    switch (stage)
    {
    case BootPost:
        SonsTocarBeep(760, 65);
        break;
    case BootMemoryTest:
        SonsTocarBeep(880, 70);
        break;
    case BootDevices:
        SonsTocarBeep(660, 65);
        break;
    case BootLoading:
        SonsTocarBeep(784, 75);
        break;
    case BootSplash:
        SonsTocarBeep(523, 90);
        SonsTocarBeep(659, 90);
        SonsTocarBeep(784, 130);
        break;
    case BootBios:
        break;
    }
}

void UpdateBoot(Desktop& desktop, Uint32 now)
{
    if (desktop.bootComplete)
    {
        return;
    }

    const Uint32 elapsed = now - desktop.bootStageStarted;
    switch (desktop.bootStage)
    {
    case BootBios:
        if (elapsed >= 1600)
        {
            EnterBootStage(desktop, BootPost, now);
        }
        break;
    case BootPost:
        if (elapsed >= 1400)
        {
            EnterBootStage(desktop, BootMemoryTest, now);
        }
        break;
    case BootMemoryTest:
        desktop.bootMemoryKb = std::min(
            1024u, static_cast<unsigned int>(elapsed * 1024 / 1800));
        if (elapsed >= 1800)
        {
            desktop.bootMemoryKb = 1024;
            EnterBootStage(desktop, BootDevices, now);
        }
        break;
    case BootDevices:
        if (elapsed >= 1400)
        {
            EnterBootStage(desktop, BootLoading, now);
        }
        break;
    case BootLoading:
        desktop.bootLoadPercent = std::min(
            100u, static_cast<unsigned int>(elapsed * 100 / 1900));
        if (elapsed >= 1900)
        {
            desktop.bootLoadPercent = 100;
            EnterBootStage(desktop, BootSplash, now);
        }
        break;
    case BootSplash:
        if (elapsed >= 1200)
        {
            desktop.bootComplete = true;
            SDL_SetWindowTitle(desktop.window, "MiniSO 95");
            SonsTocarEfeito(SomSistemaIniciar);
        }
        break;
    }
}

void SkipBoot(Desktop& desktop)
{
    if (desktop.bootComplete)
    {
        return;
    }
    desktop.bootComplete = true;
    SDL_SetWindowTitle(desktop.window, "MiniSO 95");
    SonsTocarEfeito(SomSistemaIniciar);
}

void DrawBootScreen(Desktop& desktop, int width, int height)
{
    const Uint32 elapsed = SDL_GetTicks() - desktop.bootStageStarted;
    const SDL_Color cyan = { 0, 255, 255, 255 };
    const SDL_Color postGreen = { 0, 255, 0, 255 };
    const char* const postLines[] = {
        "MAIN PROCESSOR: MINI-486, 66 MHZ",
        "SYSTEM BIOS SHADOW: ENABLED",
        "KEYBOARD CONTROLLER: OK",
        "CMOS CHECKSUM: OK",
        "BASE MEMORY: 620 KB",
        "UPPER MEMORY: 128 KB",
        "VIDEO MEMORY: 256 KB"
    };
    const char* const deviceLines[] = {
        "PRIMARY IDE MASTER  : MINISO VIRTUAL DISK",
        "PRIMARY IDE SLAVE   : NONE",
        "SECONDARY IDE MASTER: NONE",
        "FLOPPY DRIVE A      : 1.44 MB",
        "VGA ADAPTER         : 256 KB VIDEO RAM",
        "BOOT DEVICE         : C:"
    };

    if (desktop.bootStage == BootLoading)
    {
        SDL_SetRenderDrawColor(desktop.renderer, 0, 0, 128, 255);
        SDL_RenderClear(desktop.renderer);
        FillRect(desktop.renderer, 0, 0, width, 18,
                 SDL_Color{ 0, 0, 64, 255 });
        DrawText(desktop.renderer, "MINISO 95 - SYSTEM STARTUP",
                 20, 6, 1, kWhite);
        DrawSprite(desktop.renderer, kSpriteWinFlag16, 16, 16,
                   width / 2 - 8, height / 3 - 10, false);
        DrawCenteredText(desktop.renderer, "MINISO OPERATING SYSTEM",
                         width / 2, height / 3 + 22, 2, kWhite);
        DrawCenteredText(desktop.renderer, "INITIALIZING 1995 DESKTOP",
                         width / 2, height / 3 + 50, 1, kWhite);

        const int barWidth = std::min(360, width - 80);
        const int barX = (width - barWidth) / 2;
        const int barY = height * 2 / 3;
        FillRect(desktop.renderer, barX, barY, barWidth, 24, kBlack);
        DrawBevel(desktop.renderer, barX, barY, barWidth, 24, true);
        const int filled = (barWidth - 4) *
                           static_cast<int>(desktop.bootLoadPercent) / 100;
        FillRect(desktop.renderer, barX + 2, barY + 2, filled, 20, cyan);

        std::ostringstream progress;
        progress << "LOADING SYSTEM FILES: "
                 << desktop.bootLoadPercent << " PCT";
        DrawCenteredText(desktop.renderer, progress.str(), width / 2,
                         barY + 34, 1, kWhite);
        DrawCenteredText(desktop.renderer,
                         "KERNEL  |  MEMORY MANAGER  |  DESKTOP SHELL",
                         width / 2, barY + 56, 1, kWhite);
    }
    else if (desktop.bootStage == BootSplash)
    {
        SDL_SetRenderDrawColor(desktop.renderer, 0, 0, 128, 255);
        SDL_RenderClear(desktop.renderer);
        FillRect(desktop.renderer, width / 8, height / 4,
                 width * 3 / 4, height / 2, kButtonColor);
        DrawBevel(desktop.renderer, width / 8, height / 4,
                  width * 3 / 4, height / 2, false);
        DrawSprite(desktop.renderer, kSpriteWinFlag16, 16, 16,
                   width / 2 - 8, height / 3, false);
        DrawCenteredText(desktop.renderer, "MINISO 95",
                         width / 2, height / 2 - 8, 3, kNavy);
        DrawCenteredText(desktop.renderer, "GAMBIARRA SYSTEM 1.022",
                         width / 2, height / 2 + 28, 1, kBlack);
        DrawCenteredText(desktop.renderer, "SYSTEM READY",
                         width / 2, height / 2 + 54, 1, kNavy);
    }
    else
    {
        SDL_SetRenderDrawColor(desktop.renderer, 0, 0, 0, 255);
        SDL_RenderClear(desktop.renderer);
        DrawText(desktop.renderer, "MINISO SYSTEM BIOS 4.0",
                 20, 20, 1, cyan);
        DrawText(desktop.renderer, "COPYRIGHT (C) 1995 MINISO SYSTEMS",
                 20, 40, 1, kWhite);
        DrawText(desktop.renderer, "VIRTUAL MACHINE POST",
                 20, 76, 1, kWhite);

        if (desktop.bootStage == BootBios)
        {
            DrawText(desktop.renderer, "CPU: MINI-486 COMPATIBLE",
                     20, 106, 1, kWhite);
            DrawText(desktop.renderer, "SYSTEM MEMORY: 1024 KB",
                     20, 126, 1, kWhite);
            DrawText(desktop.renderer, "CMOS SETUP: DEFAULT CONFIGURATION",
                     20, 166, 1, kWhite);
            DrawText(desktop.renderer, "IDE DETECTION: INITIALIZING...",
                     20, 186, 1, postGreen);
        }
        else if (desktop.bootStage == BootPost)
        {
            const unsigned int visible = std::min(
                7u, static_cast<unsigned int>(elapsed / 180));
            for (unsigned int i = 0; i < visible; ++i)
            {
                DrawText(desktop.renderer, postLines[i], 20,
                         106 + static_cast<int>(i) * 20, 1, postGreen);
            }
        }
        else if (desktop.bootStage == BootMemoryTest)
        {
            std::ostringstream memory;
            memory << "TESTING MEMORY: " << desktop.bootMemoryKb
                   << " KB / 1024 KB";
            DrawText(desktop.renderer, memory.str(), 20, 106, 1, postGreen);
            const int barWidth = std::min(480, width - 40);
            FillRect(desktop.renderer, 20, 130, barWidth, 20, kBlack);
            DrawRect(desktop.renderer, 20, 130, barWidth, 20, kWhite);
            FillRect(desktop.renderer, 22, 132,
                     (barWidth - 4) *
                         static_cast<int>(desktop.bootMemoryKb) / 1024,
                     16, postGreen);
            DrawText(desktop.renderer, "MEMORY TEST: OK",
                     20, 166, 1, kWhite);
        }
        else
        {
            const unsigned int visible = std::min(
                6u, static_cast<unsigned int>(elapsed / 220));
            for (unsigned int i = 0; i < visible; ++i)
            {
                DrawText(desktop.renderer, deviceLines[i], 20,
                         106 + static_cast<int>(i) * 20, 1, postGreen);
            }
        }
    }

    if ((SDL_GetTicks() / 400) % 2 == 0)
    {
        DrawText(desktop.renderer, "PRESS ENTER OR SPACE TO SKIP",
                 20, height - 24, 1, kWhite);
    }
    SDL_RenderPresent(desktop.renderer);
}

void DrawDesktop(Desktop& desktop)
{
    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(desktop.renderer, &width, &height);

    if (!desktop.bootComplete)
    {
        DrawBootScreen(desktop, width, height);
        return;
    }

    if (desktop.bsod)
    {
        DrawBsod(desktop, width, height);
        return;
    }

    const SDL_Color wallpaper = DesktopWallpaperColor(desktop.desktopWallpaper);
    SDL_SetRenderDrawColor(desktop.renderer, wallpaper.r, wallpaper.g,
                           wallpaper.b, wallpaper.a);
    SDL_RenderClear(desktop.renderer);

    int mouseX = 0;
    int mouseY = 0;
    SDL_GetMouseState(&mouseX, &mouseY);
    EnsureDesktopIconPositions(desktop, width, height);
    for (int icon = 0; icon < kDesktopIconCount; ++icon)
    {
        int iconX = 0;
        int iconY = 0;
        DesktopIconPosition(desktop, icon, iconX, iconY);
        DrawDesktopIcon(desktop.renderer, DesktopIconLabel(icon), icon,
                        iconX, iconY,
                        desktop.selectedDesktopIcon == icon, mouseX, mouseY);
    }

    char timeText[16] = "--:--";
    const std::time_t now = std::time(NULL);
    const std::tm* localTime = std::localtime(&now);
    if (localTime != NULL)
    {
        std::strftime(timeText, sizeof(timeText), "%H:%M", localTime);
    }
    DrawTaskbar(desktop, width, height, timeText);
    if (desktop.menuOpen)
    {
        DrawStartMenu(desktop.renderer, height, desktop.vgaEffect, mouseX, mouseY);
    }
    if (!desktop.desktopNotice.empty() &&
        static_cast<Sint32>(desktop.desktopNoticeUntil - SDL_GetTicks()) > 0)
    {
        const int noticeWidth = TextWidth(desktop.desktopNotice, 1) + 14;
        const int noticeX = 8;
        const int noticeY = height - kTaskbarHeight - 24;
        FillRect(desktop.renderer, noticeX, noticeY, noticeWidth, 20, kButtonColor);
        DrawBevel(desktop.renderer, noticeX, noticeY, noticeWidth, 20, false);
        DrawText(desktop.renderer, desktop.desktopNotice,
                 noticeX + 7, noticeY + 7, 1, kBlack);
    }
    if (desktop.desktopContextMenuOpen)
    {
        DrawDesktopContextMenu(desktop, mouseX, mouseY);
    }
    PresentFrame(desktop);
}

void DrawWin95CaptionButton(SDL_Renderer* renderer, int x, int y, const char* symbol)
{
    FillRect(renderer, x, y, 16, 14, kButtonColor);
    DrawBevel(renderer, x, y, 16, 14, false);
    if (symbol[0] == '_')
    {
        FillRect(renderer, x + 4, y + 10, 6, 2, kBlack);
    }
    else if (symbol[0] == 'M')
    {
        DrawRect(renderer, x + 3, y + 3, 9, 8, kBlack);
        FillRect(renderer, x + 4, y + 4, 7, 1, kBlack);
    }
    else if (symbol[0] == 'R')
    {
        DrawRect(renderer, x + 3, y + 5, 7, 6, kBlack);
        FillRect(renderer, x + 4, y + 6, 5, 1, kBlack);
        DrawRect(renderer, x + 6, y + 2, 7, 6, kBlack);
        FillRect(renderer, x + 7, y + 3, 5, 1, kBlack);
    }
    else
    {
        // Ícone 'X' nítido com traço duplo como no Windows 95
        SetColor(renderer, kBlack);
        for (int i = 0; i < 7; ++i)
        {
            SDL_RenderDrawPoint(renderer, x + 4 + i, y + 3 + i);
            SDL_RenderDrawPoint(renderer, x + 5 + i, y + 3 + i);
            SDL_RenderDrawPoint(renderer, x + 10 - i, y + 3 + i);
            SDL_RenderDrawPoint(renderer, x + 11 - i, y + 3 + i);
        }
    }
}

void DrawTitleBarGradient(SDL_Renderer* renderer, int x, int y, int width,
                          int height, bool focused)
{
    if (!focused || width <= 1)
    {
        FillRect(renderer, x, y, width, height, focused ? kNavy : kDarkShadow);
        return;
    }
    for (int px = 0; px < width; ++px)
    {
        const int r = kNavy.r + (kActiveGradientEnd.r - kNavy.r) * px / width;
        const int g = kNavy.g + (kActiveGradientEnd.g - kNavy.g) * px / width;
        const int b = kNavy.b + (kActiveGradientEnd.b - kNavy.b) * px / width;
        SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(r),
                               static_cast<Uint8>(g), static_cast<Uint8>(b), 255);
        SDL_RenderDrawLine(renderer, x + px, y, x + px, y + height - 1);
    }
}

bool CurrentAppWindowMaximized(const Desktop& desktop)
{
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].renderer == desktop.renderer)
        {
            return (SDL_GetWindowFlags(desktop.appWindows[i].window) &
                    SDL_WINDOW_MAXIMIZED) != 0;
        }
    }
    return false;
}

void DrawAppFrame(SDL_Renderer* renderer, Screen screen, int width, int height,
                  const std::string& title, const std::string& status,
                  bool focused, bool maximized)
{
    FillRect(renderer, 0, 0, width, height, kButtonColor);
    DrawBevel(renderer, 0, 0, width, height, false);

    // Barra de título estilo Windows 95 com mini ícone do programa à esquerda
    DrawTitleBarGradient(renderer, 4, 4, width - 8, 20, focused);
    DrawScreenMiniIcon(renderer, screen, 7, 6);
    DrawBoldText(renderer, title, 27, 11, 1, focused ? kWhite : kButtonColor);

    // Botões minimizar, maximizar/restaurar e fechar com espaçamento oficial Win95
    DrawWin95CaptionButton(renderer, width - 56, 7, "_");
    DrawWin95CaptionButton(renderer, width - 40, 7, maximized ? "R" : "M");
    DrawWin95CaptionButton(renderer, width - 22, 7, "X");

    // Barra de status afundada com alça diagonal de redimensionamento
    const int statusY = height - 24;
    FillRect(renderer, 4, statusY, width - 8, 20, kButtonColor);
    DrawThinBevel(renderer, 4, statusY, width - 8, 20, true);
    DrawText(renderer, status, 10, statusY + 6, 1, kBlack);

    // Alça de redimensionamento no canto inferior direito
    for (int line = 0; line < 3; ++line)
    {
        const int span = 3 + line * 4;
        SetColor(renderer, kWhite);
        SDL_RenderDrawLine(renderer, width - 6 - span, height - 6,
                           width - 6, height - 6 - span);
        SetColor(renderer, kDarkShadow);
        SDL_RenderDrawLine(renderer, width - 5 - span, height - 6,
                           width - 6, height - 5 - span);
    }
}

void DrawExplorerButton(SDL_Renderer* renderer, int x, int y, int width,
                        const std::string& label)
{
    FillRect(renderer, x, y, width, 24, kButtonColor);
    DrawBevel(renderer, x, y, width, 24, false);
    DrawCenteredText(renderer, label, x + width / 2, y + 8, 1, kBlack);
}

std::string FormatFileSize(std::uint64_t size)
{
    std::ostringstream text;
    if (size >= 1024)
    {
        text << size / 1024 << " KB";
    }
    else
    {
        text << size << " B";
    }
    return text.str();
}

std::string FileType(const FileEntry& entry)
{
    if (entry.drive)
    {
        return entry.virtualDrive ? "DISCO VIRTUAL" : "DISCO LOCAL";
    }
    if (entry.directory)
    {
        return "PASTA DE ARQUIVOS";
    }
    const std::string::size_type dot = entry.name.find_last_of('.');
    if (dot == std::string::npos || dot + 1 == entry.name.size())
    {
        return "ARQUIVO";
    }

    std::string extension = entry.name.substr(dot + 1);
    for (std::size_t i = 0; i < extension.size(); ++i)
    {
        if (extension[i] >= 'a' && extension[i] <= 'z')
        {
            extension[i] = static_cast<char>(extension[i] - 'a' + 'A');
        }
    }
    if (extension.size() > 8)
    {
        extension.resize(8);
    }
    return "ARQUIVO " + extension;
}

std::string FileExtension(const std::string& path)
{
    const std::string::size_type dot = path.find_last_of('.');
    const std::string::size_type separator = path.find_last_of("/\\");
    if (dot == std::string::npos ||
        (separator != std::string::npos && dot < separator) ||
        dot + 1 == path.size())
    {
        return std::string();
    }
    std::string extension = path.substr(dot + 1);
    for (std::size_t i = 0; i < extension.size(); ++i)
    {
        if (extension[i] >= 'A' && extension[i] <= 'Z')
        {
            extension[i] = static_cast<char>(extension[i] - 'A' + 'a');
        }
    }
    return extension;
}

bool IsAudioFileExtension(const std::string& extension)
{
    return extension == "wav" || extension == "mp3";
}

bool IsImageFileExtension(const std::string& extension)
{
    return extension == "bmp" || extension == "png" ||
           extension == "jpg" || extension == "jpeg";
}

bool CanModifyExplorerSelection(const Desktop& desktop)
{
    return !desktop.explorerDriveView && desktop.selectedFile >= 0 &&
           desktop.selectedFile < static_cast<int>(desktop.files.size()) &&
           !desktop.files[desktop.selectedFile].drive;
}

void ExecuteExplorerMenuAction(Desktop& desktop, int item)
{
    if (item == 0 && !desktop.explorerDriveView)
    {
        BeginExplorerDialog(desktop, ExplorerDialogCreateFolder);
    }
    else if (item == 1 && !desktop.explorerDriveView)
    {
        BeginExplorerDialog(desktop, ExplorerDialogCreateFile);
    }
    else if (item == 2 && CanModifyExplorerSelection(desktop))
    {
        BeginExplorerDialog(desktop, ExplorerDialogRename);
    }
    else if (item == 3 && CanModifyExplorerSelection(desktop))
    {
        BeginExplorerDialog(desktop, ExplorerDialogDelete);
    }
}

int ExplorerMenuItemCount(ExplorerMenu menu)
{
    switch (menu)
    {
    case ExplorerMenuFile: return 4;
    case ExplorerMenuEdit: return 6;
    case ExplorerMenuView: return 7;
    case ExplorerMenuTools: return 2;
    case ExplorerMenuHelp: return 2;
    default: return 0;
    }
}

int ExplorerMenuX(ExplorerMenu menu)
{
    switch (menu)
    {
    case ExplorerMenuFile: return 8;
    case ExplorerMenuEdit: return 58;
    case ExplorerMenuView: return 106;
    case ExplorerMenuTools: return 154;
    case ExplorerMenuHelp: return 236;
    default: return 8;
    }
}

int ExplorerMenuWidth(ExplorerMenu menu)
{
    switch (menu)
    {
    case ExplorerMenuFile: return 148;
    case ExplorerMenuEdit: return 152;
    case ExplorerMenuView: return 170;
    case ExplorerMenuTools: return 190;
    case ExplorerMenuHelp: return 168;
    default: return 148;
    }
}

ExplorerMenu ExplorerMenuAt(int x)
{
    if (x >= 8 && x < 58)
    {
        return ExplorerMenuFile;
    }
    if (x >= 58 && x < 106)
    {
        return ExplorerMenuEdit;
    }
    if (x >= 106 && x < 154)
    {
        return ExplorerMenuView;
    }
    if (x >= 154 && x < 236)
    {
        return ExplorerMenuTools;
    }
    if (x >= 236 && x < 292)
    {
        return ExplorerMenuHelp;
    }
    return ExplorerMenuNone;
}

const char* ExplorerMenuItemLabel(ExplorerMenu menu, int item)
{
    static const char* const fileItems[] = {
        "Nova Pasta", "Novo Arquivo", "Renomear", "Excluir"
    };
    static const char* const editItems[] = {
        "Desfazer", "", "Recortar", "Copiar", "Colar", "Selecionar tudo"
    };
    static const char* const viewItems[] = {
        "Icones grandes", "Icones pequenos", "Lista", "Detalhes",
        "", "Organizar por nome", "Atualizar"
    };
    static const char* const toolsItems[] = {
        "Desfragmentador virtual", "Opcoes de pasta..."
    };
    static const char* const helpItems[] = {
        "Topicos da Ajuda", "Sobre Meu Computador"
    };
    const char* const* items = NULL;
    switch (menu)
    {
    case ExplorerMenuFile: items = fileItems; break;
    case ExplorerMenuEdit: items = editItems; break;
    case ExplorerMenuView: items = viewItems; break;
    case ExplorerMenuTools: items = toolsItems; break;
    case ExplorerMenuHelp: items = helpItems; break;
    default: return "";
    }
    return item >= 0 && item < ExplorerMenuItemCount(menu) ?
               items[item] : "";
}

bool ExplorerMenuItemSeparator(ExplorerMenu menu, int item)
{
    return (menu == ExplorerMenuEdit && item == 1) ||
           (menu == ExplorerMenuView && item == 4);
}

bool ExplorerMenuItemEnabled(const Desktop& desktop, ExplorerMenu menu,
                             int item)
{
    if (menu == ExplorerMenuFile)
    {
        return item < 2 ? !desktop.explorerDriveView :
               CanModifyExplorerSelection(desktop);
    }
    if (menu == ExplorerMenuEdit)
    {
        return false;
    }
    return menu != ExplorerMenuNone;
}

void ExecuteExplorerPopupMenuAction(Desktop& desktop, ExplorerMenu menu,
                                    int item)
{
    if (menu == ExplorerMenuFile)
    {
        ExecuteExplorerMenuAction(desktop, item);
    }
    else if (menu == ExplorerMenuView)
    {
        if (item >= 0 && item <= 3)
        {
            desktop.explorerViewMode =
                static_cast<ExplorerViewMode>(item);
            desktop.explorerIconScrollOffset = 0;
            desktop.fileScroll = 0;
            desktop.selectedFile = -1;
            desktop.status.clear();
        }
        else if (item == 5)
        {
            desktop.explorerViewMode = ExplorerViewLargeIcons;
            desktop.explorerIconScrollOffset = 0;
            std::sort(desktop.files.begin(), desktop.files.end(),
                      [](const FileEntry& left, const FileEntry& right)
                      {
                          if (left.drive != right.drive)
                          {
                              return left.drive;
                          }
                          return CompareCaseInsensitive(left.name.c_str(),
                                                        right.name.c_str()) < 0;
                      });
        }
        else if (item == 6)
        {
            RefreshExplorer(desktop);
        }
    }
    else if (menu == ExplorerMenuTools)
    {
        if (item == 0)
        {
            StartVirtualDefragmenter(desktop);
        }
        else
        {
            ShowMessage("Meu Computador",
                        "As opcoes de pasta estao disponiveis no menu Exibir.",
                        SDL_MESSAGEBOX_INFORMATION);
        }
    }
    else if (menu == ExplorerMenuHelp)
    {
        ShowMessage("Meu Computador",
                    item == 0 ?
                        "Use duplo clique para abrir uma unidade, pasta ou arquivo." :
                        "Meu Computador - MiniSO 95",
                    SDL_MESSAGEBOX_INFORMATION);
    }
    desktop.explorerMenu = ExplorerMenuNone;
}

void DrawExplorerMenu(Desktop& desktop, int mouseX, int mouseY)
{
    const ExplorerMenu menu = desktop.explorerMenu;
    const int menuX = ExplorerMenuX(menu);
    const int menuY = 46;
    const int menuWidth = ExplorerMenuWidth(menu);
    const int itemHeight = 22;
    const int menuHeight = ExplorerMenuItemCount(menu) * itemHeight + 2;
    FillRect(desktop.renderer, menuX, menuY, menuWidth, menuHeight,
             kButtonColor);
    DrawBevel(desktop.renderer, menuX, menuY, menuWidth, menuHeight, false);

    for (int item = 0; item < ExplorerMenuItemCount(menu); ++item)
    {
        const int itemY = menuY + 1 + item * itemHeight;
        if (ExplorerMenuItemSeparator(menu, item))
        {
            SetColor(desktop.renderer, kDarkShadow);
            SDL_RenderDrawLine(desktop.renderer, menuX + 6,
                               itemY + itemHeight / 2,
                               menuX + menuWidth - 7,
                               itemY + itemHeight / 2);
            SetColor(desktop.renderer, kWhite);
            SDL_RenderDrawLine(desktop.renderer, menuX + 6,
                               itemY + itemHeight / 2 + 1,
                               menuX + menuWidth - 7,
                               itemY + itemHeight / 2 + 1);
            continue;
        }

        const bool enabled = ExplorerMenuItemEnabled(desktop, menu, item);
        const bool hovered = enabled && mouseX >= menuX + 2 &&
                             mouseX < menuX + menuWidth - 2 &&
                             mouseY >= itemY && mouseY < itemY + itemHeight;
        if (hovered)
        {
            FillRect(desktop.renderer, menuX + 2, itemY,
                     menuWidth - 4, itemHeight, kNavy);
        }
        if (menu == ExplorerMenuView && item <= 3 &&
            static_cast<int>(desktop.explorerViewMode) == item)
        {
            DrawText(desktop.renderer, "X", menuX + 7, itemY + 7, 1,
                     hovered ? kWhite : kBlack);
        }
        DrawText(desktop.renderer, ExplorerMenuItemLabel(menu, item),
                 menuX + 20, itemY + 7, 1,
                 !enabled ? kDarkShadow : hovered ? kWhite : kBlack);
    }
}

void DrawExplorerContextMenu(Desktop& desktop, int mouseX, int mouseY)
{
    const int menuX = desktop.explorerContextMenuX;
    const int menuY = desktop.explorerContextMenuY;
    const int menuWidth = 164;
    const int itemHeight = 22;
    FillRect(desktop.renderer, menuX, menuY, menuWidth, itemHeight * 4 + 2,
             kButtonColor);
    DrawBevel(desktop.renderer, menuX, menuY, menuWidth, itemHeight * 4 + 2, false);

    const char* labels[] = { "Nova Pasta", "Novo Arquivo", "Renomear", "Excluir" };
    const bool enabled[] = {
        !desktop.explorerDriveView,
        !desktop.explorerDriveView,
        CanModifyExplorerSelection(desktop),
        CanModifyExplorerSelection(desktop)
    };
    for (int i = 0; i < 4; ++i)
    {
        const int itemY = menuY + 1 + i * itemHeight;
        const bool hovered = enabled[i] && mouseX >= menuX + 2 &&
                             mouseX < menuX + menuWidth - 2 &&
                             mouseY >= itemY && mouseY < itemY + itemHeight;
        if (hovered)
        {
            FillRect(desktop.renderer, menuX + 2, itemY,
                     menuWidth - 4, itemHeight, kNavy);
        }
        DrawText(desktop.renderer, labels[i], menuX + 12, itemY + 7, 1,
                 !enabled[i] ? kDarkShadow : hovered ? kWhite : kBlack);
    }
}

void DrawExplorerDialog(Desktop& desktop, int width, int height)
{
    const ExplorerDialogMode mode = desktop.explorerDialogMode;
    if (mode == ExplorerDialogNone)
    {
        return;
    }

    FillRect(desktop.renderer, 0, 0, width, height, SDL_Color{ 0, 0, 0, 88 });
    const int dialogWidth = std::min(420, width - 32);
    const int dialogHeight = mode == ExplorerDialogDelete ? 172 : 158;
    const int dialogX = (width - dialogWidth) / 2;
    const int dialogY = (height - dialogHeight) / 2;
    FillRect(desktop.renderer, dialogX, dialogY, dialogWidth, dialogHeight,
             kButtonColor);
    DrawBevel(desktop.renderer, dialogX, dialogY, dialogWidth, dialogHeight, false);
    FillRect(desktop.renderer, dialogX + 3, dialogY + 3,
             dialogWidth - 6, 20, kNavy);

    const char* title = mode == ExplorerDialogCreateFolder ? "Criar nova pasta" :
                        mode == ExplorerDialogCreateFile ? "Criar novo arquivo" :
                        mode == ExplorerDialogRename ? "Renomear item" :
                        "Confirmar exclusao";
    DrawText(desktop.renderer, title, dialogX + 9, dialogY + 10, 1, kWhite);

    const int buttonY = dialogY + dialogHeight - 34;
    const int cancelX = dialogX + dialogWidth - 100;
    const int confirmX = cancelX - 86;
    if (mode == ExplorerDialogDelete)
    {
        DrawText(desktop.renderer, "Excluir este item permanentemente?",
                 dialogX + 16, dialogY + 43, 1, kBlack);
        DrawText(desktop.renderer, desktop.explorerDialogInput,
                 dialogX + 16, dialogY + 66, 1, kNavy);
        DrawExplorerButton(desktop.renderer, confirmX, buttonY, 80, "Excluir");
    }
    else
    {
        DrawText(desktop.renderer,
                 mode == ExplorerDialogCreateFolder ? "Nome da pasta:" :
                 mode == ExplorerDialogCreateFile ? "Nome do arquivo:" : "Novo nome:",
                 dialogX + 16, dialogY + 42, 1, kBlack);
        const int fieldX = dialogX + 14;
        const int fieldY = dialogY + 62;
        const int fieldWidth = dialogWidth - 28;
        FillRect(desktop.renderer, fieldX, fieldY, fieldWidth, 25, kWhite);
        DrawBevel(desktop.renderer, fieldX, fieldY, fieldWidth, 25, true);

        const int maxCharacters = std::max(1, (fieldWidth - 14) / 6);
        std::vector<std::size_t> characterStarts;
        for (std::size_t index = 0; index < desktop.explorerDialogInput.size();)
        {
            characterStarts.push_back(index);
            NextGlyphCode(desktop.explorerDialogInput, index);
        }
        const std::size_t firstVisible = characterStarts.size() >
                                                 static_cast<std::size_t>(maxCharacters) ?
                                             characterStarts.size() - maxCharacters : 0;
        const std::size_t textStart = firstVisible < characterStarts.size() ?
                                          characterStarts[firstVisible] :
                                          desktop.explorerDialogInput.size();
        DrawText(desktop.renderer, desktop.explorerDialogInput.substr(textStart),
                 fieldX + 6, fieldY + 8, 1, kBlack);
        DrawExplorerButton(desktop.renderer, confirmX, buttonY, 80, "OK");
    }
    DrawExplorerButton(desktop.renderer, cancelX, buttonY, 88, "Cancelar");
}

void DrawExplorerIconView(Desktop& desktop, int width, int height)
{
    const ExplorerGridLayout layout =
        BuildExplorerGridLayout(desktop, width, height);
    SDL_RenderSetClipRect(desktop.renderer, &layout.viewport);

    for (std::size_t section = 0; section < layout.sectionHeaders.size(); ++section)
    {
        const int category = layout.sectionHeaders[section].first;
        const int y = layout.sectionHeaders[section].second;
        DrawText(desktop.renderer, ExplorerDriveCategoryLabel(category),
                 layout.viewport.x + 6, y + 3, 1, kBlack);
        SetColor(desktop.renderer, kDarkShadow);
        SDL_RenderDrawLine(desktop.renderer, layout.viewport.x + 6, y + 14,
                           layout.viewport.x + layout.viewport.w - 8, y + 14);
        SetColor(desktop.renderer, kWhite);
        SDL_RenderDrawLine(desktop.renderer, layout.viewport.x + 6, y + 15,
                           layout.viewport.x + layout.viewport.w - 8, y + 15);
    }

    for (std::size_t i = 0; i < desktop.files.size(); ++i)
    {
        const SDL_Rect& item = layout.itemRects[i];
        if (item.w <= 0 || item.y + item.h <= layout.viewport.y ||
            item.y >= layout.viewport.y + layout.viewport.h)
        {
            continue;
        }

        const FileEntry& entry = desktop.files[i];
        const bool selected = desktop.selectedFile == static_cast<int>(i);
        const SDL_Color textColor = selected ? kWhite : kBlack;
        std::string name = TruncateExplorerLabel(
            ExplorerDisplayName(entry), item.w - 8);

        if (desktop.explorerViewMode == ExplorerViewLargeIcons)
        {
            const int spriteX = item.x + (item.w - 32) / 2;
            const int spriteY = item.y + 3;
            const char* const* sprite = entry.drive ?
                ExplorerDriveSprite(entry) :
                entry.directory ? kSpriteFolder16 : kSpriteFile16;
            DrawSpriteScaled(desktop.renderer, sprite, 16, 16,
                             spriteX, spriteY, 2, selected);

            const int labelWidth = std::min(item.w - 4,
                                             TextWidth(name, 1) + 6);
            const int labelX = item.x + (item.w - labelWidth) / 2;
            const int labelY = item.y + 41;
            if (selected)
            {
                FillRect(desktop.renderer, labelX, labelY, labelWidth, 13,
                         kNavy);
                DrawDottedRect(desktop.renderer, labelX, labelY, labelWidth, 13,
                               SDL_Color{ 255, 255, 128, 255 });
            }
            DrawCenteredText(desktop.renderer, name, item.x + item.w / 2,
                             labelY + 3, 1, textColor);
        }
        else
        {
            if (selected)
            {
                FillRect(desktop.renderer, item.x, item.y + 1,
                         item.w, item.h - 2, kNavy);
                DrawDottedRect(desktop.renderer, item.x, item.y + 1,
                               item.w, item.h - 2,
                               SDL_Color{ 255, 255, 128, 255 });
            }
            const char* const* sprite = entry.drive ?
                ExplorerDriveSprite(entry) :
                entry.directory ? kSpriteFolder16 : kSpriteFile16;
            DrawSprite(desktop.renderer, sprite, 16, 16,
                       item.x + 3, item.y + 3, selected);
            DrawText(desktop.renderer, name, item.x + 24, item.y + 8, 1,
                     textColor);
        }
    }

    if (desktop.files.empty())
    {
        DrawText(desktop.renderer, "Esta pasta esta vazia.",
                 layout.viewport.x + 12, layout.viewport.y + 12, 1, kDarkShadow);
    }

    if (layout.contentHeight > layout.viewport.h)
    {
        const int trackX = layout.viewport.x + layout.viewport.w - 16;
        const int trackY = layout.viewport.y;
        const int arrowHeight = 16;
        const int trackHeight = layout.viewport.h;
        FillCheckerboard(desktop.renderer, trackX, trackY + arrowHeight, 16,
                         std::max(0, trackHeight - arrowHeight * 2),
                         kLightHighlight, kWhite);
        FillRect(desktop.renderer, trackX, trackY, 16, arrowHeight, kButtonColor);
        DrawBevel(desktop.renderer, trackX, trackY, 16, arrowHeight, false);
        FillRect(desktop.renderer, trackX, trackY + trackHeight - arrowHeight,
                 16, arrowHeight, kButtonColor);
        DrawBevel(desktop.renderer, trackX, trackY + trackHeight - arrowHeight,
                  16, arrowHeight, false);
        SetColor(desktop.renderer, kBlack);
        for (int step = 0; step < 4; ++step)
        {
            const int left = trackX + 4 + step;
            const int right = trackX + 11 - step;
            const int upY = trackY + 8 - step;
            const int downY = trackY + trackHeight - 9 + step;
            SDL_RenderDrawLine(desktop.renderer, left, upY, right, upY);
            SDL_RenderDrawLine(desktop.renderer, left, downY, right, downY);
        }
        const int innerY = trackY + arrowHeight;
        const int innerHeight = std::max(16, trackHeight - arrowHeight * 2);
        const int thumbHeight = std::max(
            16, innerHeight * layout.viewport.h / layout.contentHeight);
        const int maxScroll = layout.contentHeight - layout.viewport.h;
        const int thumbTravel = std::max(0, innerHeight - thumbHeight);
        const int scroll = std::max(
            0, std::min(maxScroll, desktop.explorerIconScrollOffset));
        const int thumbY = innerY + (maxScroll == 0 ? 0 :
            thumbTravel * scroll / maxScroll);
        FillRect(desktop.renderer, trackX, thumbY, 16, thumbHeight, kButtonColor);
        DrawBevel(desktop.renderer, trackX, thumbY, 16, thumbHeight, false);
    }
    SDL_RenderSetClipRect(desktop.renderer, NULL);
}

void DrawExplorer(Desktop& desktop, int width, int height)
{
    std::ostringstream status;
    status << desktop.files.size() << " OBJETO(S)  |  DUPLO CLIQUE OU ENTER PARA ABRIR";
    const std::string location = desktop.explorerDriveView ? "Meu Computador" :
        desktop.explorerVirtualView ?
            std::string("V:\\") + desktop.currentPath :
            desktop.currentPath;
    DrawAppFrame(desktop.renderer, ScreenExplorer, width, height,
                 location,
                 desktop.status.empty() ? status.str() : desktop.status,
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));

    // Barra de menus clássica do Windows 95
    FillRect(desktop.renderer, 4, 25, width - 8, 20, kButtonColor);
    const ExplorerMenu barMenus[] = {
        ExplorerMenuFile, ExplorerMenuEdit, ExplorerMenuView,
        ExplorerMenuTools, ExplorerMenuHelp
    };
    const char* const barLabels[] = {
        "Arquivo", "Editar", "Exibir", "Ferramentas", "Ajuda"
    };
    const int barX[] = { 12, 62, 110, 158, 240 };
    for (int i = 0; i < 5; ++i)
    {
        const bool active = desktop.explorerMenu == barMenus[i];
        if (active)
        {
            FillRect(desktop.renderer, ExplorerMenuX(barMenus[i]), 26,
                     i == 3 ? 82 : 48, 18, kNavy);
        }
        DrawText(desktop.renderer, barLabels[i], barX[i], 31, 1,
                 active ? kWhite : kBlack);
    }

    SetColor(desktop.renderer, kDarkShadow);
    SDL_RenderDrawLine(desktop.renderer, 4, 45, width - 5, 45);
    SetColor(desktop.renderer, kWhite);
    SDL_RenderDrawLine(desktop.renderer, 4, 46, width - 5, 46);

    // Barra de ferramentas com alça vertical gravada
    DrawThinBevel(desktop.renderer, 8, 51, 3, 22, false);
    DrawThinBevel(desktop.renderer, 12, 51, 3, 22, false);
    DrawExplorerButton(desktop.renderer, 20, 50, 68, "Voltar");
    DrawExplorerButton(desktop.renderer, 92, 50, 82, "Pasta Acima");
    DrawExplorerButton(desktop.renderer, 178, 50, 82, "Atualizar");
    DrawExplorerButton(desktop.renderer, 264, 50, 152, "Desfrag. Virtual");

    SetColor(desktop.renderer, kDarkShadow);
    SDL_RenderDrawLine(desktop.renderer, 4, 78, width - 5, 78);
    SetColor(desktop.renderer, kWhite);
    SDL_RenderDrawLine(desktop.renderer, 4, 79, width - 5, 79);

    // Barra de endereço com ícone dentro da caixa branca afundada
    DrawThinBevel(desktop.renderer, 8, 84, 3, 20, false);
    DrawText(desktop.renderer, "Endereco:", 18, 91, 1, kBlack);
    FillRect(desktop.renderer, 80, 83, width - 88, 22, kWhite);
    DrawBevel(desktop.renderer, 80, 83, width - 88, 22, true);
    if (desktop.explorerDriveView)
    {
        DrawSprite(desktop.renderer, kSpriteComputer16, 16, 16, 84, 86, false);
    }
    else
    {
        DrawSprite(desktop.renderer, kSpriteFolder16, 16, 16, 84, 86, false);
    }

    std::string address = desktop.explorerVirtualView ?
                              std::string("V:\\") + desktop.currentPath :
                              desktop.currentPath;
    const std::size_t addressCapacity = static_cast<std::size_t>(
        std::max(0, (width - 122) / 6));
    if (address.size() > addressCapacity && addressCapacity > 3)
    {
        address = "..." + address.substr(address.size() - addressCapacity + 3);
    }
    DrawText(desktop.renderer, desktop.explorerDriveView ? "Meu Computador" : address,
             104, 91, 1, kBlack);

    // Área cliente branca afundada com cabeçalhos de coluna em relevo
    const int clientX = 6;
    const int clientY = 110;
    const int clientW = width - 12;
    const int clientH = height - clientY - 28;
    FillRect(desktop.renderer, clientX, clientY, clientW, clientH, kWhite);
    DrawBevel(desktop.renderer, clientX, clientY, clientW, clientH, true);

    if (desktop.explorerViewMode != ExplorerViewDetails)
    {
        DrawExplorerIconView(desktop, width, height);
    }
    else
    {
    const int headerY = clientY + 2;
    const int typeX = width * 2 / 3 - 20;
    const int sizeX = width - 98;
    FillRect(desktop.renderer, clientX + 2, headerY, typeX - (clientX + 2), 20, kButtonColor);
    DrawBevel(desktop.renderer, clientX + 2, headerY, typeX - (clientX + 2), 20, false);
    FillRect(desktop.renderer, typeX, headerY, sizeX - typeX, 20, kButtonColor);
    DrawBevel(desktop.renderer, typeX, headerY, sizeX - typeX, 20, false);
    FillRect(desktop.renderer, sizeX, headerY, clientX + clientW - 2 - sizeX, 20, kButtonColor);
    DrawBevel(desktop.renderer, sizeX, headerY, clientX + clientW - 2 - sizeX, 20, false);

    DrawText(desktop.renderer, "Nome", 34, headerY + 6, 1, kBlack);
    DrawText(desktop.renderer, "Tipo", typeX + 6, headerY + 6, 1, kBlack);
    DrawText(desktop.renderer, "Tamanho", sizeX + 6, headerY + 6, 1, kBlack);

    const int rowHeight = kExplorerRowHeight;
    const int listTop = headerY + 21;
    const int visibleRows = std::max(0, (clientY + clientH - 2 - listTop) / rowHeight);
    const int totalRows = static_cast<int>(desktop.files.size());
    const int scrollbarWidth = totalRows > visibleRows ? 16 : 0;
    const int rowRight = clientX + clientW - 2 - scrollbarWidth;

    for (int row = 0; row < visibleRows; ++row)
    {
        const int index = desktop.fileScroll + row;
        if (index >= totalRows)
        {
            break;
        }
        const FileEntry& entry = desktop.files[index];
        const int y = listTop + row * rowHeight;
        const bool isSelected = desktop.selectedFile == index;
        if (isSelected)
        {
            FillRect(desktop.renderer, clientX + 3, y + 1, rowRight - (clientX + 4),
                     rowHeight - 2, kNavy);
            DrawDottedRect(desktop.renderer, clientX + 3, y + 1, rowRight - (clientX + 4),
                           rowHeight - 2, SDL_Color{ 255, 255, 128, 255 });
        }
        const SDL_Color textColor = isSelected ? kWhite : kBlack;
        if (entry.drive)
        {
            DrawSprite(desktop.renderer, kSpriteDrive16, 16, 16, 14, y + 3, isSelected);
        }
        else if (entry.directory)
        {
            DrawSprite(desktop.renderer, kSpriteFolder16, 16, 16, 14, y + 3, isSelected);
        }
        else
        {
            DrawSprite(desktop.renderer, kSpriteFile16, 16, 16, 14, y + 3, isSelected);
        }
        std::string name = ExplorerDisplayName(entry);
        const std::size_t maxCharacters = static_cast<std::size_t>(
            std::max(0, (typeX - 42) / 6));
        if (name.size() > maxCharacters && maxCharacters > 3)
        {
            name.resize(maxCharacters - 3);
            name += "...";
        }
        DrawText(desktop.renderer, name, 36, y + 7, 1, textColor);
        DrawText(desktop.renderer, FileType(entry), typeX + 6, y + 7, 1, textColor);
        if (!entry.directory || entry.drive)
        {
            const std::string size = entry.drive && entry.size == 0 ?
                                         "N/D" : FormatFileSize(entry.size);
            DrawText(desktop.renderer, size, sizeX + 6, y + 7, 1, textColor);
        }
    }
    if (desktop.files.empty())
    {
        DrawText(desktop.renderer, "Esta pasta esta vazia.", 18, listTop + 10, 1, kDarkShadow);
    }

    // Barra de rolagem estilo Windows 95 com botões de seta ▲ e ▼
    if (totalRows > visibleRows && visibleRows > 0)
    {
        const int trackX = rowRight;
        const int trackY = headerY;
        const int trackHeight = clientY + clientH - 2 - trackY;
        const int arrowH = 16;

        FillCheckerboard(desktop.renderer, trackX, trackY + arrowH, scrollbarWidth,
                         std::max(0, trackHeight - 2 * arrowH), kLightHighlight, kWhite);

        // Botão superior ▲
        FillRect(desktop.renderer, trackX, trackY, scrollbarWidth, arrowH, kButtonColor);
        DrawBevel(desktop.renderer, trackX, trackY, scrollbarWidth, arrowH, false);
        SetColor(desktop.renderer, kBlack);
        SDL_RenderDrawLine(desktop.renderer, trackX + 7, trackY + 5, trackX + 8, trackY + 5);
        SDL_RenderDrawLine(desktop.renderer, trackX + 6, trackY + 6, trackX + 9, trackY + 6);
        SDL_RenderDrawLine(desktop.renderer, trackX + 5, trackY + 7, trackX + 10, trackY + 7);
        SDL_RenderDrawLine(desktop.renderer, trackX + 4, trackY + 8, trackX + 11, trackY + 8);

        // Botão inferior ▼
        const int downY = trackY + trackHeight - arrowH;
        FillRect(desktop.renderer, trackX, downY, scrollbarWidth, arrowH, kButtonColor);
        DrawBevel(desktop.renderer, trackX, downY, scrollbarWidth, arrowH, false);
        SetColor(desktop.renderer, kBlack);
        SDL_RenderDrawLine(desktop.renderer, trackX + 4, downY + 6, trackX + 11, downY + 6);
        SDL_RenderDrawLine(desktop.renderer, trackX + 5, downY + 7, trackX + 10, downY + 7);
        SDL_RenderDrawLine(desktop.renderer, trackX + 6, downY + 8, trackX + 9, downY + 8);
        SDL_RenderDrawLine(desktop.renderer, trackX + 7, downY + 9, trackX + 8, downY + 9);

        const int innerTrackY = trackY + arrowH;
        const int innerTrackH = std::max(16, trackHeight - 2 * arrowH);
        const int maxScroll = totalRows - visibleRows;
        const int thumbHeight = std::max(16, innerTrackH * visibleRows / totalRows);
        const int thumbTravel = std::max(0, innerTrackH - thumbHeight);
        const int thumbY = innerTrackY + (maxScroll > 0 ?
            thumbTravel * desktop.fileScroll / maxScroll : 0);
        FillRect(desktop.renderer, trackX, thumbY, scrollbarWidth, thumbHeight, kButtonColor);
        DrawBevel(desktop.renderer, trackX, thumbY, scrollbarWidth, thumbHeight, false);
    }
    }

    if (desktop.explorerMenu != ExplorerMenuNone)
    {
        int mouseX = 0;
        int mouseY = 0;
        SDL_GetMouseState(&mouseX, &mouseY);
        DrawExplorerMenu(desktop, mouseX, mouseY);
    }
    if (desktop.explorerContextMenuOpen)
    {
        int mouseX = 0;
        int mouseY = 0;
        SDL_GetMouseState(&mouseX, &mouseY);
        DrawExplorerContextMenu(desktop, mouseX, mouseY);
    }
    DrawExplorerDialog(desktop, width, height);
}

void DrawCalculator(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenCalculator, width, height, "Calculadora",
                 "TECLADO OU BOTOES | ENTER PARA CALCULAR | ESC PARA FECHAR",
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    const int displayX = std::max(40, width / 2 - 155);
    const int displayWidth = 310;
    FillRect(desktop.renderer, displayX, 58, displayWidth, 50, kWhite);
    DrawBevel(desktop.renderer, displayX, 58, displayWidth, 50, true);

    const std::string& expression = desktop.calculatorExpression;
    const std::size_t visibleStart = expression.size() > 48 ? expression.size() - 48 : 0;
    DrawText(desktop.renderer, expression.substr(visibleStart), displayX + 10, 70, 1, kBlack);
    DrawBoldText(desktop.renderer, desktop.calculatorResult, displayX + 10, 90, 1, kNavy);

    const char* buttons[16] = {
        "7", "8", "9", "/", "4", "5", "6", "*",
        "1", "2", "3", "-", "C", "0", "=", "+"
    };
    const int buttonWidth = 68;
    const int buttonHeight = 48;
    const int gap = 8;
    const int gridWidth = 4 * buttonWidth + 3 * gap;
    const int gridX = (width - gridWidth) / 2;
    const int gridY = 128;
    for (int i = 0; i < 16; ++i)
    {
        const int column = i % 4;
        const int row = i / 4;
        const int x = gridX + column * (buttonWidth + gap);
        const int y = gridY + row * (buttonHeight + gap);
        FillRect(desktop.renderer, x, y, buttonWidth, buttonHeight, kButtonColor);
        DrawBevel(desktop.renderer, x, y, buttonWidth, buttonHeight, false);
        SDL_Color labelColor = kNavy;
        if (column == 3 || i == 14)
        {
            labelColor = SDL_Color{ 192, 0, 0, 255 };
        }
        else if (i == 12)
        {
            labelColor = SDL_Color{ 128, 0, 0, 255 };
        }
        DrawCenteredText(desktop.renderer, buttons[i], x + buttonWidth / 2,
                         y + 18, 2, labelColor);
    }
}

std::vector<std::string> BuildEditorLines(const std::string& text, int columns)
{
    std::vector<std::string> lines(1);
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const char character = text[i];
        if (character == '\r')
        {
            continue;
        }
        if (character == '\n')
        {
            lines.push_back(std::string());
            continue;
        }
        if (static_cast<int>(lines.back().size()) >= columns)
        {
            lines.push_back(std::string());
        }
        lines.back() += character;
    }
    return lines;
}

void DrawEditor(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenEditor, width, height, "Bloco de Notas",
                 desktop.status.empty() ? "CTRL+S SALVA | ESC FECHA" :
                                          desktop.status,
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    FillRect(desktop.renderer, 10, 32, 80, 24, kButtonColor);
    DrawBevel(desktop.renderer, 10, 32, 80, 24, false);
    DrawText(desktop.renderer, "Salvar", 32, 40, 1, kBlack);
    DrawSprite(desktop.renderer, kSpriteFile16, 16, 16, 100, 36, false);
    DrawText(desktop.renderer, desktop.editorFile, 122, 40, 1, kNavy);
    FillRect(desktop.renderer, 10, 62, width - 20, height - 94, kWhite);
    DrawBevel(desktop.renderer, 10, 62, width - 20, height - 94, true);

    SDL_Rect clip = { 14, 66, width - 28, height - 102 };
    SDL_RenderSetClipRect(desktop.renderer, &clip);
    const int columns = std::max(1, (width - 44) / 6);
    const int visibleLines = std::max(1, (height - 94) / 10);
    std::vector<std::string> lines = BuildEditorLines(desktop.editorText, columns);
    if (!lines.empty() && static_cast<int>(lines.back().size()) >= columns)
    {
        lines.push_back(std::string());
    }
    const int cursorLine = static_cast<int>(lines.size()) - 1;
    const int firstVisibleLine = std::max(0, static_cast<int>(lines.size()) - visibleLines);
    for (int lineNumber = firstVisibleLine;
         lineNumber < static_cast<int>(lines.size()); ++lineNumber)
    {
        DrawText(desktop.renderer, lines[lineNumber], 17,
                 70 + (lineNumber - firstVisibleLine) * 10, 1, kBlack);
    }
    const int cursorColumn = static_cast<int>(lines.back().size());
    const int cursorX = 17 + cursorColumn * 6;
    const int cursorY = 70 + (cursorLine - firstVisibleLine) * 10;
    SetColor(desktop.renderer, kBlack);
    SDL_RenderDrawLine(desktop.renderer, cursorX, cursorY, cursorX, cursorY + 8);
    SDL_RenderSetClipRect(desktop.renderer, NULL);
}

unsigned int MemoryUsedInArea(const Desktop& desktop, int area)
{
    unsigned int used = 0;
    for (std::size_t i = 0; i < desktop.memoryBlocks.size(); ++i)
    {
        if (desktop.memoryBlocks[i].area == area)
        {
            used += desktop.memoryBlocks[i].size;
        }
    }
    return used;
}

void DrawMemory(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenMemory, width, height,
                 "Mapa de Memoria Simulada - 1 MiB",
                 desktop.status.empty() ?
                     "SIMULACAO INDEPENDENTE DO KERNEL C" :
                     desktop.status,
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    const unsigned int areaSizes[] = {
        kGuiConventionalRam, kGuiUpperRam, kGuiRomSize
    };
    const unsigned int areaStarts[] = { 0x05000, 0xA0000, 0xC0000 };
    const char* areaNames[] = { "CONVENCIONAL", "UPPER MEMORY", "ROM / CACHE" };
    for (int area = 0; area < 3; ++area)
    {
        const int y = 58 + area * 78;
        const unsigned int used = MemoryUsedInArea(desktop, area);
        const unsigned int total = areaSizes[area];
        const unsigned int free = total - std::min(total, used);
        std::ostringstream label;
        label << areaNames[area];
        if (area == 2)
        {
            label << "  RESERVADA " << total / 1024 << " KB";
        }
        else
        {
            label << "  USADO " << used / 1024
                  << " KB  LIVRE " << free / 1024 << " KB";
        }
        DrawBoldText(desktop.renderer, label.str(), 32, y, 1, kBlack);
        FillRect(desktop.renderer, 32, y + 16, width - 64, 34, kNavy);
        DrawBevel(desktop.renderer, 32, y + 16, width - 64, 34, true);
        if (area == 2)
        {
            FillRect(desktop.renderer, 34, y + 18, width - 68, 30,
                     SDL_Color{ 96, 96, 96, 255 });
        }
        else
        {
            FillRect(desktop.renderer, 34, y + 18, width - 68, 30,
                     SDL_Color{ 0, 160, 0, 255 });
        }
        if (area == 0)
        {
            DrawText(desktop.renderer, "20 KB RESERVADOS PARA O SISTEMA",
                     42, y + 27, 1, kWhite);
        }
        else if (area == 1)
        {
            DrawText(desktop.renderer, "BLOCOS ALOCADOS EM VERMELHO",
                     42, y + 27, 1, kWhite);
        }
        else
        {
            DrawText(desktop.renderer, "ROM / VIDEO RESERVADA",
                     42, y + 27, 1, kWhite);
        }
        for (std::size_t i = 0; i < desktop.memoryBlocks.size(); ++i)
        {
            const MemoryBlock& block = desktop.memoryBlocks[i];
            if (block.area == area)
            {
                const int blockX = 34 + static_cast<int>(
                    static_cast<unsigned long long>(width - 68) *
                    (block.address - areaStarts[area]) / total);
                const int blockWidth = std::max(2, static_cast<int>(
                    static_cast<unsigned long long>(width - 68) *
                    block.size / total));
                FillRect(desktop.renderer, blockX, y + 18, blockWidth, 30,
                         SDL_Color{ 192, 0, 0, 255 });
            }
        }
        std::ostringstream address;
        address << "INICIO 0X" << std::hex << areaStarts[area];
        DrawText(desktop.renderer, address.str(), 32, y + 55, 1, kNavy);
    }

    const int buttonY = 315;
    const int buttonWidth = std::min(180, (width - 90) / 4);
    const char* actions[] = { "ALOCAR 16 KB", "LIBERAR ULTIMO", "LIMPAR TUDO", "SALVAR DUMP" };
    for (int i = 0; i < 4; ++i)
    {
        const int x = 18 + i * (buttonWidth + 12);
        FillRect(desktop.renderer, x, buttonY, buttonWidth, 30, kButtonColor);
        DrawBevel(desktop.renderer, x, buttonY, buttonWidth, 30, false);
        DrawCenteredText(desktop.renderer, actions[i], x + buttonWidth / 2,
                         buttonY + 11, 1, kBlack);
    }
    std::ostringstream blocks;
    blocks << "BLOCOS ATIVOS: " << desktop.memoryBlocks.size();
    for (std::size_t i = 0; i < desktop.memoryBlocks.size() && i < 5; ++i)
    {
        blocks << "  0X" << std::hex << desktop.memoryBlocks[i].address
               << std::dec << " " << desktop.memoryBlocks[i].size / 1024 << " KB";
    }
    DrawText(desktop.renderer, blocks.str(), 26, 362, 1, kBlack);
}

void DrawHelpSection(SDL_Renderer* renderer, int x, int y, int width,
                     const std::string& heading,
                     const std::string& firstLine,
                     const std::string& secondLine)
{
    FillRect(renderer, x, y, width, 18, kButtonColor);
    DrawBevel(renderer, x, y, width, 18, false);
    DrawBoldText(renderer, heading, x + 7, y + 6, 1, kBlack);
    DrawText(renderer, firstLine, x + 10, y + 23, 1, kBlack);
    DrawText(renderer, secondLine, x + 10, y + 34, 1, kBlack);
}

void DrawHelp(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenHelp, width, height,
                 "Ajuda do MiniSO 95",
                 "F1: Abrir ajuda | Esc: Fechar",
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));

    const int panelX = 16;
    const int panelY = 36;
    const int panelWidth = width - 32;
    const int panelHeight = height - 104;
    FillRect(desktop.renderer, panelX, panelY, panelWidth, panelHeight, kWhite);
    DrawBevel(desktop.renderer, panelX, panelY, panelWidth, panelHeight, true);
    DrawSprite(desktop.renderer, kSpriteHelp16, 16, 16, panelX + 12, panelY + 12,
               false);
    DrawBoldText(desktop.renderer, "Bem-vindo ao MiniSO 95",
                 panelX + 36, panelY + 12, 1, kNavy);
    DrawText(desktop.renderer, "Consulte os topicos para conhecer os recursos.",
             panelX + 36, panelY + 27, 1, kBlack);

    const int sectionX = panelX + 12;
    const int sectionWidth = panelWidth - 24;
    DrawHelpSection(desktop.renderer, sectionX, panelY + 52, sectionWidth,
                    "Arquivos e pastas",
                    "Meu Computador mostra unidades Windows e o disco virtual V:.",
                    "Use Arquivo ou o botao direito para criar, renomear e excluir.");
    DrawHelpSection(desktop.renderer, sectionX, panelY + 101, sectionWidth,
                    "Aplicativos",
                    "Abra textos ate 64 KB, imagens e sons pelo Explorador.",
                    "A Calculadora aceita teclado; o Bloco de Notas salva com Ctrl+S.");
    DrawHelpSection(desktop.renderer, sectionX, panelY + 150, sectionWidth,
                    "Jogos",
                    "Cobra, Adivinha, Campo Minado, Pong, Tetris e Doom.",
                    "Doom usa 256 KB simulados enquanto estiver aberto.");
    DrawHelpSection(desktop.renderer, sectionX, panelY + 199, sectionWidth,
                    "Memoria e sistema",
                    "O Gerenciador mostra e finaliza GUI e Doom.",
                    "F2 alterna o efeito VGA; MS-DOS inicia o kernel C original.");

    DrawExplorerButton(desktop.renderer, width - 98, height - 56, 72, "OK");
}

void DrawTaskManager(Desktop& desktop, int width, int height)
{
    const unsigned int usable = kGuiConventionalRam + kGuiUpperRam;
    const unsigned int used = MemoryUsedInArea(desktop, 0) +
                              MemoryUsedInArea(desktop, 1);
    const unsigned int free = usable - std::min(usable, used);
    DrawAppFrame(desktop.renderer, ScreenTaskManager, width, height,
                 "Gerenciador de Tarefas",
                 "PROCESSOS DA RAM SIMULADA - ATUALIZACAO CONTINUA",
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));

    std::ostringstream summary;
    summary << "RAM FISICA: " << kGuiRamSize / 1024 << " KB"
            << "   EM USO: " << used / 1024 << " KB"
            << "   DISPONIVEL: " << free / 1024 << " KB";
    DrawBoldText(desktop.renderer, summary.str(), 28, 62, 1, kNavy);

    const int barX = 28;
    const int barY = 82;
    const int barWidth = width - 56;
    FillRect(desktop.renderer, barX, barY, barWidth, 24, kWhite);
    DrawBevel(desktop.renderer, barX, barY, barWidth, 24, true);
    const int usedWidth = static_cast<int>(
        static_cast<unsigned long long>(barWidth - 4) * used / usable);
    if (usedWidth > 0)
    {
        FillRect(desktop.renderer, barX + 2, barY + 2, usedWidth, 20,
                 SDL_Color{ 0, 128, 0, 255 });
    }
    DrawText(desktop.renderer,
             "USAVEL 748 KB | SISTEMA RESERVADO 20 KB | ROM/VIDEO 256 KB",
             30, 114, 1, kBlack);

    const int tableX = 24;
    const int tableWidth = width - 48;
    const int headerY = 137;
    FillRect(desktop.renderer, tableX, headerY, tableWidth, 23, kNavy);
    DrawText(desktop.renderer, "PROCESSO", tableX + 8, headerY + 7, 1, kWhite);
    DrawText(desktop.renderer, "PID", tableX + tableWidth - 220,
             headerY + 7, 1, kWhite);
    DrawText(desktop.renderer, "MEMORIA", tableX + tableWidth - 150,
             headerY + 7, 1, kWhite);
    DrawText(desktop.renderer, "ESTADO", tableX + tableWidth - 76,
             headerY + 7, 1, kWhite);

    const int rowHeight = 24;
    int rowY = headerY + 25;
    FillRect(desktop.renderer, tableX, rowY, tableWidth, rowHeight, kButtonColor);
    DrawText(desktop.renderer, "Kernel MiniSO", tableX + 8, rowY + 7, 1, kBlack);
    DrawText(desktop.renderer, "SYSTEM", tableX + tableWidth - 220,
             rowY + 7, 1, kBlack);
    DrawText(desktop.renderer, "20 KB", tableX + tableWidth - 150,
             rowY + 7, 1, kBlack);
    DrawText(desktop.renderer, "ATIVO", tableX + tableWidth - 76,
             rowY + 7, 1, kBlack);

    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        rowY += rowHeight;
        if (rowY + rowHeight >= height - 58)
        {
            break;
        }
        const AppWindow& app = desktop.appWindows[i];
        const bool selected = app.id == desktop.selectedTaskWindowId;
        FillRect(desktop.renderer, tableX, rowY, tableWidth, rowHeight,
                 selected ? kNavy : (i % 2 == 0 ? kWhite : kLightHighlight));
        const SDL_Color textColor = selected ? kWhite : kBlack;
        DrawText(desktop.renderer, ScreenTitle(app.screen), tableX + 8,
                 rowY + 7, 1, textColor);
        std::ostringstream pid;
        pid << app.id;
        DrawText(desktop.renderer, pid.str(), tableX + tableWidth - 220,
                 rowY + 7, 1, textColor);
        std::ostringstream memory;
        memory << app.ramBytes / 1024 << " KB";
        DrawText(desktop.renderer, memory.str(), tableX + tableWidth - 150,
                 rowY + 7, 1, textColor);
        const bool minimized =
            (SDL_GetWindowFlags(app.window) & SDL_WINDOW_MINIMIZED) != 0;
        DrawText(desktop.renderer, minimized ? "OCULTO" : "ATIVO",
                 tableX + tableWidth - 76, rowY + 7, 1, textColor);
    }

    if (desktop.doomProcessHandle != PROCESS_HANDLE_EMPTY)
    {
        rowY += rowHeight;
        if (rowY + rowHeight < height - 58)
        {
            const bool selected = desktop.selectedDoomTask;
            FillRect(desktop.renderer, tableX, rowY, tableWidth, rowHeight,
                     selected ? kNavy :
                         (desktop.appWindows.size() % 2 == 0 ?
                              kWhite : kLightHighlight));
            const SDL_Color textColor = selected ? kWhite : kBlack;
            DrawText(desktop.renderer, "Chocolate Doom", tableX + 8,
                     rowY + 7, 1, textColor);
            std::ostringstream pid;
            pid << desktop.doomProcessId;
            DrawText(desktop.renderer, pid.str(), tableX + tableWidth - 220,
                     rowY + 7, 1, textColor);
            std::ostringstream memory;
            memory << MemoryUsedByOwner(desktop, kDoomMemoryOwner) / 1024
                   << " KB";
            DrawText(desktop.renderer, memory.str(), tableX + tableWidth - 150,
                     rowY + 7, 1, textColor);
            DrawText(desktop.renderer, "ATIVO",
                     tableX + tableWidth - 76, rowY + 7, 1, textColor);
        }
    }

    const unsigned int manualMemory =
        MemoryUsedByOwner(desktop, kManualMemoryOwner);
    if (manualMemory > 0 && rowY + rowHeight < height - 58)
    {
        rowY += rowHeight;
        FillRect(desktop.renderer, tableX, rowY, tableWidth, rowHeight,
                 SDL_Color{ 255, 240, 192, 255 });
        DrawText(desktop.renderer, "Alocacao manual", tableX + 8,
                 rowY + 7, 1, kBlack);
        DrawText(desktop.renderer, "-", tableX + tableWidth - 220,
                 rowY + 7, 1, kBlack);
        std::ostringstream memory;
        memory << manualMemory / 1024 << " KB";
        DrawText(desktop.renderer, memory.str(), tableX + tableWidth - 150,
                 rowY + 7, 1, kBlack);
        DrawText(desktop.renderer, "ALOCADA", tableX + tableWidth - 76,
                 rowY + 7, 1, kBlack);
    }

    const int buttonY = height - 52;
    const int buttonWidth = 210;
    FillRect(desktop.renderer, 24, buttonY, buttonWidth, 28, kButtonColor);
    DrawBevel(desktop.renderer, 24, buttonY, buttonWidth, 28, false);
    DrawCenteredText(desktop.renderer, "FINALIZAR TAREFA",
                     24 + buttonWidth / 2, buttonY + 10, 1, kBlack);
    DrawText(desktop.renderer,
             "RAM simulada do MiniSO; nao representa a do Windows.",
             250, buttonY + 10, 1, kBlack);
}

void DrawGuessGame(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenGuessGame, width, height,
                 "Jogo: Adivinhe o Numero",
                 "ESC PARA FECHAR",
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    DrawCenteredText(desktop.renderer, "TENTE ADIVINHAR UM NUMERO", width / 2, 106, 2, kNavy);
    DrawCenteredText(desktop.renderer, "ENTRE 1 E 100", width / 2, 130, 2, kNavy);
    FillRect(desktop.renderer, width / 2 - 90, 176, 180, 48, kWhite);
    DrawBevel(desktop.renderer, width / 2 - 90, 176, 180, 48, true);
    DrawCenteredText(desktop.renderer, desktop.gameInput, width / 2, 194, 2, kBlack);
    DrawCenteredText(desktop.renderer, desktop.status, width / 2, 256, 1, kBlack);
    if (desktop.guessWon)
    {
        std::ostringstream result;
        result << "ACERTOU EM " << desktop.guessCount << " TENTATIVAS";
        DrawCenteredText(desktop.renderer, result.str(), width / 2, 284, 1, kNavy);
    }
    (void)height;
}

void DrawSnakeGame(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenSnakeGame, width, height, "Jogo da Cobra",
                 desktop.status.empty() ? "USE AS SETAS OU WASD | ESC PARA SAIR" :
                                          desktop.status,
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    const int cell = 20;
    const int columns = std::max(1, (width - 60) / cell);
    const int rows = std::max(1, (height - 120) / cell);
    const int boardWidth = columns * cell;
    const int boardHeight = rows * cell;
    const int left = (width - boardWidth) / 2;
    const int top = 50;
    FillRect(desktop.renderer, left, top, boardWidth, boardHeight, kBlack);
    DrawBevel(desktop.renderer, left, top, boardWidth, boardHeight, true);
    FillRect(desktop.renderer, left + desktop.foodX * cell + 2,
             top + desktop.foodY * cell + 2, cell - 4, cell - 4,
             SDL_Color{ 255, 0, 0, 255 });
    for (std::size_t i = 0; i < desktop.snakeBody.size(); ++i)
    {
        FillRect(desktop.renderer, left + desktop.snakeBody[i].x * cell + 2,
                 top + desktop.snakeBody[i].y * cell + 2, cell - 4, cell - 4,
                 SDL_Color{ 0, 220, 0, 255 });
    }
    std::ostringstream score;
    score << "PONTOS: " << desktop.snakeScore;
    DrawCenteredText(desktop.renderer, score.str(), width / 2,
                     top + boardHeight + 14, 1, kBlack);
}

void DrawVirtualDefragmenter(Desktop& desktop, int width, int height)
{
    const std::string state = desktop.defragRunning ? "DESFRAGMENTANDO..." :
        (desktop.defragProgress >= 64 ? "OTIMIZACAO CONCLUIDA" :
                                        "PRONTO PARA OTIMIZAR");
    DrawAppFrame(desktop.renderer, ScreenDefragmenter, width, height,
                 "Desfragmentador de Disco",
                 "DISCO DE TESTE | C: REAL NAO E ALTERADO | " + state,
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    DrawBoldText(desktop.renderer, "MAPA DE BLOCOS DO DISCO VIRTUAL",
                 width / 2 - TextWidth("MAPA DE BLOCOS DO DISCO VIRTUAL", 1) / 2,
                 64, 1, kNavy);

    const SDL_Color colors[] = {
        { 0, 0, 160, 255 }, { 0, 128, 0, 255 },
        { 160, 0, 0, 255 }, { 128, 0, 128, 255 },
        { 192, 96, 0, 255 }, { 0, 128, 128, 255 },
        { 128, 64, 0, 255 }, { 64, 64, 128, 255 }
    };
    const int cellWidth = std::min(66, (width - 80) / 8);
    const int cellHeight = 28;
    const int left = (width - cellWidth * 8) / 2;
    const int top = 92;
    for (int block = 0; block < 64; ++block)
    {
        const int x = left + (block % 8) * cellWidth;
        const int y = top + (block / 8) * (cellHeight + 3);
        const int file = desktop.virtualDiskBlocks[block];
        FillRect(desktop.renderer, x, y, cellWidth - 3, cellHeight,
                 file < 0 ? kWhite : colors[file]);
        DrawBevel(desktop.renderer, x, y, cellWidth - 3, cellHeight, true);
        if (file < 0)
        {
            DrawCenteredText(desktop.renderer, "--", x + (cellWidth - 3) / 2,
                             y + 10, 1, kBlack);
        }
        else
        {
            DrawCenteredText(desktop.renderer, desktop.virtualDiskFiles[file],
                             x + (cellWidth - 3) / 2, y + 10, 1, kWhite);
        }
    }

    const int legendY = top + 8 * (cellHeight + 3) + 6;
    for (std::size_t file = 0; file < desktop.virtualDiskFiles.size(); ++file)
    {
        const int x = 25 + static_cast<int>(file % 4) * (width - 50) / 4;
        const int y = legendY + static_cast<int>(file / 4) * 14;
        FillRect(desktop.renderer, x, y, 10, 10, colors[file]);
        DrawText(desktop.renderer, desktop.virtualDiskFiles[file],
                 x + 15, y + 1, 1, kBlack);
    }

    const int buttonY = height - 62;
    DrawExplorerButton(desktop.renderer, width / 2 - 170, buttonY, 158,
                       "Desfragmentar");
    DrawExplorerButton(desktop.renderer, width / 2 + 12, buttonY, 132,
                       "Reiniciar");
}

void DrawMediaViewer(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenMediaViewer, width, height,
                 "Visualizador de Midia",
                 desktop.status.empty() ? "BMP PNG JPG JPEG WAV MP3" :
                                          desktop.status,
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    AppWindow* mediaApp = NULL;
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].screen == ScreenMediaViewer &&
            desktop.appWindows[i].renderer == desktop.renderer)
        {
            mediaApp = &desktop.appWindows[i];
            break;
        }
    }

    if (desktop.mediaIsAudio)
    {
        DrawCenteredText(desktop.renderer, "AUDIO", width / 2, height / 2 - 36,
                         3, kNavy);
        DrawCenteredText(desktop.renderer, desktop.mediaPath, width / 2,
                         height / 2 + 8, 1, kBlack);
        DrawCenteredText(desktop.renderer,
                         desktop.mediaPlaying ? "REPRODUZINDO" : "PAUSADO",
                         width / 2, height / 2 + 32, 1, kNavy);
        return;
    }

    if (mediaApp == NULL || mediaApp->mediaTexture == NULL ||
        mediaApp->mediaWidth <= 0 || mediaApp->mediaHeight <= 0)
    {
        DrawCenteredText(desktop.renderer, "NAO HA IMAGEM CARREGADA",
                         width / 2, height / 2, 1, kDarkShadow);
        return;
    }

    const int availableWidth = std::max(1, width - 48);
    const int availableHeight = std::max(1, height - 92);
    const double scale = std::min(
        1.0, std::min(static_cast<double>(availableWidth) / mediaApp->mediaWidth,
                      static_cast<double>(availableHeight) / mediaApp->mediaHeight));
    const int imageWidth = std::max(1, static_cast<int>(mediaApp->mediaWidth * scale));
    const int imageHeight = std::max(1, static_cast<int>(mediaApp->mediaHeight * scale));
    SDL_Rect destination = {
        (width - imageWidth) / 2, 56 + (height - 76 - imageHeight) / 2,
        imageWidth, imageHeight
    };
    FillRect(desktop.renderer, destination.x - 2, destination.y - 2,
             destination.w + 4, destination.h + 4, kWhite);
    DrawBevel(desktop.renderer, destination.x - 2, destination.y - 2,
              destination.w + 4, destination.h + 4, true);
    if (SDL_RenderCopy(desktop.renderer, mediaApp->mediaTexture, NULL,
                       &destination) != 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Falha ao desenhar imagem: %s", SDL_GetError());
    }
}

void DrawMinesweeper(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenMinesweeper, width, height,
                 "Campo Minado",
                 desktop.status.empty() ?
                     "CLIQUE PARA REVELAR | BOTAO DIREITO PARA MARCAR" :
                     desktop.status,
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    const int cell = 38;
    const int gridWidth = kMineColumns * cell;
    const int gridX = (width - gridWidth) / 2;
    const int gridY = 92;
    const SDL_Color numberColors[] = {
        kNavy, SDL_Color{ 0, 128, 0, 255 }, SDL_Color{ 192, 0, 0, 255 },
        SDL_Color{ 0, 0, 96, 255 }, SDL_Color{ 128, 0, 0, 255 },
        SDL_Color{ 0, 128, 128, 255 }, SDL_Color{ 0, 0, 0, 255 },
        SDL_Color{ 96, 96, 96, 255 }
    };
    for (int row = 0; row < kMineRows; ++row)
    {
        for (int column = 0; column < kMineColumns; ++column)
        {
            const int x = gridX + column * cell;
            const int y = gridY + row * cell;
            if (desktop.mineRevealed[row][column])
            {
                FillRect(desktop.renderer, x, y, cell - 1, cell - 1,
                         desktop.mines[row][column] ?
                             SDL_Color{ 255, 96, 96, 255 } :
                             SDL_Color{ 208, 208, 208, 255 });
                if (!desktop.mines[row][column] &&
                    desktop.mineAdjacent[row][column] > 0)
                {
                    DrawCenteredText(
                        desktop.renderer,
                        std::to_string(desktop.mineAdjacent[row][column]),
                        x + cell / 2, y + 13, 2,
                        numberColors[desktop.mineAdjacent[row][column] - 1]);
                }
                else if (desktop.mines[row][column])
                {
                    DrawCenteredText(desktop.renderer, "*", x + cell / 2,
                                     y + 12, 2, kBlack);
                }
            }
            else
            {
                FillRect(desktop.renderer, x, y, cell - 1, cell - 1, kButtonColor);
                DrawBevel(desktop.renderer, x, y, cell - 1, cell - 1, false);
                if (desktop.mineFlagged[row][column])
                {
                    DrawCenteredText(desktop.renderer, "F", x + cell / 2,
                                     y + 13, 2, SDL_Color{ 192, 0, 0, 255 });
                }
            }
        }
    }
}

void DrawPong(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenPong, width, height, "Pong",
                 desktop.status.empty() ? "W/S PARA MOVER | PRIMEIRO A 5 PONTOS" :
                                          desktop.status,
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    const int boardWidth = std::min(600, width - 40);
    const int left = (width - boardWidth) / 2;
    const int top = 88;
    const int bottom = height - 58;
    DrawBevel(desktop.renderer, left, top, boardWidth, bottom - top, true);
    DrawCenteredText(desktop.renderer,
                     std::to_string(desktop.pongPlayerScore) + "     " +
                         std::to_string(desktop.pongComputerScore),
                     width / 2, 60, 2, kNavy);
    for (int y = top + 8; y < bottom - 8; y += 18)
    {
        FillRect(desktop.renderer, width / 2 - 2, y, 4, 10, kDarkShadow);
    }
    FillRect(desktop.renderer, left + 20, desktop.pongPlayerY - 36,
             12, 72, kNavy);
    FillRect(desktop.renderer, left + boardWidth - 32,
             desktop.pongComputerY - 36, 12, 72, kNavy);
    FillRect(desktop.renderer, desktop.pongBallX - 7, desktop.pongBallY - 7,
             14, 14, kBlack);
}

void DrawTetris(Desktop& desktop, int width, int height)
{
    DrawAppFrame(desktop.renderer, ScreenTetris, width, height, "Tetris",
                 desktop.status.empty() ?
                     "ESQUERDA/DIREITA: MOVER | CIMA: GIRAR | ESPACO: SOLTAR" :
                     desktop.status,
                 desktop.appWindowFocused, CurrentAppWindowMaximized(desktop));
    const int cell = 21;
    const int boardWidth = kTetrisColumns * cell;
    const int boardHeight = kTetrisRows * cell;
    const int left = (width - boardWidth) / 2;
    const int top = 74;
    const SDL_Color colors[] = {
        kBlack, SDL_Color{ 0, 220, 220, 255 }, SDL_Color{ 240, 220, 0, 255 },
        SDL_Color{ 160, 0, 200, 255 }, SDL_Color{ 0, 200, 0, 255 },
        SDL_Color{ 220, 0, 0, 255 }, SDL_Color{ 0, 80, 220, 255 },
        SDL_Color{ 240, 128, 0, 255 }
    };
    FillRect(desktop.renderer, left - 2, top - 2, boardWidth + 4,
             boardHeight + 4, kDarkShadow);
    for (int row = 0; row < kTetrisRows; ++row)
    {
        for (int column = 0; column < kTetrisColumns; ++column)
        {
            int piece = desktop.tetrisBoard[row][column];
            if (!desktop.tetrisGameOver)
            {
                for (int cellIndex = 0; cellIndex < 4; ++cellIndex)
                {
                    int offsetX = 0;
                    int offsetY = 0;
                    GetTetrisCell(desktop.tetrisPiece, desktop.tetrisRotation,
                                  cellIndex, offsetX, offsetY);
                    if (desktop.tetrisX + offsetX == column &&
                        desktop.tetrisY + offsetY == row)
                    {
                        piece = desktop.tetrisPiece + 1;
                    }
                }
            }
            const int x = left + column * cell;
            const int y = top + row * cell;
            FillRect(desktop.renderer, x, y, cell - 1, cell - 1,
                     piece == 0 ? SDL_Color{ 32, 32, 32, 255 } :
                                  colors[piece]);
            if (piece != 0)
            {
                DrawBevel(desktop.renderer, x, y, cell - 1, cell - 1, false);
            }
        }
    }
    DrawText(desktop.renderer,
             "PONTOS " + std::to_string(desktop.tetrisScore),
             left + boardWidth + 18, top + 20, 1, kBlack);
    DrawText(desktop.renderer,
             "LINHAS " + std::to_string(desktop.tetrisLines),
             left + boardWidth + 18, top + 42, 1, kBlack);
}

void DrawAppScreen(Desktop& desktop)
{
    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
    SDL_SetRenderDrawColor(desktop.renderer, kDesktopColor.r, kDesktopColor.g,
                           kDesktopColor.b, kDesktopColor.a);
    SDL_RenderClear(desktop.renderer);
    switch (desktop.screen)
    {
    case ScreenExplorer:
        DrawExplorer(desktop, width, height);
        break;
    case ScreenCalculator:
        DrawCalculator(desktop, width, height);
        break;
    case ScreenEditor:
        DrawEditor(desktop, width, height);
        break;
    case ScreenMemory:
        DrawMemory(desktop, width, height);
        break;
    case ScreenGuessGame:
        DrawGuessGame(desktop, width, height);
        break;
    case ScreenSnakeGame:
        DrawSnakeGame(desktop, width, height);
        break;
    case ScreenMediaViewer:
        DrawMediaViewer(desktop, width, height);
        break;
    case ScreenMinesweeper:
        DrawMinesweeper(desktop, width, height);
        break;
    case ScreenPong:
        DrawPong(desktop, width, height);
        break;
    case ScreenTetris:
        DrawTetris(desktop, width, height);
        break;
    case ScreenDefragmenter:
        DrawVirtualDefragmenter(desktop, width, height);
        break;
    case ScreenTaskManager:
        DrawTaskManager(desktop, width, height);
        break;
    case ScreenHelp:
        DrawHelp(desktop, width, height);
        break;
    case ScreenDesktop:
        break;
    }
    PresentFrame(desktop);
}

MenuCommand GetMenuCommand(int mouseX, int mouseY, int height)
{
    const int menuHeight = kMenuItemCount * kMenuItemHeight + 12;
    const int menuX = 4;
    const int menuY = height - kTaskbarHeight - menuHeight;
    if (mouseX < menuX + 30 || mouseX >= menuX + kMenuWidth - 4 ||
        mouseY < menuY + 4 || mouseY >= menuY + 4 + kMenuItemCount * kMenuItemHeight)
    {
        return MenuNone;
    }

    const int index = (mouseY - menuY - 4) / kMenuItemHeight;
    switch (index)
    {
    case 0: return MenuDos;
    case 1: return MenuComputer;
    case 2: return MenuCalculator;
    case 3: return MenuEditor;
    case 4: return MenuMemory;
    case 5: return MenuDefragmenter;
    case 6: return MenuGuessGame;
    case 7: return MenuSnakeGame;
    case 8: return MenuMinesweeper;
    case 9: return MenuPong;
    case 10: return MenuTetris;
    case 11: return MenuDoom;
    case 12: return MenuTaskManager;
    case 13: return MenuToggleVga;
    case 14: return MenuHelp;
    case 15: return MenuAbout;
    case 16: return MenuShutdown;
    default: return MenuNone;
    }
}

void LaunchGuiEditor(Desktop& desktop)
{
    if (!HasAppWindow(desktop, ScreenExplorer))
    {
        OpenExplorer(desktop);
    }
    desktop.editorText.clear();
    char* basePath = SDL_GetBasePath();
    const std::string documentDirectory = basePath == NULL ? "." : basePath;
    if (basePath != NULL)
    {
        SDL_free(basePath);
    }
    desktop.editorFile = JoinPath(documentDirectory, "miniso-notas.txt");
    desktop.editorUsesVfs = false;
    desktop.pathBeforeEditor = desktop.currentPath;
    desktop.status = "NOVO DOCUMENTO | CTRL+S PARA CRIAR";
    desktop.screen = ScreenEditor;
    SDL_StartTextInput();
}

void HandleMenuCommand(Desktop& desktop, MenuCommand command)
{
    desktop.menuOpen = false;
    switch (command)
    {
    case MenuDos:
        LaunchDosMode(desktop);
        break;
    case MenuComputer:
        if (!HasAppWindow(desktop, ScreenExplorer))
        {
            OpenExplorer(desktop);
        }
        OpenAppWindow(desktop, ScreenExplorer);
        break;
    case MenuCalculator:
        if (!HasAppWindow(desktop, ScreenCalculator))
        {
            desktop.calculatorExpression.clear();
            desktop.calculatorResult.clear();
        }
        OpenAppWindow(desktop, ScreenCalculator);
        break;
    case MenuEditor:
        if (HasAppWindow(desktop, ScreenEditor))
        {
            OpenAppWindow(desktop, ScreenEditor);
        }
        else
        {
            LaunchGuiEditor(desktop);
            OpenAppWindow(desktop, ScreenEditor);
        }
        break;
    case MenuMemory:
        if (!HasAppWindow(desktop, ScreenMemory))
        {
            desktop.status.clear();
        }
        OpenAppWindow(desktop, ScreenMemory);
        break;
    case MenuDefragmenter:
        StartVirtualDefragmenter(desktop);
        break;
    case MenuGuessGame:
        if (!HasAppWindow(desktop, ScreenGuessGame))
        {
            StartGuessGame(desktop);
        }
        OpenAppWindow(desktop, ScreenGuessGame);
        break;
    case MenuSnakeGame:
        if (!HasAppWindow(desktop, ScreenSnakeGame))
        {
            StartSnakeGame(desktop);
        }
        OpenAppWindow(desktop, ScreenSnakeGame);
        break;
    case MenuMinesweeper:
        if (!HasAppWindow(desktop, ScreenMinesweeper))
        {
            StartMinesweeper(desktop);
        }
        OpenAppWindow(desktop, ScreenMinesweeper);
        break;
    case MenuPong:
        if (!HasAppWindow(desktop, ScreenPong))
        {
            StartPong(desktop);
        }
        OpenAppWindow(desktop, ScreenPong);
        break;
    case MenuTetris:
        if (!HasAppWindow(desktop, ScreenTetris))
        {
            StartTetris(desktop);
        }
        OpenAppWindow(desktop, ScreenTetris);
        break;
    case MenuDoom:
        LaunchDoom(desktop);
        break;
    case MenuTaskManager:
        desktop.selectedTaskWindowId = 0;
        desktop.selectedDoomTask = false;
        OpenAppWindow(desktop, ScreenTaskManager);
        break;
    case MenuToggleVga:
        desktop.vgaEffect = !desktop.vgaEffect;
        break;
    case MenuHelp:
        OpenAppWindow(desktop, ScreenHelp);
        break;
    case MenuAbout:
        ShowMessage("Sobre o MiniSO",
                    "MiniSO em C++ com SDL2 (Interface estilo Windows 95).\n"
                    "GUI e kernel C compartilham o disco virtual MiniSO (V:).\n"
                    "A RAM simulada da GUI e independente da RAM do kernel.",
                    SDL_MESSAGEBOX_INFORMATION);
        break;
    case MenuShutdown:
        desktop.running = false;
        break;
    case MenuNone:
        break;
    }
}

void CloseCurrentApp(Desktop& desktop)
{
    if (desktop.activeAppWindow >= 0)
    {
        RemoveAppWindow(desktop, desktop.activeAppWindow);
    }
    desktop.menuOpen = false;
    desktop.screen = ScreenDesktop;
    SDL_StopTextInput();
}

void HandleCalculatorButton(Desktop& desktop, int x, int y, int width)
{
    const int buttonWidth = 68;
    const int buttonHeight = 48;
    const int gap = 8;
    const int gridWidth = 4 * buttonWidth + 3 * gap;
    const int gridX = (width - gridWidth) / 2;
    const int gridY = 128;
    if (x < gridX || x >= gridX + gridWidth || y < gridY)
    {
        return;
    }
    const int column = (x - gridX) / (buttonWidth + gap);
    const int row = (y - gridY) / (buttonHeight + gap);
    if (column < 0 || column >= 4 || row < 0 || row >= 4 ||
        (x - gridX) % (buttonWidth + gap) >= buttonWidth ||
        (y - gridY) % (buttonHeight + gap) >= buttonHeight)
    {
        return;
    }
    const char* buttons[16] = {
        "7", "8", "9", "/", "4", "5", "6", "*",
        "1", "2", "3", "-", "C", "0", "=", "+"
    };
    const std::string key(buttons[row * 4 + column]);
    if (key == "C")
    {
        desktop.calculatorExpression.clear();
        desktop.calculatorResult.clear();
    }
    else if (key == "=")
    {
        Calculate(desktop);
    }
    else
    {
        const std::size_t previousSize = desktop.calculatorExpression.size();
        desktop.calculatorExpression += key;
        if (!RefreshAppMemoryForScreen(desktop, ScreenCalculator))
        {
            desktop.calculatorExpression.resize(previousSize);
            desktop.status = "RAM INSUFICIENTE - ENTRADA NAO INSERIDA";
        }
        desktop.calculatorResult.clear();
    }
}

void HandleMenuCommand(Desktop& desktop, MenuCommand command);

void LaunchDesktopIcon(Desktop& desktop, int index)
{
    HandleMenuCommand(desktop, DesktopIconCommand(index));
}

void HandleMouseClick(Desktop& desktop, int x, int y, int clicks,
                      Uint8 button = SDL_BUTTON_LEFT)
{
    if (desktop.bsod)
    {
        return;
    }

    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
    if (button != SDL_BUTTON_LEFT && button != SDL_BUTTON_RIGHT)
    {
        return;
    }

    if (desktop.screen == ScreenDesktop)
    {
        EnsureDesktopIconPositions(desktop, width, height);
        if (button == SDL_BUTTON_RIGHT)
        {
            if (desktop.desktopContextMenuOpen &&
                (y >= height - kTaskbarHeight))
            {
                desktop.desktopContextMenuOpen = false;
                desktop.desktopContextMenuTargetIcon = -1;
                desktop.desktopContextMenuSelection = -1;
                return;
            }
            if (y >= height - kTaskbarHeight)
            {
                return;
            }
            const int targetIcon = FindDesktopIconAt(desktop, x, y);
            desktop.selectedDesktopIcon = targetIcon;
            OpenDesktopContextMenu(desktop, x, y, width, height, targetIcon);
            return;
        }
        if (desktop.desktopContextMenuOpen)
        {
            const int menuX = desktop.desktopContextMenuX;
            const int menuY = desktop.desktopContextMenuY;
            if (x >= menuX + 2 && x < menuX + kDesktopContextMenuWidth - 2 &&
                y >= menuY + 1 &&
                y < menuY + 1 +
                        kDesktopContextMenuItemCount *
                            kDesktopContextMenuItemHeight)
            {
                const int item =
                    (y - menuY - 1) / kDesktopContextMenuItemHeight;
                if (item != 1)
                {
                    ExecuteDesktopContextAction(desktop, item);
                }
                else
                {
                    desktop.desktopContextMenuOpen = false;
                    desktop.desktopContextMenuTargetIcon = -1;
                    desktop.desktopContextMenuSelection = -1;
                }
                return;
            }
            desktop.desktopContextMenuOpen = false;
            desktop.desktopContextMenuTargetIcon = -1;
            desktop.desktopContextMenuSelection = -1;
        }
        if (desktop.menuOpen)
        {
            const MenuCommand command = GetMenuCommand(x, y, height);
            if (command != MenuNone)
            {
                HandleMenuCommand(desktop, command);
            }
            else
            {
                const int menuHeight = kMenuItemCount * kMenuItemHeight + 12;
                const int menuY = height - kTaskbarHeight - menuHeight;
                if (x >= 4 && x < 4 + kMenuWidth && y >= menuY &&
                    y < height - kTaskbarHeight)
                {
                    return;
                }
                desktop.menuOpen = false;
            }
            return;
        }

        if (y >= height - kTaskbarHeight + 5 && y < height - 4 &&
            x >= 4 && x < 4 + kStartButtonWidth)
        {
            desktop.menuOpen = true;
            return;
        }

        const int trayX = width - 84 - 5;
        const int appButtonWidth = 132;
        if (y >= height - kTaskbarHeight + 5 && y < height - 4 &&
            x >= 99 && x < trayX)
        {
            const int index = (x - 99) / (appButtonWidth + 4);
            if (index >= 0 && index < static_cast<int>(desktop.appWindows.size()) &&
                x < 99 + index * (appButtonWidth + 4) + appButtonWidth)
            {
                SDL_RestoreWindow(desktop.appWindows[index].window);
                SDL_RaiseWindow(desktop.appWindows[index].window);
                desktop.menuOpen = false;
                return;
            }
        }

        if (desktop.dosProcessHandle != PROCESS_HANDLE_EMPTY &&
            y >= height - kTaskbarHeight + 5 && y < height - 4 &&
            x >= trayX && x < width - 5)
        {
            FocusDosConsole(desktop.dosProcessId);
            return;
        }

        // Um clique seleciona e permite mover; o duplo clique abre.
        const int icon = FindDesktopIconAt(desktop, x, y);
        if (icon >= 0)
        {
            desktop.selectedDesktopIcon = icon;
            if (clicks >= 2)
            {
                desktop.desktopIconDragging = false;
                desktop.desktopDraggingIcon = -1;
                LaunchDesktopIcon(desktop, icon);
            }
            else
            {
                int iconX = 0;
                int iconY = 0;
                DesktopIconPosition(desktop, icon, iconX, iconY);
                desktop.desktopIconDragging = true;
                desktop.desktopIconDragMoved = false;
                desktop.desktopDraggingIcon = icon;
                desktop.desktopIconDragOffsetX = x - iconX;
                desktop.desktopIconDragOffsetY = y - iconY;
                desktop.desktopIconDragStartX = x;
                desktop.desktopIconDragStartY = y;
                if (SDL_CaptureMouse(SDL_TRUE) != 0)
                {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                "Nao foi possivel capturar o mouse: %s",
                                SDL_GetError());
                }
            }
            return;
        }

        desktop.selectedDesktopIcon = -1;
        return;
    }

    if (desktop.screen == ScreenExplorer)
    {
        if (button == SDL_BUTTON_RIGHT)
        {
            if (desktop.explorerDialogMode != ExplorerDialogNone)
            {
                return;
            }
            desktop.explorerMenu = ExplorerMenuNone;
            int index = -1;
            if (desktop.explorerViewMode != ExplorerViewDetails)
            {
                index = ExplorerIconHitTest(desktop, x, y, width, height);
            }
            else
            {
                const int clientX = 6;
                const int clientY = 110;
                const int clientW = width - 12;
                const int clientH = height - clientY - 28;
                const int listTop = clientY + 23;
                const int row = (y - listTop) / kExplorerRowHeight;
                const int rowIndex = desktop.fileScroll + row;
                const int visibleRows = std::max(
                    0, (clientY + clientH - 2 - listTop) /
                           kExplorerRowHeight);
                if (x >= clientX + 3 && x < clientX + clientW - 2 &&
                    y >= listTop && row >= 0 && row < visibleRows &&
                    rowIndex < static_cast<int>(desktop.files.size()))
                {
                    index = rowIndex;
                }
            }
            desktop.selectedFile = index;
            const int menuWidth = 164;
            const int menuHeight = 90;
            desktop.explorerContextMenuX =
                std::max(0, std::min(x, width - menuWidth - 2));
            desktop.explorerContextMenuY =
                std::max(0, std::min(y, height - menuHeight - 2));
            desktop.explorerContextMenuOpen = true;
            return;
        }

        if (desktop.explorerDialogMode != ExplorerDialogNone)
        {
            const int dialogWidth = std::min(420, width - 32);
            const int dialogHeight =
                desktop.explorerDialogMode == ExplorerDialogDelete ? 172 : 158;
            const int dialogX = (width - dialogWidth) / 2;
            const int dialogY = (height - dialogHeight) / 2;
            const int buttonY = dialogY + dialogHeight - 34;
            const int cancelX = dialogX + dialogWidth - 100;
            const int confirmX = cancelX - 86;
            if (y >= buttonY && y < buttonY + 24 &&
                x >= cancelX && x < cancelX + 88)
            {
                CloseExplorerDialog(desktop);
            }
            else if (desktop.explorerDialogMode == ExplorerDialogDelete &&
                     y >= buttonY && y < buttonY + 24 &&
                     x >= confirmX && x < confirmX + 80)
            {
                SubmitExplorerDialog(desktop);
            }
            else if (desktop.explorerDialogMode != ExplorerDialogDelete &&
                     y >= buttonY && y < buttonY + 24 &&
                     x >= confirmX && x < confirmX + 80)
            {
                SubmitExplorerDialog(desktop);
            }
            return;
        }

        if (desktop.explorerContextMenuOpen)
        {
            const int menuX = desktop.explorerContextMenuX;
            const int menuY = desktop.explorerContextMenuY;
            const int menuWidth = 164;
            const int itemHeight = 22;
            if (x >= menuX + 2 && x < menuX + menuWidth - 2 &&
                y >= menuY + 1 && y < menuY + 1 + itemHeight * 4)
            {
                ExecuteExplorerMenuAction(
                    desktop, (y - menuY - 1) / itemHeight);
                desktop.explorerContextMenuOpen = false;
                return;
            }
            desktop.explorerContextMenuOpen = false;
        }

        if (y >= 25 && y < 45)
        {
            const ExplorerMenu menu = ExplorerMenuAt(x);
            if (menu != ExplorerMenuNone)
            {
                desktop.explorerMenu =
                    desktop.explorerMenu == menu ? ExplorerMenuNone : menu;
                return;
            }
        }

        if (desktop.explorerMenu != ExplorerMenuNone)
        {
            const ExplorerMenu menu = desktop.explorerMenu;
            const int menuX = ExplorerMenuX(menu);
            const int menuY = 46;
            const int menuWidth = ExplorerMenuWidth(menu);
            const int itemHeight = 22;
            const int itemCount = ExplorerMenuItemCount(menu);
            if (x >= menuX + 2 && x < menuX + menuWidth - 2 &&
                y >= menuY + 1 && y < menuY + 1 + itemHeight * itemCount)
            {
                const int item =
                    std::min(itemCount - 1, (y - menuY - 1) / itemHeight);
                if (!ExplorerMenuItemSeparator(menu, item) &&
                    ExplorerMenuItemEnabled(desktop, menu, item))
                {
                    ExecuteExplorerPopupMenuAction(desktop, menu, item);
                }
                else
                {
                    desktop.explorerMenu = ExplorerMenuNone;
                }
                return;
            }
            desktop.explorerMenu = ExplorerMenuNone;
        }

        if (y >= 50 && y < 74)
        {
            if (x >= 20 && x < 88)
            {
                GoExplorerBack(desktop);
            }
            else if (x >= 92 && x < 174)
            {
                GoExplorerUp(desktop);
            }
            else if (x >= 178 && x < 260)
            {
                RefreshExplorer(desktop);
            }
            else if (x >= 264 && x < 416)
            {
                StartVirtualDefragmenter(desktop);
            }
            return;
        }

        if (desktop.explorerViewMode != ExplorerViewDetails)
        {
            const ExplorerGridLayout layout =
                BuildExplorerGridLayout(desktop, width, height);
            if (layout.contentHeight > layout.viewport.h &&
                x >= layout.viewport.x + layout.viewport.w - 16 &&
                x < layout.viewport.x + layout.viewport.w)
            {
                const int maxScroll =
                    layout.contentHeight - layout.viewport.h;
                if (y < layout.viewport.y + 16)
                {
                    desktop.explorerIconScrollOffset = std::max(
                        0, desktop.explorerIconScrollOffset - 64);
                }
                else if (y >= layout.viewport.y + layout.viewport.h - 16)
                {
                    desktop.explorerIconScrollOffset = std::min(
                        maxScroll, desktop.explorerIconScrollOffset + 64);
                }
                else if (y < layout.viewport.y + layout.viewport.h / 2)
                {
                    desktop.explorerIconScrollOffset = std::max(
                        0, desktop.explorerIconScrollOffset - layout.viewport.h);
                }
                else
                {
                    desktop.explorerIconScrollOffset = std::min(
                        maxScroll, desktop.explorerIconScrollOffset +
                                       layout.viewport.h);
                }
                return;
            }
            const int index = ExplorerIconHitTest(
                desktop, x, y, width, height);
            if (index >= 0)
            {
                if (desktop.selectedFile == index && clicks >= 2)
                {
                    OpenExplorerEntry(desktop, index);
                }
                else
                {
                    desktop.selectedFile = index;
                }
            }
            else
            {
                desktop.selectedFile = -1;
            }
            return;
        }

        const int clientX = 6;
        const int clientY = 110;
        const int clientW = width - 12;
        const int clientH = height - clientY - 28;
        const int headerY = clientY + 2;
        const int listTop = headerY + 21;
        const int rowHeight = kExplorerRowHeight;
        const int visibleRows = std::max(0, (clientY + clientH - 2 - listTop) / rowHeight);
        const int totalRows = static_cast<int>(desktop.files.size());
        const int scrollbarWidth = totalRows > visibleRows ? 16 : 0;
        const int rowRight = clientX + clientW - 2 - scrollbarWidth;

        // Cliques nas setas ▲ e ▼ da barra de rolagem do Explorador
        if (scrollbarWidth > 0 && x >= rowRight && x < clientX + clientW - 2)
        {
            const int trackHeight = clientY + clientH - 2 - headerY;
            const int maxScroll = std::max(0, totalRows - visibleRows);
            if (y >= headerY && y < headerY + 16 && desktop.fileScroll > 0)
            {
                --desktop.fileScroll;
            }
            else if (y >= headerY + trackHeight - 16 && y < headerY + trackHeight &&
                     desktop.fileScroll < maxScroll)
            {
                ++desktop.fileScroll;
            }
            return;
        }

        const int row = (y - listTop) / rowHeight;
        const int index = desktop.fileScroll + row;
        if (x >= clientX + 3 && x < rowRight && y >= listTop &&
            row >= 0 && row < visibleRows && index < totalRows)
        {
            if (desktop.selectedFile == index && clicks >= 2)
            {
                OpenExplorerEntry(desktop, index);
            }
            else
            {
                desktop.selectedFile = index;
            }
        }
        return;
    }

    if (desktop.screen == ScreenMinesweeper)
    {
        const int cell = 38;
        const int gridX = (width - kMineColumns * cell) / 2;
        const int gridY = 92;
        const int column = (x - gridX) / cell;
        const int row = (y - gridY) / cell;
        if (x >= gridX && x < gridX + kMineColumns * cell &&
            y >= gridY && y < gridY + kMineRows * cell &&
            row >= 0 && row < kMineRows &&
            column >= 0 && column < kMineColumns &&
            !desktop.mineGameOver)
        {
            if (button == SDL_BUTTON_RIGHT)
            {
                if (!desktop.mineRevealed[row][column])
                {
                    desktop.mineFlagged[row][column] =
                        !desktop.mineFlagged[row][column];
                }
            }
            else
            {
                RevealMineCell(desktop, row, column);
            }
        }
        return;
    }

    if (desktop.screen == ScreenDefragmenter)
    {
        const int buttonY = height - 62;
        if (y >= buttonY && y < buttonY + 24)
        {
            if (x >= width / 2 - 170 && x < width / 2 - 12)
            {
                if (!desktop.defragRunning &&
                    desktop.defragProgress < static_cast<int>(
                        desktop.virtualDiskBlocks.size()))
                {
                    desktop.defragRunning = true;
                    desktop.defragLastStep = SDL_GetTicks();
                }
            }
            else if (x >= width / 2 + 12 && x < width / 2 + 144)
            {
                ResetVirtualDisk(desktop);
            }
        }
        return;
    }

    if (desktop.screen == ScreenCalculator)
    {
        HandleCalculatorButton(desktop, x, y, width);
        return;
    }

    if (desktop.screen == ScreenMemory && y >= 315 && y < 345)
    {
        const int buttonWidth = std::min(180, (width - 90) / 4);
        const int step = buttonWidth + 12;
        if (x >= 18 && x < 18 + 4 * step)
        {
            const int button = (x - 18) / step;
            if ((x - 18) % step < buttonWidth)
            {
                if (button == 0)
                {
                    AllocateGuiMemory(desktop, 16 * 1024);
                }
                else if (button == 1)
                {
                    std::vector<MemoryBlock>::reverse_iterator block =
                        std::find_if(
                            desktop.memoryBlocks.rbegin(),
                            desktop.memoryBlocks.rend(),
                            [](const MemoryBlock& candidate)
                            {
                                return candidate.owner == kManualMemoryOwner;
                            });
                    if (block == desktop.memoryBlocks.rend())
                    {
                        desktop.status = "NAO HA BLOCOS MANUAIS ALOCADOS";
                    }
                    else
                    {
                        desktop.memoryBlocks.erase((block + 1).base());
                        desktop.status = "ULTIMO BLOCO MANUAL LIBERADO";
                    }
                }
                else if (button == 2)
                {
                    ReleaseGuiMemoryOwner(desktop, kManualMemoryOwner);
                    desktop.status = "BLOCOS MANUAIS LIBERADOS";
                }
                else if (button == 3)
                {
                    SaveGuiMemoryDump(desktop);
                }
            }
        }
        return;
    }

    if (desktop.screen == ScreenHelp)
    {
        if (button == SDL_BUTTON_LEFT &&
            x >= width - 98 && x < width - 26 &&
            y >= height - 56 && y < height - 32)
        {
            CloseCurrentApp(desktop);
        }
        return;
    }

    if (desktop.screen == ScreenTaskManager)
    {
        const int firstAppRowY = 186;
        if (y >= height - 52 && y < height - 24 &&
            x >= 24 && x < 234)
        {
            if (desktop.selectedDoomTask)
            {
                TerminateDoomProcess(desktop);
                return;
            }
            for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
            {
                if (desktop.appWindows[i].id == desktop.selectedTaskWindowId)
                {
                    RemoveAppWindow(desktop, static_cast<int>(i));
                    desktop.selectedTaskWindowId = 0;
                    break;
                }
            }
            return;
        }
        if (x >= 24 && x < width - 24 && y >= firstAppRowY)
        {
            const int processIndex = (y - firstAppRowY) / 24;
            if (processIndex >= 0 &&
                processIndex < static_cast<int>(desktop.appWindows.size()))
            {
                desktop.selectedTaskWindowId =
                    desktop.appWindows[processIndex].id;
                desktop.selectedDoomTask = false;
            }
            else if (processIndex ==
                         static_cast<int>(desktop.appWindows.size()) &&
                     desktop.doomProcessHandle != PROCESS_HANDLE_EMPTY)
            {
                desktop.selectedTaskWindowId = 0;
                desktop.selectedDoomTask = true;
            }
        }
        return;
    }

    if (desktop.screen == ScreenEditor && x >= 10 && x < 90 && y >= 32 && y < 56)
    {
        SaveEditor(desktop);
    }
}

void HandleTextInput(Desktop& desktop, const char* text)
{
    if (desktop.screen == ScreenExplorer &&
        (desktop.explorerDialogMode == ExplorerDialogCreateFolder ||
         desktop.explorerDialogMode == ExplorerDialogCreateFile ||
         desktop.explorerDialogMode == ExplorerDialogRename))
    {
        const std::size_t inputLength = std::strlen(text);
        if (desktop.explorerDialogInput.size() + inputLength <= 240)
        {
            desktop.explorerDialogInput.append(text, inputLength);
        }
        else
        {
            desktop.status = "LIMITE DO NOME ATINGIDO";
        }
        return;
    }

    if (desktop.screen == ScreenEditor)
    {
        const std::size_t previousSize = desktop.editorText.size();
        for (const unsigned char* character =
                 reinterpret_cast<const unsigned char*>(text);
             *character != '\0'; ++character)
        {
            if (*character >= 32 && *character != 127 &&
                desktop.editorText.size() < 65536)
            {
                desktop.editorText += static_cast<char>(*character);
            }
        }
        if (!RefreshActiveAppMemory(desktop))
        {
            desktop.editorText.resize(previousSize);
            desktop.status = "RAM INSUFICIENTE - TEXTO NAO INSERIDO";
            return;
        }
        desktop.status = "CTRL+S PARA SALVAR";
        return;
    }
    if (desktop.screen == ScreenCalculator)
    {
        const std::size_t previousSize = desktop.calculatorExpression.size();
        for (const char* character = text; *character != '\0'; ++character)
        {
            if ((*character >= '0' && *character <= '9') ||
                *character == '.' || *character == '+' || *character == '-' ||
                *character == '*' || *character == '/' || *character == '(' ||
                *character == ')')
            {
                desktop.calculatorExpression += *character;
                desktop.calculatorResult.clear();
            }
        }
        if (!RefreshActiveAppMemory(desktop))
        {
            desktop.calculatorExpression.resize(previousSize);
            desktop.status = "RAM INSUFICIENTE - ENTRADA NAO INSERIDA";
        }
        return;
    }
    if (desktop.screen == ScreenGuessGame)
    {
        const std::size_t previousSize = desktop.gameInput.size();
        for (const char* character = text; *character != '\0'; ++character)
        {
            if (*character >= '0' && *character <= '9' &&
                desktop.gameInput.size() < 3)
            {
                desktop.gameInput += *character;
            }
        }
        if (!RefreshActiveAppMemory(desktop))
        {
            desktop.gameInput.resize(previousSize);
            desktop.status = "RAM INSUFICIENTE - ENTRADA NAO INSERIDA";
        }
    }
}

void HandleKeyDown(Desktop& desktop, const SDL_KeyboardEvent& key)
{
    const SDL_Keycode symbol = key.keysym.sym;
    if (desktop.bsod)
    {
        if (symbol == SDLK_ESCAPE)
        {
            desktop.running = false;
        }
        else if (symbol == SDLK_RETURN || symbol == SDLK_F1)
        {
            ReleaseGuiMemoryOwner(desktop, kManualMemoryOwner);
            desktop.bsod = false;
            desktop.bsodMessage.clear();
            desktop.status = "TESTE DE RAM REINICIADO - PROCESSOS PRESERVADOS";
        }
        return;
    }

    if (desktop.screen == ScreenExplorer &&
        desktop.explorerDialogMode != ExplorerDialogNone)
    {
        if (symbol == SDLK_ESCAPE)
        {
            CloseExplorerDialog(desktop);
        }
        else if (symbol == SDLK_RETURN || symbol == SDLK_KP_ENTER)
        {
            SubmitExplorerDialog(desktop);
        }
        else if ((symbol == SDLK_BACKSPACE) &&
                 (desktop.explorerDialogMode == ExplorerDialogCreateFolder ||
                  desktop.explorerDialogMode == ExplorerDialogCreateFile ||
                  desktop.explorerDialogMode == ExplorerDialogRename) &&
                 !desktop.explorerDialogInput.empty())
        {
            std::size_t lastCharacter =
                desktop.explorerDialogInput.size() - 1;
            while (lastCharacter > 0 &&
                   (static_cast<unsigned char>(
                        desktop.explorerDialogInput[lastCharacter]) & 0xC0) == 0x80)
            {
                --lastCharacter;
            }
            desktop.explorerDialogInput.erase(lastCharacter);
        }
        return;
    }
    if (desktop.screen == ScreenExplorer &&
        (desktop.explorerMenu != ExplorerMenuNone ||
         desktop.explorerContextMenuOpen) && symbol == SDLK_ESCAPE)
    {
        desktop.explorerMenu = ExplorerMenuNone;
        desktop.explorerContextMenuOpen = false;
        return;
    }

    if (desktop.screen == ScreenDesktop && desktop.desktopContextMenuOpen)
    {
        if (symbol == SDLK_ESCAPE)
        {
            desktop.desktopContextMenuOpen = false;
            desktop.desktopContextMenuTargetIcon = -1;
            desktop.desktopContextMenuSelection = -1;
        }
        else if (symbol == SDLK_UP || symbol == SDLK_DOWN)
        {
            desktop.desktopContextMenuSelection =
                MoveDesktopContextMenuSelection(
                    desktop, symbol == SDLK_UP ? -1 : 1);
        }
        else if (symbol == SDLK_RETURN || symbol == SDLK_KP_ENTER)
        {
            if (desktop.desktopContextMenuSelection >= 0)
            {
                ExecuteDesktopContextAction(
                    desktop, desktop.desktopContextMenuSelection);
            }
        }
        return;
    }

    if (symbol == SDLK_F2 && key.repeat == 0)
    {
        desktop.vgaEffect = !desktop.vgaEffect;
        return;
    }
    if (symbol == SDLK_F1 && key.repeat == 0)
    {
        HandleMenuCommand(desktop, MenuHelp);
        return;
    }
    if (desktop.screen == ScreenHelp &&
        (symbol == SDLK_RETURN || symbol == SDLK_KP_ENTER))
    {
        CloseCurrentApp(desktop);
        return;
    }
    if (symbol == SDLK_ESCAPE)
    {
        if (desktop.screen == ScreenDesktop)
        {
            desktop.menuOpen = false;
            desktop.desktopContextMenuOpen = false;
            desktop.desktopContextMenuTargetIcon = -1;
            desktop.desktopContextMenuSelection = -1;
            desktop.desktopIconDragging = false;
            desktop.desktopDraggingIcon = -1;
            SDL_CaptureMouse(SDL_FALSE);
            desktop.selectedDesktopIcon = -1;
        }
        else
        {
            CloseCurrentApp(desktop);
        }
        return;
    }

    if (desktop.screen == ScreenMediaViewer)
    {
        if (symbol == SDLK_SPACE && desktop.mediaIsAudio)
        {
#if defined(_WIN32)
            MCIERROR error = desktop.mediaPlaying ?
                mciSendStringA("pause MiniSOMedia", NULL, 0, NULL) :
                mciSendStringA("resume MiniSOMedia", NULL, 0, NULL);
            if (error != 0 && !desktop.mediaPlaying)
            {
                error = mciSendStringA("play MiniSOMedia", NULL, 0, NULL);
            }
            if (error == 0)
            {
                desktop.mediaPlaying = !desktop.mediaPlaying;
                desktop.status = desktop.mediaPlaying ? "REPRODUZINDO" : "PAUSADO";
            }
            else
            {
                desktop.status = "ERRO AO ALTERAR A REPRODUCAO";
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                             "Falha de controle MCI (erro %u).",
                             static_cast<unsigned int>(error));
            }
#else
            if (desktop.mediaPlaying)
            {
                Mix_PauseMusic();
                desktop.mediaPlaying = false;
                desktop.status = "PAUSADO";
            }
            else if (Mix_PlayingMusic() || Mix_PausedMusic())
            {
                Mix_ResumeMusic();
                desktop.mediaPlaying = true;
                desktop.status = "REPRODUZINDO";
            }
            else if (gMediaMusic != NULL && Mix_PlayMusic(gMediaMusic, 1) == 0)
            {
                desktop.mediaPlaying = true;
                desktop.status = "REPRODUZINDO";
            }
            else
            {
                desktop.status = "ERRO AO ALTERAR A REPRODUCAO";
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                             "Falha ao alterar a reproducao de audio: %s",
                             Mix_GetError());
            }
#endif
        }
        return;
    }

    if (desktop.screen == ScreenDesktop)
    {
        int width = 0;
        int height = 0;
        SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
        (void)width;
        const int iconRows = DesktopIconRows(height);
        if (symbol == SDLK_RETURN && desktop.selectedDesktopIcon >= 0)
        {
            LaunchDesktopIcon(desktop, desktop.selectedDesktopIcon);
        }
        else if (symbol == SDLK_DOWN)
        {
            desktop.selectedDesktopIcon =
                (desktop.selectedDesktopIcon + 1 + kDesktopIconCount) %
                kDesktopIconCount;
        }
        else if (symbol == SDLK_UP)
        {
            desktop.selectedDesktopIcon = desktop.selectedDesktopIcon < 0 ?
                kDesktopIconCount - 1 :
                (desktop.selectedDesktopIcon + kDesktopIconCount - 1) %
                    kDesktopIconCount;
        }
        else if (symbol == SDLK_RIGHT &&
                 desktop.selectedDesktopIcon + iconRows < kDesktopIconCount)
        {
            desktop.selectedDesktopIcon += iconRows;
        }
        else if (symbol == SDLK_LEFT &&
                 desktop.selectedDesktopIcon >= iconRows)
        {
            desktop.selectedDesktopIcon -= iconRows;
        }
        return;
    }

    if (desktop.screen == ScreenExplorer)
    {
        if (symbol == SDLK_UP && desktop.selectedFile > 0)
        {
            --desktop.selectedFile;
            if (desktop.selectedFile < desktop.fileScroll)
            {
                desktop.fileScroll = desktop.selectedFile;
            }
        }
        else if (symbol == SDLK_DOWN &&
                 desktop.selectedFile + 1 < static_cast<int>(desktop.files.size()))
        {
            ++desktop.selectedFile;
            int width = 0;
            int height = 0;
            SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
            const int visibleRows = std::max(1, ExplorerVisibleRows(height));
            if (desktop.selectedFile >= desktop.fileScroll + visibleRows)
            {
                desktop.fileScroll = desktop.selectedFile - visibleRows + 1;
            }
        }
        else if (symbol == SDLK_RETURN)
        {
            OpenExplorerEntry(desktop, desktop.selectedFile);
        }
        else if (symbol == SDLK_BACKSPACE)
        {
            GoExplorerUp(desktop);
        }
        return;
    }

    if (desktop.screen == ScreenEditor)
    {
        if (symbol == SDLK_BACKSPACE && !desktop.editorText.empty())
        {
            desktop.editorText.erase(desktop.editorText.size() - 1);
            desktop.status = "CTRL+S PARA SALVAR";
        }
        else if (symbol == SDLK_RETURN && desktop.editorText.size() < 65536)
        {
            const std::size_t previousSize = desktop.editorText.size();
            desktop.editorText += '\n';
            if (!RefreshActiveAppMemory(desktop))
            {
                desktop.editorText.resize(previousSize);
                desktop.status = "RAM INSUFICIENTE - TEXTO NAO INSERIDO";
            }
            else
            {
                desktop.status = "CTRL+S PARA SALVAR";
            }
        }
        else if ((key.keysym.mod & KMOD_CTRL) != 0 && symbol == SDLK_s)
        {
            SaveEditor(desktop);
        }
        return;
    }

    if (desktop.screen == ScreenCalculator)
    {
        if (symbol == SDLK_RETURN || symbol == SDLK_KP_ENTER)
        {
            Calculate(desktop);
        }
        else if (symbol == SDLK_BACKSPACE && !desktop.calculatorExpression.empty())
        {
            desktop.calculatorExpression.erase(desktop.calculatorExpression.size() - 1);
            desktop.calculatorResult.clear();
        }
        else if (symbol == SDLK_c)
        {
            desktop.calculatorExpression.clear();
            desktop.calculatorResult.clear();
        }
        return;
    }

    if (desktop.screen == ScreenGuessGame)
    {
        if (desktop.guessWon && symbol == SDLK_RETURN)
        {
            StartGuessGame(desktop);
            return;
        }
        if (symbol == SDLK_BACKSPACE && !desktop.gameInput.empty())
        {
            desktop.gameInput.erase(desktop.gameInput.size() - 1);
        }
        else if (symbol == SDLK_RETURN && !desktop.gameInput.empty())
        {
            char* end = NULL;
            const long guess = std::strtol(desktop.gameInput.c_str(), &end, 10);
            ++desktop.guessCount;
            if (end != desktop.gameInput.c_str() && *end == '\0' &&
                guess >= 1 && guess <= 100)
            {
                if (guess == desktop.guessNumber)
                {
                    desktop.guessWon = true;
                    desktop.status = "ACERTOU! ENTER PARA JOGAR NOVAMENTE";
                }
                else
                {
                    desktop.status = guess < desktop.guessNumber ? "TENTE UM NUMERO MAIOR" :
                                                                   "TENTE UM NUMERO MENOR";
                }
            }
            else
            {
                desktop.status = "NUMERO INVALIDO: USE VALORES DE 1 A 100";
            }
            desktop.gameInput.clear();
        }
        return;
    }

    if (desktop.screen == ScreenSnakeGame)
    {
        if ((symbol == SDLK_UP || symbol == SDLK_w) && desktop.snakeDy == 0)
        {
            desktop.snakeDx = 0;
            desktop.snakeDy = -1;
        }
        else if ((symbol == SDLK_DOWN || symbol == SDLK_s) && desktop.snakeDy == 0)
        {
            desktop.snakeDx = 0;
            desktop.snakeDy = 1;
        }
        else if ((symbol == SDLK_LEFT || symbol == SDLK_a) && desktop.snakeDx == 0)
        {
            desktop.snakeDx = -1;
            desktop.snakeDy = 0;
        }
        else if ((symbol == SDLK_RIGHT || symbol == SDLK_d) && desktop.snakeDx == 0)
        {
            desktop.snakeDx = 1;
            desktop.snakeDy = 0;
        }
        return;
    }

    if (desktop.screen == ScreenMinesweeper)
    {
        if (desktop.mineGameOver && symbol == SDLK_RETURN)
        {
            StartMinesweeper(desktop);
        }
        return;
    }

    if (desktop.screen == ScreenPong)
    {
        if ((desktop.pongPlayerScore >= 5 || desktop.pongComputerScore >= 5) &&
            symbol == SDLK_RETURN)
        {
            StartPong(desktop);
            return;
        }
        if (desktop.pongPlayerScore < 5 && desktop.pongComputerScore < 5)
        {
            if (symbol == SDLK_w || symbol == SDLK_UP)
            {
                desktop.pongPlayerY -= 28;
            }
            else if (symbol == SDLK_s || symbol == SDLK_DOWN)
            {
                desktop.pongPlayerY += 28;
            }
        }
        return;
    }

    if (desktop.screen == ScreenTetris)
    {
        if (desktop.tetrisGameOver && symbol == SDLK_RETURN)
        {
            StartTetris(desktop);
            return;
        }
        if (desktop.tetrisGameOver)
        {
            return;
        }
        if (symbol == SDLK_LEFT &&
            TetrisCanPlace(desktop, desktop.tetrisX - 1, desktop.tetrisY,
                           desktop.tetrisRotation))
        {
            --desktop.tetrisX;
        }
        else if (symbol == SDLK_RIGHT &&
                 TetrisCanPlace(desktop, desktop.tetrisX + 1, desktop.tetrisY,
                                desktop.tetrisRotation))
        {
            ++desktop.tetrisX;
        }
        else if (symbol == SDLK_DOWN &&
                 TetrisCanPlace(desktop, desktop.tetrisX, desktop.tetrisY + 1,
                                desktop.tetrisRotation))
        {
            ++desktop.tetrisY;
        }
        else if (symbol == SDLK_UP)
        {
            const int rotation = (desktop.tetrisRotation + 1) % 4;
            if (TetrisCanPlace(desktop, desktop.tetrisX, desktop.tetrisY,
                               rotation))
            {
                desktop.tetrisRotation = rotation;
            }
        }
        else if (symbol == SDLK_SPACE)
        {
            while (TetrisCanPlace(desktop, desktop.tetrisX,
                                  desktop.tetrisY + 1,
                                  desktop.tetrisRotation))
            {
                ++desktop.tetrisY;
            }
            LockTetrisPiece(desktop);
        }
    }
}

// Jogo da Cobra
void UpdateSnake(Desktop& desktop)
{
    const Uint32 now = SDL_GetTicks();
    if (desktop.screen != ScreenSnakeGame || now - desktop.snakeLastStep < 130)
    {
        return;
    }
    desktop.snakeLastStep = now;

    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
    const int columns = std::max(1, (width - 60) / 20);
    const int rows = std::max(1, (height - 120) / 20);
    const int nextX = desktop.snakeX + desktop.snakeDx;
    const int nextY = desktop.snakeY + desktop.snakeDy;

    if (nextX < 0 || nextX >= columns || nextY < 0 || nextY >= rows)
    {
        StartSnakeGame(desktop);
        desktop.status = "BATEU NA PAREDE - JOGO REINICIADO";
        return;
    }
    const bool growing = nextX == desktop.foodX && nextY == desktop.foodY;
    const std::size_t bodyLimit = growing || desktop.snakeBody.empty()
                                      ? desktop.snakeBody.size()
                                      : desktop.snakeBody.size() - 1;
    for (std::size_t i = 0; i < bodyLimit; ++i)
    {
        if (desktop.snakeBody[i].x == nextX && desktop.snakeBody[i].y == nextY)
        {
            StartSnakeGame(desktop);
            desktop.status = "BATEU NA COBRA - JOGO REINICIADO";
            return;
        }
    }

    const int previousX = desktop.snakeX;
    const int previousY = desktop.snakeY;
    desktop.snakeX = nextX;
    desktop.snakeY = nextY;
    desktop.snakeBody.insert(desktop.snakeBody.begin(), SDL_Point{ nextX, nextY });
    if (nextX == desktop.foodX && nextY == desktop.foodY)
    {
        if (!RefreshAppMemoryForScreen(desktop, ScreenSnakeGame))
        {
            desktop.snakeBody.erase(desktop.snakeBody.begin());
            desktop.snakeX = previousX;
            desktop.snakeY = previousY;
            desktop.status = "RAM INSUFICIENTE - COBRA NAO CRESCEU";
            return;
        }
        ++desktop.snakeScore;
        bool occupied = true;
        for (int attempt = 0; occupied && attempt < columns * rows; ++attempt)
        {
            desktop.foodX = std::rand() % columns;
            desktop.foodY = std::rand() % rows;
            occupied = false;
            for (std::size_t i = 0; i < desktop.snakeBody.size(); ++i)
            {
                if (desktop.snakeBody[i].x == desktop.foodX &&
                    desktop.snakeBody[i].y == desktop.foodY)
                {
                    occupied = true;
                    break;
                }
            }
        }
        if (occupied)
        {
            StartSnakeGame(desktop);
            desktop.status = "TABULEIRO PREENCHIDO - NOVA PARTIDA";
        }
    }
    else if (!desktop.snakeBody.empty())
    {
        desktop.snakeBody.pop_back();
    }
}

int FindAppWindow(const Desktop& desktop, Uint32 windowId)
{
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].id == windowId)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

Uint32 EventWindowId(const SDL_Event& event)
{
    switch (event.type)
    {
    case SDL_WINDOWEVENT: return event.window.windowID;
    case SDL_KEYDOWN: return event.key.windowID;
    case SDL_TEXTINPUT: return event.text.windowID;
    case SDL_MOUSEBUTTONDOWN: return event.button.windowID;
    case SDL_MOUSEBUTTONUP: return event.button.windowID;
    case SDL_MOUSEMOTION: return event.motion.windowID;
    case SDL_MOUSEWHEEL: return event.wheel.windowID;
    default: return 0;
    }
}

enum
{
    ResizeLeft = 1,
    ResizeRight = 2,
    ResizeTop = 4,
    ResizeBottom = 8
};

void StartWindowInteraction(AppWindow& app, bool resizing, int resizeEdges)
{
    app.dragging = !resizing;
    app.resizing = resizing;
    app.resizeEdges = resizeEdges;
    SDL_GetGlobalMouseState(&app.startMouseX, &app.startMouseY);
    SDL_GetWindowPosition(app.window, &app.startWindowX, &app.startWindowY);
    SDL_GetWindowSize(app.window, &app.startWindowWidth, &app.startWindowHeight);
    SDL_CaptureMouse(SDL_TRUE);
}

bool HandleAppChromeClick(Desktop& desktop, int index, int x, int y)
{
    AppWindow& app = desktop.appWindows[index];
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(app.window, &width, &height);

    // Botões de controle da janela: minimizar, maximizar/restaurar e fechar
    if (y >= 7 && y < 21 && x >= width - 56 && x < width - 6)
    {
        if (x >= width - 22)
        {
            CloseCurrentApp(desktop);
        }
        else if (x >= width - 40)
        {
            if ((SDL_GetWindowFlags(app.window) & SDL_WINDOW_MAXIMIZED) != 0)
            {
                SDL_RestoreWindow(app.window);
            }
            else
            {
                SDL_MaximizeWindow(app.window);
            }
        }
        else
        {
            SDL_MinimizeWindow(app.window);
        }
        return true;
    }

    int edges = 0;
    if (x < 6)
    {
        edges |= ResizeLeft;
    }
    else if (x >= width - 6)
    {
        edges |= ResizeRight;
    }
    if (y < 6)
    {
        edges |= ResizeTop;
    }
    else if (y >= height - 6)
    {
        edges |= ResizeBottom;
    }
    if (edges != 0 &&
        (SDL_GetWindowFlags(app.window) & SDL_WINDOW_MAXIMIZED) == 0)
    {
        StartWindowInteraction(app, true, edges);
        return true;
    }
    if (y >= 4 && y < 24)
    {
        StartWindowInteraction(app, false, 0);
        return true;
    }
    return false;
}

void UpdateAppWindowInteraction(AppWindow& app)
{
    if (!app.dragging && !app.resizing)
    {
        return;
    }

    int mouseX = 0;
    int mouseY = 0;
    SDL_GetGlobalMouseState(&mouseX, &mouseY);
    const int deltaX = mouseX - app.startMouseX;
    const int deltaY = mouseY - app.startMouseY;

    if (app.dragging)
    {
        SDL_SetWindowPosition(app.window, app.startWindowX + deltaX,
                              app.startWindowY + deltaY);
        return;
    }

    const int minimumWidth = 640;
    const int minimumHeight = 480;
    int newWidth = app.startWindowWidth;
    int newHeight = app.startWindowHeight;
    int newX = app.startWindowX;
    int newY = app.startWindowY;
    if ((app.resizeEdges & ResizeLeft) != 0)
    {
        newWidth = std::max(minimumWidth, app.startWindowWidth - deltaX);
        newX = app.startWindowX + app.startWindowWidth - newWidth;
    }
    else if ((app.resizeEdges & ResizeRight) != 0)
    {
        newWidth = std::max(minimumWidth, app.startWindowWidth + deltaX);
    }
    if ((app.resizeEdges & ResizeTop) != 0)
    {
        newHeight = std::max(minimumHeight, app.startWindowHeight - deltaY);
        newY = app.startWindowY + app.startWindowHeight - newHeight;
    }
    else if ((app.resizeEdges & ResizeBottom) != 0)
    {
        newHeight = std::max(minimumHeight, app.startWindowHeight + deltaY);
    }
    SDL_SetWindowPosition(app.window, newX, newY);
    SDL_SetWindowSize(app.window, newWidth, newHeight);
}

void HandleAppWindowEvent(Desktop& desktop, int index, const SDL_Event& event)
{
    if (index < 0 || index >= static_cast<int>(desktop.appWindows.size()))
    {
        return;
    }
    if (desktop.bsod)
    {
        if (event.type == SDL_KEYDOWN)
        {
            HandleKeyDown(desktop, event.key);
        }
        return;
    }

    const Screen appScreen = desktop.appWindows[index].screen;
    desktop.activeAppWindow = index;
    desktop.screen = appScreen;
    desktop.renderer = desktop.appWindows[index].renderer;

    if (event.type == SDL_WINDOWEVENT)
    {
        if (event.window.event == SDL_WINDOWEVENT_CLOSE)
        {
            CloseCurrentApp(desktop);
        }
        else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
        {
            if (appScreen == ScreenEditor || appScreen == ScreenCalculator ||
                appScreen == ScreenGuessGame)
            {
                SDL_StartTextInput();
            }
            else
            {
                SDL_StopTextInput();
            }
        }
    }
    else if (event.type == SDL_KEYDOWN)
    {
        HandleKeyDown(desktop, event.key);
    }
    else if (event.type == SDL_TEXTINPUT)
    {
        HandleTextInput(desktop, event.text.text);
    }
    else if (event.type == SDL_MOUSEBUTTONDOWN &&
             (event.button.button == SDL_BUTTON_LEFT ||
              event.button.button == SDL_BUTTON_RIGHT))
    {
        if (event.button.button == SDL_BUTTON_LEFT &&
            HandleAppChromeClick(desktop, index, event.button.x, event.button.y))
        {
            desktop.renderer = desktop.desktopRenderer;
            desktop.screen = ScreenDesktop;
            desktop.activeAppWindow = -1;
            return;
        }
        HandleMouseClick(desktop, event.button.x, event.button.y,
                         event.button.clicks, event.button.button);
    }
    else if (event.type == SDL_MOUSEMOTION)
    {
        UpdateAppWindowInteraction(desktop.appWindows[index]);
    }
    else if (event.type == SDL_MOUSEBUTTONUP &&
             event.button.button == SDL_BUTTON_LEFT)
    {
        AppWindow& app = desktop.appWindows[index];
        app.dragging = false;
        app.resizing = false;
        SDL_CaptureMouse(SDL_FALSE);
    }
    else if (event.type == SDL_MOUSEWHEEL && appScreen == ScreenExplorer)
    {
        const int wheel = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ?
                              -event.wheel.y : event.wheel.y;
        int width = 0;
        int height = 0;
        SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
        if (desktop.explorerViewMode == ExplorerViewDetails)
        {
            const int maxScroll = std::max(
                0, static_cast<int>(desktop.files.size()) -
                       ExplorerVisibleRows(height));
            desktop.fileScroll = std::max(
                0, std::min(maxScroll, desktop.fileScroll - wheel));
        }
        else
        {
            const ExplorerGridLayout layout =
                BuildExplorerGridLayout(desktop, width, height);
            const int maxScroll = std::max(
                0, layout.contentHeight - layout.viewport.h);
            desktop.explorerIconScrollOffset = std::max(
                0, std::min(maxScroll,
                            desktop.explorerIconScrollOffset - wheel * 64));
        }
    }

    if (desktop.screen != appScreen && desktop.screen != ScreenDesktop)
    {
        OpenAppWindow(desktop, desktop.screen);
    }
    desktop.renderer = desktop.desktopRenderer;
    desktop.screen = ScreenDesktop;
    desktop.activeAppWindow = -1;
}

void DrawAppWindows(Desktop& desktop)
{
    if (!desktop.bootComplete)
    {
        return;
    }

    if (desktop.bsod)
    {
        for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
        {
            AppWindow& app = desktop.appWindows[i];
            if ((SDL_GetWindowFlags(app.window) & SDL_WINDOW_MINIMIZED) != 0)
            {
                continue;
            }
            desktop.renderer = app.renderer;
            int width = 0;
            int height = 0;
            SDL_GetRendererOutputSize(app.renderer, &width, &height);
            DrawBsod(desktop, width, height);
        }
        desktop.renderer = desktop.desktopRenderer;
        desktop.screen = ScreenDesktop;
        return;
    }
    if (HasAppWindow(desktop, ScreenDefragmenter))
    {
        UpdateVirtualDefragmenter(desktop);
    }
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        AppWindow& app = desktop.appWindows[i];
        if ((SDL_GetWindowFlags(app.window) & SDL_WINDOW_MINIMIZED) != 0)
        {
            continue;
        }
        desktop.screen = app.screen;
        desktop.renderer = app.renderer;
        desktop.appWindowFocused =
            (SDL_GetWindowFlags(app.window) & SDL_WINDOW_INPUT_FOCUS) != 0;
        if (app.screen == ScreenSnakeGame)
        {
            UpdateSnake(desktop);
        }
        else if (app.screen == ScreenPong)
        {
            UpdatePong(desktop);
        }
        else if (app.screen == ScreenTetris)
        {
            UpdateTetris(desktop);
        }
        DrawAppScreen(desktop);
    }
    desktop.renderer = desktop.desktopRenderer;
    desktop.screen = ScreenDesktop;
}

void Cleanup(Desktop& desktop)
{
    CloseMediaPlayback(desktop);
    CloseDosProcessHandle(desktop);
    CloseDoomProcessHandle(desktop);
    for (std::size_t i = 0; i < desktop.appWindows.size(); ++i)
    {
        if (desktop.appWindows[i].mediaTexture != NULL)
        {
            SDL_DestroyTexture(desktop.appWindows[i].mediaTexture);
        }
        if (desktop.appWindows[i].renderer != NULL)
        {
            SDL_DestroyRenderer(desktop.appWindows[i].renderer);
        }
        if (desktop.appWindows[i].window != NULL)
        {
            SDL_DestroyWindow(desktop.appWindows[i].window);
        }
    }
    if (desktop.desktopRenderer != NULL)
    {
        SDL_DestroyRenderer(desktop.desktopRenderer);
    }
    if (desktop.window != NULL)
    {
        SDL_DestroyWindow(desktop.window);
    }
#if !defined(_WIN32)
    IMG_Quit();
#endif
    SDL_Quit();
}
}

int main(int argc, char* argv[])
{
    std::string installationError;
    const bool installed = VerifyInstalledLaunch(installationError);
    if (argc > 1 && std::strcmp(argv[1], "--verify-install") == 0)
    {
        return installed ? 0 : 1;
    }
    if (!installed)
    {
#if defined(_WIN32)
        MessageBoxA(NULL, installationError.c_str(), "MiniSO 95",
                    MB_OK | MB_ICONERROR);
#else
        std::fprintf(stderr, "MiniSO: %s\n", installationError.c_str());
#endif
        return 1;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Falha ao iniciar SDL2: %s",
                     SDL_GetError());
        return 1;
    }
#if !defined(_WIN32)
    const int imageFlags = IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    if ((imageFlags & (IMG_INIT_PNG | IMG_INIT_JPG)) !=
        (IMG_INIT_PNG | IMG_INIT_JPG))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Alguns formatos de imagem podem estar indisponiveis: %s",
                     IMG_GetError());
    }
#endif

    Desktop desktop = {};
    desktop.running = true;
    desktop.vgaEffect = true;
    desktop.activeAppWindow = -1;
    desktop.selectedDesktopIcon = -1;
    desktop.desktopDraggingIcon = -1;
    desktop.desktopContextMenuTargetIcon = -1;
    desktop.desktopContextMenuSelection = -1;
    if (!miniso_vfs_initialize())
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Disco virtual indisponivel (erro %lu).",
                     static_cast<unsigned long>(miniso_vfs_last_error()));
    }
    desktop.window = SDL_CreateWindow("MiniSO - Windows 95",
                                      SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                      1024, 700,
                                      SDL_WINDOW_RESIZABLE);
    if (desktop.window == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Falha ao criar janela: %s",
                     SDL_GetError());
        Cleanup(desktop);
        return 1;
    }
    SDL_SetWindowMinimumSize(desktop.window, 640, 480);

    desktop.renderer = SDL_CreateRenderer(desktop.window, -1,
                                          SDL_RENDERER_ACCELERATED |
                                          SDL_RENDERER_PRESENTVSYNC);
    if (desktop.renderer == NULL)
    {
        desktop.renderer = SDL_CreateRenderer(desktop.window, -1,
                                              SDL_RENDERER_SOFTWARE);
    }
    if (desktop.renderer == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Falha ao criar renderer: %s",
                     SDL_GetError());
        Cleanup(desktop);
        return 1;
    }

    desktop.desktopRenderer = desktop.renderer;
    std::srand(static_cast<unsigned int>(std::time(NULL)));
    SDL_SetRenderDrawBlendMode(desktop.renderer, SDL_BLENDMODE_BLEND);
    desktop.bootStage = BootBios;
    desktop.bootStageStarted = SDL_GetTicks();
#if defined(_WIN32)
    SonsInicializar();
#else
    gAudioReady = SonsInicializar();
#endif
    SonsTocarBeep(659, 90);
    const Uint32 desktopWindowId = SDL_GetWindowID(desktop.window);
    while (desktop.running)
    {
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_QUIT)
            {
                desktop.running = false;
            }
            else if (EventWindowId(event) == desktopWindowId)
            {
                desktop.renderer = desktop.desktopRenderer;
                desktop.screen = ScreenDesktop;
                if (event.type == SDL_WINDOWEVENT &&
                    event.window.event == SDL_WINDOWEVENT_CLOSE)
                {
                    desktop.running = false;
                }
                else if (event.type == SDL_KEYDOWN)
                {
                    if (!desktop.bootComplete)
                    {
                        if (event.key.keysym.sym == SDLK_RETURN ||
                            event.key.keysym.sym == SDLK_SPACE)
                        {
                            SkipBoot(desktop);
                        }
                    }
                    else
                    {
                        HandleKeyDown(desktop, event.key);
                    }
                }
                else if (event.type == SDL_MOUSEBUTTONDOWN &&
                         (event.button.button == SDL_BUTTON_LEFT ||
                          event.button.button == SDL_BUTTON_RIGHT))
                {
                    if (!desktop.bootComplete &&
                        event.button.button == SDL_BUTTON_LEFT)
                    {
                        SkipBoot(desktop);
                    }
                    else if (desktop.bootComplete)
                    {
                        HandleMouseClick(desktop, event.button.x, event.button.y,
                                         event.button.clicks,
                                         event.button.button);
                    }
                }
                else if (event.type == SDL_MOUSEMOTION &&
                         desktop.bootComplete)
                {
                    int width = 0;
                    int height = 0;
                    SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
                    UpdateDesktopIconDrag(desktop, event.motion.x,
                                          event.motion.y, width, height);
                }
                else if (event.type == SDL_MOUSEBUTTONUP &&
                         event.button.button == SDL_BUTTON_LEFT &&
                         desktop.bootComplete)
                {
                    int width = 0;
                    int height = 0;
                    SDL_GetRendererOutputSize(desktop.renderer, &width, &height);
                    FinishDesktopIconDrag(desktop, height);
                    SDL_CaptureMouse(SDL_FALSE);
                }
                desktop.screen = ScreenDesktop;
                desktop.renderer = desktop.desktopRenderer;
                desktop.activeAppWindow = -1;
            }
            else
            {
                const int index = FindAppWindow(desktop, EventWindowId(event));
                if (index >= 0)
                {
                    HandleAppWindowEvent(desktop, index, event);
                }
            }
        }
        PollDosProcess(desktop);
        PollDoomProcess(desktop);
        UpdateBoot(desktop, SDL_GetTicks());
        desktop.renderer = desktop.desktopRenderer;
        desktop.screen = ScreenDesktop;
        DrawDesktop(desktop);
        if (desktop.bootComplete)
        {
            DrawAppWindows(desktop);
        }
        SDL_Delay(16);
    }

    SDL_StopTextInput();
    CloseMediaPlayback(desktop);
    SonsEncerrar();
    Cleanup(desktop);
    return 0;
}