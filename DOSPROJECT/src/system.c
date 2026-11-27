#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <windows.h>
#include <stdlib.h>
#include <conio.h>  // Para kbhit() e getch()


///https://pt.stackoverflow.com/questions/49892/como-executar-assembly-inline-em-um-c%C3%B3digo-com-vari%C3%A1veis-em-c
///==========================
///Area de include
#include "include/verificainstall.h"
#include "include/geren_mem.h"
#include "include/funcgraficas.h"
#include "include/jogos.h"
#include "include/programas.h"
#include "include/system.h"
#include "include/escalonamento.h"
#include "include/funcoes_diretorio.h"
#include "include/miniso_architecture.h"
#include "include/miniso_vfs.h"
///==========================

//#include "include/verificainstall.h"
#define RAM_TOTAL 1024 * 1024  // 1MB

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
//Muda grafico talvez s� funcine no MSDOS em modo 16 bits

///==========================
///Ponte para o modo grafico (projeto SDL2)
///==========================
// The GUI target writes MiniSO-GUI.exe and SDL2.dll beside each other.
#define GUI_PASTA_PROJETO "GUI"
#define GUI_EXECUTAVEL    "MiniSO-GUI.exe"

static int arquivo_existe(const char* caminho)
{
    FILE* arquivo = fopen(caminho, "rb");
    if (arquivo == NULL)
    {
        return 0;
    }
    fclose(arquivo);
    return 1;
}

static void remover_ultimo_componente(char* caminho)
{
    char* barra = strrchr(caminho, '\\');
    if (barra != NULL)
    {
        *barra = '\0';
    }
    else
    {
        caminho[0] = '\0';
    }
}

static int encontrar_executavel_gui(char* caminhoSaida, size_t tamanho,
                                    int* dllAusente)
{
    char diretorio[MAX_PATH];
    char candidato[MAX_PATH];
    const char* configuracoes[3] = { "Debug-GUI", "Debug", "Release" };
    DWORD comprimento;
    int nivel;
    int i;

    *dllAusente = 0;
    comprimento = GetModuleFileNameA(NULL, diretorio, sizeof(diretorio));
    if (comprimento == 0 || comprimento >= sizeof(diretorio))
    {
        return 0;
    }
    remover_ultimo_componente(diretorio);

    for (nivel = 0; nivel < 8 && diretorio[0] != '\0'; ++nivel)
    {
        for (i = 0; i < 3; ++i)
        {
            int caminhoComprimento = snprintf(
                candidato, sizeof(candidato), "%s\\%s\\bin\\%s\\%s",
                diretorio, GUI_PASTA_PROJETO, configuracoes[i], GUI_EXECUTAVEL);
            char biblioteca[MAX_PATH];
            char* separador;

            if (caminhoComprimento < 0 ||
                (size_t)caminhoComprimento >= sizeof(candidato) ||
                !arquivo_existe(candidato))
            {
                continue;
            }

            if (strlen(candidato) >= sizeof(biblioteca))
                continue;
            strcpy(biblioteca, candidato);
            separador = strrchr(biblioteca, '\\');
            if (separador == NULL)
                continue;
            strcpy(separador + 1, "SDL2.dll");
            if (!arquivo_existe(biblioteca))
            {
                *dllAusente = 1;
                continue;
            }

            caminhoComprimento = snprintf(caminhoSaida, tamanho, "%s",
                                           candidato);
            if (caminhoComprimento < 0 ||
                (size_t)caminhoComprimento >= tamanho)
            {
                return 0;
            }
            return 1;
        }
        remover_ultimo_componente(diretorio);
    }
    return 0;
}

