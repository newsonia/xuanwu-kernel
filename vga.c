#include "vga.h"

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

void vga_putc(char ch, size_t *cx, size_t *cy)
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

void print(const char *s, size_t *cx, size_t *cy)
{
    while (*s)
    {
        vga_putc(*s++, cx, cy);
    }
}

void print_dec(uint32_t val, size_t *cx, size_t *cy)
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

void print_hex8(uint8_t v, size_t *cx, size_t *cy)
{
    const char *hex = "0123456789ABCDEF";
    vga_putc(hex[v >> 4], cx, cy);
    vga_putc(hex[v & 0x0F], cx, cy);
}
