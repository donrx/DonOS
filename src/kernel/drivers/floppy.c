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

// Macros
#define FDC_SEND_RETRY(x) do { err = fdc_send(x); if(err != DON_OK) goto retry; } while(0)
#define FDC_RECV_RETRY(x) do { err = fdc_recv(x); if(err != DON_OK) goto retry; } while(0)
#define FDC_SEND(x) do { err = fdc_send(x); if(err != DON_OK) return err;} while(0)
#define FDC_RECV(x) do { err = fdc_recv(x); if(err != DON_OK) return err;} while(0)
#define FDC_WAIT_IRQ() do { err = fdc_wait_irq(); if(err != DON_OK) return err; } while(0)
#define FDC_SENSE_INTERRUPT(a,b)  do { err = fdc_sense_interrupt(a,b); if(err != DON_OK) return err; } while(0)
#define FDC_SEEK(t,h) do { err = fdc_seek(t,h); if(err != DON_OK) return err; } while(0)
#define FDC_RECALIBRATE() do { err = fdc_recalibrate(); if(err != DON_OK) return err; } while(0)

volatile uint8_t floppy_irq_fired = 0;

// 512-byte aligned = never crosses 64K boundary
static uint8_t dma_buf[512 * SPT] __attribute__((aligned(16384)));

//
// FDC
//


// send byte to controller
static DonResult fdc_send(uint8_t b){
    // loop 100000 time (polling) until the controller is ready
    for(int i = 0; i < 100000; i++){
        uint8_t s = inb(FDC_MSR);
        if ((s & MSR_RQM) && !(s & MSR_DIO)){
            outb(FDC_DATA, b);
            return DON_OK;
        }
    }

    return DON_FLOPPY_SEND_TIMEOUT;
}

// recevie byte from controller
static DonResult fdc_recv(uint32_t *out) {
    // polls 100k time
    for (int i = 0; i < 100000; i++){
        uint8_t s = inb(FDC_MSR);
        if ((s & MSR_RQM) && (s & MSR_DIO)){
            *out = inb(FDC_DATA);
            return DON_OK;
        }
    }
    return DON_FLOPPY_RECV_TIMEOUT;
}

// wait for interrupt
static DonResult fdc_wait_irq(void){
    uint32_t timeout = pit_ticks + 50;
    while(!floppy_irq_fired){
        if(pit_ticks >= timeout){
            return DON_FLOPPY_IRQ_TIMEOUT;
        }
        asm volatile ("hlt");
    }
    floppy_irq_fired = 0;
    return DON_OK;
}