static void iniciar_modo_grafico(void)
{
    char executavel[MAX_PATH];
    char diretorio[MAX_PATH];
    STARTUPINFOA inicializacao;
    PROCESS_INFORMATION processo;
    char* barra;
    int dllAusente;

    if (!encontrar_executavel_gui(executavel, sizeof(executavel),
                                  &dllAusente))
    {
        if (dllAusente)
        {
            fprintf(stderr, "Encontrei %s, mas nao encontrei SDL2.dll ao lado.\n",
                    GUI_EXECUTAVEL);
        }
        else
        {
            fprintf(stderr,
                    "Nao encontrei %s. Compile o projeto GUI e mantenha a pasta "
                    "\"%s\" ao lado de DOSPROJECT.\n",
                    GUI_EXECUTAVEL, GUI_PASTA_PROJETO);
        }
        return;
    }

    if (strlen(executavel) >= sizeof(diretorio))
    {
        fprintf(stderr, "O caminho do executavel GUI e muito longo.\n");
        return;
    }
    strcpy(diretorio, executavel);
    barra = strrchr(diretorio, '\\');
    if (barra != NULL)
    {
        *barra = '\0';
    }

    memset(&inicializacao, 0, sizeof(inicializacao));
    memset(&processo, 0, sizeof(processo));
    inicializacao.cb = sizeof(inicializacao);
    inicializacao.dwFlags = STARTF_USESHOWWINDOW;
    inicializacao.wShowWindow = SW_SHOWNORMAL;

    if (!CreateProcessA(executavel, NULL, NULL, NULL, FALSE, 0, NULL,
                        diretorio, &inicializacao, &processo))
    {
        fprintf(stderr, "Falha ao iniciar a GUI (erro %lu).\n",
                (unsigned long)GetLastError());
        return;
    }
    CloseHandle(processo.hThread);
    CloseHandle(processo.hProcess);
    printf("Interface grafica iniciada.\n");
}

static int ler_entrada_vfs(const char *mensagem, char *buffer, size_t capacidade)
{
    size_t tamanho;
    int caractere;

    printf("%s", mensagem);
    if (fgets(buffer, (int)capacidade, stdin) == NULL) {
        fprintf(stderr, "Nao foi possivel ler a entrada.\n");
        return 0;
    }
    tamanho = strlen(buffer);
    if (tamanho > 0 && buffer[tamanho - 1] != '\n' && !feof(stdin)) {
        while ((caractere = getchar()) != '\n' && caractere != EOF) {
        }
        fprintf(stderr, "Entrada excede o limite de %zu caracteres.\n",
                capacidade - 1);
        return 0;
    }
    while (tamanho > 0 &&
           (buffer[tamanho - 1] == '\n' || buffer[tamanho - 1] == '\r')) {
        buffer[--tamanho] = '\0';
    }
    return 1;
}

static int caminho_vfs_da_pasta_atual(const char *entrada, char *saida,
                                     size_t capacidade)
{
    char atual[MAX_PATH];
    int escrito;

    if (entrada == NULL || entrada[0] == '\0') {
        return 0;
    }
    if (entrada[0] == '\\' || entrada[0] == '/') {
        while (*entrada == '\\' || *entrada == '/') {
            ++entrada;
        }
        escrito = snprintf(saida, capacidade, "%s", entrada);
    } else if (!miniso_vfs_getcwd(atual, sizeof(atual))) {
        return 0;
    } else if (atual[0] != '\0') {
        escrito = snprintf(saida, capacidade, "%s\\%s", atual, entrada);
    } else {
        escrito = snprintf(saida, capacidade, "%s", entrada);
    }
    return escrito >= 0 && (size_t)escrito < capacidade;
}

static void erro_vfs(const char *operacao)
{
    fprintf(stderr, "%s falhou (erro do Windows %lu).\n", operacao,
            (unsigned long)miniso_vfs_last_error());
}

static void listar_disco_virtual(void)
{
    char atual[MAX_PATH];
    MinisoVfsEntry *entradas = NULL;
    size_t quantidade = 0;
    size_t i;

    if (!miniso_vfs_getcwd(atual, sizeof(atual)) ||
        !miniso_vfs_list(atual, NULL, 0, &quantidade)) {
        erro_vfs("Leitura do indice B-tree");
        return;
    }
    if (quantidade != 0) {
        entradas = (MinisoVfsEntry *)calloc(quantidade, sizeof(*entradas));
        if (entradas == NULL) {
            fprintf(stderr, "Memoria insuficiente para listar o disco virtual.\n");
            return;
        }
        if (!miniso_vfs_list(atual, entradas, quantidade, &quantidade)) {
            erro_vfs("Leitura do indice B-tree");
            free(entradas);
            return;
        }
    }

    printf("\nV:\\%s\n", atual);
    printf("%-30s %-8s %12s\n", "Nome", "Tipo", "Tamanho");
    printf("----------------------------------------------------------\n");
    for (i = 0; i < quantidade; ++i) {
        printf("%-30s %-8s %12llu\n", entradas[i].name,
               (entradas[i].attributes & MINISO_VFS_ATTRIBUTE_DIRECTORY) ?
                   "<DIR>" : "ARQUIVO",
               entradas[i].size);
    }
    if (quantidade == 0) {
        printf("(pasta vazia)\n");
    }
    free(entradas);
}

