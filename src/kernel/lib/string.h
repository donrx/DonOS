#pragma once
#include <stdint.h>

int strcmp(const char* a, const char* b);
int strncmp(const char* a, const char*b, int n);
int strlen(const char* s);
void* memcpy(void* dest, const void* src, int n);
void* memset(void* dest, int c, int n);
int memcmp(const void* a, const void* b, int n);
void* memmove(void* dst, const void* src, uint32_t n);