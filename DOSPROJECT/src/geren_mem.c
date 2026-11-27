#include <stdio.h>
#include <stdlib.h>
#include <string.h>  // Inclui o cabeçalho com os protótipos
#include <windows.h>
#define MAX_BLOCOS 100
#define RAM_TOTAL (1024 * 1024) // 1 MB de memória simulada
#include <time.h>
#include <math.h>
#define HASH_TAMANHO 128


///==========================
///Area de include
#include "../include/verificainstall.h"
#include "../include/geren_mem.h"
#include "../include/funcgraficas.h"
#include "../include/jogos.h"
#include "../include/programas.h"
#include "../include/system.h"
///==========================

/*Area de memoria do programma
*/
#define INICIO_CONV   0x00000
#define FIM_CONV      0x9FFFF

#define INICIO_UPPER  0xA0000
#define FIM_UPPER     0xBFFFF

#define INICIO_ROM    0xC0000
#define FIM_ROM       0xFFFFF
#define INICIO_CONV_USAVEL 0x05000

typedef enum
{
    AREA_CONVENCIONAL,
    AREA_UPPER,
    AREA_ROM
} AreaMemoria;

static void* alocar_na_area(unsigned int inicio, unsigned int fim, size_t tamanho,
                            AreaMemoria area, unsigned int* endereco,
                            const char* proprietario);
extern int total_blocos;

void bsod(const char* mensagem);

void limpar_buffer(void)
{
    int caractere;
    while ((caractere = getchar()) != '\n' && caractere != EOF) {
    }
}

void* carregar_aplicativo(const char* nome, size_t tamanho)
{
    char rotulo[32];
    unsigned int endereco;
    void* imagem;

    if (nome == NULL || *nome == '\0' || tamanho == 0) {
        fprintf(stderr, "Nome ou tamanho de aplicativo invalido.\n");
        return NULL;
    }
    snprintf(rotulo, sizeof(rotulo), "APP:%s", nome);
    imagem = alocar_na_area(INICIO_CONV_USAVEL, FIM_CONV, tamanho,
                            AREA_CONVENCIONAL, &endereco, rotulo);
    if (imagem == NULL) {
        fprintf(stderr, "Nao ha RAM convencional suficiente para carregar '%s' "
                        "(%zu bytes).\n", nome, tamanho);
        if (total_blocos < MAX_BLOCOS)
        {
            bsod("MEMORIA INSUFICIENTE PARA CARREGAR O APLICATIVO");
        }
        return NULL;
    }
    snprintf((char*)imagem, tamanho < 32 ? tamanho : 32, "MINISO-APP:%s", nome);
    printf("Aplicativo %-12s carregado na RAM em 0x%05X (%zu bytes).\n",
           nome, endereco, tamanho);
    return imagem;
}

void descarregar_aplicativo(void* imagem)
{
    if (imagem != NULL && liberar_bloco(imagem)) {
        printf("Aplicativo descarregado da RAM.\n");
    }
}

void listar_aplicativos(void)
{
    printf("\nAplicativos instalados (carregados sob demanda na RAM):\n");
    printf("  calc          Calculadora              8 KB\n");
    printf("  calcasm       Calculadora Assembly     8 KB\n");
    printf("  adivinha.exe  Jogo de adivinhacao     16 KB\n");
    printf("  cobra.exe     Jogo da cobra            48 KB\n");
    printf("  editor        Editor de texto          64 KB\n");
    printf("  mem.exe       Gerenciador de memoria    4 KB\n");
    printf("  memex         Mapa das areas             4 KB\n");
}

void som_acerto() {
    Beep(1000, 100);
    Beep(1500, 100);
}
void som_erro() {
    Beep(600, 200);
    Beep(400,- 200);
}
void som_suspense() {
    for (int i = 800; i <= 1200; i += 100) {
        Beep(i, 100);
        Sleep(50); // pequena pausa entre os tons
    }
}

