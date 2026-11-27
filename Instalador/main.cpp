#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <uxtheme.h>

#include <cstdio>
#include <cwchar>
#include <string>

namespace
{
const int kInstallButtonId = 1001;
const int kCancelButtonId = 1002;
const int kDesktopShortcutId = 1003;
const int kRunAfterInstallId = 1004;
const int kProgressId = 1005;
const int kStatusId = 1006;
const int kBackButtonId = 1007;

enum InstallerPage
{
    InstallerWelcome,
    InstallerReady,
    InstallerInstalling,
    InstallerFinished
};

const wchar_t* const kPayloadFiles[] = {
    L"GUI\\bin\\Debug-GUI\\MiniSO-GUI.exe",
    L"GUI\\bin\\Debug-GUI\\SDL2.dll",
    L"GUI\\bin\\Debug-GUI\\libwinpthread-1.dll",
    L"GUI\\sons\\windows95_startup.wav",
    L"DOSPROJECT\\bin\\Debug\\DOSPROJECT.exe"
};

const wchar_t* const kDoomPayloadFiles[] = {
    L"GUI\\bin\\Debug-GUI\\Doom\\chocolate-doom.exe",
    L"GUI\\bin\\Debug-GUI\\Doom\\freedoom1.wad",
    L"GUI\\bin\\Debug-GUI\\Doom\\COPYING.md",
    L"GUI\\bin\\Debug-GUI\\Doom\\chocolate-doom-3.1.1-source.zip",
    L"GUI\\bin\\Debug-GUI\\Doom\\freedoom-COPYING.txt",
    L"GUI\\bin\\Debug-GUI\\Doom\\freedoom-CREDITS.txt"
};

HWND g_window = NULL;
HWND g_status = NULL;
HWND g_progress = NULL;
HWND g_installButton = NULL;
HWND g_cancelButton = NULL;
HWND g_desktopShortcut = NULL;
HWND g_runAfterInstall = NULL;
HWND g_heading = NULL;
HWND g_description = NULL;
HWND g_destinationLabel = NULL;
HWND g_destination = NULL;
HWND g_backButton = NULL;
HFONT g_uiFont = NULL;
HFONT g_headingFont = NULL;
HFONT g_logoFont = NULL;
InstallerPage g_page = InstallerWelcome;

struct InstallPaths
{
    std::wstring localAppData;
    std::wstring installRoot;
    std::wstring programRoot;
    std::wstring payloadRoot;
    std::wstring guiExecutable;
};

std::wstring JoinPath(const std::wstring& left, const std::wstring& right)
{
    return left + L"\\" + right;
}

bool GetInstallPaths(InstallPaths& paths, std::wstring& error)
{
    wchar_t localAppData[MAX_PATH];
    const DWORD localAppDataLength =
        GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
    if (localAppDataLength == 0 || localAppDataLength >= MAX_PATH)
    {
        error = L"Windows nao informou a pasta LocalAppData.";
        return false;
    }

    wchar_t modulePath[MAX_PATH];
    const DWORD moduleLength =
        GetModuleFileNameW(NULL, modulePath, MAX_PATH);
    if (moduleLength == 0 || moduleLength >= MAX_PATH)
    {
        error = L"Nao foi possivel localizar o instalador.";
        return false;
    }

    std::wstring installerDirectory(modulePath, moduleLength);
    const std::wstring::size_type separator =
        installerDirectory.find_last_of(L"\\/");
    if (separator == std::wstring::npos)
    {
        error = L"O instalador nao esta em uma pasta valida.";
        return false;
    }
    installerDirectory.erase(separator);

    paths.localAppData.assign(localAppData, localAppDataLength);
    paths.installRoot = JoinPath(paths.localAppData, L"MiniSO");
    paths.programRoot = JoinPath(paths.installRoot, L"Program");
    paths.payloadRoot = JoinPath(installerDirectory, L"payload");
    paths.guiExecutable =
        JoinPath(paths.programRoot,
                 L"GUI\\bin\\Debug-GUI\\MiniSO-GUI.exe");
    return true;
}

std::wstring FormatSystemError(const wchar_t* operation, DWORD errorCode)
{
    wchar_t message[256] = {};
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL, errorCode, 0, message,
        static_cast<DWORD>(sizeof(message) / sizeof(message[0])), NULL);
    if (length == 0)
    {
        return std::wstring(operation) + L" (erro " +
               std::to_wstring(errorCode) + L").";
    }
    std::size_t messageLength = wcslen(message);
    while (messageLength > 0 &&
           (message[messageLength - 1] == L'\r' ||
            message[messageLength - 1] == L'\n'))
    {
        message[--messageLength] = L'\0';
    }
    return std::wstring(operation) + L": " + message;
}

