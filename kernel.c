#include <stdint.h>
#include <stddef.h>

extern void outb(uint16_t port, uint8_t val);
extern uint8_t inb(uint16_t port);
extern uint8_t getkey(void);
extern void clear_screen(void);
extern void set_cursor(void);
extern void set_cursor_shape(uint8_t top, uint8_t bottom);

#define VGA ((volatile uint16_t *)0xB8000)
#define VGA_COLOR_GREEN 0x0A
#define VGA_COLOR_YELLOW 0x0E
#define WIDTH 80
#define HEIGHT 25

static size_t cursor_x = 0;
static size_t cursor_y = 0;

static void putc(char ch)
{
    if (ch == '\n')
    {
        cursor_x = 0;
        cursor_y++;
        if (cursor_y >= HEIGHT)
            cursor_y = 0;
        return;
    }
    size_t pos = cursor_y * WIDTH + cursor_x;
    VGA[pos] = ( (uint16_t)VGA_COLOR_YELLOW << 8 ) | ch;
    cursor_x++;
    if (cursor_x >= WIDTH)
    {
        cursor_x = 0;
        cursor_y++;
    }
}

static void print(const char *s)
{
    while (*s)
    {
        putc(*s++);
    }
}

void kmain(void)
{
    clear_screen();
    set_cursor_shape(0x06, 0x07);

    print("\n=== C Shell Ready (XuanWu Kernel) ===\n");
    print("C layer running, keyboard ready.\n");
    print("$ ");

    for(;;)
    {
        uint8_t c = getkey();
        if (c == 0x1B)
        {
            print("\nESC pressed\n$ ");
            continue;
        }
        putc(c);
    }
}
