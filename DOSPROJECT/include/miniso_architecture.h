#ifndef MINISO_ARCHITECTURE_H
#define MINISO_ARCHITECTURE_H

typedef enum
{
    MINISO_STARTUP_ERROR = -1,
    MINISO_STARTUP_WINDOWS = 0,
    MINISO_STARTUP_VHDL = 1
} MinisoStartupResult;

MinisoStartupResult miniso_run_selected_architecture(void);

#endif
