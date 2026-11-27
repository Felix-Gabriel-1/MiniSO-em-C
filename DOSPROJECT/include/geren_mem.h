#ifndef GEREN_MEM_H_INCLUDED
#define GEREN_MEM_H_INCLUDED

#include <stddef.h>

void liberar_memoria(void);
int liberar_bloco(void *endereco);
void* alocar_memoria(unsigned int inicio, unsigned int fim, size_t tamanho);
void* carregar_aplicativo(const char *nome, size_t tamanho);
void descarregar_aplicativo(void *imagem);
void listar_aplicativos(void);
void comando_mem();
void salvar_memoria_em_arquivo();
size_t memoria_restante();
void bsod(const char* mensagem);
void limpar_buffer();
void jogo_adivinha();
void memmaker();
void exibir_mapa_memoria();
int comparar_blocos(const void* a, const void* b);
void listar_cache();
void memoria_cache_hash();

//int login_hash(const *char chave, int primo);

#endif // GEREN_MEM_H_INCLUDED