void jogo_adivinha()
{
    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    int *estado = (int*)alocar_memoria(INICIO_CONV_USAVEL, FIM_CONV, 3 * sizeof(int));
    if (estado == NULL) {
        fprintf(stderr, "Adivinha: sem RAM simulada para os dados do jogo.\n");
        return;
    }
    SetConsoleTextAttribute(hConsole, BACKGROUND_BLUE | FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);

    srand(time(NULL));
    estado[0] = rand() % 100 + 1;
    estado[1] = 0;

    printf("===========================================================================\n");
    printf("                    Bem-vindo ao jogo da Adivinha!    \n");
    printf("                    Tente adivinhar o numero (1-100)  \n");
    printf("                           ver 0.12\n");
    printf("===========================================================================\n");

    while (1)
    {
        printf("Seu palpite: ");
        if (scanf("%d", &estado[2]) != 1) {
            printf("Entrada invalida; encerrando o jogo.\n");
            limpar_buffer();
            break;
        }
        ++estado[1];

        if (estado[2] < estado[0])
        {
            som_erro();
            printf("Muito baixo! Tente novamente.\n");
        }
        else if (estado[2] > estado[0])
        {
            som_acerto();
            printf("Muito alto! Tente novamente.\n");
        }
        else
        {
            som_suspense();
            printf("Parabens! Voce acertou em %d tentativas!\n", estado[1]);
            break;
        }
    }
    liberar_bloco(estado);
}

typedef struct
{
    void* endereco;
    size_t tamanho;
    int usado;
    unsigned int endereco_simulado;
    AreaMemoria area;
    char proprietario[32];
} BlocoMemoria;

BlocoMemoria memoria[MAX_BLOCOS];
int total_blocos = 0;
static unsigned char ram_simulada[RAM_TOTAL];

int comparar_blocos(const void* a, const void* b)
{
    const BlocoMemoria* blocoA = (const BlocoMemoria*)a;
    const BlocoMemoria* blocoB = (const BlocoMemoria*)b;

    if (blocoA->endereco_simulado < blocoB->endereco_simulado) return -1;
    if (blocoA->endereco_simulado > blocoB->endereco_simulado) return 1;
    return 0;
}

static int encontrar_endereco_livre(unsigned int inicio, unsigned int fim,
                                    size_t tamanho, unsigned int* endereco)
{
    unsigned long long candidato = inicio;
    unsigned long long limite = (unsigned long long)fim + 1;

    if (tamanho == 0 || candidato >= limite || tamanho > limite - candidato)
    {
        return 0;
    }

    while (candidato + tamanho <= limite)
    {
        unsigned long long proximo_livre = candidato;
        int encontrou_colisao = 0;

        for (int i = 0; i < MAX_BLOCOS; ++i)
        {
            unsigned long long bloco_inicio;
            unsigned long long bloco_fim;

            if (!memoria[i].usado)
            {
                continue;
            }
            bloco_inicio = memoria[i].endereco_simulado;
            bloco_fim = bloco_inicio + memoria[i].tamanho;
            if (candidato < bloco_fim && candidato + tamanho > bloco_inicio)
            {
                if (bloco_fim > proximo_livre)
                {
                    proximo_livre = bloco_fim;
                }
                encontrou_colisao = 1;
            }
        }

        if (!encontrou_colisao)
        {
            *endereco = (unsigned int)candidato;
            return 1;
        }
        candidato = proximo_livre;
    }

    return 0;
}