//depois remover esse monte de if
int main()
{
    MinisoStartupResult startup = miniso_run_selected_architecture();
    if (startup == MINISO_STARTUP_VHDL)
    {
        return 0;
    }
    if (startup == MINISO_STARTUP_ERROR)
    {
        return 1;
    }

    boot_screen();
    if (!miniso_vfs_initialize()) {
        fprintf(stderr, "Aviso: disco virtual indisponivel (erro %lu).\n",
                (unsigned long)miniso_vfs_last_error());
    }
    char command[30], filename[MAX_PATH];
    char cwd[MAX_PATH];
    while(1)
    {
        if(getcwd(cwd, sizeof(cwd)) != NULL)
        {
            printf("%s>", cwd);
        }
        else
        {
            printf("ERRO EM EXIBIR O DIRETORIO");
            encerrar_programa();
        }
        if (scanf("%29s", command) != 1) {
            fprintf(stderr, "Nao foi possivel ler o comando.\n");
            encerrar_programa();
        }
        registrar_log(command);

        if (_stricmp(command, "gui") == 0 || _stricmp(command, "so") == 0)
        {
            iniciar_modo_grafico();
            continue;
        }

        int cmd = identificar_comando(command);
        //Sai cadeia de if-else entra switch case

        switch (cmd)
        {
        case 1: // xopen
            if (scanf("%259s", filename) == 1) {
                xopen(filename);
            } else {
                fprintf(stderr, "Nao foi possivel ler o nome do arquivo.\n");
                limpar_buffer();
            }
            break;
        case 2: // xgfx
            //change_graphics();
            break;
        case 3: // diretorio
            mostar_diretorio();
            break;
        case 4: // sair
            encerrar_programa();
            break;
        case 5: // voltar
            voltar_diretorio();
            break;
        case 6: // calc
        {
            void *app = carregar_aplicativo("calc", 8 * 1024);
            if (app != NULL) {
                calculadora();
                descarregar_aplicativo(app);
            }
            break;
        }
        case 7: // ajuda
            ajuda();
            break;
        case 8:   // calcasm
        {
            void *app = carregar_aplicativo("calcasm", 8 * 1024);
            if (app != NULL) {
                executar_calculadora_asm();
                descarregar_aplicativo(app);
            }
            break;
        }
        case 9: // limpar
            limpa_tela();
            break;
        case 10:
            versao();
            break;
        case 11: // md = mudar de diret�rio
        {
            char comando[256];
            printf("md ");
            limpar_buffer();
            fgets(comando, sizeof(comando), stdin);
            comando[strcspn(comando, "\n")] = '\0';
            while (comando[0] == ' ')
            {
                memmove(comando, comando + 1, strlen(comando));
            }
            entrar_diretorio(comando);  // aqui usa chdir()
            break;
        }
        case 12:
            listar_diretorio();
            break;
        case 13:
            relogio();
            break;
        case 14:
        {
            void *app = carregar_aplicativo("mem.exe", 4 * 1024);
            if (app != NULL) {
                comando_mem();
                descarregar_aplicativo(app);
            }
            break;
        }
        case 15:
            liberar_memoria();
            break;
        case 16:
        {
            char entrada[64];
            char area;
            char *fim_entrada;
            unsigned long long tamanho_digitado;
            unsigned int inicio;
            unsigned int fim;
            const char *nome_area;
            printf("Tamanho a alocar (em bytes): ");
            if (scanf("%63s", entrada) != 1) {
                printf("Nao foi possivel ler o tamanho.\n");
                limpar_buffer();
                break;
            }
            tamanho_digitado = strtoull(entrada, &fim_entrada, 10);
            if (entrada[0] == '-' || fim_entrada == entrada ||
                *fim_entrada != '\0' || tamanho_digitado == 0 ||
                tamanho_digitado > RAM_TOTAL) {
                printf("Tamanho invalido. Informe um valor entre 1 e 1048576 bytes.\n");
                break;
            }
            printf("Area (C=convencional, U=upper, R=ROM/cache): ");
            if (scanf(" %c", &area) != 1) {
                printf("Area invalida.\n");
                limpar_buffer();
                break;
            }
            switch (area) {
            case 'c': case 'C':
                inicio = 0x00000;
                fim = 0x9FFFF;
                nome_area = "convencional";
                break;
            case 'u': case 'U':
                inicio = INICIO_UPPER;
                fim = FIM_UPPER;
                nome_area = "upper";
                break;
            case 'r': case 'R':
                inicio = INICIO_ROM;
                fim = FIM_ROM;
                nome_area = "ROM/cache";
                break;
            default:
                printf("Area invalida. Use C, U ou R.\n");
                break;
            }
            if (area != 'c' && area != 'C' && area != 'u' && area != 'U' &&
                area != 'r' && area != 'R') {
                break;
            }

            void* bloco = alocar_memoria(inicio, fim, (size_t)tamanho_digitado);
            if (bloco)
            {
                printf("%llu bytes alocados na area %s (ponteiro do processo: %p).\n",
                       tamanho_digitado, nome_area, bloco);
            }
            else
            {
                printf("Erro: nao foi possivel alocar memoria nessa area.\n");
            }
            break;
        }
        case 17:
            salvar_memoria_em_arquivo();
            break;
        case 18:
        {
            void *app = carregar_aplicativo("adivinha.exe", 16 * 1024);
            if (app != NULL) {
                mudar_cor(7, 1);
                jogo_adivinha();
                resetar_cor();
                descarregar_aplicativo(app);
            }
            break;
        }
        case 19:
        {
            void *app = carregar_aplicativo("editor", 16 * 1024);
            if (app != NULL) {
                editor_texto();
                descarregar_aplicativo(app);
            }
            break;
        }
        case 20: //remmaker
        {
            mudar_cor(7, 1);  // texto branco (7), fundo azul (1)
            memmaker();
            resetar_cor();
        }
        break;
        case 21:
        {
            void *app = carregar_aplicativo("memex", 4 * 1024);
            if (app != NULL) {
                mudar_cor(7,1);
                exibir_mapa_memoria();
                resetar_cor();
                descarregar_aplicativo(app);
            }
            break;
        }
        case 22: //jogo cobra
        {
            void *app = carregar_aplicativo("cobra.exe", 48 * 1024);
            if (app == NULL) {
                break;
            }
            if (!iniciar_jogo_memoria()) {
                descarregar_aplicativo(app);
                break;
            }
            mudar_cor(7,1);
            printf("-------------------------------------------------------------------------\n");
            som_menu();
            printf("                        JOGO DA COBRA \n");
            som_menu();
            printf("-------------------------------------------------------------------------\n");
            som_menu();
            printf("link de quem ensinou https://www.youtube.com/watch?v=jTzQ9s3-ThU \n");
            som_menu();
            printf("                                                                 ver 0.03\n");
            som_menu();
            printf("-------------------------------------------------------------------------\n");
            Sleep(300);
            printf("Carregando...");
            Sleep(2000);
            system("cls");
            //Para resetar o jogo caso inciasse denovo dava bug
            resetar_jogo();
            int i, gameover=0;
            int tecla;

            for(i=0; i<50; i++)
            {
                gotoxy(i,0);
                printf("%c",219);
                Sleep(5);
            }
            for(i=0; i<20; i++)
            {
                gotoxy(50,i);
                printf("%c",219);
                Sleep(5);
            }
            for(i=50; i>=0; i--)
            {
                gotoxy(i,20);
                printf("%c",219);
                Sleep(05);
            }
            for(i=20; i>0; i--)
            {
                gotoxy(0,i);
                printf("%c",219);
                Sleep(5);
            }
            geraComida();
            desenha();
            tecla='d';
            while(gameover==0)
            {
                gotoxy(52,2);
                printf("Pontos: %d\t",pontos);
                gotoxy(52,4);
                printf("Velocidade: %.2f caracteres/s", 1000.0 / velo);
                c[0][0]=cx;
                c[0][1]=cy;
                if(kbhit()) // Se alguma tecla for apertada, o valor
                    tecla=getch(); // vai para a vari�vel 'tecla'

                if(tecla=='w' || tecla=='W' || tecla==72)
                {
                    cy--;
                    if(cy==0) { som_game_over_8bit(); break; } // Se a cabe�a da cobra estiver na parede superior,
                }                    // O jogo acaba
                if(tecla=='a' || tecla=='A' || tecla==75)
                {
                    cx--;
                    if(cx==0) { som_game_over_8bit(); break; } // Se a cabe�a da cobra estiver na parede da esquerda,
                }                    // O Jogo acaba
                if(tecla=='s' || tecla=='S' || tecla==80)
                {
                    cy++;
                    if(cy==20) { som_game_over_8bit(); break; } // Se a cabe�a da cobra estiver na parede de baixo,
                }                     // O jogo acaba
                if(tecla=='d' || tecla=='D' || tecla==77)
                {
                    cx++;
                    if(cx>=50) { som_game_over_8bit(); break; } // Se a a cabe�a da cobra estiver na parede da direida,
                }                     // O jogo acaba

                if(cx==comida[0] && cy==comida[1])  // Se a cobra comer a comida
                {
                    pontos++;
                    if(velo>50) velo-=10; // Velocidade em milissegundos abaixa
                    geraComida();
                    som_acerto_j();
                }
                gameover=analiza();
                atualiza(); // Atualiza a cobra
                desenha(); // Desenha a cobra
                gotoxy(50,20);
                Sleep(velo);
            }
            system("cls"); // Quando o usu�rio perder, limpa a tela e exibe uma mensagem final
            printf("Voce perdeu! Fez %d pontos.\n",pontos);
            som_game_over_8bit();
            system("pause");
            resetar_cor();
            encerrar_jogo_memoria();
            descarregar_aplicativo(app);
        }
        break;
        case 23:
            mudar_cor(7,1);
            memoria_cache_hash();
            resetar_cor();
            break;
        case 24:
            mudar_cor(7,1);
            listar_cache();
            resetar_cor();
            break;
        case 25:
            listar_aplicativos();
            break;
        case 26:
        {
            const char *root = miniso_vfs_root();
            if (root == NULL) {
                erro_vfs("Inicializacao do disco virtual");
            } else {
                printf("Disco MiniSO persistente: V:\\\n");
                printf("Armazenamento local: %s\n", root);
                printf("Indice de diretorios: arvore B em memoria, atualizado ao listar.\n");
            }
            break;
        }
        case 27:
            listar_disco_virtual();
            break;
        case 28:
        {
            char caminho[MAX_PATH];
            char atual[MAX_PATH];
            limpar_buffer();
            if (ler_entrada_vfs("VFS cd> ", caminho, sizeof(caminho))) {
                if (!miniso_vfs_chdir(caminho)) {
                    erro_vfs("Alteracao de diretorio virtual");
                } else if (miniso_vfs_getcwd(atual, sizeof(atual))) {
                    printf("Diretorio VFS: V:\\%s\n", atual);
                }
            }
            break;
        }
        case 29:
        case 30:
        {
            char entrada[MAX_PATH];
            char caminho[MAX_PATH];
            limpar_buffer();
            if (ler_entrada_vfs(cmd == 29 ? "Nome/caminho da pasta> " :
                                             "Nome/caminho do arquivo> ",
                                entrada, sizeof(entrada)) &&
                caminho_vfs_da_pasta_atual(entrada, caminho, sizeof(caminho))) {
                int sucesso = cmd == 29 ? miniso_vfs_mkdir(caminho) :
                                          miniso_vfs_create_file(caminho);
                if (!sucesso) {
                    erro_vfs(cmd == 29 ? "Criacao da pasta" :
                                          "Criacao do arquivo");
                } else {
                    printf("Criado em V:\\%s\n", caminho);
                }
            }
            break;
        }
        case 31:
        {
            char entrada[MAX_PATH];
            char caminho[MAX_PATH];
            char conteudo[64 * 1024];
            size_t bytes_lidos = 0;
            limpar_buffer();
            if (!ler_entrada_vfs("Arquivo de texto> ", entrada, sizeof(entrada)) ||
                !caminho_vfs_da_pasta_atual(entrada, caminho, sizeof(caminho))) {
                break;
            }
            if (!miniso_vfs_read(caminho, conteudo, sizeof(conteudo),
                                 &bytes_lidos)) {
                erro_vfs("Leitura do arquivo (limite 64 KiB)");
                break;
            }
            if (bytes_lidos != 0 &&
                fwrite(conteudo, 1, bytes_lidos, stdout) != bytes_lidos) {
                perror("Erro ao exibir arquivo");
            }
            if (bytes_lidos == 0 || conteudo[bytes_lidos - 1] != '\n') {
                putchar('\n');
            }
            break;
        }
        case 32:
        {
            char entrada[MAX_PATH];
            char caminho[MAX_PATH];
            char novo_nome[MAX_PATH];
            limpar_buffer();
            if (ler_entrada_vfs("Item para renomear> ", entrada, sizeof(entrada)) &&
                caminho_vfs_da_pasta_atual(entrada, caminho, sizeof(caminho)) &&
                ler_entrada_vfs("Novo nome (somente nome, sem caminho)> ",
                                novo_nome, sizeof(novo_nome))) {
                if (!miniso_vfs_rename(caminho, novo_nome)) {
                    erro_vfs("Renomeacao");
                }
            }
            break;
        }
        case 33:
        {
            char entrada[MAX_PATH];
            char caminho[MAX_PATH];
            char confirmacao[16];
            limpar_buffer();
            if (!ler_entrada_vfs("Item para excluir> ", entrada, sizeof(entrada)) ||
                !caminho_vfs_da_pasta_atual(entrada, caminho, sizeof(caminho)) ||
                !ler_entrada_vfs("Excluir definitivamente? (s/N)> ",
                                 confirmacao, sizeof(confirmacao))) {
                break;
            }
            if (_stricmp(confirmacao, "s") != 0 &&
                _stricmp(confirmacao, "sim") != 0) {
                printf("Exclusao cancelada.\n");
                break;
            }
            if (!miniso_vfs_delete(caminho, 1)) {
                erro_vfs("Exclusao");
            } else {
                printf("Item excluido do disco virtual.\n");
            }
            break;
        }
        case 34:
        case 35:
        {
            char entrada[MAX_PATH];
            char caminho_origem[MAX_PATH];
            char destino[MAX_PATH];
            char caminho_destino[MAX_PATH];
            limpar_buffer();
            if (ler_entrada_vfs("Arquivo de origem> ", entrada, sizeof(entrada)) &&
                caminho_vfs_da_pasta_atual(entrada, caminho_origem,
                                           sizeof(caminho_origem)) &&
                ler_entrada_vfs("Destino (caminho completo dentro do VFS)> ",
                                destino, sizeof(destino)) &&
                caminho_vfs_da_pasta_atual(destino, caminho_destino,
                                           sizeof(caminho_destino))) {
                int sucesso = cmd == 34 ?
                    miniso_vfs_copy(caminho_origem, caminho_destino) :
                    miniso_vfs_move(caminho_origem, caminho_destino);
                if (!sucesso) {
                    erro_vfs(cmd == 34 ? "Copia" : "Movimentacao");
                } else {
                    printf("Operacao concluida no disco virtual.\n");
                }
            }
            break;
        }
        resetar_cor();
        break;
        default:
            //printf("Comando desconhecido, use ajuda caso nao saiba os comandos\n");
            mudar_cor(12, 0);  // Vermelho
            printf("Erro: comando nao reconhecido!\n");
            resetar_cor();
        }
    }


    return 0;
}