bits 16
global main

%define ENDL 0x0D, 0x0A

E820_COUNT equ 0x0500
E820_MAP equ 0x0504

main:
    cli
    ; setup data segments
    mov ax, 0x2000  ; set ds, es to 0
    mov ds, ax
    mov es, ax

    ; setup stack
    xor ax, ax
    mov ss, ax
    mov sp, 0x7c00

    call load_e820 ; get the memory map

    cli ; disable interrupts

    xor ax, ax
    mov ds, ax ; zero ds

    a32 lgdt [gdt_descriptor] ; load GDT register, a32 = 32-bit address size

    ;mov ax, 0x0013 ; VGA mode 13h: 320x200, 8-bit colors
    ;int 0x10 ; Call BIOS video interrupt

    ; set PE (bit 0) to 1 (enable protected mode), you cant or a control register directly
    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp dword 0x08:pm_entry ; 0x08 is the code segment selector, jump to pm_entry

.msg_ok: db 'OK', ENDL, 0

load_e820:
    push es
    push ds
    xor ax, ax
    mov es, ax ; es = 0, so ES:DI is physical addr
    mov ds, ax;
    mov di, E820_MAP ; BIOS writes result here
    xor ebx, ebx ; ebx = 0 means "start from beggining"
    xor bp, bp ; bp = 0 
.next:
    mov eax, 0xE820 ; function number
    mov ecx, 24 ; how many bytes we want per entry
    mov edx, 0x534D4150 ; "SMAP" in ASCII
    int 0x15 ; call bios
    jc .done ; nah i quit commenting
    cmp eax, 0x534D4150
    jne .done
    cmp ecx, 20
    jl .skip
    mov ecx, [es:di+8]
    or ecx, [es:di+12]
    jz .skip
    inc bp
    add di, 24
.skip:
    test ebx, ebx
    jnz .next
.done:
    mov [E820_COUNT], bp 
    pop ds
    pop es 
    ret

;
; GDT (Global descriptor table)
;

gdt_start:

; descriptor 0, selector 0x00
gdt_null:
    dq 0 ; must be 0 (null)

; descriptor 1, selector 0x08
gdt_code:
    dw 0xFFFF ; bytes 0-1: limit (size)
    dw 0x0000 ; bytes 2-3: base (starting addr) 0-15
    db 0x00 ; bytes 4: also base 16-23

    ;
    ; Byte 5: access byte:
    ;
    ; bit 7: P(Present): must be 1 (valid), if set to 0 will make the CPU fault if anything tries to use it
    ; bits 6-5: DPL(Descriptor privilege level): ring level of the segment
    ; bit 4: S(Descriptor type): 1 -> code or data segment, 0 -> system segment
    ; bit 3: E(Executable): 1 -> can be execute, 0 -> cant
    ; bit 2: DC(Direction/Conforming): Means different based on E:
    ;   Data segment: Direction bit, 0 -> grow up (normal), 1 -> grows down
    ;   Code segment: Conforming bit, 0 -> can only be call from the same ring, 1 -> can be call from this or lower ring
    ; bit 1: RW(Readable/Writeable): Also depends on E:
    ;   Data segment: 0 = read only, 1 = read/write
    ;   Code segment: 0 = execute only, 1 = can also read segment as data
    ; bit 0: A(Accessed): The CPU sets this to 1 when you load it into a segment register.
    ;                     It is useful to set to 0 to track which segments are in use
    db 10011010b

    ;
    ; Byte 6: flags + limit
    ;
    ; Flags (bit 7-4):
    ;   G(Granularity) (bit 7): Controls the unit of the limit value
    ;       0: limit is in bytes -> max segment size is 1MB
    ;       1: limit is in 4KB pages -> max segment size is 4GB
    ;   DB(Default operation size) (bit 6):
    ;       0: 16-bit segment (like real mode)
    ;       1: 32-bit segment (default operand and address size is 32 bit)
    ;   L(Long mode) (bit 5)
    ;       1: 64-bit code segment. If you set this, DB must be 0
    ;       0: always for 32-bit PM
    ;   bit 4 is reversed (always 0)
    ;
    ; Low nibble (bit 3 - 0) (16:19): a 20 bit value split into two places in the descriptor
    ;
    db 11001111b
    db 0x00

; descriptor 2 - selector 0x10
; same as descriptor 1, just E
gdt_data:
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 10010010b  ; E = 0 for data
    db 11001111b
    db 0x0

gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1 ; size
    dd gdt_start ; address

bits 32

pm_entry:
    ; 0x10 is the byte offset of gdt_data, this make the cpu make this the description of the segment
    mov ax, 0x10 
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov esp, 0x90000 ; esp grows downward from here

    ; zero BSS
    extern __bss_start
    extern __bss_end
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi 
    xor eax, eax
    rep stosd

    ; call paging_init() to set up identiry mapping and enable paging
    extern paging_init
    call paging_init

    ; call main function in c
    extern kernel_main

    ; push memory map results
    push dword E820_MAP
    push dword [E820_COUNT]
    call kernel_main

.halt:
    jmp .halt