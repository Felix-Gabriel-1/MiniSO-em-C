#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <windows.h>
#include <stdlib.h>
#include <conio.h>  // Para kbhit() e getch()
#include <limits.h>
//#include "include/verificainstall.h"
#define RAM_TOTAL 1024 * 1024  // 1MB


///==========================
///Area de include
#include "../include/verificainstall.h"
#include "../include/geren_mem.h"
#include "../include/funcgraficas.h"
#include "../include/jogos.h"
#include "../include/programas.h"
#include "../include/system.h"
#include "../include/indice_arquivos.h"

extern int calcasm_asm(int operando1, int operando2, char operador);
///==========================

/*Area de memoria do programma
*/
#define INICIO_CONV   0x00000
#define FIM_CONV      0x9FFFF

#define INICIO_UPPER  0xA0000
#define FIM_UPPER     0xBFFFF

#define INICIO_ROM    0xC0000 //Desatinada a memoria cache
#define FIM_ROM       0xFFFFF

//Fim da area de mem
#define HASH_TAMANHO 128

//Abrir arquivo usando o buffer
void xopen(const char *filename)
{
    FILE *file;
    long tamanho;
    char *buffer;
    int existe;

    if (filename == NULL || *filename == '\0') {
        fprintf(stderr, "Informe o nome do arquivo.\n");
        return;
    }

    existe = indice_arquivo_existe(filename);
    if (existe == 0) {
        fprintf(stderr, "Arquivo nao encontrado na pasta atual: %s\n", filename);
        return;
    }
    if (existe < 0) {
        return;
    }

    file = fopen(filename, "rb");
    if (!file)
    {
        printf("Erro ao abrir arquivo: %s\n", filename);
        return;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        perror("Erro ao medir arquivo");
        fclose(file);
        return;
    }
    tamanho = ftell(file);
    if (tamanho < 0 || fseek(file, 0, SEEK_SET) != 0) {
        perror("Erro ao ler arquivo");
        fclose(file);
        return;
    }

    if ((unsigned long long)tamanho >= (unsigned long long)(0x9FFFF - 0x05000 + 1)) {
        fprintf(stderr, "Arquivo excede o limite da memoria simulada.\n");
        fclose(file);
        return;
    }
    buffer = (char *)alocar_memoria(0x05000, 0x9FFFF, (size_t)tamanho + 1);
    if (!buffer)
    {
        printf("Erro: Mem�ria insuficiente para carregar o arquivo\n");
        fclose(file);
        return;
    }

    if (fread(buffer, 1, (size_t)tamanho, file) != (size_t)tamanho) {
        perror("Erro ao ler arquivo");
        fclose(file);
        liberar_memoria(buffer);
        return;
    }
    buffer[tamanho] = '\0';
    printf("Conteudo de %s:\n", filename);
    if (fwrite(buffer, 1, (size_t)tamanho, stdout) != (size_t)tamanho) {
        perror("Erro ao exibir arquivo");
    } else {
        putchar('\n');
    }

    fclose(file);
    liberar_memoria(buffer);
}

