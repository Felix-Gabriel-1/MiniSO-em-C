#include "../include/rv16cm_simulator.h"

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RV16CM_MEMORY_WORDS 1024
#define RV16CM_REGISTER_COUNT 8
#define RV16CM_FETCH_LIMIT 20

typedef enum
{
    STATE_FETCH,
    STATE_DECODE,
    STATE_MEMORY_ADDRESS,
    STATE_MEMORY_READ,
    STATE_MEMORY_WRITEBACK,
    STATE_MEMORY_WRITE,
    STATE_EXECUTE_REGISTER,
    STATE_ALU_WRITEBACK,
    STATE_EXECUTE_IMMEDIATE,
    STATE_BRANCH
} Rv16cmState;

typedef struct
{
    int pc_write;
    int address_source;
    int memory_write;
    int instruction_write;
    int register_write;
    int result_source;
    int alu_control;
    int alu_source_a;
    int alu_source_b;
    int immediate_source;
    int branch;
} Rv16cmControl;

typedef struct
{
    uint16_t memory[RV16CM_MEMORY_WORDS];
    uint16_t registers[RV16CM_REGISTER_COUNT];
    uint16_t pc;
    uint16_t instruction;
    uint16_t read_data;
    uint16_t data;
    uint16_t write_data;
    uint16_t operand_b;
    uint16_t alu_out;
    Rv16cmState state;
    unsigned long cycles;
} Rv16cm;

static char *trim_whitespace(char *text)
{
    char *end;

    while (isspace((unsigned char)*text))
    {
        ++text;
    }

    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1]))
    {
        --end;
    }
    *end = '\0';
    return text;
}

static int parse_hex_value(char *text, unsigned long *value)
{
    char *end;
    char *start = trim_whitespace(text);

    errno = 0;
    *value = strtoul(start, &end, 16);
    while (isspace((unsigned char)*end))
    {
        ++end;
    }
    return start != end && *end == '\0' && errno != ERANGE;
}

static int parse_mif_assignment(char *line, unsigned long *first_address,
                                unsigned long *last_address,
                                unsigned long *value)
{
    char *colon = strchr(line, ':');
    char *semicolon;
    char *address_text;
    char *value_text;

    if (colon == NULL)
    {
        return 0;
    }

    semicolon = strchr(colon + 1, ';');
    if (semicolon == NULL)
    {
        return -1;
    }

    *colon = '\0';
    *semicolon = '\0';
    address_text = trim_whitespace(line);
    value_text = trim_whitespace(colon + 1);

    if (address_text[0] == '[')
    {
        char *closing_bracket = strchr(address_text, ']');
        char *range;
        char *separator;
        char *trailing;

        if (closing_bracket == NULL)
        {
            return -1;
        }
        *closing_bracket = '\0';
        trailing = trim_whitespace(closing_bracket + 1);
        if (*trailing != '\0')
        {
            return -1;
        }

        range = trim_whitespace(address_text + 1);
        separator = strstr(range, "..");
        if (separator == NULL)
        {
            return -1;
        }
        *separator = '\0';
        if (!parse_hex_value(range, first_address) ||
            !parse_hex_value(separator + 2, last_address))
        {
            return -1;
        }
    }
    else
    {
        if (!parse_hex_value(address_text, first_address))
        {
            return -1;
        }
        *last_address = *first_address;
    }

    if (*first_address > *last_address ||
        !parse_hex_value(value_text, value))
    {
        return -1;
    }
    return 1;
}

static int load_program_memory(Rv16cm *cpu, const char *program_path)
{
    char line[512];
    unsigned long line_number = 0;
    unsigned long assignments = 0;
    FILE *program = fopen(program_path, "r");

    if (program == NULL)
    {
        fprintf(stderr, "Nao foi possivel abrir a memoria VHDL '%s'.\n",
                program_path);
        return 0;
    }

    while (fgets(line, sizeof(line), program) != NULL)
    {
        unsigned long first_address;
        unsigned long last_address;
        unsigned long value;
        unsigned long address;
        int parsed;
        char *content = trim_whitespace(line);

        ++line_number;
        if (*content == '\0' || strncmp(content, "--", 2) == 0)
        {
            continue;
        }

        parsed = parse_mif_assignment(content, &first_address, &last_address,
                                      &value);
        if (parsed == 0)
        {
            continue;
        }
        if (parsed < 0 || value > 0xFFFFUL)
        {
            fprintf(stderr, "Entrada MIF invalida na linha %lu de '%s'.\n",
                    line_number, program_path);
            fclose(program);
            return 0;
        }

        ++assignments;
        for (address = first_address;
             address <= last_address && address < RV16CM_MEMORY_WORDS;
             ++address)
        {
            cpu->memory[address] = (uint16_t)value;
        }
    }

    if (ferror(program))
    {
        fprintf(stderr, "Erro ao ler a memoria VHDL '%s'.\n", program_path);
        fclose(program);
        return 0;
    }
    fclose(program);

    if (assignments == 0)
    {
        fprintf(stderr, "A memoria MIF '%s' nao contem instrucoes validas.\n",
                program_path);
        return 0;
    }
    return 1;
}

