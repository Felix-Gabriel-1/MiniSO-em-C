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

//depois remover esse monte de if
int main()
{
    boot_screen();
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
