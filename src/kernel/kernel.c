#include <stdint.h>
#include <stdarg.h>
#include "cpu/idt.h"
#include "shell.h"
#include "lib/kprintf.h"
#include "cpu/pmm.h"
#include "lib/kmalloc.h"
#include "video/vga.h"
#include "drivers/floppy.h"
#include "fs/fat12.h"
#include "cpu/paging.h"
#include "drivers/pit.h"
#include "sched.h"
#include "task.h"
#include "cpu/memory_map.h"

void task_a(){
    for(;;){
        for (volatile int i = 0; i < 500000; i++);
    }
}
void task_b(){
    for(;;){
        for (volatile int i = 0; i < 500000; i++);
    }
}

void kernel_main(uint32_t e820_count, e820_entry_t* e820_map){
    idt_init();

    pmm_init(e820_map, e820_count);
    heap_init(0x200000, 4 * 1024 * 1024);

    pit_init(100);

    vga_clear();

    floppy_init();
    if(fat12_init() != 0){
        kprintf("\nFAT12 init failed!");
        for(;;);
    }

    sched_init();
    // sched_add(task_create(task_a));
    // sched_add(task_create(task_b));

    shell_init();
    for(;;){
        shell_update();
    } // loop forever
}