#pragma once
#include <stdint.h>
#include <stdarg.h>

void kprintf(const char* fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
int snprintf(char *buf, int n, const char *fmt, ...);
int vsnprintf(char *buf, int n, const char *fmt, va_list a);