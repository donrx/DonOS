#pragma once
#include <stdint.h>

#define KEY_UP 0x80
#define KEY_DOWN 0x81
#define KEY_LEFT 0x82
#define KEY_RIGHT 0x83

int keyboard_getchar();
void keyboard_handle(uint8_t scan);

extern uint8_t kb_shift;
extern uint8_t kb_ctrl;
extern uint8_t kb_caps;