bool CheckPayload(const InstallPaths& paths, std::wstring& error)
{
    for (std::size_t i = 0;
         i < sizeof(kPayloadFiles) / sizeof(kPayloadFiles[0]); ++i)
    {
        const std::wstring filePath = JoinPath(paths.payloadRoot, kPayloadFiles[i]);
        const DWORD attributes = GetFileAttributesW(filePath.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            error = L"Pacote incompleto. Arquivo ausente: " + filePath;
            return false;
        }
    }
    for (std::size_t i = 0;
         i < sizeof(kDoomPayloadFiles) / sizeof(kDoomPayloadFiles[0]); ++i)
    {
        const std::wstring filePath =
            JoinPath(paths.payloadRoot, kDoomPayloadFiles[i]);
        const DWORD attributes = GetFileAttributesW(filePath.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            error = L"Pacote incompleto. Arquivo de Doom ausente: " + filePath;
            return false;
        }
    }
    return true;
}

bool EnsureDirectory(const std::wstring& path, std::wstring& error);

bool WriteControlFile(const InstallPaths& paths, std::wstring& error)
{
    const std::wstring controlPath =
        JoinPath(paths.programRoot, L"DOSPROJECT\\controle.txt");
    const std::wstring controlDirectory =
        controlPath.substr(0, controlPath.find_last_of(L"\\/"));
    if (!EnsureDirectory(controlDirectory, error))
    {
        return false;
    }

    HANDLE control = CreateFileW(controlPath.c_str(), GENERIC_WRITE, 0, NULL,
                                 CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (control == INVALID_HANDLE_VALUE)
    {
        error = FormatSystemError(L"Nao foi possivel configurar o modo inicial do kernel",
                                  GetLastError());
        return false;
    }
    const char mode[] = "windows\n";
    DWORD bytesWritten = 0;
    const BOOL written =
        WriteFile(control, mode, sizeof(mode) - 1, &bytesWritten, NULL);
    const DWORD writeError = written ? ERROR_SUCCESS : GetLastError();
    CloseHandle(control);
    if (!written || bytesWritten != sizeof(mode) - 1)
    {
        error = FormatSystemError(L"Nao foi possivel configurar o modo inicial do kernel",
                                  writeError == ERROR_SUCCESS ?
                                      ERROR_WRITE_FAULT : writeError);
        return false;
    }
    return true;
}

bool EnsureDirectory(const std::wstring& path, std::wstring& error)
{
    const int result = SHCreateDirectoryExW(NULL, path.c_str(), NULL);
    if (result == ERROR_SUCCESS || result == ERROR_ALREADY_EXISTS ||
        result == ERROR_FILE_EXISTS)
    {
        return true;
    }
    error = FormatSystemError(L"Nao foi possivel criar a pasta de instalacao",
                              static_cast<DWORD>(result));
    return false;
}

bool CopyDirectoryTree(const std::wstring& source,
                       const std::wstring& destination,
                       std::wstring& error)
{
    if (!EnsureDirectory(destination, error))
    {
        return false;
    }

    WIN32_FIND_DATAW entry;
    const std::wstring searchPath = JoinPath(source, L"*");
    HANDLE search = FindFirstFileW(searchPath.c_str(), &entry);
    if (search == INVALID_HANDLE_VALUE)
    {
        const DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_NO_MORE_FILES)
        {
            return true;
        }
        error = FormatSystemError(L"Nao foi possivel ler o pacote de Doom", code);
        return false;
    }

    bool success = true;
    do
    {
        if (wcscmp(entry.cFileName, L".") == 0 ||
            wcscmp(entry.cFileName, L"..") == 0)
        {
            continue;
        }
        if ((entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
        {
            error = L"O pacote de Doom contem um atalho de arquivo inesperado.";
            success = false;
            break;
        }

        const std::wstring sourcePath = JoinPath(source, entry.cFileName);
        const std::wstring destinationPath =
            JoinPath(destination, entry.cFileName);
        if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            if (!CopyDirectoryTree(sourcePath, destinationPath, error))
            {
                success = false;
                break;
            }
        }
        else if (!CopyFileW(sourcePath.c_str(), destinationPath.c_str(), FALSE))
        {
            error = FormatSystemError(L"Nao foi possivel copiar o pacote de Doom",
                                      GetLastError()) +
                    L"\n" + sourcePath;
            success = false;
            break;
        }
    } while (FindNextFileW(search, &entry));

    const DWORD enumerationError = GetLastError();
    FindClose(search);
    if (success && enumerationError != ERROR_NO_MORE_FILES)
    {
        error = FormatSystemError(L"Nao foi possivel ler o pacote de Doom",
                                  enumerationError);
        return false;
    }
    return success;
}

void SetInstallStatus(const std::wstring& text, int progress)
{
    if (g_status != NULL)
    {
        SetWindowTextW(g_status, text.c_str());
    }
    if (g_progress != NULL)
    {
        SendMessageW(g_progress, PBM_SETPOS, progress, 0);
    }
    if (g_window != NULL)
    {
        UpdateWindow(g_window);
    }
}

void SetControlFont(HWND control, HFONT font)
{
    if (control != NULL && font != NULL)
    {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

void ApplyClassicControl(HWND control)
{
    if (control != NULL)
    {
        SetWindowTheme(control, L"", L"");
        SetControlFont(control, g_uiFont);
    }
}

void SetInstallerPage(InstallerPage page)
{
    g_page = page;
    const bool showDestination = page == InstallerReady;
    const bool showOptions = page == InstallerReady || page == InstallerFinished;
    const bool showProgress = page == InstallerInstalling;

    ShowWindow(g_destinationLabel, showDestination ? SW_SHOW : SW_HIDE);
    ShowWindow(g_destination, showDestination ? SW_SHOW : SW_HIDE);
    ShowWindow(g_desktopShortcut,
               page == InstallerReady ? SW_SHOW : SW_HIDE);
    ShowWindow(g_runAfterInstall, showOptions ? SW_SHOW : SW_HIDE);
    ShowWindow(g_status,
               showProgress || page == InstallerFinished ? SW_SHOW : SW_HIDE);
    ShowWindow(g_progress, showProgress ? SW_SHOW : SW_HIDE);
    ShowWindow(g_backButton, page == InstallerReady ? SW_SHOW : SW_HIDE);
    ShowWindow(g_installButton, SW_SHOW);
    ShowWindow(g_cancelButton,
               page == InstallerWelcome || page == InstallerReady ?
                   SW_SHOW : SW_HIDE);
    EnableWindow(g_cancelButton, page != InstallerInstalling);
    EnableWindow(g_installButton, page != InstallerInstalling);

    switch (page)
    {
    case InstallerWelcome:
        SetWindowTextW(g_heading, L"Bem-vindo ao Assistente de Instalacao");
        SetWindowTextW(g_description,
                       L"Este assistente instala o MiniSO 95 neste computador.\n\n"
                       L"A instalacao e feita somente para o usuario atual e "
                       L"nao exige privilegios de administrador.\n\n"
                       L"Feche outros programas antes de continuar.");
        SetWindowTextW(g_installButton, L"Avancar >");
        SetWindowTextW(g_status, L"");
        SendMessageW(g_progress, PBM_SETPOS, 0, 0);
        break;
    case InstallerReady:
        SetWindowTextW(g_heading, L"Pronto para instalar");
        SetWindowTextW(g_description,
                       L"O MiniSO sera copiado para a pasta abaixo. "
                       L"Os arquivos do disco virtual serao mantidos.");
        SetWindowTextW(g_installButton, L"Instalar");
        SetWindowTextW(g_status, L"Pronto para instalar.");
        SendMessageW(g_progress, PBM_SETPOS, 0, 0);
        break;
    case InstallerInstalling:
        SetWindowTextW(g_heading, L"Instalando o MiniSO 95");
        SetWindowTextW(g_description,
                       L"Aguarde enquanto os arquivos do sistema sao copiados.");
        SetWindowTextW(g_installButton, L"Instalando...");
        SetWindowTextW(g_status, L"Iniciando instalacao...");
        SendMessageW(g_progress, PBM_SETPOS, 0, 0);
        break;
    case InstallerFinished:
        SetWindowTextW(g_heading, L"Instalacao concluida");
        SetWindowTextW(g_description,
                       L"O MiniSO 95 foi instalado corretamente.\n\n"
                       L"Clique em Concluir para fechar o assistente.");
        SetWindowTextW(g_installButton, L"Concluir");
        SetWindowTextW(g_status, L"Instalacao concluida.");
        SendMessageW(g_progress, PBM_SETPOS, 100, 0);
        break;
    }
    InvalidateRect(g_window, NULL, TRUE);
}

void DrawWizardSidebar(HDC deviceContext, int height)
{
    RECT sidebar = { 0, 0, 154, height };
    HBRUSH navy = CreateSolidBrush(RGB(0, 0, 128));
    HBRUSH screen = CreateSolidBrush(RGB(0, 64, 128));
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    HBRUSH yellow = CreateSolidBrush(RGB(255, 220, 0));
    HBRUSH red = CreateSolidBrush(RGB(224, 48, 48));
    HBRUSH green = CreateSolidBrush(RGB(0, 160, 64));
    HBRUSH blue = CreateSolidBrush(RGB(32, 96, 224));
    FillRect(deviceContext, &sidebar, navy);

    const int oldBackgroundMode = SetBkMode(deviceContext, TRANSPARENT);
    const COLORREF oldTextColor = SetTextColor(deviceContext, RGB(255, 255, 255));
    HFONT brandFont = g_headingFont != NULL ? g_headingFont :
        static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HFONT logoFont = g_logoFont != NULL ? g_logoFont :
        static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HFONT oldFont = static_cast<HFONT>(SelectObject(deviceContext, brandFont));
    TextOutW(deviceContext, 22, 36, L"MINISO", 6);
    SelectObject(deviceContext, logoFont);
    SetTextColor(deviceContext, RGB(255, 220, 0));
    TextOutW(deviceContext, 51, 72, L"95", 2);

    RECT monitor = { 26, 142, 128, 214 };
    FrameRect(deviceContext, &monitor, white);
    RECT monitorScreen = { 31, 147, 123, 204 };
    FillRect(deviceContext, &monitorScreen, screen);
    MoveToEx(deviceContext, 77, 214, NULL);
    LineTo(deviceContext, 77, 223);
    MoveToEx(deviceContext, 51, 224, NULL);
    LineTo(deviceContext, 103, 224);
    MoveToEx(deviceContext, 39, 234, NULL);
    LineTo(deviceContext, 115, 234);

    RECT flagRed = { 27, 249, 43, 265 };
    RECT flagGreen = { 45, 249, 61, 265 };
    RECT flagBlue = { 27, 267, 43, 283 };
    RECT flagYellow = { 45, 267, 61, 283 };
    FillRect(deviceContext, &flagRed, red);
    FillRect(deviceContext, &flagGreen, green);
    FillRect(deviceContext, &flagBlue, blue);
    FillRect(deviceContext, &flagYellow, yellow);
    SetTextColor(deviceContext, RGB(255, 255, 255));
    SelectObject(deviceContext, g_uiFont != NULL ? g_uiFont :
                 static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT)));
    TextOutW(deviceContext, 27, 299, L"SISTEMA", 7);
    TextOutW(deviceContext, 27, 314, L"OPERACIONAL", 11);
    TextOutW(deviceContext, 27, height - 31, L"EDICAO 95", 9);

    SelectObject(deviceContext, oldFont);
    SetBkMode(deviceContext, oldBackgroundMode);
    SetTextColor(deviceContext, oldTextColor);
    DeleteObject(navy);
    DeleteObject(screen);
    DeleteObject(white);
    DeleteObject(yellow);
    DeleteObject(red);
    DeleteObject(green);
    DeleteObject(blue);
}

bool LaunchInstalledMiniSO(std::wstring& error)
{
    InstallPaths paths;
    if (!GetInstallPaths(paths, error))
    {
        return false;
    }
    const std::wstring workingDirectory =
        JoinPath(paths.programRoot, L"GUI\\bin\\Debug-GUI");
    const HINSTANCE result = ShellExecuteW(
        NULL, L"open", paths.guiExecutable.c_str(), NULL,
        workingDirectory.c_str(), SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32)
    {
        error = FormatSystemError(L"Nao foi possivel iniciar o MiniSO",
                                  static_cast<DWORD>(
                                      reinterpret_cast<INT_PTR>(result)));
        return false;
    }
    return true;
}

bool CreateDesktopShortcut(const InstallPaths& paths, std::wstring& error)
{
    wchar_t desktopPath[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, SHGFP_TYPE_CURRENT,
                         desktopPath) != S_OK)
    {
        error = L"Nao foi possivel localizar a area de trabalho.";
        return false;
    }

    const HRESULT initResult = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    const bool uninitialize = SUCCEEDED(initResult);
    if (FAILED(initResult) && initResult != RPC_E_CHANGED_MODE)
    {
        error = L"Nao foi possivel iniciar o servico de atalhos do Windows.";
        return false;
    }

    IShellLinkW* shellLink = NULL;
    HRESULT result = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                      IID_IShellLinkW,
                                      reinterpret_cast<void**>(&shellLink));
    if (SUCCEEDED(result))
    {
        result = shellLink->SetPath(paths.guiExecutable.c_str());
    }
    if (SUCCEEDED(result))
    {
        result = shellLink->SetWorkingDirectory(
            JoinPath(paths.programRoot, L"GUI\\bin\\Debug-GUI").c_str());
    }
    if (SUCCEEDED(result))
    {
        result = shellLink->SetDescription(L"MiniSO 95");
    }

    IPersistFile* persistFile = NULL;
    if (SUCCEEDED(result))
    {
        result = shellLink->QueryInterface(IID_IPersistFile,
                                           reinterpret_cast<void**>(&persistFile));
    }
    if (SUCCEEDED(result))
    {
        result = persistFile->Save(
            JoinPath(desktopPath, L"MiniSO 95.lnk").c_str(), TRUE);
    }

    if (persistFile != NULL)
    {
        persistFile->Release();
    }
    if (shellLink != NULL)
    {
        shellLink->Release();
    }
    if (uninitialize)
    {
        CoUninitialize();
    }

    if (FAILED(result))
    {
        error = FormatSystemError(L"Nao foi possivel criar o atalho",
                                  static_cast<DWORD>(result));
        return false;
    }
    return true;
}

