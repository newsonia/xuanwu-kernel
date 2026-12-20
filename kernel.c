#include <stdint.h>
#include <stddef.h>

extern void outb(uint16_t port, uint8_t val);
extern uint8_t inb(uint16_t port);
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

static int strcmp(const char *a, const char *b)
{
    while (*a && *b && *a == *b)
    {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

static int strncmp(const char *a, const char *b, size_t n)
{
    while (n-- > 0 && *a && *b && *a == *b)
    {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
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
        VGA[(HEIGHT - 1) * WIDTH + x] = ((uint16_t)VGA_COLOR_YELLOW << 8) | ' ';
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

    size_t pos = (*cy) * WIDTH + (*cx);
    VGA[pos] = ((uint16_t)VGA_COLOR_YELLOW << 8) | ch;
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

static void cmd_vm_stat(size_t *cx, size_t *cy)
{
    size_t free_pages = 0;
    size_t total_pages = sizeof(pmm_bitmap) * 8;
    for (size_t i = 0; i < total_pages; i++)
    {
        if (!(pmm_bitmap[i / 8] & (1U << (i % 8))))
            free_pages++;
    }

    print("XuanWu Virtual Memory Statistics: (page size of 4096 bytes)\n", cx, cy);
    print("Pages free:                              ", cx, cy);
    print_dec((uint32_t)free_pages, cx, cy);
    print(".\n", cx, cy);
    print("Pages active:                             0.\n", cx, cy);
    print("Pages inactive:                           0.\n", cx, cy);
    print("Pages speculative:                        0.\n", cx, cy);
    print("Pages throttled:                           0.\n", cx, cy);
    print("Pages wired down:                          0.\n", cx, cy);
    print("Pages purgeable:                           0.\n", cx, cy);
    print("\"Translation faults\":                     0.\n", cx, cy);
    print("Pages copy-on-write:                       0.\n", cx, cy);
    print("Pages zero filled:                         0.\n", cx, cy);
    print("Pages reactivated:                         0.\n", cx, cy);
    print("Pages purged:                              0.\n", cx, cy);
    print("File-backed pages:                         0.\n", cx, cy);
    print("Anonymous pages:                           0.\n", cx, cy);
    print("Pages stored in compressor:               0.\n", cx, cy);
    print("Pages occupied by compressor:             0.\n", cx, cy);
    print("Decompressions:                            0.\n", cx, cy);
    print("Compressions:                             0.\n", cx, cy);
    print("Pageins:                                  0.\n", cx, cy);
    print("Pageouts:                                 0.\n", cx, cy);
    print("Swapins:                                  0.\n", cx, cy);
    print("Swapouts:                                 0.\n", cx, cy);
}

static void cmd_memtest(size_t *cx, size_t *cy)
{
    uintptr_t p = pmm_alloc_page();
    if (p)
    {
        print("alloc ok, free now\n", cx, cy);
        pmm_free_page(p);
    }
    else
    {
        print("alloc failed\n", cx, cy);
    }
}

static void run_cmd(const char *cmdline, size_t *cx, size_t *cy)
{
    const char *p = cmdline;
    const char *arg = NULL;

    while (*p && *p != ' ')
        p++;
    while (*p == ' ')
        p++;
    if (*p != '\0')
        arg = p;

    if (strncmp(cmdline, "uname", 5) == 0 && (cmdline[5] == ' ' || cmdline[5] == '\0'))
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
    else if (strcmp(cmdline, "help") == 0)
    {
        print("Built-in commands:\n", cx, cy);
        print("  uname    Print system information\n", cx, cy);
        print("  help     Show this help message\n", cx, cy);
        print("  vm_stat  Show virtual memory statistics\n", cx, cy);
        print("  memtest  Test physical memory allocator\n", cx, cy);
    }
    else if (strcmp(cmdline, "vm_stat") == 0)
    {
        cmd_vm_stat(cx, cy);
    }
    else if (strcmp(cmdline, "memtest") == 0)
    {
        cmd_memtest(cx, cy);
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
    print("Last login: Tue Dec  8 03:49:05 on ttys000\n", &cursor_x, &cursor_y);
    print("XuanWu ~ % ", &cursor_x, &cursor_y);

    uint16_t pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
    set_cursor(pos);

    for (;;)
    {
        uint8_t c = kb_poll();
        if (c == 0) continue;

        if (c == 0x1B)
        {
            clear_screen();
            cursor_x = 0;
            cursor_y = 0;
            buf_idx = 0;
            print("XuanWu ~ % ", &cursor_x, &cursor_y);
            pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
            set_cursor(pos);
            continue;
        }
        if (c == 0x0D)
        {
            vga_putc('\n', &cursor_x, &cursor_y);
            buf[buf_idx] = 0;
            run_cmd(buf, &cursor_x, &cursor_y);
            buf_idx = 0;
            print("XuanWu ~ % ", &cursor_x, &cursor_y);
            pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
            set_cursor(pos);
            continue;
        }
        if (c == 0x08)
        {
            if (buf_idx > 0 && cursor_x > 0)
            {
                buf_idx--;
                cursor_x--;
                pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
                VGA[pos] = ((uint16_t)VGA_COLOR_YELLOW << 8) | ' ';
                set_cursor(pos);
            }
            continue;
        }
        if (c >= 0x20 && c <= 0x7E && buf_idx < BUF_LEN - 1)
        {
            buf[buf_idx++] = c;
            vga_putc(c, &cursor_x, &cursor_y);
            pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
            set_cursor(pos);
        }
    }
}
