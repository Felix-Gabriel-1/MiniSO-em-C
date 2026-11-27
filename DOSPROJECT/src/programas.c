#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <windows.h>
#include <stdlib.h>
#include <conio.h>  // Para kbhit() e getch()
#include <limits.h>
#include <errno.h>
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
    void *app;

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

    app = carregar_aplicativo("xopen", 8 * 1024);
    if (app == NULL) {
        return;
    }
    file = fopen(filename, "rb");
    if (!file)
    {
        printf("Erro ao abrir arquivo: %s\n", filename);
        descarregar_aplicativo(app);
        return;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        perror("Erro ao medir arquivo");
        fclose(file);
        descarregar_aplicativo(app);
        return;
    }
    tamanho = ftell(file);
    if (tamanho < 0 || fseek(file, 0, SEEK_SET) != 0) {
        perror("Erro ao ler arquivo");
        fclose(file);
        descarregar_aplicativo(app);
        return;
    }

    if ((unsigned long long)tamanho >= (unsigned long long)(0x9FFFF - 0x05000 + 1)) {
        fprintf(stderr, "Arquivo excede o limite da memoria simulada.\n");
        fclose(file);
        descarregar_aplicativo(app);
        return;
    }
    buffer = (char *)alocar_memoria(0x05000, 0x9FFFF, (size_t)tamanho + 1);
    if (!buffer)
    {
        printf("Erro: Mem�ria insuficiente para carregar o arquivo\n");
        fclose(file);
        descarregar_aplicativo(app);
        return;
    }

    if (fread(buffer, 1, (size_t)tamanho, file) != (size_t)tamanho) {
        perror("Erro ao ler arquivo");
        fclose(file);
        liberar_bloco(buffer);
        descarregar_aplicativo(app);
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
    liberar_bloco(buffer);
    descarregar_aplicativo(app);
}

void calculadora()
{
    int *n1 = (int *) alocar_memoria(0x00000, 0x9FFFF,sizeof(int));
    int *n2 = (int *) alocar_memoria(0x00000, 0x9FFFF,sizeof(int));
    int *res = (int *) alocar_memoria(0x00000, 0x9FFFF,sizeof(int));

    if (!n1 || !n2 || !res)
    {
        printf("Erro: Mem�ria insuficiente na RAM simulada.\n");
        liberar_bloco(n1);
        liberar_bloco(n2);
        liberar_bloco(res);
        return;
    }

    printf("Escolha um valor: ");
    if (scanf("%d", n1) != 1) {
        printf("Valor invalido.\n");
        limpar_buffer();
        liberar_bloco(n1);
        liberar_bloco(n2);
        liberar_bloco(res);
        return;
    }
    printf("Escolha outro valor: ");
    if (scanf("%d", n2) != 1) {
        printf("Valor invalido.\n");
        limpar_buffer();
        liberar_bloco(n1);
        liberar_bloco(n2);
        liberar_bloco(res);
        return;
    }

    *res = *n1 + *n2;

    printf("%d + %d = %d\n", *n1, *n2, *res);

    liberar_bloco(n1);
    liberar_bloco(n2);
    liberar_bloco(res);
}

void executar_calculadora_asm(void)
{
    int a = 0, b = 0, resultado = 0;
    char operador;

    printf("numero1: ");
    if (scanf("%d", &a) != 1) {
        printf("Numero invalido.\n");
        limpar_buffer();
        return;
    }
    printf("numero2: ");
    if (scanf("%d", &b) != 1) {
        printf("Numero invalido.\n");
        limpar_buffer();
        return;
    }
    printf("operacao (+ - * /): ");
    if (scanf(" %c", &operador) != 1) {
        printf("Operacao invalida.\n");
        limpar_buffer();
        return;
    }
    if (!calcasm(a, b, operador, &resultado)) {
        printf("Operacao invalida ou divisao por zero/overflow.\n");
        return;
    }
    printf("Resultado: %d\n", resultado);
}

