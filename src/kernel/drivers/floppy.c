#include "floppy.h"
#include "lib/io.h"
#include "lib/kprintf.h"
#include "lib/string.h"
#include "pit.h"

// FDC ports
#define FDC_DOR 0x3F2 // Digital Output Register (controls motor and selects dirve)
#define FDC_MSR 0x3F4 // Main Status Register (read only, tells if drive is ready)
#define FDC_DATA 0x3F5 // Data FIFO (read/write), commands are sent/read here
#define FDC_CCR 0x3F7 // Data Rate Select (write) (select data transfer rate)

// MSR bits
#define MSR_RQM 0x80 // Ready for transfer
#define MSR_DIO 0x40 // 1 = FDC->CPU 0 = CPU->FDC

// FDC commands
#define CMD_SPECIFY 0x03 // set mechanical timings (step rate, head unload time)
#define CMD_RECAL 0x07 // retract head to track 0
#define CMD_SENSE_INT 0x08 // check status after an interrupt
#define CMD_SEEK 0x0F // move head to a specific cylinder
#define CMD_READ 0xE6 // read sector (0x06), MFM Mode, skip deleted
#define CMD_WRITE 0xC5  // write sector(0x05), MFM mode

// 1.44MB geometry
#define SPT 18 // sectors per track
#define HEADS 2
#define TRACKS 80

// DMA channel 2 ports
#define DMA_ADDR 0x04 // address register
#define DMA_COUNT 0x05 // word count register
#define DMA_PAGE 0x81
#define DMA_MASK 0x0A
#define DMA_MODE 0x0B
#define DMA_FLIP 0x0C // flip flop

volatile uint8_t floppy_irq_fired = 0;

// 512-byte aligned = never crosses 64K boundary
static uint8_t dma_buf[512 * SPT] __attribute__((aligned(16384)));

//
// FDC
//


// send byte to controller
static void fdc_send(uint8_t b){
    // loop 100000 time (polling) until the controller is ready
    for(int i = 0; i < 100000; i++){
        uint8_t s = inb(FDC_MSR);
        if ((s & MSR_RQM) && !(s & MSR_DIO)){
            outb(FDC_DATA, b);
            return;
        }
    }

    // fall sliently
}

// recevie byte from controller
static uint8_t fdc_recv(void) {
    // polls 100k time
    for (int i = 0; i < 100000; i++){
        uint8_t s = inb(FDC_MSR);
        if ((s & MSR_RQM) && (s & MSR_DIO)) return inb(FDC_DATA);
    }
    return 0xFF; // error
}

// wait for interrupt
static void fdc_wait_irq(void){
    uint32_t timeout = pit_ticks + 50;
    while(!floppy_irq_fired){
        if(pit_ticks >= timeout) break;
        asm volatile ("hlt");
    }
    floppy_irq_fired = 0;
}

// get data from interrupt
static void fdc_sense_interrupt(uint8_t* st0, uint8_t* cyl){
    fdc_send(CMD_SENSE_INT);
    *st0 = fdc_recv();
    *cyl = fdc_recv();
}

//
// DMA
//

static void dma_setup(int write, uint16_t size){
    uint32_t addr = (uint32_t)dma_buf;
    uint8_t page = (addr >> 16) & 0xFF;
    uint16_t offset = addr & 0xFFFF;
    uint16_t count = size - 1;

    outb(DMA_MASK, 0x06); // mask channel 2
    outb(DMA_FLIP, 0xFF); // reset flip flop
    outb(DMA_ADDR, offset & 0xFF); // send low byte to offset
    outb(DMA_ADDR, offset >> 8); // send high byte to offset
    outb(DMA_FLIP, 0xFF); // reset flip flop
    outb(DMA_COUNT, count & 0xFF); // send low byte of transfer count
    outb(DMA_COUNT, count >> 8); // high byte
    outb(DMA_PAGE, page); // send page
    outb(DMA_MODE, write ? 0x4A : 0x46); // write=mem->dev, read=dev->mem (too confusing =( )
    outb(DMA_MASK, 0x02); // unmask ch2
}

// Motor init

void floppy_motor_on(void){
    outb(FDC_DOR, 0x1C); // start spinning, access in A:
    pit_sleep(300);
}

void floppy_motor_off(void){
    outb(FDC_DOR, 0x0C); // motor off
}

static void fdc_recalibrate(void){
    floppy_irq_fired = 0;
    fdc_send(CMD_RECAL);
    fdc_send(0x00); // drive A:
    fdc_wait_irq();
    uint8_t st0, cyl;
    fdc_sense_interrupt(&st0, &cyl);
}

static int fdc_seek(uint8_t track, uint8_t head){
    floppy_irq_fired = 0;
    fdc_send(CMD_SEEK);
    fdc_send((head << 2) | 0); // head | drive 0
    fdc_send(track); // tell fdc to bring the arm to this ring
    fdc_wait_irq();
    uint8_t st0, cyl;
    fdc_sense_interrupt(&st0, &cyl);
    return ((st0 & 0xC0) == 0x00 && cyl == track) ? 0 : - 1; // error or not
}