static void* alocar_na_area(unsigned int inicio, unsigned int fim, size_t tamanho,
                            AreaMemoria area, unsigned int* endereco,
                            const char* proprietario)
{
    int indice_livre = -1;
    void* bloco;

    if (tamanho == 0 || total_blocos >= MAX_BLOCOS ||
        !encontrar_endereco_livre(inicio, fim, tamanho, endereco))
    {
        return NULL;
    }

    for (int i = 0; i < MAX_BLOCOS; ++i)
    {
        if (!memoria[i].usado)
        {
            indice_livre = i;
            break;
        }
    }
    if (indice_livre < 0)
    {
        return NULL;
    }

    bloco = &ram_simulada[*endereco];
    memset(bloco, 0, tamanho);

    memoria[indice_livre].endereco = bloco;
    memoria[indice_livre].tamanho = tamanho;
    memoria[indice_livre].usado = 1;
    memoria[indice_livre].endereco_simulado = *endereco;
    memoria[indice_livre].area = area;
    snprintf(memoria[indice_livre].proprietario,
             sizeof(memoria[indice_livre].proprietario), "%s",
             proprietario != NULL ? proprietario : "Sistema");
    ++total_blocos;
    qsort(memoria, MAX_BLOCOS, sizeof(memoria[0]), comparar_blocos);
    return bloco;
}

void* alocar_memoria(unsigned int inicio, unsigned int fim, size_t tamanho)
{
    static const struct
    {
        unsigned int inicio;
        unsigned int fim;
        AreaMemoria area;
    } areas[] = {
        {INICIO_CONV_USAVEL, FIM_CONV, AREA_CONVENCIONAL},
        {INICIO_UPPER, FIM_UPPER, AREA_UPPER},
        {INICIO_ROM, FIM_ROM, AREA_ROM}
    };
    unsigned int endereco;
    void* bloco;

    if (tamanho == 0 || inicio > fim)
    {
        fprintf(stderr, "Tamanho ou faixa de memoria invalida.\n");
        return NULL;
    }
    if (total_blocos >= MAX_BLOCOS)
    {
        fprintf(stderr, "Limite de %d blocos de memoria atingido.\n", MAX_BLOCOS);
        return NULL;
    }
    for (size_t i = 0; i < sizeof(areas) / sizeof(areas[0]); ++i)
    {
        unsigned int faixa_inicio = inicio > areas[i].inicio ? inicio : areas[i].inicio;
        unsigned int faixa_fim = fim < areas[i].fim ? fim : areas[i].fim;

        if (faixa_inicio <= faixa_fim)
        {
            bloco = alocar_na_area(faixa_inicio, faixa_fim, tamanho,
                                   areas[i].area, &endereco, "Sistema");
            if (bloco != NULL)
            {
                return bloco;
            }
        }
    }
    fprintf(stderr, "Memoria insuficiente: nao ha bloco livre de %zu bytes entre "
                    "0x%05X e 0x%05X.\n", tamanho, inicio, fim);
    bsod("MEMORIA SIMULADA INSUFICIENTE PARA A ALOCACAO SOLICITADA");
    return NULL;
}

static const char* nome_area(AreaMemoria area)
{
    switch (area)
    {
    case AREA_CONVENCIONAL: return "Convencional";
    case AREA_UPPER: return "Upper";
    case AREA_ROM: return "ROM/Cache";
    default: return "Desconhecida";
    }
}

static size_t bytes_usados_area(AreaMemoria area)
{
    size_t usados = 0;
    for (int i = 0; i < MAX_BLOCOS; ++i)
    {
        if (memoria[i].usado && memoria[i].area == area)
        {
            usados += memoria[i].tamanho;
        }
    }
    return usados;
}

static size_t tamanho_area(AreaMemoria area)
{
    switch (area)
    {
    case AREA_CONVENCIONAL: return (size_t)(FIM_CONV - INICIO_CONV_USAVEL + 1);
    case AREA_UPPER: return (size_t)(FIM_UPPER - INICIO_UPPER + 1);
    case AREA_ROM: return (size_t)(FIM_ROM - INICIO_ROM + 1);
    default: return 0;
    }
}

