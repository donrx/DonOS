org 0x7E00
bits 16


%define ENDL 0x0D, 0x0A

fat_buffer equ 0x8000 + (14 * 512) ; right after root dir (14 sectors * 512)
kernel_load_seg equ 0x2000 ; where kernel loads (segment)
kernel_load_off equ 0x0000 ; offset

bpb_oem                  equ 0x7C03
bpb_bytes_per_sector     equ 0x7C0B
bpb_sectors_per_cluster  equ 0x7C0D
bpb_reserved_sectors     equ 0x7C0E
bpb_fat_count            equ 0x7C10
bpb_dir_entries_count    equ 0x7C11
bpb_total_sectors        equ 0x7C13
bpb_media_descriptor     equ 0x7C15
bpb_sectors_per_fat      equ 0x7C16
bpb_sectors_per_track    equ 0x7C18
bpb_heads                equ 0x7C1A
bpb_hidden_sectors       equ 0x7C1C
bpb_large_sector_count   equ 0x7C20

; EBR
ebr_drive_number         equ 0x7C24

; entry point
main:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00

    mov si, .msg_stage2
    call print

    mov [ebr_drive_number], dl ; save drive number from stage 1

    call root_dir_start

    ; load root dir at 0x8000
    mov ax, [root_dir_lba]
    mov cl, [root_dir_size]
    mov dl, [ebr_drive_number]
    mov bx, 0x8000
    call disk_read
    jc disk_error

    call find_kernel
    jc kernel_not_found

    call load_fat
    call load_kernel

    mov dl, [ebr_drive_number] ; Save drive number
    jmp kernel_load_seg:kernel_load_off

.msg_stage2: db 'STAGE2', ENDL, 0

;
; Variables
;
root_dir_lba: dw 0
root_dir_size: dw 0
kernel_cluster: dw 0
data_start_lba: dw 0


;
;
; DISK FUNCTIONS
;
;


;
; Disk read
; Parameters:
;   ax = LBA address
;   cl = number of sectors to read
;   dl = drive number (0x00 for floppy)
;   es:bx = destination
; Returns:
;   CF = 0 success, 1 failure
;
disk_read:  
    push bp
    mov bp, sp
    push cx
    pusha ; Save all registers

    mov di, 3 ; Retry counter (3 attempts)

.retry:
    pusha ; Save state for this attempt

    call lba_to_chs ; Sets CH, CL to column and DH to head

    mov al, [bp - 2] ; Get original sector count

    mov ah, 0x02 ; BIOS read command
    int 0x13 ; Call BIOS

    jnc .success ; If success

    ; If failure
    call disk_reset
    popa ; Restore registers
    dec di ; Decrease attempt counter
    jnz .retry

    jmp .fail ; If out of attempt then fail

.success:
    popa ; Restore registers
    popa ; Restore registers before disk_read

    ; Clean up stack frame
    mov sp, bp
    pop bp

    ; Clear carry
    clc

    ret

.fail:
    popa ; Restore registers
    popa ; Restore registers before disk_read

    ; Clean up stack frame
    mov sp, bp
    pop bp

    stc ; Set carry (Error)

    ret

;
; LBA to CHS
; Parameters:
;   ax = LBA address
; Returns:
;   ch = cylinder (low 8 bits)
;   cl = sector (0 - 5 bits) + cylinder high 2 bits (6 - 7)
;   dh = head
;
lba_to_chs:
    push ax
    push dx

    ; sector = (LBA % bpb_sectors_per_track) + 1
    xor dx, dx ; clear dx
    div word [bpb_sectors_per_track] ; ax = LBA / bpb_sectors_per_track, dx = LBA % bpb_sectors_per_track
    inc dx ; sectors start at 1
    mov cx, dx ; cl = sector number

    ; head = (LBA / sectors_per_track) % heads
    xor dx, dx ; clear dx
    div word [bpb_heads] ; ax = cylinder, dx = head

    ; BIOS expect dh = head, dl = drive
    mov dh, dl ; dh = head

    ; pack cylinder into ch and top 2 bits of cl
    ; cylinder is 10 bits: low 8 go into ch, high 2 go into bits 7-6 of cl
    mov ch, al
    shl ah, 6
    or cl, ah

    ; restore registers
    pop ax
    mov dl, al
    pop ax

    ret

;
; Disk reset
; Parameters:
;   dl = drive number
; Returns:
;   CF = 0 success, 1 failure
; Side effects: jump to disk_error if reset fails
;
disk_reset:
    pusha ; Save registers
    mov ah, 0x00 ; Command for disk reset
    int 0x13
    popa
    ret

disk_error:
    mov si, .disk_error_msg 
    call print
    jmp halt

.disk_error_msg: db 'Disk error!', ENDL, 0


;
; KERNEL LOADING
;


;
; Calculate the root directory LBA
; Return:
;   [root_dir_lba] = reserved_sectors + (fat_count * sectors_per_fat)
;   [root_dir_size] = (dir_entries_count * 32) / bytes_per_sector
;

