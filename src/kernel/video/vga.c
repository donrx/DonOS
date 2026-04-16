#include "vga.h"
#include "lib/io.h"
#include "lib/string.h"
#include "lib/kprintf.h"

#define VGA_BUFFER ((uint16_t*)0xB8000)
#define BUF_CELLS (32768 / sizeof(uint16_t))
#define BUF_HEIGHT (BUF_CELLS / VGA_WIDTH)

static uint8_t cursor_x = 0;
static uint8_t cursor_y = 0;

static uint16_t buf_start = 0;
static int16_t view_delta;
static uint16_t rows_written = VGA_HEIGHT;

static inline uint16_t abs_row(uint8_t vy){
    return (buf_start + vy) % BUF_HEIGHT;
}

static void set_start_addr(uint16_t cell_off){
    outb(0x3D4, 0x0C);
    outb(0x3D5, (cell_off >> 8) & 0xFF);
    outb(0x3D4, 0x0D);
    outb(0x3D5, cell_off & 0xFF);
}

static void clear_abs_row(uint16_t r){
    uint16_t base = r * VGA_WIDTH;
    for (uint8_t x = 0; x < VGA_WIDTH; x++){
        VGA_BUFFER[base + x] = (uint16_t)' ' | ((uint16_t)0x0F << 8);
    }
}

static void scroll(){
    if(rows_written < BUF_HEIGHT) rows_written++;
    buf_start = (buf_start + 1) % BUF_HEIGHT;
    clear_abs_row((buf_start + VGA_HEIGHT - 1) % BUF_HEIGHT);
    view_delta = 0;
    set_start_addr(buf_start * VGA_WIDTH);
    cursor_y = VGA_HEIGHT - 1;
}

void vga_scroll_view(int delta){
    view_delta += delta;
    if(view_delta > 0) view_delta = 0;
    int16_t max_back = -(int16_t)(rows_written - VGA_HEIGHT);
    if(view_delta < max_back) view_delta = max_back;
    uint16_t vs = (buf_start + BUF_HEIGHT + view_delta) % BUF_HEIGHT;
    set_start_addr((uint32_t)vs * VGA_WIDTH); // it page fault after this function, but gdb doesnt step in the function, it just step over even tough i did step in
}

// update the hardware vga text cursor
void update_cursor(uint16_t pos){
    outb(0x3D4, 0x0F); // tell the vga controller to write the low byte of the cursor pos
    outb(0x3D5, pos & 0xFF); // write the low byte
    // do it again for the high byte
    outb(0x3D4, 0x0E);
    outb(0x3D5, (pos >> 8) & 0xFF);
}

void set_cursor(uint8_t x, uint8_t y){
    cursor_x = x;
    cursor_y = y;
}

uint16_t get_cursor_idx(){
    return cursor_y * VGA_WIDTH + cursor_x;
}

void get_cursor_pos(uint8_t* x, uint8_t* y){
    *x = cursor_x;
    *y = cursor_y;
}

void vga_clear(){
    buf_start = 0;
    for(uint16_t i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++){
        VGA_BUFFER[i] = (uint16_t)' ' | ((uint16_t)0x0F << 8);
    }
    view_delta = 0;
    set_start_addr(0);
    cursor_x = cursor_y = 0;
    update_cursor(0);
}

void put_char(char c, uint8_t color) {
    uint16_t ar = abs_row(cursor_y);
    switch (c) {
        case '\n':
            cursor_x = 0;
            cursor_y++;
            break;
        case '\b':
            if (cursor_x > 0) cursor_x--;
            else if (cursor_y > 0) {
                cursor_y--;
                cursor_x = VGA_WIDTH - 1;
            }
            ar = abs_row(cursor_y);
            VGA_BUFFER[ar * VGA_WIDTH + cursor_x] = (uint16_t)' ' | ((uint16_t)color << 8);
            break;
        case '\r':
            for (uint8_t x = 0; x < VGA_WIDTH; x++){
                VGA_BUFFER[ar * VGA_WIDTH + x] = (uint16_t)' ' | ((uint16_t)0x0F << 8);
            }
            cursor_x = 0;
            break;
        default:
            VGA_BUFFER[ar * VGA_WIDTH + cursor_x] = (uint16_t)c | ((uint16_t)color << 8);
            cursor_x++;
            if (cursor_x >= VGA_WIDTH) {
                cursor_x = 0;
                cursor_y++;
            }
            break;
    }
    if (cursor_y >= VGA_HEIGHT) {
        scroll();
        cursor_y = VGA_HEIGHT - 1;
    }
    update_cursor(abs_row(cursor_y) * VGA_WIDTH + cursor_x);
}

char get_char(uint16_t pos){
    return VGA_BUFFER[pos];
}

void vga_copy(uint16_t dst, uint16_t src, uint16_t count){
    memcpy(
        VGA_BUFFER + dst,
        VGA_BUFFER + src,
        count * sizeof(uint16_t)
    );
}