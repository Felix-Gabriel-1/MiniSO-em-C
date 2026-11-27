#ifndef PROGRAMAS_H_INCLUDED
#define PROGRAMAS_H_INCLUDED
void xopen(const char *filename);
void calculadora();
void executar_calculadora_asm(void);
void editor_texto(void);
int calcasm(int a, int b, char op, int *resultado);
void ajuda();
void limpa_tela();
int identificar_comando(const char* comando);
#endif // PROGRAMAS_H_INCLUDED
