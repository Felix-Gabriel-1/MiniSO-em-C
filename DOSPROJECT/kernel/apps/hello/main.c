#include "../../sdk/miniso.h"

int main(void)
{
    MinisoAppEvent event;
    miniso_clear();
    miniso_puts("MINISO ELF32 APP\n");
    miniso_puts("Teclado e mouse sao enviados pela janela.\n");
    miniso_puts("Pressione ESC para encerrar.\n");

    for (;;)
    {
        if (!miniso_poll_event(&event))
            continue;
        if (event.type == MINISO_EVENT_KEY && event.key == 27)
            break;
        if (event.type == MINISO_EVENT_MOUSE)
            miniso_puts("CLIQUE DO MOUSE RECEBIDO.\n");
    }
    return 0;
}
