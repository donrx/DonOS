#include "task.h"
#include "lib/kmalloc.h"
#include "sched.h"
#include "lib/kprintf.h"

#define TASK_STACK_SIZE (16 * 1024)

static uint32_t next_id = 1;

static void task_trampoline(){
    __asm__ volatile("sti");
    Task *t = sched_current();
    t->entry();
    t->state = TASK_DEAD;
    schedule();
}

Task *task_create(void (*entry)()){
    Task *t = (Task *)kmalloc(sizeof(Task));
    t->id = next_id++;
    t->state = TASK_READY;
    t->stack_size = TASK_STACK_SIZE;
    t->stack_base = (uint32_t*)kmalloc(TASK_STACK_SIZE);
    if(!t->stack_base){
        kprintf("\ntask_create: OOM (stack)");
        kfree(t);
        return 0;
    }
    t->entry = entry;
    t->next = 0;

    // point esp at top of the stack, then push a fake initial frame so the first context switch lands in entry()
    uint32_t *sp = (uint32_t*)((uint8_t*)t->stack_base + TASK_STACK_SIZE);

    *--sp = (uint32_t) task_trampoline; // return address
    for(int i = 0; i < 4; i++){
        *--sp = 0;
    }

    t->esp = (uint32_t)sp; // now point on top of the frame

    return t;
}

void task_destroy(Task *t){
    // free stack first
    kfree(t->stack_base);
    kfree(t);
}