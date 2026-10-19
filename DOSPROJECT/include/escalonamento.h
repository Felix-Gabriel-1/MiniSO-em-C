#ifndef ESCALONAMENTO_H
#define ESCALONAMENTO_H
#include <stdint.h>

typedef struct Context {
    void *stack_pointer;
    uintptr_t rbx;
    uintptr_t rbp;
    uintptr_t rsi;
    uintptr_t rdi;
    uintptr_t r12;
    uintptr_t r13;
    uintptr_t r14;
    uintptr_t r15;
    unsigned char xmm6_15[10][16];
    uint32_t mxcsr;
    uint16_t fpu_control;
} Context;

void switch_context(Context* atual, Context* proxima);
void inicializar_contexto(Context *contexto, void (*funcao)(void), void *topo_pilha);
void tarefa1();
void tarefa2();

#endif
