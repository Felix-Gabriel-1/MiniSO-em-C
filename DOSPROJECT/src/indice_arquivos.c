#include "../include/indice_arquivos.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <windows.h>

#define BTREE_GRAU_MINIMO 3
#define BTREE_MAX_CHAVES (2 * BTREE_GRAU_MINIMO - 1)

// Arvore B-Tree para armazenar entradas de arquivos
typedef struct {
    char nome[MAX_PATH];
    DWORD atributos;
    unsigned long long tamanho;
} EntradaArquivo;

typedef struct NoBTree {
    int quantidade;
    int folha;
    EntradaArquivo entradas[BTREE_MAX_CHAVES];
    struct NoBTree *filhos[BTREE_MAX_CHAVES + 1];
} NoBTree;

static NoBTree *raiz;
static char pasta_indexada[MAX_PATH];
static int indice_valido;

static NoBTree *criar_no(int folha)
{
    NoBTree *no = (NoBTree *)calloc(1, sizeof(*no));
    if (no != NULL) {
        no->folha = folha;
    }
    return no;
}

static void liberar_no(NoBTree *no)
{
    int i;

    if (no == NULL) {
        return;
    }
    for (i = 0; i <= no->quantidade; ++i) {
        liberar_no(no->filhos[i]);
    }
    free(no);
}

static void limpar_indice(void)
{
    liberar_no(raiz);
    raiz = NULL;
}

static int inserir_nao_cheio(NoBTree *no, const EntradaArquivo *entrada);

static int dividir_filho(NoBTree *pai, int indice)
{
    NoBTree *filho = pai->filhos[indice];
    NoBTree *novo = criar_no(filho->folha);
    int i;

    if (novo == NULL) {
        return 0;
    }

    novo->quantidade = BTREE_GRAU_MINIMO - 1;
    for (i = 0; i < BTREE_GRAU_MINIMO - 1; ++i) {
        novo->entradas[i] = filho->entradas[i + BTREE_GRAU_MINIMO];
    }
    if (!filho->folha) {
        for (i = 0; i < BTREE_GRAU_MINIMO; ++i) {
            novo->filhos[i] = filho->filhos[i + BTREE_GRAU_MINIMO];
            filho->filhos[i + BTREE_GRAU_MINIMO] = NULL;
        }
    }
    filho->quantidade = BTREE_GRAU_MINIMO - 1;

    for (i = pai->quantidade; i >= indice + 1; --i) {
        pai->filhos[i + 1] = pai->filhos[i];
    }
    pai->filhos[indice + 1] = novo;
    for (i = pai->quantidade - 1; i >= indice; --i) {
        pai->entradas[i + 1] = pai->entradas[i];
    }
    pai->entradas[indice] = filho->entradas[BTREE_GRAU_MINIMO - 1];
    ++pai->quantidade;
    return 1;
}

static int inserir_nao_cheio(NoBTree *no, const EntradaArquivo *entrada)
{
    int indice = no->quantidade - 1;
    int comparacao;

    while (indice >= 0 &&
           (comparacao = _stricmp(entrada->nome, no->entradas[indice].nome)) < 0) {
        if (no->folha) {
            no->entradas[indice + 1] = no->entradas[indice];
        }
        --indice;
    }

    if (indice >= 0 &&
        _stricmp(entrada->nome, no->entradas[indice].nome) == 0) {
        no->entradas[indice] = *entrada;
        return 1;
    }

    if (no->folha) {
        no->entradas[indice + 1] = *entrada;
        ++no->quantidade;
        return 1;
    }

    ++indice;
    if (no->filhos[indice]->quantidade == BTREE_MAX_CHAVES) {
        if (!dividir_filho(no, indice)) {
            return 0;
        }
        comparacao = _stricmp(entrada->nome, no->entradas[indice].nome);
        if (comparacao == 0) {
            no->entradas[indice] = *entrada;
            return 1;
        }
        if (comparacao > 0) {
            ++indice;
        }
    }
    return inserir_nao_cheio(no->filhos[indice], entrada);
}

static int inserir(const EntradaArquivo *entrada)
{
    NoBTree *nova_raiz;

    if (raiz == NULL) {
        raiz = criar_no(1);
        if (raiz == NULL) {
            return 0;
        }
    }

    if (raiz->quantidade < BTREE_MAX_CHAVES) {
        return inserir_nao_cheio(raiz, entrada);
    }

    nova_raiz = criar_no(0);
    if (nova_raiz == NULL) {
        return 0;
    }
    nova_raiz->filhos[0] = raiz;
    if (!dividir_filho(nova_raiz, 0)) {
        free(nova_raiz);
        return 0;
    }
    raiz = nova_raiz;
    return inserir_nao_cheio(raiz, entrada);
}

