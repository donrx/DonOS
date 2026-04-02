#include "kprintf.h"
#include "video/vga.h"

static int out_char(char *buf, int pos, int max, char c){
    if (buf){
        if(pos < max - 1) buf[pos] = c;
    } else{
        put_char(c, 0x0F);
    }
    return pos + 1;
}

static int print_dec(int n, char* out_buf, int pos, int max){
    // negative sign
    if (n < 0){
        pos = out_char(out_buf, pos, max, '-');
        n = -n;
    }

    char buf[16];
    int i = 0;

    if (n == 0){
        return out_char(out_buf, pos, max, '0');
    }

    while(n > 0){
        buf[i++] = '0' + (n % 10); // store digit
        n /= 10;
    }

    while(i > 0){
        pos = out_char(out_buf, pos, max, buf[--i]); // reverse the order
    }

    return pos;
}

static int print_udec(unsigned int n, char* out_buf, int pos, int max){
    char buf[16];
    int i = 0;

    if (n == 0){
        return out_char(out_buf, pos, max, '0');
    }

    while(n > 0){
        buf[i++] = '0' + (n % 10); // store digit
        n /= 10;
    }

    while(i > 0){
        pos = out_char(out_buf, pos, max, buf[--i]); // reverse the order
    }

    return pos;
}

static int print_hex(unsigned int n, char* out_buf, int pos, int max){
    // negative sign
    if (n < 0){
        pos = out_char(out_buf, pos, max, '-');
        n = -n;
    }

    char buf[16];
    int i = 0;

    if (n == 0){
        return out_char(out_buf, pos, max, '0');
    }

    while(n > 0){
        int index = n % 16;
        if(index <= 9){
            buf[i++] = '0' + index;
        } else{
            buf[i++] = 'a' + index - 10;
        }
         // store digit
        n /= 16;
    }

    while(i > 0){
        pos = out_char(out_buf, pos, max, buf[--i]); // reverse the order
    }
    
    return pos;
}

static int print(const char* str, char* out_buf, int pos, int max) {
    while (*str){ // while not null
        pos = out_char(out_buf, pos, max, *str++);
    }
    return pos;
}

static int do_vprintf(char *buf, int max, const char *format, va_list args){
    int pos = 0;
    while(*format){ // while character of the current position is not null
        if (*format == '%') {
            format++;
            switch(*format){
                // decimal
                case 'd': {
                    int n = va_arg(args, int);
                    pos = print_dec(n, buf, pos, max );
                    break;
                }
                case 'x': {
                    unsigned int n = va_arg(args, unsigned int);
                    pos = print_hex(n, buf, pos, max);
                    break;
                }
                case 's': {
                    char* s = va_arg(args, char*);
                    pos = print(s, buf, pos, max);
                    break;
                }
                case 'u': {
                    unsigned int n = va_arg(args, unsigned int);
                    pos = print_udec(n, buf, pos, max);
                    break;
                }
                case 'p': {
                    // pointer: print as 0x
                    pos = out_char(buf, pos, max, '0');  
                    pos = out_char(buf, pos + 1, max, 'x');
                    pos = print_hex((unsigned int)va_arg(args, void*), buf, pos, max);
                    break;
                }
                case '%': {
                    pos = out_char(buf, pos, max, '%');
                    break;
                }
                case '.':{
                    format++;
                    int prec = 0;
                    while (*format >= '0' && *format <= '9')
                        prec = prec * 10 + (*format++ - '0');
                    if(*format == 's'){
                        char* s = va_arg(args, char*);
                        for(int i = 0; i < prec && s[i]; i++){
                            pos = out_char(buf, pos, max, s[i]);
                        }
                    }
                }
            }
        } else { // normal character
            pos = out_char(buf, pos, max, *format);
        }
        format++;
    }

    return pos;
}

void kprintf(const char* format, ...){
    // Variadic agruments
    va_list args;
    va_start(args, format);
    do_vprintf(0, 0, format, args);
    va_end(args); 

    return;
}

int vsnprintf(char *buf, int n, const char *fmt, va_list a){
    return do_vprintf(buf, n, fmt, a);
}
int snprintf(char *buf, int n, const char *fmt, ...){
    va_list a; va_start(a, fmt);
    int r = vsnprintf(buf, n, fmt, a);
    va_end(a); return r;
}

int sprintf(char *buf, const char *fmt, ...){
    va_list a; va_start(a, fmt);
    int r = vsnprintf(buf, 0x7fffffff, fmt, a);
    va_end(a); return r;
}