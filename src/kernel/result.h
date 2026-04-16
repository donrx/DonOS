#pragma once

typedef enum {
    DON_OK = 0,

    // general error codes
    DON_ERROR = -1,
    DON_OOM = -2,
    DON_BAD_ARG = -3,

    // floppy error codes
    DON_FLOPPY_SEND_TIMEOUT = -100, // fdc_send: controller never ready
    DON_FLOPPY_RECV_TIMEOUT = -101, // fdc_recv: no data available
    DON_FLOPPY_IRQ_TIMEOUT = -102, // fdc_wait_irq: interrupt never fired
    DON_FLOPPY_SEEK_FAULT = -103, // fdc_seek: head on wrong cylinder
    DON_FLOPPY_RECAL_FAULT = -104, // fdc_recalibrate: did not reach track 0
    DON_FLOPPY_NO_ADDRESS = -105, // ST1 bit 2: sector ID not found
    DON_FLOPPY_ERROR_CRC = -106, // ST1 bit 5: data CRC mismatch
    DON_FLOPPY_DMA_OVERRUN = -107,  // ST1 bit 4: DMA overrun
    DON_FLOPPY_WRITE_PROT = -108,  // ST1 bit 1: disk is write-protected
    DON_FLOPPY_BAD_TRACK = -109, // ST2 bit 1: bad track marker
    DON_FLOPPY_WRONG_CYL = -110, // ST2 bit 4: wrong cylinder
    DON_FLOPPY_MAX_RETRIES = -111, // all 3 attempts failed
    DON_FLOPPY_ERROR_TRACK_HEAD = -112, // floppy_cache_disk: track/head pair failed

    // FAT errors
    DON_FAT_IO_ERROR = -300, // cache read/write failed
    DON_FAT_CORRUPT = -301,
    DON_FAT_NOT_FOUND = -302,
    DON_FAT_IS_DIR = -303,
    DON_FAT_TOO_MANY_OPEN = -304,
    DON_FAT_DISK_FULL = -305,
    DON_FAT_BAD_PATH = -306,
    DON_FAT_NOT_A_DIR = -307,
} DonResult;