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

void kernel_main(uint32_t e820_count, e820_entry_t* e820_map){
    idt_init();

    pmm_init(e820_map, e820_count);
    heap_init(0x200000, 4 * 1024 * 1024);

    vga_clear();
    __asm__ volatile ("sti"); // cpu now accept interrupts

    pit_init(100);

    floppy_init();
    if(fat12_init() != 0){
        kprintf("\nFAT12 init failed!");
        for(;;);
    }

    sched_init();

    shell_init();
    for(;;){
        shell_update();
    } // loop forever
}