void calculadora()
{
    int *n1 = (int *) alocar_memoria(0x00000, 0x9FFFF,sizeof(int));
    int *n2 = (int *) alocar_memoria(0x00000, 0x9FFFF,sizeof(int));
    int *res = (int *) alocar_memoria(0x00000, 0x9FFFF,sizeof(int));

    if (!n1 || !n2 || !res)
    {
        printf("Erro: Mem�ria insuficiente na RAM simulada.\n");
        return;
    }

    printf("Escolha um valor: ");
    scanf("%d", n1);
    printf("Escolha outro valor: ");
    scanf("%d", n2);

    *res = *n1 + *n2;

    printf("%d + %d = %d\n", *n1, *n2, *res);

    liberar_memoria(n1);
    liberar_memoria(n2);
    liberar_memoria(res);
}
int calcasm(int a, int b, char op, int *resultado)
{
#if !defined(__x86_64__) || !defined(_WIN64)
#error The Assembly calculator requires the Windows x64 ABI.
#endif
    if (resultado == NULL) {
        return 0;
    }
    if (op != '+' && op != '-' && op != '*' && op != '/') {
        return 0;
    }
    if (op == '/' && (b == 0 || (a == INT_MIN && b == -1))) {
        return 0;
    }
    *resultado = calcasm_asm(a, b, op);
    return 1;
}
void ajuda()
{
    printf("--------------------------------------------------------------------\n");
    printf("Sair        | Encerra o programa\n");
    printf("--------------------------------------------------------------------\n");
    printf("Calc        | Abre a calculadora\n");
    printf("--------------------------------------------------------------------\n");
    printf("Calcasm     | Abre a calculadora (multiplicando em modo ASSEMBLY)\n");
    printf("--------------------------------------------------------------------\n");
    printf("Diretorio   | Mostra o diretorio atual\n");
    printf("--------------------------------------------------------------------\n");
    printf("xopen       | Abre algum arquivo\n");
    printf("--------------------------------------------------------------------\n");
    printf("xgfx        | Muda o visual (SO FUNCIONA EM MS-DOS EM MODO 16BITS\n");
    printf("--------------------------------------------------------------------\n");
    printf("md          | (entra nodiretorio desejado)\n");
    printf("--------------------------------------------------------------------\n");
    printf("ed          | (exibe os diretorios)\n");
    printf("--------------------------------------------------------------------\n");
    printf("md..        | (voltar no diretorio)\n");
    printf("--------------------------------------------------------------------\n");
    printf("versao      |(exibe a versao atual do sistema)\n");
    printf("--------------------------------------------------------------------\n");
    printf("mem.exe     |(Visualizador de memoria ram)\n");
    printf("--------------------------------------------------------------------\n");
    printf("free.exe    |(Limpa a memoria ram)\n");
    printf("--------------------------------------------------------------------\n");
    printf("dump.mem    |(Salva o estado atual da memoria ram)\n");
    printf("--------------------------------------------------------------------\n");
    system("pause");
    printf("--------------------------------------------------------------------\n");
    printf("adivinha.exe|(jogo de adivinhar o numero)\n");
    printf("--------------------------------------------------------------------\n");
    printf("editor      |(Abre o notpad do windows)\n");
    printf("--------------------------------------------------------------------\n");
    printf("memmaker/otimizarmem  |(Otimiza a memoria ram jogando para upper)\n");
    printf("--------------------------------------------------------------------\n");
    printf("memex       |(visualizador da memoria comum e upper)\n");
    printf("--------------------------------------------------------------------\n");
    printf("jogocobra.exe/cobra.exe|(visualizador da memoria comum e upper)\n");
    printf("--------------------------------------------------------------------\n");
    printf("cache.exe/memcache.exe |(utiliza a memoria cache)\n");
    printf("--------------------------------------------------------------------\n");
    printf("listacache.exe/cachelista.exe |(lista a memoria cache)\n");
    printf("--------------------------------------------------------------------\n");




}

void limpa_tela()
{
    system("cls");
}
int identificar_comando(const char* comando)
{
    if (strcmp(comando, "xopen") == 0) return 1;
    if (strcmp(comando, "xgfx") == 0) return 2;
    if (strcmp(comando, "diretorio") == 0 || strcmp(comando,"dir") == 0) return 3;
    if (strcmp(comando, "sair") == 0 ) return 4;
    if (strcmp(comando, "md..") == 0) return 5;
    if (strcmp(comando, "calc") == 0 || strcmp(comando,"calculadora") == 0) return 6;
    if (strcmp(comando, "ajuda") == 0) return 7;
    if (strcmp(comando, "calcasm") == 0 || strcmp(comando,"calculadora_assembly") == 0) return 8;
    if (strcmp(comando, "limpar") == 0) return 9;
    if (strcmp(comando, "versao") == 0) return 10;
    if (strcmp(comando, "md") == 0) return 11;
    if (strcmp(comando, "ed") == 0) return 12;
    if (strcmp(comando, "hora") == 0) return 13;
    if (strcmp(comando, "mem.exe") == 0) return 14;
    if (strcmp(comando, "free.exe") == 0) return 15;
    if (strcmp(comando, "alloc.exe") == 0) return 16;
    if (strcmp(comando, "dump.mem") == 0) return 17;
    if (strcmp(comando, "adivinha.exe") == 0) return 18;
    if (strcmp(comando, "editor") == 0) return 19;
    if (strcmp(comando, "memmaker") == 0 || strcmp(comando,"otimizarmem") == 0) return 20;
    if (strcmp(comando, "memex") == 0 || strcmp(comando,"exibirmem") == 0) return 21;
    if (strcmp(comando, "cobra.exe") == 0 || strcmp(comando,"jogocobra.exe") == 0) return 22;
    if (strcmp(comando, "memcache.exe") == 0 || strcmp(comando,"cache.exe") == 0) return 23;
    if (strcmp(comando, "listacache.exe") == 0 || strcmp(comando,"cachelista.exe") == 0) return 24;
    //if (strcmp(comando, "hash") == 0) return 13;
    return 0; // Comando desconhecido
}
