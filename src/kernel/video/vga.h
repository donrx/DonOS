#pragma once
#include <stdint.h>
#include <stdarg.h>

#define VGA_WIDTH 80
#define VGA_HEIGHT 25

void vga_clear();
void update_cursor(uint16_t pos);
void set_cursor(uint8_t x, uint8_t y);
uint16_t get_cursor_idx();
void get_cursor_pos(uint8_t* x, uint8_t* y);
void put_char(char c, uint8_t color);
char get_char(uint16_t pos);
void vga_copy(uint16_t dst, uint16_t src, uint16_t count);
void vga_scroll_view(int delta);