#include "../include/escalonamento.h"
#include <stdio.h>
#include <windows.h>

Context tarefa1_ctx = {0};
Context tarefa2_ctx = {0};
void tarefa1() {
    while (1) {
        printf("Tarefa 1\n");
        Sleep(1000);
        switch_context(&tarefa1_ctx, &tarefa2_ctx);
    }
}

void tarefa2() {
    while (1) {
        printf("Tarefa 2\n");
        Sleep(1000);
        switch_context(&tarefa2_ctx, &tarefa1_ctx);
    }
}