static void get_control(Rv16cmState state, uint16_t instruction,
                        Rv16cmControl *control)
{
    int funct3 = (instruction >> 13) & 0x7;

    memset(control, 0, sizeof(*control));
    switch (state)
    {
    case STATE_FETCH:
        control->instruction_write = 1;
        control->result_source = 2;
        control->alu_source_b = 2;
        control->pc_write = 1;
        break;
    case STATE_DECODE:
        break;
    case STATE_MEMORY_ADDRESS:
        control->alu_source_a = 1;
        control->alu_source_b = 1;
        control->immediate_source = 1;
        break;
    case STATE_MEMORY_READ:
        control->address_source = 1;
        break;
    case STATE_MEMORY_WRITEBACK:
        control->result_source = 1;
        control->register_write = 1;
        break;
    case STATE_MEMORY_WRITE:
        control->address_source = 1;
        control->memory_write = 1;
        break;
    case STATE_EXECUTE_REGISTER:
        control->alu_source_a = 2;
        control->alu_control = funct3;
        break;
    case STATE_ALU_WRITEBACK:
        control->register_write = 1;
        break;
    case STATE_EXECUTE_IMMEDIATE:
        control->alu_source_a = 2;
        control->alu_source_b = 1;
        control->alu_control = funct3;
        break;
    case STATE_BRANCH:
        control->alu_source_a = 1;
        control->alu_source_b = 1;
        control->result_source = 2;
        control->immediate_source = 2;
        control->branch = 1;
        break;
    }
}

static Rv16cmState get_next_state(Rv16cmState state, uint16_t instruction)
{
    int op = instruction & 0x3;
    int funct3 = (instruction >> 13) & 0x7;

    switch (state)
    {
    case STATE_FETCH:
        return STATE_DECODE;
    case STATE_DECODE:
        if (op == 0)
        {
            return STATE_EXECUTE_REGISTER;
        }
        if (op == 1)
        {
            return STATE_EXECUTE_IMMEDIATE;
        }
        if (op == 2 && (funct3 == 0 || funct3 == 1))
        {
            return STATE_MEMORY_ADDRESS;
        }
        if (op == 3)
        {
            return STATE_BRANCH;
        }
        return STATE_FETCH;
    case STATE_MEMORY_ADDRESS:
        if (funct3 == 0)
        {
            return STATE_MEMORY_READ;
        }
        if (funct3 == 1)
        {
            return STATE_MEMORY_WRITE;
        }
        return STATE_FETCH;
    case STATE_MEMORY_READ:
        return STATE_MEMORY_WRITEBACK;
    case STATE_MEMORY_WRITEBACK:
    case STATE_MEMORY_WRITE:
    case STATE_ALU_WRITEBACK:
    case STATE_BRANCH:
        return STATE_FETCH;
    case STATE_EXECUTE_REGISTER:
    case STATE_EXECUTE_IMMEDIATE:
        return STATE_ALU_WRITEBACK;
    }
    return STATE_FETCH;
}

static uint16_t get_immediate(uint16_t instruction, int source)
{
    uint16_t immediate8 =
        (uint16_t)((((instruction >> 8) & 0x1F) << 3) |
                   ((instruction >> 2) & 0x7));

    if (source == 2)
    {
        return (uint16_t)((((instruction >> 5) & 0x7) << 8) |
                          (((instruction >> 8) & 0x1F) << 3) |
                          ((instruction >> 2) & 0x7));
    }
    if (source == 1 && (immediate8 & 0x80) != 0)
    {
        return (uint16_t)(immediate8 | 0xFF00);
    }
    return immediate8;
}

static uint16_t execute_alu(uint16_t a, uint16_t b, int control)
{
    uint16_t difference;

    switch (control)
    {
    case 0:
        return (uint16_t)(a + b);
    case 1:
        return (uint16_t)(a - b);
    case 2:
        return (uint16_t)(a & b);
    case 3:
        return (uint16_t)(a | b);
    case 5:
        difference = (uint16_t)(a - b);
        return (difference & 0x8000) != 0 ? 1 : 0;
    default:
        return 0;
    }
}

static uint16_t select_alu_a(const Rv16cm *cpu, int source)
{
    if (source == 1)
    {
        return 0;
    }
    if (source == 2)
    {
        return cpu->write_data;
    }
    return cpu->pc;
}