bool InstallMiniSO(bool createShortcut, bool runAfterInstall,
                   std::wstring& error, bool showProgress)
{
    InstallPaths paths;
    if (!GetInstallPaths(paths, error) || !CheckPayload(paths, error))
    {
        return false;
    }

    if (!EnsureDirectory(paths.installRoot, error) ||
        !EnsureDirectory(paths.programRoot, error))
    {
        return false;
    }

    const std::wstring markerPath = JoinPath(paths.installRoot, L"installed.flag");
    const DWORD markerAttributes = GetFileAttributesW(markerPath.c_str());
    if (markerAttributes != INVALID_FILE_ATTRIBUTES &&
        !DeleteFileW(markerPath.c_str()))
    {
        error = FormatSystemError(L"Nao foi possivel atualizar o marcador da instalacao",
                                  GetLastError());
        return false;
    }

    const std::size_t fileCount =
        sizeof(kPayloadFiles) / sizeof(kPayloadFiles[0]);
    for (std::size_t i = 0; i < fileCount; ++i)
    {
        const std::wstring source =
            JoinPath(paths.payloadRoot, kPayloadFiles[i]);
        const std::wstring destination =
            JoinPath(paths.programRoot, kPayloadFiles[i]);
        const std::wstring destinationDirectory =
            destination.substr(0, destination.find_last_of(L"\\/"));
        if (!EnsureDirectory(destinationDirectory, error))
        {
            return false;
        }

        if (showProgress)
        {
            SetInstallStatus(L"Copiando " + std::wstring(kPayloadFiles[i]),
                             static_cast<int>(i * 85 / fileCount));
        }
        if (!CopyFileW(source.c_str(), destination.c_str(), FALSE))
        {
            error = FormatSystemError(L"Nao foi possivel copiar o arquivo",
                                      GetLastError()) +
                    L"\n" + source;
            return false;
        }
    }

    const std::wstring doomRelativePath = L"GUI\\bin\\Debug-GUI\\Doom";
    if (showProgress)
    {
        SetInstallStatus(L"Copiando Chocolate Doom e Freedoom...", 85);
    }
    if (!CopyDirectoryTree(JoinPath(paths.payloadRoot, doomRelativePath),
                           JoinPath(paths.programRoot, doomRelativePath), error))
    {
        return false;
    }

    if (showProgress)
    {
        SetInstallStatus(L"Configurando o modo de inicializacao...", 86);
    }
    if (!WriteControlFile(paths, error))
    {
        return false;
    }

    if (showProgress)
    {
        SetInstallStatus(L"Validando a instalacao...", 92);
    }
    HANDLE marker = CreateFileW(markerPath.c_str(), GENERIC_WRITE, 0, NULL,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (marker == INVALID_HANDLE_VALUE)
    {
        error = FormatSystemError(L"Nao foi possivel validar a instalacao",
                                  GetLastError());
        return false;
    }
    const char manifest[] = "MINISO_INSTALL_V1\nLOCALAPPDATA\\MiniSO\n";
    DWORD bytesWritten = 0;
    const BOOL markerWritten =
        WriteFile(marker, manifest, sizeof(manifest) - 1, &bytesWritten, NULL);
    const DWORD markerError = markerWritten ? ERROR_SUCCESS : GetLastError();
    CloseHandle(marker);
    if (!markerWritten || bytesWritten != sizeof(manifest) - 1)
    {
        DeleteFileW(markerPath.c_str());
        error = FormatSystemError(L"Nao foi possivel gravar a validacao da instalacao",
                                  markerError == ERROR_SUCCESS ?
                                      ERROR_WRITE_FAULT : markerError);
        return false;
    }

    std::wstring shortcutWarning;
    if (createShortcut)
    {
        if (showProgress)
        {
            SetInstallStatus(L"Criando atalho na area de trabalho...", 94);
        }
        if (!CreateDesktopShortcut(paths, shortcutWarning))
        {
            shortcutWarning = L"\n\n" + shortcutWarning;
        }
    }

    if (showProgress)
    {
        SetInstallStatus(L"Instalacao concluida.", 100);
    }
    if (runAfterInstall)
    {
        const std::wstring workingDirectory =
            JoinPath(paths.programRoot, L"GUI\\bin\\Debug-GUI");
        const HINSTANCE launchResult = ShellExecuteW(
            NULL, L"open", paths.guiExecutable.c_str(), NULL,
            workingDirectory.c_str(), SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(launchResult) <= 32)
        {
            shortcutWarning =
                FormatSystemError(L"A instalacao terminou, mas a GUI nao iniciou",
                                  static_cast<DWORD>(
                                      reinterpret_cast<INT_PTR>(launchResult))) +
                L"\n\n" + shortcutWarning;
        }
    }
    error = shortcutWarning;
    return true;
}

bool HasArgument(int argc, wchar_t** argv, const wchar_t* expected)
{
    for (int i = 1; i < argc; ++i)
    {
        if (_wcsicmp(argv[i], expected) == 0)
        {
            return true;
        }
    }
    return false;
}

LRESULT CALLBACK InstallerWindowProc(HWND window, UINT message,
                                     WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        g_window = window;
        g_uiFont = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                               DEFAULT_PITCH | FF_SWISS, L"MS Sans Serif");
        g_headingFont = CreateFontW(-19, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                    CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                    DEFAULT_PITCH | FF_SWISS, L"MS Sans Serif");
        g_logoFont = CreateFontW(-48, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                 DEFAULT_PITCH | FF_SWISS, L"Arial");

        g_heading = CreateWindowW(
            L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
            176, 24, 445, 48, window, NULL, NULL, NULL);
        g_description = CreateWindowW(
            L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
            176, 82, 445, 90, window, NULL, NULL, NULL);
        g_destinationLabel = CreateWindowW(
            L"STATIC", L"Pasta de instalacao:",
            WS_CHILD | SS_LEFT | SS_NOPREFIX,
            176, 158, 445, 20, window, NULL, NULL, NULL);
        {
            InstallPaths paths;
            std::wstring error;
            const std::wstring destination =
                GetInstallPaths(paths, error) ? paths.installRoot : error;
            g_destination = CreateWindowExW(
                WS_EX_CLIENTEDGE, L"EDIT", destination.c_str(),
                WS_CHILD | ES_READONLY | ES_AUTOHSCROLL | WS_TABSTOP,
                176, 180, 445, 23, window, NULL, NULL, NULL);
        }
        g_desktopShortcut = CreateWindowW(
            L"BUTTON", L"Criar atalho na area de trabalho",
            WS_CHILD | BS_AUTOCHECKBOX | WS_TABSTOP,
            176, 218, 330, 22, window,
            reinterpret_cast<HMENU>(kDesktopShortcutId), NULL, NULL);
        SendMessageW(g_desktopShortcut, BM_SETCHECK, BST_CHECKED, 0);
        g_runAfterInstall = CreateWindowW(
            L"BUTTON", L"Iniciar o MiniSO apos instalar",
            WS_CHILD | BS_AUTOCHECKBOX | WS_TABSTOP,
            176, 244, 330, 22, window,
            reinterpret_cast<HMENU>(kRunAfterInstallId), NULL, NULL);
        SendMessageW(g_runAfterInstall, BM_SETCHECK, BST_CHECKED, 0);
        g_status = CreateWindowW(
            L"STATIC", L"", WS_CHILD | SS_LEFT | SS_NOPREFIX,
            176, 176, 445, 22, window,
            reinterpret_cast<HMENU>(kStatusId), NULL, NULL);
        g_progress = CreateWindowExW(
            0, PROGRESS_CLASSW, NULL, WS_CHILD,
            176, 204, 445, 20, window,
            reinterpret_cast<HMENU>(kProgressId), NULL, NULL);
        SendMessageW(g_progress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
        g_installButton = CreateWindowW(
            L"BUTTON", L"Avancar >",
            WS_CHILD | WS_TABSTOP | BS_DEFPUSHBUTTON,
            430, 357, 86, 27, window,
            reinterpret_cast<HMENU>(kInstallButtonId), NULL, NULL);
        g_cancelButton = CreateWindowW(
            L"BUTTON", L"Cancelar",
            WS_CHILD | WS_TABSTOP,
            522, 357, 86, 27, window,
            reinterpret_cast<HMENU>(kCancelButtonId), NULL, NULL);
        g_backButton = CreateWindowW(
            L"BUTTON", L"< Voltar",
            WS_CHILD | WS_TABSTOP,
            338, 357, 86, 27, window,
            reinterpret_cast<HMENU>(kBackButtonId), NULL, NULL);

        SetWindowTheme(window, L"", L"");
        ApplyClassicControl(g_heading);
        ApplyClassicControl(g_description);
        ApplyClassicControl(g_destinationLabel);
        ApplyClassicControl(g_destination);
        ApplyClassicControl(g_desktopShortcut);
        ApplyClassicControl(g_runAfterInstall);
        ApplyClassicControl(g_status);
        ApplyClassicControl(g_progress);
        ApplyClassicControl(g_installButton);
        ApplyClassicControl(g_cancelButton);
        ApplyClassicControl(g_backButton);
        SetControlFont(g_heading, g_headingFont);
        if (g_heading == NULL || g_description == NULL ||
            g_destinationLabel == NULL || g_destination == NULL ||
            g_desktopShortcut == NULL || g_runAfterInstall == NULL ||
            g_status == NULL || g_progress == NULL ||
            g_installButton == NULL || g_cancelButton == NULL ||
            g_backButton == NULL)
        {
            MessageBoxW(window, L"Nao foi possivel criar a janela do assistente.",
                        L"Instalador do MiniSO", MB_OK | MB_ICONERROR);
            return -1;
        }
        SetInstallerPage(InstallerWelcome);
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case kInstallButtonId:
        {
            if (g_page == InstallerWelcome)
            {
                SetInstallerPage(InstallerReady);
            }
            else if (g_page == InstallerReady)
            {
                const bool createShortcut =
                    SendMessageW(g_desktopShortcut, BM_GETCHECK, 0, 0) ==
                    BST_CHECKED;
                SetInstallerPage(InstallerInstalling);
                std::wstring result;
                if (InstallMiniSO(createShortcut, false, result, true))
                {
                    SetInstallerPage(InstallerFinished);
                    if (!result.empty())
                    {
                        MessageBoxW(window, result.c_str(),
                                    L"Instalador do MiniSO",
                                    MB_OK | MB_ICONWARNING);
                    }
                }
                else
                {
                    SetInstallerPage(InstallerReady);
                    MessageBoxW(window, result.c_str(),
                                L"Instalador do MiniSO",
                                MB_OK | MB_ICONERROR);
                }
            }
            else if (g_page == InstallerFinished)
            {
                if (SendMessageW(g_runAfterInstall, BM_GETCHECK, 0, 0) ==
                    BST_CHECKED)
                {
                    std::wstring error;
                    if (!LaunchInstalledMiniSO(error))
                    {
                        MessageBoxW(window, error.c_str(),
                                    L"Instalador do MiniSO",
                                    MB_OK | MB_ICONERROR);
                        return 0;
                    }
                }
                DestroyWindow(window);
            }
            return 0;
        }
        case kCancelButtonId:
            DestroyWindow(window);
            return 0;
        case kBackButtonId:
            if (g_page == InstallerReady)
            {
                SetInstallerPage(InstallerWelcome);
            }
            return 0;
        default:
            break;
        }
        break;

    case WM_ERASEBKGND:
    {
        RECT client;
        GetClientRect(window, &client);
        FillRect(reinterpret_cast<HDC>(wParam), &client,
                 GetSysColorBrush(COLOR_BTNFACE));
        return 1;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT paint;
        HDC deviceContext = BeginPaint(window, &paint);
        RECT client;
        GetClientRect(window, &client);
        FillRect(deviceContext, &client, GetSysColorBrush(COLOR_BTNFACE));
        DrawWizardSidebar(deviceContext, client.bottom);
        RECT divider = { 154, 0, 156, client.bottom };
        DrawEdge(deviceContext, &divider, EDGE_RAISED, BF_LEFT | BF_RIGHT);
        RECT navigationSeparator = {
            156, client.bottom - 49, client.right, client.bottom - 47
        };
        DrawEdge(deviceContext, &navigationSeparator,
                 EDGE_ETCHED, BF_TOP);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        SetBkMode(reinterpret_cast<HDC>(wParam), TRANSPARENT);
        SetTextColor(reinterpret_cast<HDC>(wParam), RGB(0, 0, 0));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        if (g_uiFont != NULL)
        {
            DeleteObject(g_uiFont);
            g_uiFont = NULL;
        }
        if (g_headingFont != NULL)
        {
            DeleteObject(g_headingFont);
            g_headingFont = NULL;
        }
        if (g_logoFont != NULL)
        {
            DeleteObject(g_logoFont);
            g_logoFont = NULL;
        }
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const bool checkOnly = argv != NULL && HasArgument(argc, argv, L"/CHECK");
    const bool silent = argv != NULL && HasArgument(argc, argv, L"/SILENT");
    const bool noLaunch = argv != NULL && HasArgument(argc, argv, L"/NO-LAUNCH");
    const bool noShortcut = argv != NULL && HasArgument(argc, argv, L"/NO-SHORTCUT");

    if (checkOnly || silent)
    {
        InstallPaths paths;
        std::wstring error;
        bool success = GetInstallPaths(paths, error);
        if (success && checkOnly)
        {
            success = CheckPayload(paths, error);
        }
        else if (success)
        {
            success = InstallMiniSO(!noShortcut, !noLaunch, error, false);
        }
        if (argv != NULL)
        {
            LocalFree(argv);
        }
        if (!success && !error.empty())
        {
            MessageBoxW(NULL, error.c_str(), L"Instalador do MiniSO",
                        MB_OK | MB_ICONERROR);
        }
        return success ? 0 : 1;
    }
    if (argv != NULL)
    {
        LocalFree(argv);
    }

    INITCOMMONCONTROLSEX controls;
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_PROGRESS_CLASS;
    if (!InitCommonControlsEx(&controls))
    {
        MessageBoxW(NULL, L"Nao foi possivel carregar os controles do instalador.",
                    L"Instalador do MiniSO", MB_OK | MB_ICONERROR);
        return 1;
    }

    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = InstallerWindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(NULL, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = L"MiniSOInstallerWindow";
    if (!RegisterClassExW(&windowClass))
    {
        MessageBoxW(NULL, L"Nao foi possivel abrir a janela do instalador.",
                    L"Instalador do MiniSO", MB_OK | MB_ICONERROR);
        return 1;
    }

    g_window = CreateWindowExW(
        WS_EX_DLGMODALFRAME, windowClass.lpszClassName,
        L"MiniSO 95 - Assistente de Instalacao",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 665, 435,
        NULL, NULL, instance, NULL);
    if (g_window == NULL)
    {
        MessageBoxW(NULL, L"Nao foi possivel criar a janela do instalador.",
                    L"Instalador do MiniSO", MB_OK | MB_ICONERROR);
        return 1;
    }

    ShowWindow(g_window, showCommand);
    UpdateWindow(g_window);
    MSG message;
    while (GetMessageW(&message, NULL, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
