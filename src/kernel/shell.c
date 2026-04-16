#include "drivers/keyboard.h"
#include "video/vga.h"
#include "shell.h"
#include "lib/kprintf.h"
#include "lib/string.h"
#include "lib/io.h"
#include "cpu/pmm.h"
#include "fs/fat12.h"
#include "drivers/pit.h"
#include "lib/kmalloc.h"

#define LOG_SIZE 1024

static char input_buf[256];
static uint8_t input_size = 0;
static uint16_t prompt_start = 0;
static char* log = 0;
static int log_len = 0;
static int scroll_offset = 0;

typedef struct Command{
    char* name;
    void (*handler)(char* arg);
} Command;

static void print_prompt(char* dir){
    kprintf("\n%s> ", dir);
    prompt_start = get_cursor_idx();
}

static void print_entry(FAT12_DirEntry* e){
    char name[9], ext[4];
    // trim trailing spaces
    int i;
    for (i = 7; i >= 0 && e->name[i] == ' '; i--);
    memcpy(name, e->name, i+1);
    name[i + 1] = '\0'; 

    for (i = 2; i >= 0 && e->ext[i] == ' '; i--);
    memcpy(ext, e->ext, i + 1);
    ext[i + 1] = '\0';

    if(e->attr & 0x10){
        kprintf("\n%s/", name);
    } else if (ext[0]){
        kprintf("\n%s.%s", name, ext);
    } else{
        kprintf("\n%s", name);
    }
}

void shell_init(){
    log = kmalloc(1024); // 1 KB
    vga_clear();
    set_cursor(0, 0);
    print_prompt("/");
}

static void cmd_help(char* arg);

static void cmd_clear(char* arg){
    vga_clear();
    set_cursor(0, 0);
}

static void cmd_echo(char* arg){
    while (*arg == ' ') arg++;
    if(arg[0] == '\0') return;
    kprintf("\n%s", arg);
}

static void cmd_uname(char* arg){
    kprintf("\nDonOS");
}

static void cmd_pwd(char* arg){
    kprintf("\n/");
}

static void cmd_reboot(char *arg){
    outb(0x64, 0xFE);
}

static void cmd_halt(char* arg){
    __asm__ volatile ("cli");
    __asm__ volatile ("hlt");
}

static void cmd_ls(char* arg){
    while (*arg == ' ') arg++;

    if(*arg == '\0' || strcmp(arg, "/") == 0){
        fat12_list_root(print_entry);
        return;
    }

    FAT12_DirEntry entry;
    if (fat12_find(arg, &entry) != 0){
        kprintf("\nDirectory not found: %s", arg);
        return;
    }

    if (!(entry.attr & 0x10)) {
        kprintf("\n%s is not a directory", arg);
        return;
    }

    fat12_list_dir(entry.start_cluster, print_entry);
}

static void cmd_uptime(char* arg){
    kprintf("\n%d seconds", pit_ticks / 100);
}

static void cmd_cat(char* arg){
    while(*arg == ' ') arg++;
    if (*arg == '\0'){
        kprintf("\nUsage: cat <file>");
        return;
    }

    int fd = fat12_open(arg);
    if (fd < 0){
        kprintf("\nFile not found: %s", arg);
        return;
    }

    uint32_t size = fat12_get_size(fd);
    uint8_t* buf = kmalloc(size);
    if (!buf) {
        fat12_close(fd);
        kprintf("\n Out of Memory!");
        return;
    }

    int bytes = fat12_read(fd, buf, size);
    put_char('\n', 0x0F);
    for (int i = 0; i < bytes; i++){
        uint8_t c = buf[i];
        if (c == '\r') continue;
        if (c != '\n' && (c < 0x20 || c > 0x7E)) continue;
        put_char(c, 0x0F);
    }

    kfree(buf);
    fat12_close(fd);
}

static void cmd_mem_help(){
    kprintf("\nUsage: mem [-u] [-m] [-h] [--help]");
    kprintf("\n  -u      memory usage");
    kprintf("\n  -m      memory map");
    kprintf("\n  -h      heap dump");
    kprintf("\n  --help  show this message");
}

