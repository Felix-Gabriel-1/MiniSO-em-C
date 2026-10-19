#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <windows.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
///==========================
///Area de include
#include "../include/verificainstall.h"
#include "../include/geren_mem.h"
#include "../include/funcgraficas.h"
#include "../include/jogos.h"
#include "../include/programas.h"
#include "../include/system.h"
#include "../include/indice_arquivos.h"
///==========================
/* gepeto e stackoverflow salvou */
void relogio(){ //Beta depois arrumar trava sistema
      while (1) {
        time_t agora;
        struct tm *infoTempo;

        time(&agora);                  // Obt�m o tempo atual
        infoTempo = localtime(&agora); // Converte para hor�rio local

        system("cls");

        printf("Hora: %02d:%02d:%02d\n",
               infoTempo->tm_hour,
               infoTempo->tm_min,
               infoTempo->tm_sec);

        Sleep(1000); // 1 segundo
    }

}


void tipo_terminal(const char *texto)//Escreve como se fosse letra por letra
{
    while (*texto)
    {
        putchar(*texto++);
        fflush(stdout);
        Sleep(50);//ajustar velocidade
    }
    printf("\n");
}

void mostar_diretorio(){
    char cwd[MAX_PATH];
    if (getcwd(cwd, sizeof(cwd)) != NULL){
        printf("Diretorio atual: %s\n", cwd);
    }
    else{
        perror("Erro ao obter diret�rio atual");
    }
}
void voltar_diretorio(){
    if(chdir("..")==0){
        //printf("voltando");
    }
    else{
        printf("erro diretorio inacessivel");
    }
}
void entrar_diretorio(const char* nome) {
    //printf("[DEBUG] Tentando entrar em: %s\n", nome);
    if (chdir(nome) == 0) {
        printf("Diretorio alterado para: %s\n", nome);
    } else {
        perror("Erro: diretorio nao existente");
    }
}


//esse aqui relmente n�o tenho a minima ideia de como replicar puro windows + algum toque meu
void listar_diretorio() {
    indice_arquivos_listar();
}

void registrar_log(const char* comando) {
    FILE *log = fopen("log.sys", "a");
    if (log) {
        fprintf(log, "%s\n", comando); // salva o comando com quebra de linha
        fclose(log);
    } else {
        printf("Erro ao escrever no log.sys\n");
    }
}