static uint16_t select_alu_b(const Rv16cm *cpu, int source,
                             const Rv16cmControl *control)
{
    if (source == 1)
    {
        return get_immediate(cpu->instruction, control->immediate_source);
    }
    if (source == 2)
    {
        return 2;
    }
    if (source == 0)
    {
        return cpu->operand_b;
    }
    return 0;
}

static uint16_t select_result(const Rv16cm *cpu, int source,
                              uint16_t alu_result)
{
    if (source == 1)
    {
        return cpu->data;
    }
    if (source == 2)
    {
        return alu_result;
    }
    if (source == 3)
    {
        return 0;
    }
    return cpu->alu_out;
}

static unsigned int get_memory_index(uint16_t address)
{
    return (unsigned int)((address >> 1) & 0x03FF);
}

static void clock_rv16cm(Rv16cm *cpu)
{
    Rv16cmControl control;
    Rv16cmControl falling_control;
    uint16_t alu_a;
    uint16_t alu_b;
    uint16_t alu_result;
    uint16_t result;
    uint16_t old_instruction = cpu->instruction;
    uint16_t next_pc;
    uint16_t next_instruction;
    uint16_t next_data;
    uint16_t next_write_data;
    uint16_t next_operand_b;
    uint16_t next_alu_out;
    uint16_t falling_alu_result;
    uint16_t falling_result;
    uint16_t falling_address;
    Rv16cmState next_state;
    unsigned int destination = (old_instruction >> 5) & 0x7;

    get_control(cpu->state, old_instruction, &control);
    alu_a = select_alu_a(cpu, control.alu_source_a);
    alu_b = select_alu_b(cpu, control.alu_source_b, &control);
    alu_result = execute_alu(alu_a, alu_b, control.alu_control);
    result = select_result(cpu, control.result_source, alu_result);

    next_pc = cpu->pc;
    if (control.pc_write || (control.branch && alu_result != 0))
    {
        next_pc = result;
    }
    next_instruction = control.instruction_write ?
                           cpu->read_data : cpu->instruction;
    next_data = cpu->read_data;
    next_write_data = cpu->registers[(old_instruction >> 5) & 0x7];
    next_operand_b = cpu->registers[(old_instruction >> 2) & 0x7];
    next_alu_out = alu_result;
    next_state = get_next_state(cpu->state, old_instruction);

    if (control.register_write)
    {
        cpu->registers[destination] = destination == 0 ? 0 : result;
    }
    cpu->pc = next_pc;
    cpu->instruction = next_instruction;
    cpu->data = next_data;
    cpu->write_data = next_write_data;
    cpu->operand_b = next_operand_b;
    cpu->alu_out = next_alu_out;
    cpu->state = next_state;

    get_control(cpu->state, cpu->instruction, &falling_control);
    alu_a = select_alu_a(cpu, falling_control.alu_source_a);
    alu_b = select_alu_b(cpu, falling_control.alu_source_b, &falling_control);
    falling_alu_result = execute_alu(alu_a, alu_b,
                                     falling_control.alu_control);
    falling_result = select_result(cpu, falling_control.result_source,
                                   falling_alu_result);
    falling_address = falling_control.address_source ?
                          falling_result : cpu->pc;

    if (falling_control.memory_write)
    {
        cpu->memory[get_memory_index(falling_address)] = cpu->write_data;
    }
    cpu->read_data = cpu->memory[get_memory_index(falling_address)];
    ++cpu->cycles;
}

int rv16cm_simulator_run(const char *program_path)
{
    Rv16cm cpu = { 0 };
    unsigned int fetched = 0;

    cpu.state = STATE_FETCH;
    if (!load_program_memory(&cpu, program_path))
    {
        return 1;
    }
    cpu.read_data = cpu.memory[0];

    printf("Simulador C do RV16Cm - programa: %s\n", program_path);
    printf("Executando ate %u buscas de instrucao (simulacao limitada).\n",
           RV16CM_FETCH_LIMIT);

    while (fetched < RV16CM_FETCH_LIMIT)
    {
        if (cpu.state == STATE_FETCH)
        {
            ++fetched;
            printf("FETCH %02u  PC=%04X  Instr=%04X\n",
                   fetched, cpu.pc, cpu.read_data);
        }
        clock_rv16cm(&cpu);
    }

    printf("Ciclos: %lu  PC final: %04X\n", cpu.cycles, cpu.pc);
    printf("Registradores:");
    {
        unsigned int index;
        for (index = 0; index < RV16CM_REGISTER_COUNT; ++index)
        {
            printf(" R%u=%04X", index, cpu.registers[index]);
        }
    }
    printf("\n");
    return 0;
}
