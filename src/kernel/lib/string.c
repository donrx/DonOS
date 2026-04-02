#include "string.h"

int strcmp(const char* a, const char* b) {
    while (*a && *b && *a == *b){
        a++;
        b++;
    }
    return *a - *b;
}

int strncmp(const char* a, const char* b, int n){
    while(n-- > 0){
        if (*a != *b) return *a - *b;
        if (*a == '\0') return 0;
        a++; b++;
    }
    return 0;
}

int strlen(const char* s){
    int len = 0;
    while(*s++) len++;
    return len;
}

void* memcpy(void* dest, const void* src, int n){
    uint8_t* d = dest;
    const uint8_t* s = src;
    for(int i = 0; i < n; i++) d[i] = s[i];
    return dest;
}

void* memset(void* dest, int c, int n){
    uint8_t* d = dest;
    for(int i = 0; i < n; i++) d[i] = (uint8_t)c;
    return dest;
}

int memcmp(const void* a, const void* b, int n){
    const uint8_t* pa = a;
    const uint8_t* pb = b;
    for (int i = 0; i < n; i++){
        if (pa[i] != pb[i]) return pa[i] - pb[i];
    }
    return 0;
}

void* memmove(void* dst, const void* src, uint32_t n){
    uint8_t* d = dst;
    const uint8_t* s = src;
    if (d < s){
        for (uint32_t i = 0; i < n; i++) d[i] = s[i];
    } else{
        for (uint32_t i = n; i > 0; i--) d[i-1] = s[i-1];
    }
    return dst;
}