root_dir_start:
    push ax
    push bx

    ; Calculate the starting address
    mov ax, [bpb_sectors_per_fat]
    mov bl, [bpb_fat_count]
    xor bh, bh 
    mul bx ; ax = fat_count * sectors_per_fat
    add ax, [bpb_reserved_sectors] ; ax = first root dir sector

    mov [root_dir_lba], ax

    ; Calculate the size
    mov ax, [bpb_dir_entries_count]
    shl ax, 5 ; multiply by 32 (entry size)
    xor dx, dx
    div word [bpb_bytes_per_sector] ; ax = ax / bpb_bytes_per_sector
    mov [root_dir_size], ax

    pop bx
    pop ax
    
    ret

;
; Find kernel (KERNEL.BIN)
; Assumes root dir is loaded at 0x7E00
; Returns:
;   CF = 0 found, ax = first cluster
;   Cf = 1 not found
;

find_kernel:
    push bx
    push cx
    push di
    push si

    mov bx, 0x8000 ; start of root dir
    mov cx, [bpb_dir_entries_count] ; number of entries to check

.loop:
    mov di, bx
    mov si, .kernel_name
    push cx
    mov cx, 11 ; compare 11 bytes
    repe cmpsb ; compare si vs di
    pop cx
    je .found 

    add bx, 32 ; next entry (each is 32 bytes)
    loop .loop

    ; not found
    stc ; set CF to 1
    jmp .done 

.found:
    mov ax, [bx + 26] ; first cluster at offset 26
    mov [kernel_cluster], ax ; save it
    clc ; set CF to 0

.done:
    pop si 
    pop di 
    pop cx 
    pop bx
    ret

.kernel_name: db 'KERNEL  BIN'

kernel_not_found:
    mov si, .msg_not_found
    call print
    jmp halt

.msg_not_found: db 'kernel.bin not found!', ENDL, 0


;
; Print
; Parameters:
;   si = pointer to null-terminated string
; Returns:
;   nothing
print:
    push ax
    push bx
    push si

.loop:
    lodsb ; load byte at [si] into al, advance si
    test al, al ; is it null?
    jz .done ; if yes then done

    mov ah, 0x0E ; BIOS type command
    mov bh, 0 ; page number
    int 0x10 ; print character in al

    jmp .loop
.done:
    pop si 
    pop bx 
    pop ax
    ret

; 
; Load FAT into memory
;
load_fat:
    push ax
    push bx
    push cx
    push dx

    mov ax, [bpb_reserved_sectors] ; FAT start after reserved sectors
    mov cl, [bpb_sectors_per_fat] ; size
    mov dl, [ebr_drive_number]
    mov bx, fat_buffer
    call disk_read
    jc disk_error 

    pop dx 
    pop cx 
    pop bx
    pop ax

    ret

;
; Get next cluster
; Parameters: 
;   ax = current cluster
; Returns:
;   ax = next cluster
;
next_cluster:
    push bx
    push cx
    push dx

    mov cx, ax
    shr ax, 1 ; ax = cluster / 2
    add ax, cx ; ax = cluster * 1.5

    mov bx, fat_buffer
    add bx, ax ; bx = fat_buffer + offset
    mov ax, [bx] ; read 2 bytes (FAT12 entries straddle bytes)

    test cx, 1 ; was original cluster odd or even
    jz .even

.odd:
    shr ax, 4 ; use high 12 bits
    jmp .done

.even: 
    and ax, 0x0FFF ; use low 12 bits
.done:
    pop dx
    pop cx
    pop bx
    ret

;
; Load kernel into memory
; Parameters:
;   kernel_cluster = first cluster
;
load_kernel:
    pusha

    ; calculate data region start
    ; data_start = root_dir_lba + root_dir_size
    mov ax, [root_dir_lba]
    add ax, [root_dir_size]
    mov [data_start_lba], ax

    ; set up destination
    mov ax, kernel_load_seg ; segment
    mov es, ax
    mov bx, kernel_load_off ; offset

    mov ax, [kernel_cluster] ; start with first cluster

.loop:
    cmp ax, 0x0FF8 ; end of chain?
    jae .done 

    ; convert cluster to LBA
    push ax 
    sub ax, 2 ; cluster start at offset 2
    movzx cx, byte [bpb_sectors_per_cluster]
    mul cx ; ax = (cluster - 2) * sectors_per_cluster
    add ax, [data_start_lba] ; actual lba

    ; read cluster
    mov cl, [bpb_sectors_per_cluster]
    mov dl, [ebr_drive_number]
    call disk_read
    jc disk_error

    ; advance buffer
    movzx dx, byte [bpb_sectors_per_cluster]
    imul dx, [bpb_bytes_per_sector] ; dx = bytes per cluster
    add bx, dx ; move buffer forward

    ; get next cluster
    pop ax
    call next_cluster
    jmp .loop

.done:
    popa
    ret

halt:
    jmp halt