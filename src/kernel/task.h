#pragma once
#include <stdint.h>

typedef enum {
    TASK_READY,
    TASK_RUNNING,
    TASK_BLOCKED,
    TASK_DEAD
} TaskState;

typedef struct Task {
    uint32_t id;
    TaskState state;
    uint32_t esp; // saved ESP
    uint32_t *stack_base; // pointer to bottom of allocated task (for kfree later)
    uint32_t stack_size;
    void (*entry)();
    struct Task *next; // circular linked list
} Task;

Task *task_create(void (*entry)());
void task_destroy(Task *t);
void task_switch(uint32_t *old_esp, uint32_t new_esp);