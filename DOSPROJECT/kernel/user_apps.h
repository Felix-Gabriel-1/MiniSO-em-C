#ifndef MINISO_USER_APPS_H
#define MINISO_USER_APPS_H

#include "storage.h"
#include "gui_platform.h"
#include "user_app_abi.h"

int user_apps_initialize(void);
unsigned int user_apps_program_directory(void);
unsigned int user_apps_install_directory(void);
int user_apps_list(unsigned int directory, MinisoFsEntry *entries,
                   unsigned int capacity, unsigned int *count);
int user_apps_install(const char *name);
int user_apps_spawn(const char *name);
unsigned int user_apps_memory_bytes(unsigned int pid);
void user_apps_reap(void);
void user_apps_kill(unsigned int pid);
int user_apps_schedule_active(void);
unsigned int *user_apps_schedule(unsigned int *interrupted_stack);
unsigned int user_apps_syscall(unsigned int *register_frame);
void user_apps_fault(unsigned int vector, unsigned int instruction_pointer);
void user_apps_post_key(unsigned int pid, const GuiKeyEvent *key);
void user_apps_post_mouse(unsigned int pid, int x, int y);

#endif
