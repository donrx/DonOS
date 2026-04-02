bits 32

; ISR with no error code, the cpu doesnt push, so we push a dummy one
%macro ISR_NOERR 1
global isr%1
isr%1:
    push dword 0 ; dummy error code
    push dword %1 ; interrupt number
    jmp isr_common
%endmacro

; ISR with error code, the cpu pushs
%macro ISR_ERR 1
global isr%1
isr%1:
    push dword %1 ; interrupt number
    jmp isr_common
%endmacro

; hardware interrupts, remapped to 0x20+
%macro IRQ 2
global irq%1
irq%1:
    push dword 0 ; dummy error code
    push dword %2 ; interrupt number
    jmp isr_common
%endmacro

; CPU exceptions
ISR_NOERR 0     ; divide by zero
ISR_NOERR 1     ; debug
ISR_NOERR 2     ; non-maskable interrupt
ISR_NOERR 3     ; breakpoint
ISR_NOERR 4     ; overflow
ISR_NOERR 5     ; bound range exceeded
ISR_NOERR 6     ; invalid opcode
ISR_NOERR 7     ; device not available
ISR_ERR   8     ; double fault
ISR_NOERR 9     ; coprocessor segment overrun
ISR_ERR   10    ; invalid TSS
ISR_ERR   11    ; segment not present
ISR_ERR   12    ; stack-segment fault
ISR_ERR   13    ; general protection fault
ISR_ERR   14    ; page fault
ISR_NOERR 15    ; reserved
ISR_NOERR 16    ; x87 floating point
ISR_ERR   17    ; alignment check

; IRQs (hardware interrupts from PIC)
IRQ 0, 0x20     ; timer
IRQ 1, 0x21     ; keyboard
IRQ 2, 0x22
IRQ 3, 0x23
IRQ 4, 0x24
IRQ 5, 0x25
IRQ 6, 0x26
IRQ 7, 0x27
IRQ 8, 0x28
IRQ 9, 0x29
IRQ 10, 0x2A
IRQ 11, 0x2B
IRQ 12, 0x2C
IRQ 13, 0x2D
IRQ 14, 0x2E
IRQ 15, 0x2F

extern isr_handler ; defined in isr.c

isr_common:
    pusha

    ; push segment registers
    push ds
    push es 
    push fs 
    push gs 

    ; load kernel data segment into all segment registers
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    push esp ; pass pointer to stack as Registers* agrument to isr_handler

    call isr_handler

    add esp, 4 ; pop the esp agrument

    ; restore segment registers
    pop gs 
    pop fs 
    pop es 
    pop ds 

    popa

    add esp, 8; pop int_no and error_code

    iret ; pop something idk bruh
