#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "../include/funcgraficas.h"
#include "../include/funcoes_diretorio.h"
#include "../include/programas.h"
#include "../include/system.h"

void mostra_arquitetura(void)
{
    SYSTEM_INFO system_info;

    GetSystemInfo(&system_info);
    tipo_terminal("Arquitetura da CPU: ");
    switch (system_info.wProcessorArchitecture)
    {
    case PROCESSOR_ARCHITECTURE_AMD64:
        tipo_terminal("x64 (AMD ou Intel 64 bits)\n");
        break;
    case PROCESSOR_ARCHITECTURE_INTEL:
        tipo_terminal("x86 (32 bits)\n");
        break;
    case PROCESSOR_ARCHITECTURE_ARM:
        tipo_terminal("ARM\n");
        break;
    case PROCESSOR_ARCHITECTURE_IA64:
        tipo_terminal("Intel Itanium (64 bits)\n");
        break;
    default:
        tipo_terminal("Desconhecida\n");
        break;
    }
}

void mostra_nome_cpu(void)
{
    HKEY key;
    char cpu_name[256];
    DWORD buffer_size = sizeof(cpu_name);

    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE,
                      "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                      0, KEY_READ, &key) != ERROR_SUCCESS)
    {
        printf("Erro ao acessar o registro do Windows.\n");
        return;
    }

    if (RegQueryValueExA(key, "ProcessorNameString", NULL, NULL,
                         (LPBYTE)cpu_name, &buffer_size) == ERROR_SUCCESS)
    {
        cpu_name[sizeof(cpu_name) - 1] = '\0';
        printf("Processador: %s\n", cpu_name);
    }
    else
    {
        printf("Erro ao obter nome do processador.\n");
    }
    RegCloseKey(key);
}

void get_system_info(void)
{
    SYSTEM_INFO system_info;
    MEMORYSTATUSEX memory_info;
    unsigned long long total_mb;

    GetSystemInfo(&system_info);
    printf("Detectando CPU...\n");
    Sleep(100);
    mostra_arquitetura();
    Sleep(100);
    printf("Numero de nucleos: %lu\n",
           (unsigned long)system_info.dwNumberOfProcessors);
    Sleep(100);
    mostra_nome_cpu();
    Sleep(100);

    printf("\nDetectando memoria RAM...\n");
    memset(&memory_info, 0, sizeof(memory_info));
    memory_info.dwLength = sizeof(memory_info);
    if (!GlobalMemoryStatusEx(&memory_info))
    {
        fprintf(stderr, "Nao foi possivel consultar a memoria RAM.\n");
        return;
    }

    total_mb = memory_info.ullTotalPhys / (1024 * 1024);
    printf("RAM fisica detectada no host: %llu MB\n", total_mb);
    printf("Disponivel no host: %llu MB\n",
           memory_info.ullAvailPhys / (1024 * 1024));
    printf("RAM simulada do MiniSO: 1024 KB\n");
}

void pega_gpu(void)
{
    DISPLAY_DEVICEA display_device;

    memset(&display_device, 0, sizeof(display_device));
    display_device.cb = sizeof(display_device);
    printf("Placa de video:\n");
    if (EnumDisplayDevicesA(NULL, 0, &display_device, 0))
    {
        printf("Nome: %s\n", display_device.DeviceString);
    }
    else
    {
        printf("Nao foi possivel obter informacoes da GPU.\n");
    }
}

static void som_post(void)
{
    Beep(523, 55);
    Beep(659, 55);
    Beep(784, 100);
}

static void som_memoria_ok(void)
{
    Beep(880, 55);
    Beep(988, 90);
}

static void som_dispositivo(void)
{
    Beep(659, 55);
    Beep(784, 90);
}

static void som_sistema_pronto(void)
{
    Beep(523, 65);
    Beep(659, 65);
    Beep(784, 65);
    Beep(1047, 150);
}

