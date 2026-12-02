#include <stdint.h>
#include <stddef.h>

extern void outb(uint16_t port, uint8_t val);
extern uint8_t inb(uint16_t port);
extern uint8_t kb_poll(void);
extern void clear_screen(void);
extern void set_cursor_shape(uint8_t top, uint8_t bottom);

#define VGA ((volatile uint16_t *)0xB8000)
#define VGA_COLOR_YELLOW 0x0E
#define WIDTH 80
#define HEIGHT 25
#define BUF_LEN 64

static void putc(char ch, size_t *cx, size_t *cy)
{
    if (ch == '\n')
    {
        *cx = 0;
        (*cy)++;
        if (*cy >= HEIGHT)
            *cy = 0;
        return;
    }
    size_t pos = (*cy) * WIDTH + (*cx);
    VGA[pos] = ((uint16_t)VGA_COLOR_YELLOW << 8) | ch;
    (*cx)++;
    if (*cx >= WIDTH)
    {
        *cx = 0;
        (*cy)++;
    }
}

static void print(const char *s, size_t *cx, size_t *cy)
{
    while (*s)
    {
        putc(*s++, cx, cy);
    }
}

void kmain(void)
{
    size_t cursor_x = 0;
    size_t cursor_y = 0;
    char buf[BUF_LEN] = {0};
    uint8_t buf_idx = 0;

    clear_screen();
    set_cursor_shape(0x06, 0x07);
    print("=== C Shell XuanWu Kernel ===\n", &cursor_x, &cursor_y);
    print("$ ", &cursor_x, &cursor_y);

    for (;;)
    {
        uint8_t c = kb_poll();
        if (c == 0)
            continue;

        if (c == 0x1B)
        {
            clear_screen();
            cursor_x = 0;
            cursor_y = 0;
            buf_idx = 0;
            print("$ ", &cursor_x, &cursor_y);
            continue;
        }
        if (c == 0x0D)
        {
            putc('\n', &cursor_x, &cursor_y);
            buf[buf_idx] = 0;
            buf_idx = 0;
            print("$ ", &cursor_x, &cursor_y);
            continue;
        }
        if (c == 0x08)
        {
            if (buf_idx > 0)
            {
                buf_idx--;
                if (cursor_x > 0)
                    cursor_x--;
                size_t pos = cursor_y * WIDTH + cursor_x;
                VGA[pos] = ((uint16_t)VGA_COLOR_YELLOW << 8) | ' ';
            }
            continue;
        }
        if (c >= 0x20 && c <= 0x7E && buf_idx < BUF_LEN - 1)
        {
            buf[buf_idx++] = c;
            putc(c, &cursor_x, &cursor_y);
        }
    }
}