void memmaker()
{
    size_t bytes_movidos = 0;
    size_t bytes_compactados = 0;
    int blocos_movidos = 0;
    unsigned int proximo_endereco = INICIO_CONV_USAVEL;

    printf("\nMEMMAKER - reorganizando memoria simulada...\n");
    printf("Movendo blocos da memoria convencional para a area upper quando houver espaco.\n\n");

    for (int i = 0; i < MAX_BLOCOS; ++i)
    {
        unsigned int endereco_upper;
        if (!memoria[i].usado || memoria[i].area != AREA_CONVENCIONAL)
        {
            continue;
        }
        if (encontrar_endereco_livre(INICIO_UPPER, FIM_UPPER,
                                     memoria[i].tamanho, &endereco_upper))
        {
            unsigned int endereco_antigo = memoria[i].endereco_simulado;
            memmove(&ram_simulada[endereco_upper],
                    &ram_simulada[endereco_antigo],
                    memoria[i].tamanho);
            memset(&ram_simulada[endereco_antigo], 0, memoria[i].tamanho);
            memoria[i].endereco_simulado = endereco_upper;
            memoria[i].endereco = &ram_simulada[endereco_upper];
            memoria[i].area = AREA_UPPER;
            bytes_movidos += memoria[i].tamanho;
            ++blocos_movidos;
            printf("Movido: %zu bytes para 0x%05X-0x%05X (conteudo realocado)\n",
                   memoria[i].tamanho, endereco_upper,
                   endereco_upper + (unsigned int)memoria[i].tamanho - 1);
        }
    }

    qsort(memoria, MAX_BLOCOS, sizeof(memoria[0]), comparar_blocos);
    for (int i = 0; i < MAX_BLOCOS; ++i)
    {
        if (!memoria[i].usado || memoria[i].area != AREA_CONVENCIONAL)
        {
            continue;
        }
        if (memoria[i].endereco_simulado > proximo_endereco)
        {
            bytes_compactados += memoria[i].endereco_simulado - proximo_endereco;
            memmove(&ram_simulada[proximo_endereco],
                    &ram_simulada[memoria[i].endereco_simulado],
                    memoria[i].tamanho);
            memoria[i].endereco_simulado = proximo_endereco;
            memoria[i].endereco = &ram_simulada[proximo_endereco];
        }
        proximo_endereco = memoria[i].endereco_simulado +
                           (unsigned int)memoria[i].tamanho;
    }

    printf("\nMemmaker concluido: %d bloco(s), %zu bytes realocados para Upper; "
           "%zu bytes de espacos fragmentados recuperados.\n",
           blocos_movidos, bytes_movidos, bytes_compactados);
    printf("Espaco livre - Convencional: %zu KB | Upper: %zu KB\n",
           (tamanho_area(AREA_CONVENCIONAL) - bytes_usados_area(AREA_CONVENCIONAL)) / 1024,
           (tamanho_area(AREA_UPPER) - bytes_usados_area(AREA_UPPER)) / 1024);
}

static void exibir_area_memoria(const char* titulo, AreaMemoria area,
                                unsigned int inicio, unsigned int fim)
{
    unsigned long long cursor = inicio;
    unsigned long long fim_exclusivo = (unsigned long long)fim + 1;
    size_t usados = bytes_usados_area(area);

    printf("\n%s  [%05X-%05X]  Usado: %zu KB  Livre: %zu KB\n",
           titulo, inicio, fim, usados / 1024,
           (tamanho_area(area) - usados) / 1024);
    for (int i = 0; i < MAX_BLOCOS; ++i)
    {
        unsigned long long bloco_inicio;
        unsigned long long bloco_fim;

        if (!memoria[i].usado || memoria[i].area != area)
        {
            continue;
        }
        bloco_inicio = memoria[i].endereco_simulado;
        bloco_fim = bloco_inicio + memoria[i].tamanho;
        if (cursor < bloco_inicio)
        {
            printf("  LIVRE   %05llX-%05llX  %llu bytes\n",
                   cursor, bloco_inicio - 1, bloco_inicio - cursor);
        }
        printf("  ALOCADO %05llX-%05llX  %zu bytes\n",
               bloco_inicio, bloco_fim - 1, memoria[i].tamanho);
        if (bloco_fim > cursor)
        {
            cursor = bloco_fim;
        }
    }
    if (cursor < fim_exclusivo)
    {
        printf("  LIVRE   %05llX-%05llX  %llu bytes\n",
               cursor, fim_exclusivo - 1, fim_exclusivo - cursor);
    }
}

