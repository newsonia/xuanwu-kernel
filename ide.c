#include "ide.h"
#include "vga.h"

extern void outb(uint16_t port, uint8_t val);
extern uint8_t inb(uint16_t port);
extern void outw(uint16_t port, uint16_t val);
extern uint16_t inw(uint16_t port);

static void io_delay(void)
{
    inb(0x80);
}

static int ide_wait_not_busy(size_t *cx, size_t *cy)
{
    for (uint32_t t = 0; t < IDE_TIMEOUT; t++)
    {
        uint8_t st = inb(IDE_STATUS);
        if (st & ATA_ERR)
        {
            print("IDE ERR during wait_not_busy\n", cx, cy);
            return -1;
        }
        if (!(st & ATA_BSY))
            return 0;
        io_delay();
    }
    print("IDE timeout: BSY never cleared\n", cx, cy);
    return -1;
}

int ide_read_sector(uint32_t lba, uint8_t *buf, size_t *cx, size_t *cy)
{
    if (lba >= DISK_TOTAL_SECTORS)
    {
        print("IDE: LBA out of range\n", cx, cy);
        return -1;
    }
    if (ide_wait_not_busy(cx, cy) != 0)
        return -1;

    outb(IDE_FEATURES, 0);
    outb(IDE_SECCOUNT, 1);
    outb(IDE_LBA0, lba & 0xFF);
    outb(IDE_LBA1, (lba >> 8) & 0xFF);
    outb(IDE_LBA2, (lba >> 16) & 0xFF);
    outb(IDE_LBA3, 0xE0 | ((lba >> 24) & 0x0F));

    outb(IDE_CMD, 0x20);
    io_delay();

    for (uint32_t t = 0; t < IDE_TIMEOUT; t++)
    {
        uint8_t st = inb(IDE_STATUS);
        if (st & ATA_ERR)
        {
            print("IDE read error bit set\n", cx, cy);
            return -1;
        }
        if (!(st & ATA_BSY) && (st & ATA_DRDY) && (st & ATA_DRQ))
        {
            for (int i = 0; i < 256; i++)
            {
                uint16_t w = inw(IDE_DATA);
                buf[i * 2 + 0] = (uint8_t)(w & 0xFF);
                buf[i * 2 + 1] = (uint8_t)(w >> 8);
            }
            return 0;
        }
        io_delay();
    }
    print("IDE read timeout waiting DRQ\n", cx, cy);
    return -1;
}

int ide_write_sector(uint32_t lba, const uint8_t *buf, size_t *cx, size_t *cy)
{
    if (lba >= DISK_TOTAL_SECTORS)
    {
        print("IDE: LBA out of range\n", cx, cy);
        return -1;
    }
    if (ide_wait_not_busy(cx, cy) != 0)
        return -1;

    outb(IDE_FEATURES, 0);
    outb(IDE_SECCOUNT, 1);
    outb(IDE_LBA0, lba & 0xFF);
    outb(IDE_LBA1, (lba >> 8) & 0xFF);
    outb(IDE_LBA2, (lba >> 16) & 0xFF);
    outb(IDE_LBA3, 0xE0 | ((lba >> 24) & 0x0F));

    outb(IDE_CMD, 0x30);
    io_delay();

    for (uint32_t t = 0; t < IDE_TIMEOUT; t++)
    {
        uint8_t st = inb(IDE_STATUS);
        if (st & ATA_ERR)
        {
            print("IDE write: ERR bit set, status=", cx, cy);
            print_hex8(st, cx, cy);
            print("\n", cx, cy);
            return -1;
        }
        if (!(st & ATA_BSY) && (st & ATA_DRQ))
        {
            for (int i = 0; i < 256; i++)
            {
                uint16_t w = buf[i * 2] | ((uint16_t)buf[i * 2 + 1] << 8);
                outw(IDE_DATA, w);
            }
            break;
        }
        io_delay();
    }

    if (ide_wait_not_busy(cx, cy) != 0)
    {
        print("write: final wait busy failed\n", cx, cy);
        return -1;
    }

    outb(IDE_CMD, 0xE7);
    ide_wait_not_busy(cx, cy);

    uint8_t st = inb(IDE_STATUS);
    if (st & ATA_ERR)
    {
        print("write: post write error\n", cx, cy);
        return -1;
    }
    return 0;
}