void bios_screen(void)
{
    mudar_cor(10, 0);
    SetConsoleTitleA("MiniSO 95 - MS-DOS");
    system("cls");
    printf("MiniSO Virtual BIOS 4.0  |  11/26/1995\n");
    printf("Copyright (C) 1995 MiniSO Systems\n\n");
    Sleep(350);
    printf("Main Processor:\n");
    mostra_nome_cpu();
    printf("Memory Testing : 1024 KB OK\n");
    som_memoria_ok();
    Sleep(300);
    printf("\nDetecting IDE Primary Master ... ");
    Sleep(250);
    printf("MINISO VIRTUAL DISK\n");
    som_dispositivo();
    Sleep(300);
    printf("Verificando instalacao...");
    fflush(stdout);
    Sleep(250);
    verificainstall();
    printf("Detecting IDE Primary Slave  ... None\n");
    printf("Detecting IDE Secondary Master ... None\n");
    printf("Detecting IDE Secondary Slave  ... None\n");
    Sleep(250);
    resetar_cor();
    limpa_tela();
}

void boot_screen(void)
{
    int progress;

    bios_screen();
    som_post();
    system("cls");
    printf("MINISO 95 - INITIALIZING SYSTEM\n\n");
    get_system_info();
    som_memoria_ok();
    pega_gpu();
    som_dispositivo();
    Sleep(100);
    printf("Carregando o sistema...\n\n");
    printf("[          ] 0%%");
    fflush(stdout);
    Sleep(250);

    for (progress = 0; progress <= 10; ++progress)
    {
        int filled;
        printf("\r[");
        for (filled = 0; filled < progress; ++filled)
        {
            printf("|");
        }
        for (; filled < 10; ++filled)
        {
            printf(" ");
        }
        printf("] %d%%", progress * 10);
        fflush(stdout);
        Sleep(140);
    }

    printf("\n\nSistema carregado com sucesso!\n");
    som_sistema_pronto();
    Sleep(100);
    tipo_terminal("  _____   ____  \n");
    tipo_terminal(" / ____| / __ \\ \n");
    tipo_terminal("| (___  | |  | |\n");
    tipo_terminal(" \\___ \\ | |  | |\n");
    tipo_terminal(" ____) || |__| |\n");
    tipo_terminal("|_____/  \\____/ \n");
    tipo_terminal("S  Y  S  T  E  M\n\n");
    Sleep(100);
    system("cls");
    printf("gambiarra system 1.022\n");
}

void encerrar_programa(void)
{
    exit(0);
}

void verificainstall(void)
{
    char executable_path[MAX_PATH];
    char base_path[MAX_PATH];
    char boot_path[MAX_PATH];
    char *separator;
    DWORD executable_length;
    int path_length;
    FILE *boot_file;
    int first;
    int second;
    int third;

    executable_length = GetModuleFileNameA(NULL, executable_path, MAX_PATH);
    if (executable_length == 0 || executable_length >= sizeof(executable_path))
    {
        fprintf(stderr, "Nao foi possivel localizar o executavel.\n");
        return;
    }
    if (strlen(executable_path) >= sizeof(base_path))
    {
        fprintf(stderr, "O caminho do executavel e muito longo.\n");
        return;
    }
    strcpy(base_path, executable_path);

    separator = strrchr(base_path, '\\');
    if (separator != NULL)
    {
        *separator = '\0';
    }
    separator = strrchr(base_path, '\\');
    if (separator != NULL)
    {
        *separator = '\0';
    }
    separator = strrchr(base_path, '\\');
    if (separator != NULL)
    {
        *separator = '\0';
    }

    path_length = snprintf(boot_path, sizeof(boot_path),
                           "%s\\..\\Instalador\\bin\\Debug\\boot.txt",
                           base_path);
    if (path_length < 0 || (size_t)path_length >= sizeof(boot_path))
    {
        fprintf(stderr, "O caminho do arquivo de boot e muito longo.\n");
        return;
    }
    boot_file = fopen(boot_path, "r");
    if (boot_file == NULL)
    {
        printf("Erro ao abrir o arquivo de boot: %s\n", boot_path);
        return;
    }
    if (fscanf(boot_file, "%d %d %d", &first, &second, &third) != 3)
    {
        fprintf(stderr, "Erro ao ler o arquivo de boot.\n");
        fclose(boot_file);
        return;
    }
    fclose(boot_file);

    if (first == 1 && second == 0 && third == 0)
    {
        printf("Verificacao de boot concluida...\n");
    }
    else if (first == 0 && second == 0 && third == 0)
    {
        printf("Verificacao de boot concluida...\n");
        printf("Linux nao esta disponivel\n");
        Sleep(1000);
        printf("encerrando...\n");
    }
    else
    {
        fprintf(stderr, "Condicao de boot nao atendida. Encerrando.\n");
        exit(1);
    }
}