// get data from interrupt
static DonResult fdc_sense_interrupt(uint32_t* st0, uint32_t* cyl){
    DonResult err;
    FDC_SEND(CMD_SENSE_INT);
    FDC_RECV(st0);
    FDC_RECV(cyl);
    return DON_OK;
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

DonResult floppy_motor_on(void){
    outb(FDC_DOR, 0x1C); // start spinning, access in A:
    pit_sleep(300);
    return DON_OK;
}

DonResult floppy_motor_off(void){
    outb(FDC_DOR, 0x0C); // motor off
    return DON_OK;
}

static DonResult fdc_recalibrate(void){
    DonResult err;
    floppy_irq_fired = 0;
    FDC_SEND(CMD_RECAL);
    FDC_SEND(0x00); // drive A:
    FDC_WAIT_IRQ();
    uint32_t st0, cyl;
    FDC_SENSE_INTERRUPT(&st0, &cyl);
    if ((st0 & 0xC0) != 0x00 || cyl != 0)
        return DON_FLOPPY_SEEK_FAULT;
    return DON_OK;
}

static DonResult fdc_seek(uint8_t track, uint8_t head){
    DonResult err;
    floppy_irq_fired = 0;
    FDC_SEND(CMD_SEEK);
    FDC_SEND((head << 2) | 0); // head | drive 0
    FDC_SEND(track); // tell fdc to bring the arm to this ring
    FDC_WAIT_IRQ();
    uint32_t st0, cyl;
    FDC_SENSE_INTERRUPT(&st0, &cyl);
    return ((st0 & 0xC0) == 0x00 && cyl == track) ? DON_OK : DON_FLOPPY_SEEK_FAULT; // error or not
}

DonResult floppy_init(void){
    DonResult err;
    // assert than release reset
    outb(FDC_DOR, 0x0); // shutdown the controller
    for (volatile int i = 0; i < 10000; i++); // polls
    floppy_irq_fired = 0;
    outb(FDC_DOR, 0x0C); // wake the motor
    FDC_WAIT_IRQ();

    // sense interrupt for all 4 possible drives
    for(int i = 0; i < 4; i++) {
        uint32_t s, c;
        FDC_SENSE_INTERRUPT(&s, &c);
    }

    outb(FDC_CCR, 0x00); // run at Kbps

    FDC_RECALIBRATE();

    FDC_SEND(CMD_SPECIFY);
    FDC_SEND(0xDF); // Step Rate Time = 3ms per step, Head Unload Time = 240ms
    FDC_SEND(0x02); // Head Load Time = 4ms, DMA mode enabled
    return DON_OK;
}

static void lba_to_chs(uint32_t lba, uint8_t* t, uint8_t* h, uint8_t* s){
    *s = (lba % SPT) + 1;
    *h = (lba / SPT) % HEADS;
    *t = lba / (SPT * HEADS);
}

DonResult floppy_read_sector(uint32_t lba, uint8_t* buf){
    DonResult err = DON_FLOPPY_ERROR_TRACK_HEAD;
    uint8_t track, head, sector;
    lba_to_chs(lba, &track, &head, &sector); // fdc doesnt understand lba

    floppy_motor_on();

    // 3 tries, else fails
    for (int try = 0; try < 3; try++){
        if ((err = fdc_seek(track, head)) != DON_OK) continue; // next attempt
        dma_setup(0, 512); // device -> memory
        floppy_irq_fired = 0;

        FDC_SEND_RETRY(CMD_READ);
        FDC_SEND_RETRY((head << 2) | 0);
        FDC_SEND_RETRY(track); FDC_SEND_RETRY(head); FDC_SEND_RETRY(sector);
        FDC_SEND_RETRY(2); // 512 bytes/sector
        FDC_SEND_RETRY(SPT); // EOT: last sector on track
        FDC_SEND_RETRY(0x1B); // GAP3 for 1.44MB
        FDC_SEND_RETRY(0xFF); // DTL (unused when N!=0)

        if((err = fdc_wait_irq()) != DON_OK) goto retry;
        uint32_t st0, st1, st2;
        FDC_RECV_RETRY(&st0);
        FDC_RECV_RETRY(&st1);
        FDC_RECV_RETRY(&st2);

        uint32_t tmp;
        for(int i = 0; i < 4; i++){
            FDC_RECV_RETRY(&tmp);
        }

        if((st0 & 0xC0) == 0x00){
            for(int i = 0; i < 512; i++)
                buf[i] = dma_buf[i];
            floppy_motor_off();
            return DON_OK;
        }
        retry:
            FDC_RECALIBRATE();
    }

    floppy_motor_off();
    return err;
}

DonResult floppy_write_sector(uint32_t lba, uint8_t* buf){
    DonResult err = DON_FLOPPY_ERROR_TRACK_HEAD;
    uint8_t track, head, sector;
    lba_to_chs(lba, &track, &head, &sector); // fdc doesnt understand lba
    for (int i = 0; i < 512; i++) dma_buf[i] = buf[i];

    floppy_motor_on();

    // 3 tries, else fails
    for (int try = 0; try < 3; try++){
        if ((err = fdc_seek(track, head)) != DON_OK) continue; // next attempt
        dma_setup(1, 512); // memory -> device
        floppy_irq_fired = 0;

        FDC_SEND_RETRY(CMD_WRITE);
        FDC_SEND_RETRY((head << 2) | 0);
        FDC_SEND_RETRY(track); FDC_SEND_RETRY(head); FDC_SEND_RETRY(sector);
        FDC_SEND_RETRY(2); // 512 bytes/sector
        FDC_SEND_RETRY(SPT); // EOT: last sector on track
        FDC_SEND_RETRY(0x1B); // GAP3 for 1.44MB
        FDC_SEND_RETRY(0xFF); // DTL (unused when N!=0)

        if((err = fdc_wait_irq()) != DON_OK) goto retry;
        uint32_t st0, st1, st2;
        FDC_RECV_RETRY(&st0);
        FDC_RECV_RETRY(&st1);
        FDC_RECV_RETRY(&st2);

        uint32_t tmp;
        for(int i = 0; i < 4; i++){
            FDC_RECV_RETRY(&tmp);
        }

        if((st0 & 0xC0) == 0x00){
            floppy_motor_off();
            return DON_OK;
        }
        retry:
            FDC_RECALIBRATE();
    }

    floppy_motor_off();
    return err;
}

DonResult floppy_read_track(uint8_t track, uint8_t head){
    DonResult err;
    for (int try = 0; try < 3; try++){
        if ((err = fdc_seek(track, head)) != DON_OK) continue;
        dma_setup(0, 512 * SPT);
        floppy_irq_fired = 0;

        FDC_SEND_RETRY(CMD_READ);
        FDC_SEND_RETRY((head << 2) | 0);
        FDC_SEND_RETRY(track); FDC_SEND_RETRY(head); FDC_SEND_RETRY(1);
        FDC_SEND_RETRY(2);
        FDC_SEND_RETRY(SPT);
        FDC_SEND_RETRY(0x1B);
        FDC_SEND_RETRY(0xFF);

        if((err = fdc_wait_irq()) != DON_OK) goto retry;
        uint32_t st0, st1, st2;
        FDC_RECV_RETRY(&st0);
        FDC_RECV_RETRY(&st1);
        FDC_RECV_RETRY(&st2);

        uint32_t tmp;
        for(int i = 0; i < 4; i++)
            FDC_RECV_RETRY(&tmp);

        if ((st0 & 0xC0) == 0x00) return DON_OK; // all 18 sectors now in dma_buf
        retry:
            FDC_RECALIBRATE();
    }
    return err;
}

DonResult floppy_write_track(uint8_t track, uint8_t head, uint8_t* src){
    DonResult err;
    memcpy(dma_buf, src, 512 * SPT);
    for (int try = 0; try < 3; try++){
        if ((err = fdc_seek(track, head)) != DON_OK) continue;
        dma_setup(1, 512 * SPT);
        floppy_irq_fired = 0;

        FDC_SEND_RETRY(CMD_WRITE);
        FDC_SEND_RETRY((head << 2) | 0);
        FDC_SEND_RETRY(track); FDC_SEND_RETRY(head); FDC_SEND_RETRY(1);
        FDC_SEND_RETRY(2);
        FDC_SEND_RETRY(SPT);
        FDC_SEND_RETRY(0x1B);
        FDC_SEND_RETRY(0xFF);

        if((err = fdc_wait_irq()) != DON_OK) goto retry;
        uint32_t st0, st1, st2, tmp;
        FDC_RECV_RETRY(&st0); FDC_RECV_RETRY(&st1); FDC_RECV_RETRY(&st2);
        for(int i = 0; i < 4; i++) FDC_RECV_RETRY(&tmp);

        if((st0 & 0xC0) == 0x00) return DON_OK;

        retry:
            FDC_RECALIBRATE();
    }
    return err;
}

DonResult floppy_cache_disk(uint8_t* cache){
    floppy_motor_on();

    for (uint8_t track = 0; track < TRACKS; track++){
        for(uint8_t head = 0; head < HEADS; head++){
            DonResult err;
            if ((err = floppy_read_track(track, head)) != 0){
                floppy_motor_off();
                return err;
            }
            // copy full track into cache
            uint32_t lba = (track * HEADS + head) * SPT;
            memcpy(cache + lba * 512, dma_buf, 512 * SPT);
        }
    }

    floppy_motor_off();
    return DON_OK;
}