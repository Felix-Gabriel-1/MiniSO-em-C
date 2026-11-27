#ifndef MINISO_USER_MODE_H
#define MINISO_USER_MODE_H

void user_mode_initialize(void);
void user_mode_set_kernel_stack(unsigned int stack_top);

#endif
