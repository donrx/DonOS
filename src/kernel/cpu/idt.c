#include "cpu/idt.h"
#include "lib/io.h"

// extern ISR/IRQ stubs from isr.asm
extern void isr0();  extern void isr1();  extern void isr2();
extern void isr3();  extern void isr4();  extern void isr5();
extern void isr6();  extern void isr7();  extern void isr8();
extern void isr9();  extern void isr10(); extern void isr11();
extern void isr12(); extern void isr13(); extern void isr14();
extern void isr15(); extern void isr16(); extern void isr17();
extern void irq0();  extern void irq1(); extern void irq6();

// IDT entry (the cpu reads this when a interrupt fires)
typedef struct {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t zero;
    uint8_t type_attr;
    uint16_t offset_high;
} __attribute__((packed)) IdtEntry;

// IDT pointer (where the IDT start and how big it is)
typedef struct {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed)) IdtPtr;

static IdtEntry idt[256];
static IdtPtr idt_ptr;

static void idt_set(uint8_t n, uint32_t handler){
    idt[n].offset_low = handler & 0xFFFF;
    idt[n].selector = 0x08; // code segment defined in main.asm
    idt[n].zero = 0;
    // type_attr is a packed flags byte:
    /*
        bit 7 = 1: means present (segment is valid)
        bit 6-5 = 00: ring 0 (kernel only)
        bit 4 = 0: storage segment = 0 for interrupt gates
        bit 3-0: 1110: gate type = 32-bit interrupt gate
    */
    idt[n].type_attr = 0b10001110;
    idt[n].offset_high = (handler >> 16) & 0xFFFF;
}

#define PIC1_CMD 0x20
#define PIC1_DATA 0x21
#define PIC2_CMD 0xA0
#define PIC2_DATA 0xA1

// Remap interrupt so it doesnt interfere with the cpu exceptions
void pic_remap(){
    // ICW means initialization command words, this is used to remap the PICs
    // ICW1: start init
    outb(PIC1_CMD, 0x11); io_wait(); // tell master
    outb(PIC2_CMD, 0x11); io_wait(); // tell slave

    // ICW2: set the vector offset (remap)
    outb(PIC1_DATA, 0x20); // master IRQ0 -> INT 0x20
    outb(PIC2_DATA, 0x28); // slave IRQ8 -> INT 0x28

    // ICW 3: describe the cascade writing
    outb(PIC1_DATA, 0x04); // tell master slave is on IRQ2 (bit 2 = 0b0000100)
    outb(PIC2_DATA, 0x02); // tell slave its cascade identity is 2

    // ICW 4: set mode
    outb(PIC1_DATA, 0x01); // master: 8086 mode
    outb(PIC2_DATA, 0x01); // slave: 8086 mode

    // mask all IRQ for now
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}

void idt_init(){
    idt_ptr.limit = sizeof(idt) - 1; // size of idt
    idt_ptr.base = (uint32_t)&idt; // where it start

    pic_remap();

    // Set handler for exceptions
    idt_set(0,  (uint32_t)isr0);  idt_set(1,  (uint32_t)isr1);
    idt_set(2,  (uint32_t)isr2);  idt_set(3,  (uint32_t)isr3);
    idt_set(4,  (uint32_t)isr4);  idt_set(5,  (uint32_t)isr5);
    idt_set(6,  (uint32_t)isr6);  idt_set(7,  (uint32_t)isr7);
    idt_set(8,  (uint32_t)isr8);  idt_set(9,  (uint32_t)isr9);
    idt_set(10, (uint32_t)isr10); idt_set(11, (uint32_t)isr11);
    idt_set(12, (uint32_t)isr12); idt_set(13, (uint32_t)isr13);
    idt_set(14, (uint32_t)isr14); idt_set(15, (uint32_t)isr15);
    idt_set(16, (uint32_t)isr16); idt_set(17, (uint32_t)isr17);

    idt_set(0x20, (uint32_t)irq0); // timer
    idt_set(0x21, (uint32_t)irq1); // keyboard
    idt_set(0x26, (uint32_t)irq6); // floppy

    __asm__ volatile ("lidt %0" : : "m"(idt_ptr)); // give the cpu the idt

    outb(PIC1_DATA, 0b10111100); // irq 1 unmasked for keyboard and pic timer and floppy
    __asm__ volatile ("sti"); // cpu now accept interrupts
}