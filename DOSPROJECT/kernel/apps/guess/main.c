#include "../../sdk/miniso.h"

static void copy_text(char *destination, const char *source,
                      unsigned int capacity)
{
    unsigned int index = 0;
    while (source[index] != '\0' && index + 1u < capacity)
    {
        destination[index] = source[index];
        ++index;
    }
    destination[index] = '\0';
}

static void draw_screen(const char *input, const char *message)
{
    miniso_clear();
    miniso_puts("ADIVINHE - PROCESSO ELF32 ISOLADO\n");
    miniso_puts("Escolhi um numero de 1 a 100.\n");
    miniso_puts("Digite um palpite e pressione Enter.\n");
    miniso_puts("R inicia outra rodada; Esc fecha.\n\n");
    miniso_puts("Palpite: ");
    miniso_puts(input);
    miniso_puts("\n");
    if (message[0] != '\0')
    {
        miniso_puts(message);
        miniso_puts("\n");
    }
}

static unsigned int new_secret(void)
{
    static unsigned int random_state = 1u;
    random_state = random_state * 1103515245u + miniso_ticks() + 12345u;
    return random_state % 100u + 1u;
}

int main(void)
{
    MinisoAppEvent event;
    char input[4] = "";
    char message[48] = "";
    unsigned int length = 0;
    unsigned int secret = new_secret();

    draw_screen(input, message);
    for (;;)
    {
        if (!miniso_poll_event(&event) || event.type != MINISO_EVENT_KEY)
            continue;
        if (event.key == 27)
            miniso_exit(0);
        if (event.key == 'r' || event.key == 'R')
        {
            secret = new_secret();
            length = 0;
            input[0] = '\0';
            copy_text(message, "Nova rodada.", sizeof(message));
        }
        else if (event.key == '\b')
        {
            if (length != 0)
                input[--length] = '\0';
        }
        else if (event.key == '\n')
        {
            unsigned int guess = 0;
            unsigned int index;
            int valid = length != 0;
            for (index = 0; index < length; ++index)
            {
                if (input[index] < '0' || input[index] > '9')
                {
                    valid = 0;
                    break;
                }
                guess = guess * 10u + (unsigned int)(input[index] - '0');
            }
            if (!valid || guess < 1u || guess > 100u)
            {
                copy_text(message, "Digite um numero de 1 a 100.",
                          sizeof(message));
            }
            else
            {
                if (guess == secret)
                    copy_text(message, "Acertou! Pressione R para jogar.",
                              sizeof(message));
                else if (guess < secret)
                    copy_text(message, "O numero secreto e maior.",
                              sizeof(message));
                else
                    copy_text(message, "O numero secreto e menor.",
                              sizeof(message));
            }
            length = 0;
            input[0] = '\0';
        }
        else if (event.key >= '0' && event.key <= '9' && length < 3u)
        {
            input[length++] = (char)event.key;
            input[length] = '\0';
            message[0] = '\0';
        }
        draw_screen(input, message);
    }
}
