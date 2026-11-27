#include "../../sdk/miniso.h"

typedef struct
{
    const char *cursor;
    int invalid;
} CalculatorParser;

static void skip_spaces(CalculatorParser *parser)
{
    while (*parser->cursor == ' ' || *parser->cursor == '\t')
        ++parser->cursor;
}

static int value_in_range(long long value)
{
    return value >= -2147483648LL && value <= 2147483647LL;
}

static long long parse_expression(CalculatorParser *parser);

static long long parse_value(CalculatorParser *parser)
{
    long long value = 0;
    char operation;
    const char *digits;

    skip_spaces(parser);
    if (*parser->cursor == '+' || *parser->cursor == '-')
    {
        operation = *parser->cursor++;
        value = parse_value(parser);
        if (parser->invalid)
            return 0;
        return operation == '-' ? -value : value;
    }
    if (*parser->cursor == '(')
    {
        ++parser->cursor;
        value = parse_expression(parser);
        skip_spaces(parser);
        if (*parser->cursor != ')')
        {
            parser->invalid = 1;
            return 0;
        }
        ++parser->cursor;
        return value;
    }

    digits = parser->cursor;
    while (*parser->cursor >= '0' && *parser->cursor <= '9')
    {
        unsigned int digit = (unsigned int)(*parser->cursor - '0');
        if (value > (2147483648LL - digit) / 10)
        {
            parser->invalid = 1;
            return 0;
        }
        value = value * 10 + digit;
        ++parser->cursor;
    }
    if (parser->cursor == digits)
        parser->invalid = 1;
    return value;
}

static long long parse_term(CalculatorParser *parser)
{
    long long value = parse_value(parser);

    while (!parser->invalid)
    {
        char operation;
        long long right;

        skip_spaces(parser);
        operation = *parser->cursor;
        if (operation != '*' && operation != '/')
            break;
        ++parser->cursor;
        right = parse_value(parser);
        if (parser->invalid || !value_in_range(value) ||
            !value_in_range(right))
        {
            parser->invalid = 1;
            return 0;
        }
        if (operation == '/' && right == 0)
        {
            parser->invalid = 1;
            return 0;
        }
        if (operation == '/' && value == -2147483648LL && right == -1)
        {
            parser->invalid = 1;
            return 0;
        }
        value = operation == '*' ? value * right :
                (int)value / (int)right;
        if (!value_in_range(value))
        {
            parser->invalid = 1;
            return 0;
        }
    }
    return value;
}

static long long parse_expression(CalculatorParser *parser)
{
    long long value = parse_term(parser);

    while (!parser->invalid)
    {
        char operation;
        long long right;

        skip_spaces(parser);
        operation = *parser->cursor;
        if (operation != '+' && operation != '-')
            break;
        ++parser->cursor;
        right = parse_term(parser);
        if (parser->invalid || !value_in_range(value) ||
            !value_in_range(right))
        {
            parser->invalid = 1;
            return 0;
        }
        value = operation == '+' ? value + right : value - right;
        if (!value_in_range(value))
        {
            parser->invalid = 1;
            return 0;
        }
    }
    return value;
}

static int evaluate(const char *expression, long long *result)
{
    CalculatorParser parser;
    parser.cursor = expression;
    parser.invalid = 0;
    *result = parse_expression(&parser);
    skip_spaces(&parser);
    return !parser.invalid && *parser.cursor == '\0' &&
           value_in_range(*result);
}

static void integer_to_text(int value, char *text, unsigned int capacity)
{
    char digits[11];
    unsigned int magnitude;
    unsigned int count = 0;
    unsigned int offset = 0;

    if (value < 0)
    {
        if (offset + 1u >= capacity)
        {
            text[0] = '\0';
            return;
        }
        text[offset++] = '-';
        magnitude = (unsigned int)(-(value + 1)) + 1u;
    }
    else
    {
        magnitude = (unsigned int)value;
    }

    do
    {
        digits[count++] = (char)('0' + magnitude % 10u);
        magnitude /= 10u;
    } while (magnitude != 0);

    while (count != 0)
    {
        if (offset + 1u >= capacity)
        {
            text[0] = '\0';
            return;
        }
        text[offset++] = digits[--count];
    }
    text[offset] = '\0';
}

static void draw_screen(const char *expression, const char *result)
{
    miniso_clear();
    miniso_puts("CALCULADORA ELF32 - PROCESSO ISOLADO\n");
    miniso_puts("Expressoes com + - * / e parenteses.\n");
    miniso_puts("Enter calcula; Backspace apaga; Esc fecha.\n\n");
    miniso_puts("Expressao: ");
    miniso_puts(expression);
    miniso_puts("\n");
    if (result[0] != '\0')
    {
        miniso_puts("Resultado: ");
        miniso_puts(result);
        miniso_puts("\n");
    }
}

int main(void)
{
    MinisoAppEvent event;
    char expression[80];
    char result_text[48];
    unsigned int length = 0;

    expression[0] = '\0';
    result_text[0] = '\0';
    draw_screen(expression, result_text);

    for (;;)
    {
        if (!miniso_poll_event(&event) || event.type != MINISO_EVENT_KEY)
            continue;

        if (event.key == 27)
            miniso_exit(0);

        if (event.key == '\n')
        {
            long long result;
            if (length != 0)
            {
                expression[length] = '\0';
                if (evaluate(expression, &result))
                {
                    integer_to_text((int)result, result_text,
                                    sizeof(result_text));
                }
                else
                {
                    const char *error = "Expressao invalida ou overflow.";
                    unsigned int index = 0;
                    while (error[index] != '\0' &&
                           index + 1u < sizeof(result_text))
                    {
                        result_text[index] = error[index];
                        ++index;
                    }
                    result_text[index] = '\0';
                }
                length = 0;
                expression[0] = '\0';
                draw_screen(expression, result_text);
            }
            continue;
        }

        if (event.key == '\b')
        {
            if (length != 0)
                expression[--length] = '\0';
        }
        else if (event.key >= 32 && event.key <= 126 &&
                 length + 1u < sizeof(expression))
        {
            expression[length++] = (char)event.key;
            expression[length] = '\0';
        }
        draw_screen(expression, result_text);
    }
}
