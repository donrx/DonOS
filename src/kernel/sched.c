#include "sched.h"
#include "lib/kmalloc.h"
#include "lib/kprintf.h"

// current task
static Task* current = 0;

DonResult sched_init(){
    // wrap the current execution context (the kernel) into a task
    Task *idle = kmalloc(sizeof(Task));
    if (!idle){
        return DON_OOM;
    }
    idle->id = 0;
    idle->state = TASK_RUNNING;
    idle->stack_base = 0; // kernel stack, no kmalloc or kfree
    idle->stack_size = 0;
    idle->next = idle;
    idle->esp = 0;

    current = idle;
    return DON_OK;
}

void sched_add(Task *t){
    t->next = current->next;
    current->next = t;
}

void schedule(){
    if(!current) return;
    // walk until we found a READY task
    Task *next = current->next;
    Task *prev_node = current;
    while (next != current){
        if(next->state == TASK_DEAD){
            // unlink first
            prev_node->next = next->next;
            task_destroy(next);
            next = prev_node->next;
            continue;
        }
        if(next->state == TASK_READY) break;
        prev_node = next;
        next = prev_node->next;
    }

    // only 1 task is ready
    if (next == current) return;

    Task *prev = current;
    current = next;
    current->state = TASK_RUNNING;
    prev->state = TASK_READY;

    task_switch(&prev->esp, current->esp);
}

Task *sched_current(){
    return current;
}