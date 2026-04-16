#include "keyboard.h"
#include "lib/kprintf.h"

static const char unshifted[128] = {
/*00*/  0,    0,   '1', '2', '3', '4', '5', '6', '7', '8',
/*0A*/  '9', '0', '-', '=', '\b', '\t',
/*10*/  'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
/*1D*/  0,                          /* L-Ctrl (tracked below) */
/*1E*/  'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
/*2A*/  0,                          /* L-Shift */
/*2B*/  '\\',
/*2C*/  'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/',
/*36*/  0,                          /* R-Shift */
/*37*/  '*',
/*38*/  0,                          /* L-Alt */
/*39*/  ' ',
/*3A*/  0,                          /* Caps Lock */
};

static const char shifted[128] = {
/*00*/  0,    0,   '!', '@', '#', '$', '%', '^', '&', '*',
/*0A*/  '(', ')', '_', '+', '\b', '\t',
/*10*/  'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
/*1D*/  0,
/*1E*/  'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
/*2A*/  0,
/*2B*/  '|',
/*2C*/  'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?',
/*36*/  0,
/*37*/  '*',
/*38*/  0,
/*39*/  ' ',
/*3A*/  0,
};

uint8_t kb_shift = 0;
uint8_t kb_ctrl = 0;
uint8_t kb_caps = 0;
static uint8_t e0_prefix = 0;

static uint8_t input_buf[256];
static uint8_t head = 0;
static uint8_t tail = 0;

int keyboard_getchar(){
    if (head == tail) return 0; // empty
    int c = input_buf[head];
    head = (head + 1) % 256;
    return c;
}

static void push(uint8_t c){
    input_buf[tail] = c;
    tail = (tail + 1) % 256;
}

void keyboard_handle(uint8_t scan){
    if (scan == 0xE0){
        e0_prefix = 1;
        return;
    }

    if(e0_prefix){
        e0_prefix = 0;
        if(!(scan & 0x80)) {
            switch(scan){
                case 0x48: push(KEY_UP); break;
                case 0x50: push(KEY_DOWN); break;
                case 0x4B: push(KEY_LEFT); break;
                case 0x4D: push(KEY_RIGHT); break;
            }
        }
        //kprintf("hi");
        return;
    }

    uint8_t released = scan & 0x80; // top bit = break code
    uint8_t key = scan & 0x7F; // strip break bit

    // l/r shift
    if(key == 0x2A || key == 0x36){
        kb_shift = released ? 0 : 1;
        return;
    }
    // ctrl
    if (key == 0x1D){
        kb_ctrl = released ? 0 : 1;
        return;
    }
    // caps
    if (key == 0x3A && !released){
        kb_caps ^= 1;
        return;
    }

    // ignore all other break codes
    if (released) return;
    if (key >= 128) return;

    int use_shift = kb_shift;

    // caps flip case for letter only
    if (kb_caps && key >= 0x10 && key <= 0x32){
        char base = unshifted[key];
        if (base >= 'a' && base <= 'z') use_shift ^=1;
    }

    char c = use_shift ? shifted[key] : unshifted[key];
    if (c == 0) return; // unampped

    if (kb_ctrl && c >= 'a' && c <= 'z') c -= 'a' - 1;
    if (kb_ctrl && c >= 'A' && c <= 'Z') c -= 'A' - 1;

    push(c);
}