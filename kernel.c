#include <stdint.h>
#include <stddef.h>

extern void outb(uint16_t port, uint8_t val);
extern uint8_t inb(uint16_t port);
extern void outw(uint16_t port, uint16_t val);
extern uint16_t inw(uint16_t port);
extern uint8_t kb_poll(void);
extern void clear_screen(void);
extern void set_cursor_shape(uint8_t top, uint8_t bottom);
extern void set_cursor(uint16_t pos);

#define VGA ((volatile uint16_t *)0xB8000)
#define VGA_COLOR_YELLOW 0x0E
#define WIDTH 80
#define HEIGHT 25
#define BUF_LEN 64

#define PAGE_SIZE 4096
#define PMM_MAX_PHYS 0x40000000UL

static uint8_t pmm_bitmap[PMM_MAX_PHYS / PAGE_SIZE / 8];

static void scroll(size_t *cx, size_t *cy);
static void vga_putc(char ch, size_t *cx, size_t *cy);
static void print(const char *s, size_t *cx, size_t *cy);
static void print_dec(uint32_t val, size_t *cx, size_t *cy);
static void print_hex8(uint8_t v, size_t *cx, size_t *cy);

static void pmm_mark_used(uintptr_t phys)
{
    size_t idx = phys / PAGE_SIZE;
    pmm_bitmap[idx / 8] |= (1U << (idx % 8));
}

static void pmm_mark_free(uintptr_t phys)
{
    size_t idx = phys / PAGE_SIZE;
    pmm_bitmap[idx / 8] &= ~(1U << (idx % 8));
}

uintptr_t pmm_alloc_page(void)
{
    for (size_t i = 0; i < sizeof(pmm_bitmap) * 8; i++)
    {
        if (!(pmm_bitmap[i / 8] & (1U << (i % 8))))
        {
            uintptr_t a = i * PAGE_SIZE;
            pmm_mark_used(a);
            return a;
        }
    }
    return 0;
}

void pmm_free_page(uintptr_t phys)
{
    pmm_mark_free(phys);
}

static void pmm_init(void)
{
    for (size_t i = 0; i < sizeof(pmm_bitmap); i++)
        pmm_bitmap[i] = 0xFF;

    for (uintptr_t a = 0x100000; a < 0x400000; a += PAGE_SIZE)
    {
        pmm_mark_free(a);
    }

    uintptr_t bm_start = (uintptr_t)pmm_bitmap;
    uintptr_t bm_end = bm_start + sizeof(pmm_bitmap);
    for (uintptr_t a = bm_start; a < bm_end; a += PAGE_SIZE)
    {
        pmm_mark_used(a);
    }
}

static void print_dec(uint32_t val, size_t *cx, size_t *cy)
{
    if (val == 0)
    {
        vga_putc('0', cx, cy);
        return;
    }
    char buf[10];
    int p = 0;
    while (val > 0)
    {
        buf[p++] = '0' + (val % 10);
        val /= 10;
    }
    while (p > 0)
    {
        vga_putc(buf[--p], cx, cy);
    }
}

static void print_hex8(uint8_t v, size_t *cx, size_t *cy)
{
    const char *hex = "0123456789ABCDEF";
    vga_putc(hex[v >> 4], cx, cy);
    vga_putc(hex[v & 0x0F], cx, cy);
}

