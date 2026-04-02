#include "cpu/isr.h"
#include "lib/io.h"
#include "lib/kprintf.h"
#include "drivers/keyboard.h"
#include "drivers/floppy.h"
#include "drivers/pit.h"
#include "sched.h"

void isr_handler(Registers* r){
    if (r->int_no == 14){ // Page fault 
        uint32_t faulting_addr;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(faulting_addr));
        // error_code bits: 0=present, 1=write, 2=user
        kprintf("\nPAGE FAULT at 0x%x | present=%d write=%d user=%d\n",
            faulting_addr,
            r->error_code & 0x1,
            (r->error_code >> 1) & 0x1,
            (r->error_code >> 2) & 0x1
        );

        kprintf("\nEAX=%x  EBX=%x  ECX=%x  EDX=%x",
            r->eax, r->ebx, r->ecx, r->edx);
        kprintf("\nESI=%x  EDI=%x  EBP=%x  ESP=%x",
            r->esi, r->edi, r->ebp, r->esp);
        kprintf("\nEIP=%x  CS=%x  EFLAGS=%x",
            r->eip, r->cs, r->elflags);

        uint32_t* sp = (uint32_t*)r->esp;
        kprintf("\nStack:");
        for(int i = 0; i < 8; i++){
            kprintf("\n  [esp+%d] = %x", i*4, sp[i]);
        }
    }

    if (r->int_no < 32){ // if interupt number is smaller than 32 (exception)
        kprintf("\nEXCEPTION %d err=%x eip=%x\n", r->int_no, r->error_code, r->eip); // print exception
        for (;;); // loop forever
    }

    if (r->int_no == 0x20){
        pit_tick();
        outb(0x20, 0x20); // EOI
        __asm__ volatile("cli");
        schedule();
        __asm__ volatile("sti");
    }

    // keyboard
    if (r->int_no == 0x21){
        uint8_t scan = inb(0x60);
        keyboard_handle(scan);
    }

    // floppy
    if (r->int_no == 0x26){
        floppy_irq_fired = 1;
    }

    // only hardwares need EOI
    if (r->int_no >= 0x20 && r->int_no <= 0x2F){
        if (r->int_no >= 0x28){
            outb(0xA0, 0x20); // IRQ8-15 came through slave PIC, acknowledge it first
        }
        if (r->int_no != 0x20)
            outb(0x20, 0x20); // always acknowledge master PIC
    }
}