void exibir_mapa_memoria()
{
    printf("\n================ MAPA DE MEMORIA ================\n");
    printf("Espaco de enderecos simulado: 1 MiB\n");
    printf("  SISTEMA/DOS  [00000-04FFF]  Reservado: 20 KB\n");
    exibir_area_memoria("CONVENCIONAL", AREA_CONVENCIONAL,
                        INICIO_CONV_USAVEL, FIM_CONV);
    exibir_area_memoria("UPPER MEMORY", AREA_UPPER, INICIO_UPPER, FIM_UPPER);
    exibir_area_memoria("ROM / CACHE", AREA_ROM, INICIO_ROM, FIM_ROM);
    printf("==================================================\n");
}

int liberar_bloco(void* endereco)
{
    if (endereco == NULL)
    {
        return 0;
    }
    for (int i = 0; i < MAX_BLOCOS; ++i)
    {
        if (memoria[i].usado && memoria[i].endereco == endereco)
        {
            memset(&ram_simulada[memoria[i].endereco_simulado], 0, memoria[i].tamanho);
            memset(&memoria[i], 0, sizeof(memoria[i]));
            --total_blocos;
            return 1;
        }
    }
    fprintf(stderr, "Bloco de memoria nao encontrado para liberacao.\n");
    return 0;
}

void liberar_memoria(void)
{
    for (int i = 0; i < MAX_BLOCOS; ++i)
    {
        if (memoria[i].usado)
        {
            memset(&ram_simulada[memoria[i].endereco_simulado], 0, memoria[i].tamanho);
        }
    }
    memset(memoria, 0, sizeof(memoria));
    total_blocos = 0;
    printf("Memoria simulada liberada.\n");
}

size_t memoria_restante()
{
    return (tamanho_area(AREA_CONVENCIONAL) - bytes_usados_area(AREA_CONVENCIONAL)) +
           (tamanho_area(AREA_UPPER) - bytes_usados_area(AREA_UPPER)) +
           (tamanho_area(AREA_ROM) - bytes_usados_area(AREA_ROM));
}

void comando_mem()
{
    printf("\nGerenciador de memoria - resumo por area\n");
    printf("%-18s %10s %10s %10s\n", "Area", "Total", "Usado", "Livre");
    printf("----------------------------------------------------\n");
    for (int area = AREA_CONVENCIONAL; area <= AREA_ROM; ++area)
    {
        size_t total = tamanho_area((AreaMemoria)area);
        size_t usados = bytes_usados_area((AreaMemoria)area);
        printf("%-18s %7zu KB %7zu KB %7zu KB\n",
               nome_area((AreaMemoria)area), total / 1024,
               usados / 1024, (total - usados) / 1024);
    }
    printf("Blocos ativos: %d/%d | Memoria total livre: %zu KB\n",
           total_blocos, MAX_BLOCOS, memoria_restante() / 1024);
    printf("\nBlocos residentes:\n");
    for (int i = 0; i < MAX_BLOCOS; ++i)
    {
        if (memoria[i].usado)
        {
            printf("  0x%05X-0x%05X %-18s %zu bytes (%s)\n",
                   memoria[i].endereco_simulado,
                   memoria[i].endereco_simulado + (unsigned int)memoria[i].tamanho - 1,
                   nome_area(memoria[i].area), memoria[i].tamanho,
                   memoria[i].proprietario);
        }
    }
}

