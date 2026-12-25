#ifndef IDE_H
#define IDE_H

#include <stdint.h>
#include <stddef.h>

#define IDE_DATA        0x1F0
#define IDE_FEATURES    0x1F1
#define IDE_SECCOUNT    0x1F2
#define IDE_LBA0        0x1F3
#define IDE_LBA1        0x1F4
#define IDE_LBA2        0x1F5
#define IDE_LBA3        0x1F6
#define IDE_CMD         0x1F7
#define IDE_STATUS      0x1F7

#define ATA_BSY     0x80
#define ATA_DRDY    0x40
#define ATA_DRQ     0x08
#define ATA_ERR     0x01
#define IDE_TIMEOUT  500000

#define DISK_TOTAL_SECTORS 20480UL

int ide_read_sector(uint32_t lba, uint8_t *buf, size_t *cx, size_t *cy);
int ide_write_sector(uint32_t lba, const uint8_t *buf, size_t *cx, size_t *cy);

#endif
