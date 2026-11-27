#ifndef MINISO_SONS_H
#define MINISO_SONS_H

enum SonsEfeito
{
    SomAplicativoAbrir,
    SomAplicativoFechar,
    SomSistemaIniciar,
    SomDosIniciar,
    SomDosEncerrar,
    SomAviso
};

bool SonsInicializar();
void SonsTocarBeep(unsigned int frequenciaHz, unsigned int duracaoMs);
void SonsTocarEfeito(SonsEfeito efeito);
void SonsEncerrar();

#endif
