#include "../include/miniso_architecture.h"
#include "../include/rv16cm_simulator.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

static int join_path(char *output, size_t output_size,
                     const char *directory, const char *name)
{
    int length = snprintf(output, output_size, "%s\\%s", directory, name);
    return length > 0 && (size_t)length < output_size;
}

static void remove_last_directory(char *directory)
{
    char *separator = strrchr(directory, '\\');
    char *forward_separator = strrchr(directory, '/');

    if (forward_separator != NULL &&
        (separator == NULL || forward_separator > separator))
    {
        separator = forward_separator;
    }
    if (separator == NULL)
    {
        directory[0] = '\0';
    }
    else if (separator == directory + 2 && directory[1] == ':')
    {
        separator[1] = '\0';
    }
    else
    {
        *separator = '\0';
    }
}

static int locate_control_from(const char *start_directory,
                               char *control_path, size_t path_size)
{
    char directory[MAX_PATH];
    unsigned int depth;

    if (strlen(start_directory) >= sizeof(directory))
    {
        return 0;
    }
    strcpy(directory, start_directory);

    for (depth = 0; depth < 16 && directory[0] != '\0'; ++depth)
    {
        char candidate[MAX_PATH];
        FILE *control;

        if (!join_path(candidate, sizeof(candidate), directory, "controle.txt"))
        {
            return 0;
        }
        control = fopen(candidate, "r");
        if (control != NULL)
        {
            fclose(control);
            if (strlen(candidate) >= path_size)
            {
                return 0;
            }
            strcpy(control_path, candidate);
            return 1;
        }

        {
            char previous[MAX_PATH];
            strcpy(previous, directory);
            remove_last_directory(directory);
            if (strcmp(previous, directory) == 0)
            {
                break;
            }
        }
    }
    return 0;
}

static int locate_control_file(char *control_path, size_t path_size)
{
    char directory[MAX_PATH];
    DWORD length = GetCurrentDirectoryA((DWORD)sizeof(directory), directory);

    if (length > 0 && length < sizeof(directory) &&
        locate_control_from(directory, control_path, path_size))
    {
        return 1;
    }

    length = GetModuleFileNameA(NULL, directory, (DWORD)sizeof(directory));
    if (length == 0 || length >= sizeof(directory))
    {
        return 0;
    }
    remove_last_directory(directory);
    return locate_control_from(directory, control_path, path_size);
}

static int locate_program_file(const char *control_path,
                               char *program_path, size_t path_size)
{
    char directory[MAX_PATH];
    char *separator;
    unsigned int depth;

    if (strlen(control_path) >= sizeof(directory))
    {
        return 0;
    }
    strcpy(directory, control_path);
    separator = strrchr(directory, '\\');
    if (separator == NULL)
    {
        separator = strrchr(directory, '/');
    }
    if (separator == NULL)
    {
        return 0;
    }
    *separator = '\0';

    for (depth = 0; depth < 16 && directory[0] != '\0'; ++depth)
    {
        char candidate[MAX_PATH];
        FILE *program;

        if (join_path(candidate, sizeof(candidate), directory,
                      "src\\program.mif"))
        {
            program = fopen(candidate, "r");
            if (program != NULL)
            {
                fclose(program);
                if (strlen(candidate) >= path_size)
                {
                    return 0;
                }
                strcpy(program_path, candidate);
                return 1;
            }
        }
        if (join_path(candidate, sizeof(candidate), directory,
                      "DOSPROJECT\\src\\program.mif"))
        {
            program = fopen(candidate, "r");
            if (program != NULL)
            {
                fclose(program);
                if (strlen(candidate) >= path_size)
                {
                    return 0;
                }
                strcpy(program_path, candidate);
                return 1;
            }
        }

        {
            char previous[MAX_PATH];
            strcpy(previous, directory);
            remove_last_directory(directory);
            if (strcmp(previous, directory) == 0)
            {
                break;
            }
        }
    }
    return 0;
}

static MinisoStartupResult read_selected_mode(const char *control_path)
{
    char line[64];
    char *mode;
    FILE *control = fopen(control_path, "r");

    if (control == NULL)
    {
        fprintf(stderr, "Nao foi possivel ler '%s'.\n", control_path);
        return MINISO_STARTUP_ERROR;
    }
    if (fgets(line, sizeof(line), control) == NULL)
    {
        fclose(control);
        fprintf(stderr, "O arquivo '%s' esta vazio.\n", control_path);
        return MINISO_STARTUP_ERROR;
    }
    fclose(control);

    mode = line;
    while (isspace((unsigned char)*mode))
    {
        ++mode;
    }
    {
        char *end = mode + strlen(mode);
        while (end > mode && isspace((unsigned char)end[-1]))
        {
            --end;
        }
        *end = '\0';
    }

    if (_stricmp(mode, "windows") == 0)
    {
        return MINISO_STARTUP_WINDOWS;
    }
    if (_stricmp(mode, "vhdl") == 0)
    {
        return MINISO_STARTUP_VHDL;
    }

    fprintf(stderr,
            "Modo invalido em '%s': use somente 'windows' ou 'vhdl'.\n",
            control_path);
    return MINISO_STARTUP_ERROR;
}

MinisoStartupResult miniso_run_selected_architecture(void)
{
    char control_path[MAX_PATH];
    char program_path[MAX_PATH];
    MinisoStartupResult mode;

    if (!locate_control_file(control_path, sizeof(control_path)))
    {
        return MINISO_STARTUP_WINDOWS;
    }

    mode = read_selected_mode(control_path);
    if (mode != MINISO_STARTUP_VHDL)
    {
        return mode;
    }

    if (!locate_program_file(control_path, program_path, sizeof(program_path)))
    {
        fprintf(stderr,
                "Nao encontrei src\\program.mif perto de '%s'.\n",
                control_path);
        return MINISO_STARTUP_ERROR;
    }

    return rv16cm_simulator_run(program_path) == 0 ?
               MINISO_STARTUP_VHDL : MINISO_STARTUP_ERROR;
}