void floppy_init(void){
    // assert than release reset
    outb(FDC_DOR, 0x0); // shutdown the controller
    for (volatile int i = 0; i < 10000; i++); // polls
    floppy_irq_fired = 0;
    outb(FDC_DOR, 0x0C); // wake the motor
    fdc_wait_irq();

    // sense interrupt for all 4 possible drives
    for(int i = 0; i < 4; i++) {
        uint8_t s, c;
        fdc_sense_interrupt(&s, &c);
    }

    outb(FDC_CCR, 0x00); // run at Kbps

    fdc_recalibrate();

    fdc_send(CMD_SPECIFY);
    fdc_send(0xDF); // Step Rate Time = 3ms per step, Head Unload Time = 240ms
    fdc_send(0x02); // Head Load Time = 4ms, DMA mode enabled
}

static void lba_to_chs(uint32_t lba, uint8_t* t, uint8_t* h, uint8_t* s){
    *s = (lba % SPT) + 1;
    *h = (lba / SPT) % HEADS;
    *t = lba / (SPT * HEADS);
}

int floppy_read_sector(uint32_t lba, uint8_t* buf){
    uint8_t track, head, sector;
    lba_to_chs(lba, &track, &head, &sector); // fdc doesnt understand lba

    floppy_motor_on();

    // 3 tries, else fails
    for (int try = 0; try < 3; try++){
        if (fdc_seek(track, head) < 0) continue; // next attempt
        dma_setup(0, 512); // device -> memory
        floppy_irq_fired = 0;

        fdc_send(CMD_READ);
        fdc_send((head << 2) | 0);
        fdc_send(track); fdc_send(head); fdc_send(sector);
        fdc_send(2); // 512 bytes/sector
        fdc_send(SPT); // EOT: last sector on track
        fdc_send(0x1B); // GAP3 for 1.44MB
        fdc_send(0xFF); // DTL (unused when N!=0)

        fdc_wait_irq();
        uint8_t st0 = fdc_recv(), st1 = fdc_recv(), st2 = fdc_recv();
        for(int i = 0; i < 4; i++){
            fdc_recv();
        }

        if((st0 & 0xC0) == 0x00){
            for(int i = 0; i < 512; i++)
                buf[i] = dma_buf[i];
            floppy_motor_off();
            return 0;
        }
        fdc_recalibrate();
    }

    floppy_motor_off();
    return -1;
}

int floppy_write_sector(uint32_t lba, uint8_t* buf){
    uint8_t track, head, sector;
    lba_to_chs(lba, &track, &head, &sector); // fdc doesnt understand lba
    for (int i = 0; i < 512; i++) dma_buf[i] = buf[i];

    floppy_motor_on();

    // 3 tries, else fails
    for (int try = 0; try < 3; try++){
        if (fdc_seek(track, head) < 0) continue; // next attempt
        dma_setup(1, 512); // memory -> device
        floppy_irq_fired = 0;

        fdc_send(CMD_WRITE);
        fdc_send((head << 2) | 0);
        fdc_send(track); fdc_send(head); fdc_send(sector);
        fdc_send(2); // 512 bytes/sector
        fdc_send(SPT); // EOT: last sector on track
        fdc_send(0x1B); // GAP3 for 1.44MB
        fdc_send(0xFF); // DTL (unused when N!=0)

        fdc_wait_irq();
        uint8_t st0 = fdc_recv(), st1 = fdc_recv(), st2 = fdc_recv();
        for(int i = 0; i < 4; i++){
            fdc_recv();
        }

        if((st0 & 0xC0) == 0x00){
            floppy_motor_off();
            return 0;
        }
        fdc_recalibrate();
    }

    floppy_motor_off();
    return -1;
}

static int fdc_read_track(uint8_t track, uint8_t head){
    for (int try = 0; try < 3; try++){
        if (fdc_seek(track, head) < 0) continue;
        dma_setup(0, 512 * SPT);
        floppy_irq_fired = 0;

        fdc_send(CMD_READ);
        fdc_send((head << 2) | 0);
        fdc_send(track); fdc_send(head); fdc_send(1); // start at sector 1
        fdc_send(2); // 512 bytes / sector
        fdc_send(SPT); // EOT, read through last sector
        fdc_send(0x1B);
        fdc_send(0xFF);

        fdc_wait_irq();
        uint8_t st0 = fdc_recv(), st1 = fdc_recv(), st2 = fdc_recv();
        for(int i = 0; i < 4; i++){
            fdc_recv();
        }

        if ((st0 & 0xC0) == 0x00) return 0; // all 18 sectors now in dma_buf
        fdc_recalibrate();
    }
    return -1;
}

int floppy_cache_disk(uint8_t* cache){
    floppy_motor_on();

    for (uint8_t track = 0; track < TRACKS; track++){
        for(uint8_t head = 0; head < HEADS; head++){
            if (fdc_read_track(track, head) != 0){
                floppy_motor_off();
                return -1;
            }
            // copy full track into cache
            uint32_t lba = (track * HEADS + head) * SPT;
            memcpy(cache + lba * 512, dma_buf, 512 * SPT);

            // progress: (track * 2 + head + 1) out of (TRACKS * HEADS)
            int done = track * HEADS + head + 1;
            int total = TRACKS * HEADS;
            int pct = done * 100 / total;
            int filled = done * 20 / total;
            kprintf("\r[");
            for (int j = 0; j < 20; j++){
                kprintf(j < filled ? "#" : "-");
            }
            kprintf("] %d%%  track %d/%d", pct, done, total);
        }
    }

    floppy_motor_off();
    kprintf("\nDone.\n");
    return 0;
}