void salvar_memoria_em_arquivo()
{
    FILE* f = fopen("dump.txt", "wb");
    if (!f)
    {
        printf("Erro ao salvar memoria em arquivo.\n");
        return;
    }

    for (int i = 0; i < MAX_BLOCOS; i++)
    {
        if (memoria[i].usado)
        {
            fwrite(memoria[i].endereco, 1, memoria[i].tamanho, f);
        }
    }

    fclose(f);
    printf("Estado da memoria salvo em dump.txt\n");
}

void bsod(const char* mensagem)
{
    unsigned long long total_usado = 0;
    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(hConsole, BACKGROUND_BLUE | FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);

    system("cls"); // limpa a tela

    printf("\n\n\n");
    Beep(600, 300); // tom grave
    Beep(400, 500); // tom mais grave ainda
    printf("  *** SISTEMA ENCONTROU UM ERRO FATAL ***\n\n");
    Beep(600, 300); // tom grave
    Beep(400, 500); // tom mais grave ainda
    printf("  %s\n\n", mensagem);
    Beep(600, 300); // tom grave
    Beep(400, 500); // tom mais grave ainda
    for (int i = 0; i < MAX_BLOCOS; i++)
    {
        if (memoria[i].usado)
        {
            printf("%p |%llu bytes\n",
                   memoria[i].endereco,
                   (unsigned long long)memoria[i].tamanho);
            total_usado += memoria[i].tamanho;
        }
    }
    printf("  O sistema sera encerrado para evitar danos.\n");
    printf("  Pressione qualquer tecla para desligar...\n");

    system("pause > nul");
    SetConsoleTextAttribute(hConsole, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    exit(1); // encerra o sistema
}
//Parte do hash ainda não entendo muito bem o chat tá dando uma mãozinha

typedef struct EntradaHash {
    char chave[32];
    void* valor;
    struct EntradaHash* proximo;
} EntradaHash;

#define MAX_ENTRADAS_CACHE 32

EntradaHash* tabela_hash[HASH_TAMANHO] = { NULL };
static EntradaHash entradas_cache[MAX_ENTRADAS_CACHE];
static size_t entradas_cache_usadas;
//Codigo da aula
int funcao_hash(const char* chave) {
    unsigned int hash = 0;
    for (int i = 0; chave[i] != '\0'; i++) {
        hash = (hash * 31 + chave[i]) % HASH_TAMANHO;
    }
    return hash;
}

void inserir_hash(const char* chave, void* valor) {
    int indice = funcao_hash(chave);
    EntradaHash* nova;

    if (chave == NULL || strlen(chave) >= sizeof(entradas_cache[0].chave)) {
        fprintf(stderr, "Chave de cache invalida ou muito longa.\n");
        return;
    }
    for (EntradaHash* atual = tabela_hash[indice]; atual != NULL; atual = atual->proximo) {
        if (strcmp(atual->chave, chave) == 0) {
            atual->valor = valor;
            return;
        }
    }
    if (entradas_cache_usadas >= MAX_ENTRADAS_CACHE) {
        fprintf(stderr, "Tabela de cache cheia.\n");
        return;
    }

    nova = &entradas_cache[entradas_cache_usadas++];
    snprintf(nova->chave, sizeof(nova->chave), "%s", chave);
    nova->valor = valor;
    nova->proximo = tabela_hash[indice];
    tabela_hash[indice] = nova;
}

void* buscar_hash(const char* chave) {
    int indice = funcao_hash(chave);
    EntradaHash* atual = tabela_hash[indice];
    while (atual) {
        if (strcmp(atual->chave, chave) == 0) {
            return atual->valor;
        }
        atual = atual->proximo;
    }
    return NULL;
}
void memoria_cache_hash() {
    printf("Iniciando cache na ROM usando tabela hash...\n\n");
    Sleep(1000);

    for (int i = 0; i < 2; i++) {
        printf("Carregando driver%d na ROM (8 KB):\n", i);

        void* driver = alocar_memoria(INICIO_ROM, FIM_ROM, 8192); // 8 KB
        if (driver) {
            char chave[32];
            sprintf(chave, "driversROM%d", i);
            inserir_hash(chave, driver);

            // Simula endereço base como sendo o endereço da alocação
            unsigned int endereco_base = INICIO_ROM + i * 8192;

            for (int kb = 1; kb <= 8; kb++) {
                printf("  - %2d KB carregados em 0x%05X até 0x%05X\n",
                    kb,
                    endereco_base + (kb - 1) * 1024,
                    endereco_base + kb * 1024 - 1
                );
                Sleep(200);
            }

            printf("Driver '%s' armazenado com sucesso!\n\n", chave);
        } else {
            printf("Erro: Falha ao alocar memoria para driver%d\n\n", i);
            Sleep(1000);
            bsod("MEMORIA INSUFICIENTE PARA ROM: excedido o limite de 8Kb!");
        }
        Sleep(500);
    }

    printf("Cache concluído! Use 'memex' para visualizar a ROM.\n");
}



//Para debug hash
void listar_cache() {
    printf("Conteudo do cache:\n");
    for (int i = 0; i < HASH_TAMANHO; i++) {
        EntradaHash* atual = tabela_hash[i];
        while (atual) {
            printf(" - %s => %p\n", atual->chave, atual->valor);
            atual = atual->proximo;
        }
    }
}
///Simular a memoria ram como um array de bits
///Parte que vai ser extremamente complexa
///Registradores de 16 e 32 bits manuais
/*typedef struct {
    unsigned short AX;
    unsigned short BX;
    unsigned short CX;
    unsigned short DX;

    unsigned int PC;  // Program Counter
    unsigned int SP;  // Stack Pointer
    unsigned char FLAGS; // Flags (bit a bit)

    unsigned int MAR; // Memory Address Register
    unsigned char MDR; // Memory Data Register
} Registradores;
///Barramentos
typedef struct {
    unsigned int endereco;     // Endereço sendo acessado
    unsigned char dado;        // Dado no barramento
    int leitura;               // 1 se leitura, 0 se escrita
    int habilitado;            // Ativo ou não
} Barramento;
///Memoria Ram manual
Registradores reg = {0};
Barramento bus = {0};
void ciclo_maquina(Registradores* r, Barramento* b) {
    if (!b->habilitado) return;

    if (b->leitura) {
        // Leitura da memória (simulada como um array estático)
        // Ex: RAM[b->endereco] → b->dado
        extern unsigned char memoria_simulada[RAM_TOTAL];
        if (b->endereco < RAM_TOTAL) {
            b->dado = memoria_simulada[b->endereco];
            r->MDR = b->dado;
        }
    } else {
        // Escrita na memória
        extern unsigned char memoria_simulada[RAM_TOTAL];
        if (b->endereco < RAM_TOTAL) {
            memoria_simulada[b->endereco] = b->dado;
        }
    }

    b->habilitado = 0;  // desativa o barramento após a operação
}

// Simula escrever 42 na posição 0x1000
reg.MAR = 0x1000;
reg.MDR = 42;
bus.endereco = reg.MAR;
bus.dado = reg.MDR;
bus.leitura = 0; // escrita
bus.habilitado = 1;

void mov_reg_imediato(unsigned short* reg, unsigned short valor) {
    *reg = valor;
}

void store(Registradores* r, Barramento* b, unsigned short valor, unsigned int endereco) {
    r->MDR = valor;
    r->MAR = endereco;
    b->dado = valor;
    b->endereco = endereco;
    b->leitura = 0; // escrita
    b->habilitado = 1;
    ciclo_maquina(r, b);
}

unsigned char load(Registradores* r, Barramento* b, unsigned int endereco) {
    r->MAR = endereco;
    b->endereco = endereco;
    b->leitura = 1;
    b->habilitado = 1;
    ciclo_maquina(r, b);
    return r->MDR;
}


ciclo_maquina(&reg, &bus);

*/
//Parte refrente as opções ajuda
