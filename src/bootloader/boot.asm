org 0x7C00
bits 16


%define ENDL 0x0D, 0x0A

; jump over disk format info
jmp short main
nop

;
; BPB
;

bpb_oem: db 'DONOS   '
bpb_bytes_per_sector: dw 512 ; Size of a sector in a floppy disk
bpb_sectors_per_cluster: db 1 ; Also for floppy
bpb_reserved_sectors: dw 18 ; Sector 0  and 1 (stage 2) is our bootloader
bpb_fat_count: db 2 ; Numbers of FAT tables, 2 for a backup
bpb_dir_entries_count: dw 0E0h ; Maximum file count for FAT12
bpb_total_sectors: dw 2880 ; Also for floppy
bpb_media_descriptor_type: db 0F0h ; What kind of storage, this mean a 3.5 inch floppy
bpb_sectors_per_fat: dw 9 ; Size of a FAT table
bpb_sectors_per_track: dw 18 ; How many sectors are in 1 track of the floppy
bpb_heads: dw 2 ; How many read/write head the floppy have
bpb_hidden_sectors: dd 0 ; Where does the partition begin
bpb_large_sector_count: dd 0 ; Use this instead of bpb_total_sectors if the disk is larger than 65535 sectors

;
; EBR
;

ebr_drive_number: db 0 
db 0 ; Just a padding
ebr_signature: db 29h ; It means this disk has a valid EBR
ebr_volume_id: db 00h, 00h, 00h, 00h ; Disk indentifier
ebr_volume_label: db 'DONOS      ' ; Disk's Name
ebr_system_id: db 'FAT12   '

main:
    ; setup data segments
    mov ax, 0  ; set ds, es to 0
    mov ds, ax
    mov es, ax

    ; setup stack
    mov ss, ax
    mov sp, 0x7C00 ; stack grown downwards from os

    ; save drive number BIOS gave us
    mov [ebr_drive_number], dl 

    ; print loading message
    mov si, .msg_loading
    call print

    ; load stage 2 to 0x7E00
    mov ax, 1 ; sector right after bootloader
    mov cl, 1 ; 1 sector for now
    mov dl, [ebr_drive_number]
    mov bx, 0x7E00
    call disk_read
    jc disk_error

    jmp 0x0000:0x7E00

.msg_loading: db 'Loading...', ENDL, 0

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
    pusha ; Save all registers

    mov di, 3 ; Retry counter (3 attempts)

.retry:
    pusha ; Save state for this attempt

    call lba_to_chs ; Sets CH, CL to column and DH to head

    mov al, [bp-4] ; Get original sector count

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

halt:
    jmp halt

times 510-($-$$) db 0
dw 0AA55h