void editor_texto(void)
{
    enum { EDITOR_CAPACIDADE = 48 * 1024 };
    char *buffer = (char*)alocar_memoria(0x05000, 0x9FFFF, EDITOR_CAPACIDADE);
    char nome_arquivo[MAX_PATH];
    char linha[512];
    size_t tamanho = 0;
    FILE *arquivo;

    if (buffer == NULL) {
        fprintf(stderr, "Editor: nao ha RAM simulada suficiente para o buffer.\n");
        return;
    }
    printf("Buffer de trabalho: 48 KB na RAM simulada.\n");

    limpar_buffer();
    printf("Arquivo para abrir/editar (Enter cria um novo): ");
    if (fgets(nome_arquivo, sizeof(nome_arquivo), stdin) == NULL) {
        liberar_bloco(buffer);
        return;
    }
    nome_arquivo[strcspn(nome_arquivo, "\r\n")] = '\0';

    if (nome_arquivo[0] != '\0') {
        arquivo = fopen(nome_arquivo, "rb");
        if (arquivo != NULL) {
            tamanho = fread(buffer, 1, EDITOR_CAPACIDADE - 1, arquivo);
            if (ferror(arquivo)) {
                perror("Erro ao ler arquivo");
                fclose(arquivo);
                liberar_bloco(buffer);
                return;
            }
            if (tamanho == EDITOR_CAPACIDADE - 1 && !feof(arquivo)) {
                fprintf(stderr, "Arquivo maior que o buffer de 48 KB do editor.\n");
                fclose(arquivo);
                liberar_bloco(buffer);
                return;
            }
            fclose(arquivo);
            printf("Arquivo carregado: %zu bytes.\n", tamanho);
        } else if (errno == ENOENT) {
            printf("Arquivo novo: %s\n", nome_arquivo);
        } else {
            perror("Erro ao abrir arquivo");
            liberar_bloco(buffer);
            return;
        }
    }

    printf("Digite linhas de texto. Comandos: :salvar [arquivo], :limpar, :sair\n");
    for (;;) {
        size_t comprimento;
        printf("editor> ");
        if (fgets(linha, sizeof(linha), stdin) == NULL) {
            break;
        }
        comprimento = strlen(linha);
        while (comprimento > 0 &&
               (linha[comprimento - 1] == '\n' || linha[comprimento - 1] == '\r')) {
            linha[--comprimento] = '\0';
        }

        if (strcmp(linha, ":sair") == 0) {
            break;
        }
        if (strcmp(linha, ":limpar") == 0) {
            memset(buffer, 0, EDITOR_CAPACIDADE);
            tamanho = 0;
            printf("Buffer limpo.\n");
            continue;
        }
        if (strncmp(linha, ":salvar", 7) == 0) {
            const char *destino = linha + 7;
            while (*destino == ' ') ++destino;
            if (*destino != '\0') {
                if (strlen(destino) >= sizeof(nome_arquivo)) {
                    fprintf(stderr, "Nome de arquivo muito longo.\n");
                    continue;
                }
                strcpy(nome_arquivo, destino);
            }
            if (nome_arquivo[0] == '\0') {
                fprintf(stderr, "Informe o nome: :salvar arquivo.txt\n");
                continue;
            }
            arquivo = fopen(nome_arquivo, "wb");
            if (arquivo == NULL) {
                perror("Erro ao salvar arquivo");
                continue;
            }
            if (fwrite(buffer, 1, tamanho, arquivo) != tamanho) {
                perror("Erro ao gravar arquivo");
                fclose(arquivo);
                continue;
            }
            if (fclose(arquivo) != 0) {
                perror("Erro ao fechar arquivo salvo");
                continue;
            }
            printf("Salvo: %s (%zu bytes).\n", nome_arquivo, tamanho);
            continue;
        }
        if (tamanho + comprimento + 1 > EDITOR_CAPACIDADE) {
            fprintf(stderr, "Buffer cheio (48 KB); salve ou limpe antes de continuar.\n");
            continue;
        }
        memcpy(buffer + tamanho, linha, comprimento);
        tamanho += comprimento;
        buffer[tamanho++] = '\n';
    }
    liberar_bloco(buffer);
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
    printf("gui/so      | Abre a interface grafica MiniSO\n");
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
    printf("free.exe    |(Libera toda a memoria simulada)\n");
    printf("--------------------------------------------------------------------\n");
    printf("dump.mem    |(Salva o estado atual da memoria ram)\n");
    printf("--------------------------------------------------------------------\n");
    system("pause");
    printf("--------------------------------------------------------------------\n");
    printf("adivinha.exe|(jogo de adivinhar o numero)\n");
    printf("--------------------------------------------------------------------\n");
    printf("editor      |(Editor interno com buffer na RAM simulada)\n");
    printf("--------------------------------------------------------------------\n");
    printf("memmaker/otimizarmem  |(Move blocos para Upper e compacta a convencional)\n");
    printf("--------------------------------------------------------------------\n");
    printf("memex       |(visualizador da memoria comum e upper)\n");
    printf("--------------------------------------------------------------------\n");
    printf("jogocobra.exe/cobra.exe|(visualizador da memoria comum e upper)\n");
    printf("--------------------------------------------------------------------\n");
    printf("cache.exe/memcache.exe |(utiliza a memoria cache)\n");
    printf("--------------------------------------------------------------------\n");
    printf("listacache.exe/cachelista.exe |(lista a memoria cache)\n");
    printf("--------------------------------------------------------------------\n");
    printf("apps        |Lista aplicativos que carregam na RAM simulada\n");
    printf("--------------------------------------------------------------------\n");
    printf("vfs         |Mostra a unidade virtual persistente MiniSO (V:)\n");
    printf("vdir        |Lista arquivos e pastas do disco virtual\n");
    printf("vcd         |Muda de pasta dentro do disco virtual\n");
    printf("vmd / vnew  |Cria pasta / arquivo vazio no disco virtual\n");
    printf("vtype       |Exibe um arquivo de texto do disco virtual\n");
    printf("vren / vdel |Renomeia / exclui itens do disco virtual\n");
    printf("vcopy/vmove |Copia / move arquivos no disco virtual\n");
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
    if (strcmp(comando, "apps") == 0) return 25;
    if (strcmp(comando, "vfs") == 0 || strcmp(comando, "vinfo") == 0) return 26;
    if (strcmp(comando, "vdir") == 0 || strcmp(comando, "vls") == 0) return 27;
    if (strcmp(comando, "vcd") == 0) return 28;
    if (strcmp(comando, "vmd") == 0) return 29;
    if (strcmp(comando, "vnew") == 0) return 30;
    if (strcmp(comando, "vtype") == 0) return 31;
    if (strcmp(comando, "vren") == 0) return 32;
    if (strcmp(comando, "vdel") == 0) return 33;
    if (strcmp(comando, "vcopy") == 0) return 34;
    if (strcmp(comando, "vmove") == 0) return 35;
    //if (strcmp(comando, "hash") == 0) return 13;
    return 0; // Comando desconhecido
}