static int strcmp(const char *a, const char *b)
{
    while (*a && *b && *a == *b)
    {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

static int atoi_d(const char *s, uint32_t *out)
{
    *out = 0;
    while (*s >= '0' && *s <= '9')
    {
        *out = *out * 10 + (*s - '0');
        s++;
    }
    return *s == '\0';
}

static void scroll(size_t *cx, size_t *cy)
{
    for (size_t y = 0; y < HEIGHT - 1; y++)
    {
        for (size_t x = 0; x < WIDTH; x++)
        {
            VGA[y * WIDTH + x] = VGA[(y + 1) * WIDTH + x];
        }
    }
    for (size_t x = 0; x < WIDTH; x++)
    {
        VGA[(HEIGHT - 1) * WIDTH + x] = (VGA_COLOR_YELLOW << 8) | ' ';
    }
    *cy = HEIGHT - 1;
    *cx = 0;
}

static void vga_putc(char ch, size_t *cx, size_t *cy)
{
    if (ch == '\n')
    {
        *cx = 0;
        (*cy)++;
        if (*cy >= HEIGHT)
        {
            scroll(cx, cy);
        }
        return;
    }
    if (ch == '\b')
    {
        if (*cx > 0)
            (*cx)--;
        return;
    }

    size_t pos = (*cy) * WIDTH + (*cx);
    VGA[pos] = (VGA_COLOR_YELLOW << 8) | (uint8_t)ch;
    (*cx)++;
    if (*cx >= WIDTH)
    {
        *cx = 0;
        (*cy)++;
        if (*cy >= HEIGHT)
        {
            scroll(cx, cy);
        }
    }
}

static void print(const char *s, size_t *cx, size_t *cy)
{
    while (*s)
    {
        vga_putc(*s++, cx, cy);
    }
}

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

#define MBR_LBA 0
#define MBR_SIG 0xAA55
#define FAT_START_LBA 2048

struct mbr_part {
    uint8_t  boot_flag;
    uint8_t  start_chs[3];
    uint8_t  type;
    uint8_t  end_chs[3];
    uint32_t lba_start;
    uint32_t sector_count;
} __attribute__((packed));

struct mbr {
    uint8_t bootcode[446];
    struct mbr_part part[4];
    uint16_t sig;
} __attribute__((packed));

struct fat_bpb {
    uint8_t  jump[3];
    char     oem_name[8];
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t  fat_count;
    uint16_t root_entry_count;
    uint16_t total_sectors_16;
    uint8_t  media;
    uint16_t sectors_per_fat_16;
    uint16_t sectors_per_track;
    uint16_t head_count;
    uint32_t hidden_sectors;
    uint32_t total_sectors_32;
} __attribute__((packed));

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

static int ide_read_sector(uint32_t lba, uint8_t *buf, size_t *cx, size_t *cy)
{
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
        if (!(st & ATA_BSY) && (st & ATA_DRQ))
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

static int ide_write_sector(uint32_t lba, const uint8_t *buf, size_t *cx, size_t *cy)
{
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
                uint16_t word = buf[i * 2] | ((uint16_t)buf[i * 2 + 1] << 8);
                outw(IDE_DATA, word);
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
    if (ide_wait_not_busy(cx, cy) != 0)
    {
        print("write: flush cache warning, ignored\n", cx, cy);
    }

    uint8_t st = inb(IDE_STATUS);
    if (st & ATA_ERR)
    {
        print("write: post write error\n", cx, cy);
        return -1;
    }
    return 0;
}

static void cmd_partinfo(size_t *cx, size_t *cy)
{
    uint8_t buf[512];
    if (ide_read_sector(MBR_LBA, buf, cx, cy) != 0)
    {
        print("partinfo: read MBR failed\n", cx, cy);
        return;
    }
    struct mbr *mbr = (struct mbr *)buf;

    if (mbr->sig != MBR_SIG)
    {
        print("partinfo: invalid MBR signature\n", cx, cy);
        return;
    }

    print("MBR partition table:\n", cx, cy);
    for (int i = 0; i < 4; i++)
    {
        struct mbr_part *p = &mbr->part[i];
        if (p->type == 0)
        {
            print("  part ", cx, cy);
            print_dec(i, cx, cy);
            print(": empty\n", cx, cy);
            continue;
        }
        print("  part ", cx, cy);
        print_dec(i, cx, cy);
        print(" type=", cx, cy);
        print_hex8(p->type, cx, cy);
        print(" start=", cx, cy);
        print_dec(p->lba_start, cx, cy);
        print(" size=", cx, cy);
        print_dec(p->sector_count, cx, cy);
        print("\n", cx, cy);
    }
}

static void cmd_fatinfo(size_t *cx, size_t *cy)
{
    uint8_t buf[512];
    if (ide_read_sector(FAT_START_LBA, buf, cx, cy) != 0)
    {
        print("fatinfo: read failed\n", cx, cy);
        return;
    }
    struct fat_bpb *bpb = (struct fat_bpb *)buf;

    print("FAT start LBA: ", cx, cy);
    print_dec(FAT_START_LBA, cx, cy);
    print("\n", cx, cy);

    print("bytes/sector: ", cx, cy);
    print_dec(bpb->bytes_per_sector, cx, cy);
    print("\n", cx, cy);

    print("sectors/cluster: ", cx, cy);
    print_dec(bpb->sectors_per_cluster, cx, cy);
    print("\n", cx, cy);

    print("FAT count: ", cx, cy);
    print_dec(bpb->fat_count, cx, cy);
    print("\n", cx, cy);

    print("root entries: ", cx, cy);
    print_dec(bpb->root_entry_count, cx, cy);
    print("\n", cx, cy);
}

static void cmd_vm_stat(size_t *cx, size_t *cy)
{
    size_t free_pages = 0;
    size_t total_pages = sizeof(pmm_bitmap) * 8;
    for (size_t i = 0; i < total_pages; i++)
    {
        if (!(pmm_bitmap[i / 8] & (1U << (i % 8))))
        {
            free_pages++;
        }
    }
    print("XuanWu Virtual Memory Statistics:\n", cx, cy);
    print("Pages free: ", cx, cy);
    print_dec((uint32_t)free_pages, cx, cy);
    print("\n", cx, cy);
}

static void cmd_memtest(size_t *cx, size_t *cy)
{
    uintptr_t p = pmm_alloc_page();
    if (p != 0)
    {
        print("alloc ok, free now\n", cx, cy);
        pmm_free_page(p);
    }
    else
    {
        print("alloc failed\n", cx, cy);
    }
}

static void cmd_diskread(const char *arg, size_t *cx, size_t *cy)
{
    uint32_t lba;
    if (!atoi_d(arg, &lba))
    {
        print("diskread: need sector number\n", cx, cy);
        return;
    }
    uint8_t buf[512];
    if (ide_read_sector(lba, buf, cx, cy) != 0)
    {
        print("diskread: IDE failed\n", cx, cy);
        return;
    }
    print("sector ", cx, cy);
    print_dec(lba, cx, cy);
    print(" (first 16 bytes):\n", cx, cy);

    for (int i = 0; i < 16; i++)
    {
        print_hex8(buf[i], cx, cy);
        vga_putc(' ', cx, cy);
    }
    print("\n... truncated\n", cx, cy);
}

static void cmd_diskwrite(const char *arg, size_t *cx, size_t *cy)
{
    uint32_t lba;
    if (!atoi_d(arg, &lba))
    {
        print("diskwrite: need sector number\n", cx, cy);
        return;
    }
    uint8_t buf[512] = {0};
    for (int i = 0; i < 512; i++)
        buf[i] = (uint8_t)('A' + (i % 26));
    if (ide_write_sector(lba, buf, cx, cy) != 0)
    {
        print("diskwrite: IDE error\n", cx, cy);
        return;
    }
    print("wrote test pattern to sector ", cx, cy);
    print_dec(lba, cx, cy);
    print("\n", cx, cy);
}

static void run_cmd(const char *cmdline, size_t *cx, size_t *cy)
{
    const char *cmd = cmdline;
    const char *arg = NULL;
    const char *p = cmdline;

    while (*p && *p != ' ')
        p++;
    if (*p == ' ')
    {
        *((char *)p) = '\0';
        p++;
        while (*p == ' ')
            p++;
        if (*p != '\0')
            arg = p;
    }

    if (strcmp(cmd, "uname") == 0)
    {
        if (arg == NULL)
        {
            print("XuanWu 0.0.16\n", cx, cy);
        }
        else if (strcmp(arg, "-s") == 0)
        {
            print("XuanWu\n", cx, cy);
        }
        else if (strcmp(arg, "-r") == 0)
        {
            print("0.0.16\n", cx, cy);
        }
        else if (strcmp(arg, "-m") == 0)
        {
            print("i386\n", cx, cy);
        }
        else if (strcmp(arg, "-a") == 0)
        {
            print("XuanWu 0.0.16 i386\n", cx, cy);
        }
        else
        {
            print("uname: invalid option\n", cx, cy);
        }
    }
    else if (strcmp(cmd, "help") == 0)
    {
        print("Built-in commands:\n", cx, cy);
        print("  uname    Print system information\n", cx, cy);
        print("  help     Show this help message\n", cx, cy);
        print("  vm_stat  Show virtual memory statistics\n", cx, cy);
        print("  memtest  Test physical memory allocator\n", cx, cy);
        print("  partinfo Show MBR partition table\n", cx, cy);
        print("  fatinfo  Show FAT volume info (fixed LBA 2048)\n", cx, cy);
        print("  diskread N  Read IDE sector N\n", cx, cy);
        print("  diskwrite N Write test pattern to sector N\n", cx, cy);
    }
    else if (strcmp(cmd, "vm_stat") == 0)
    {
        cmd_vm_stat(cx, cy);
    }
    else if (strcmp(cmd, "memtest") == 0)
    {
        cmd_memtest(cx, cy);
    }
    else if (strcmp(cmd, "partinfo") == 0)
    {
        cmd_partinfo(cx, cy);
    }
    else if (strcmp(cmd, "fatinfo") == 0)
    {
        cmd_fatinfo(cx, cy);
    }
    else if (strcmp(cmd, "diskread") == 0)
    {
        if (arg == NULL)
        {
            print("diskread: missing sector number\n", cx, cy);
            return;
        }
        cmd_diskread(arg, cx, cy);
    }
    else if (strcmp(cmd, "diskwrite") == 0)
    {
        if (arg == NULL)
        {
            print("diskwrite: missing sector number\n", cx, cy);
            return;
        }
        cmd_diskwrite(arg, cx, cy);
    }
    else
    {
        print("unknown command\n", cx, cy);
    }
}

void kmain(void)
{
    pmm_init();

    size_t cursor_x = 0;
    size_t cursor_y = 0;
    char buf[BUF_LEN] = {0};
    uint8_t buf_idx = 0;

    clear_screen();
    set_cursor_shape(6, 7);
    print("XuanWu booted.\n", &cursor_x, &cursor_y);
    print("XuanWu ~ % ", &cursor_x, &cursor_y);

    uint16_t pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
    set_cursor(pos);

    for (;;)
    {
        uint8_t c = kb_poll();
        if (c == 0)
            continue;

        if (c == 0x0D)
        {
            vga_putc('\n', &cursor_x, &cursor_y);
            buf[buf_idx] = '\0';
            run_cmd(buf, &cursor_x, &cursor_y);
            buf_idx = 0;
            print("XuanWu ~ % ", &cursor_x, &cursor_y);
            pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
            set_cursor(pos);
        }
        else if (c == 0x08)
        {
            if (buf_idx > 0)
            {
                buf_idx--;
                cursor_x--;
                size_t back_pos = cursor_y * WIDTH + cursor_x;
                VGA[back_pos] = (VGA_COLOR_YELLOW << 8) | ' ';
                pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
                set_cursor(pos);
            }
        }
        else if (buf_idx < BUF_LEN - 1)
        {
            buf[buf_idx++] = (char)c;
            vga_putc((char)c, &cursor_x, &cursor_y);
        }

        pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
        set_cursor(pos);
    }
}
