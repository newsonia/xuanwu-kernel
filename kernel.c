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
    if (n == (size_t)-1) return 0;
    return (unsigned char)*a - (unsigned char)*b;
}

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

static void run_cmd(const char *cmdline, size_t *cx, size_t *cy)
{
    const char *p = cmdline;
    const char *arg = NULL;

    // 跳过命令，找到第一个参数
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
        print("built-in: uname, help\n", cx, cy);
    }
    else
    {
        print("unknown command\n", cx, cy);
    }
}

void kmain(void)
{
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
            putc('\n', &cursor_x, &cursor_y);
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
            putc(c, &cursor_x, &cursor_y);
            pos = (uint16_t)(cursor_y * WIDTH + cursor_x);
            set_cursor(pos);
        }
    }
}