static const EntradaArquivo *buscar(const NoBTree *no, const char *nome)
{
    int indice = 0;

    if (no == NULL) {
        return NULL;
    }
    while (indice < no->quantidade &&
           _stricmp(nome, no->entradas[indice].nome) > 0) {
        ++indice;
    }
    if (indice < no->quantidade &&
        _stricmp(nome, no->entradas[indice].nome) == 0) {
        return &no->entradas[indice];
    }
    if (no->folha) {
        return NULL;
    }
    return buscar(no->filhos[indice], nome);
}

static void listar_em_ordem(const NoBTree *no)
{
    int i;

    if (no == NULL) {
        return;
    }
    for (i = 0; i < no->quantidade; ++i) {
        const char *tipo =
            (no->entradas[i].atributos & FILE_ATTRIBUTE_DIRECTORY) ? "<DIR>" : "     ";
        listar_em_ordem(no->filhos[i]);
        printf("%-30s %s %10llu bytes\n",
               no->entradas[i].nome, tipo, no->entradas[i].tamanho);
    }
    listar_em_ordem(no->filhos[no->quantidade]);
}

int indice_arquivos_atualizar(void)
{
    WIN32_FIND_DATAA dados;
    HANDLE busca;
    DWORD erro;
    char pasta_atual[MAX_PATH];

    limpar_indice();
    indice_valido = 0;
    if (getcwd(pasta_atual, sizeof(pasta_atual)) == NULL) {
        perror("Erro ao obter a pasta para indexacao");
        return 0;
    }
    busca = FindFirstFileA("*", &dados);
    if (busca == INVALID_HANDLE_VALUE) {
        erro = GetLastError();
        if (erro == ERROR_FILE_NOT_FOUND) {
            strcpy(pasta_indexada, pasta_atual);
            indice_valido = 1;
            return 1;
        }
        fprintf(stderr, "Erro ao indexar a pasta atual (codigo %lu).\n",
                (unsigned long)erro);
        return 0;
    }

    do {
        EntradaArquivo entrada;
        if (strcmp(dados.cFileName, ".") == 0 ||
            strcmp(dados.cFileName, "..") == 0) {
            continue;
        }
        if (strlen(dados.cFileName) >= sizeof(entrada.nome)) {
            FindClose(busca);
            limpar_indice();
            fprintf(stderr, "Nome de arquivo excede o limite suportado.\n");
            return 0;
        }

        strcpy(entrada.nome, dados.cFileName);
        entrada.atributos = dados.dwFileAttributes;
        entrada.tamanho = ((unsigned long long)dados.nFileSizeHigh << 32) |
                          dados.nFileSizeLow;
        if (!inserir(&entrada)) {
            FindClose(busca);
            limpar_indice();
            fprintf(stderr, "Memoria insuficiente ao montar o indice de arquivos.\n");
            return 0;
        }
    } while (FindNextFileA(busca, &dados));

    erro = GetLastError();
    FindClose(busca);
    if (erro != ERROR_NO_MORE_FILES) {
        limpar_indice();
        fprintf(stderr, "Erro ao concluir a leitura da pasta (codigo %lu).\n",
                (unsigned long)erro);
        return 0;
    }
    strcpy(pasta_indexada, pasta_atual);
    indice_valido = 1;
    return 1;
}

int indice_arquivo_existe(const char *nome)
{
    char pasta_atual[MAX_PATH];
    const EntradaArquivo *entrada;

    if (nome == NULL || *nome == '\0') {
        return 0;
    }
    if (strchr(nome, '\\') != NULL || strchr(nome, '/') != NULL) {
        return 2;
    }
    if (getcwd(pasta_atual, sizeof(pasta_atual)) == NULL) {
        perror("Erro ao obter a pasta atual");
        return -1;
    }
    if (!indice_valido || strcmp(pasta_atual, pasta_indexada) != 0) {
        if (!indice_arquivos_atualizar()) {
            return -1;
        }
    }
    entrada = buscar(raiz, nome);
    if (entrada == NULL) {
        if (!indice_arquivos_atualizar()) {
            return -1;
        }
        entrada = buscar(raiz, nome);
    }
    return entrada != NULL;
}

void indice_arquivos_listar(void)
{
    if (!indice_arquivos_atualizar()) {
        return;
    }
    printf("\nNome                          Tipo       Tamanho\n");
    printf("---------------------------------------------------------------\n");
    listar_em_ordem(raiz);
}