static void cmd_mem(char* arg){
    while(*arg == ' ') arg++;
    if (strcmp(arg, "--help") == 0){
        cmd_mem_help();
        return;
    }

    uint8_t u = 0, m = 0, h = 0;

    if (*arg != '-'){
        kprintf("\nInvalid argument\n");
        cmd_mem_help();
        return;
    }

    arg++;

    for(int i = 0; arg[i]; i++){
        if (arg[i] == 'u') u = 1;
        if (arg[i] == 'm') m = 1;
        if (arg[i] == 'h') h = 1;
    }

    if (u == 0 && m == 0 && h == 0){
        kprintf("\nInvalid argument");
        cmd_mem_help();
        return;
    }

    if(u){
        kprintf("\n--- Memory Usage ---");
        uint32_t used = pmm_frames_used() * PAGE_SIZE / 1024;
        uint32_t free = pmm_frames_free() * PAGE_SIZE / 1024;
        kprintf("\nMemory used: %d KB", used);
        kprintf("\nMemory free: %d KB", free);
        kprintf("\nMemory total: %d KB", used + free);
    }

    if(m){
        kprintf("\n--- Memory Map ---");
        uint32_t total = pmm_frames_used() + pmm_frames_free();
        uint32_t start = 0;
        uint8_t in_block = 0;

        for (uint32_t i = 0; i <= total; i++){
            uint8_t used = (i < total) ? pmm_frame_used(i) : 0;
            if (used && !in_block){
                start = i;
                in_block = 1;
            } else if(!used && in_block){
                kprintf("\n[0x%x - 0x%x] USED (%d KB)",
                    start * PAGE_SIZE,
                    (i - 1) * PAGE_SIZE,
                    (i - start) * PAGE_SIZE / 1024
                );
                in_block = 0;
            }
        }
    }

    if(h){
        kprintf("\n--- Heap Dump ---");
        uint32_t count;
        heap_dump(0, &count);

        HeapBlockInfo* blocks = kmalloc((count + 1) * sizeof(HeapBlockInfo));
        heap_dump(blocks, &count);
        for(uint32_t i = 0; i < count; i++){
            kprintf("\n[%d] addr=0x%x size=%d %s",
                i, blocks[i].addr, blocks[i].size, blocks[i].used ? "USED" : "free");
        }

        kfree(blocks);
    }
}

static void cmd_mkdir(char* arg){
    while(*arg == ' ') arg++;
    if(fat12_mkdir(arg) != 0){
        kprintf("\nFailed to make directory: %s", arg);
    }
}

static void cmd_touch(char* arg){
    while(*arg == ' ') arg++;
    if(fat12_create_file(arg) != 0){
        kprintf("\nFailed to create file: %s", arg);
    }
}

static Command commands[] = {
    {"help", cmd_help},
    {"clear", cmd_clear},
    {"echo", cmd_echo},
    {"uname", cmd_uname},
    {"pwd", cmd_pwd},
    {"reboot", cmd_reboot},
    {"halt", cmd_halt},
    {"mem", cmd_mem},
    {"ls", cmd_ls},
    {"cat", cmd_cat},
    {"uptime", cmd_uptime},
    {"mkdir", cmd_mkdir},
    {"touch", cmd_touch},
};

static const int num_commands = sizeof(commands) / sizeof(commands[0]);

static void cmd_help(char* arg) {
    kprintf("\nAvailable commands:");
    for (int i = 0; i < num_commands; i++)
        kprintf(i == 0 ? " %s" : ", %s", commands[i].name);
}

void execute(char* cmd){
    int len = strlen(cmd);
    while (len > 0 && cmd[len - 1] == ' '){
        cmd[--len] = '\0';
    }

    if(strlen(cmd) == 0) return;

    for(int i = 0; i < num_commands; i++){
        int nlen = strlen(commands[i].name);
        if (strncmp(cmd, commands[i].name, nlen) == 0 &&
            (cmd[nlen] == ' ' || cmd[nlen] == '\0')){
            commands[i].handler(cmd + nlen);
            return;
        }
    }
    kprintf("\nCommand not found: %s", cmd);
}

void shell_update(){
    int c = keyboard_getchar();
    if (c == 0) return; // if c is null, ignore

    switch (c){
        case '\n':{
            input_buf[input_size] = '\0';
            execute(input_buf);
            input_size = 0;
            print_prompt("/"); // just hardcoded root
            break;
        }

        case '\b':{
            if(get_cursor_idx() <= prompt_start) break;
            if(input_size > 0) input_size--;
            put_char('\b', 0x0F);
            break;
        }

        case KEY_LEFT:{
            
            break;
        }

        case KEY_RIGHT:{
            break;
        }

        case KEY_UP:{
            vga_scroll_view(-1);
            break;
        }

        case KEY_DOWN:{
            vga_scroll_view(1);
            break;
        }

        default:{
            put_char(c, 0x0F);
            input_buf[input_size++] = c;
            break;
        }
    }
}