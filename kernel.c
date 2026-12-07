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
    const char *cmd = cmdline;
    const char *arg = NULL;
    const char *p = cmdline;

    // 找到第一个非空白后的空格，分割命令和参数
    while (*p)
    {
        if (*p == ' ')
        {
            p++;
            while (*p == ' ') p++;
            if (*p != '\0')
                arg = p;
            break;
        }
        p++;
    }

    // 先比较命令，到空格为止
    size_t cmd_len = 0;
    while (cmd[cmd_len] && cmd[cmd_len] != ' ') cmd_len++;
    if (cmd_len == 5 && strcmp(cmd, "uname") == 0)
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
        else
        {
            print("uname: invalid option\n", cx, cy);
        }
    }
    else if (cmd_len == 4 && strcmp(cmd, "help") == 0)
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

    print("=== C Shell XuanWu Kernel ===\n", &cursor_x, &cursor_y);
    print("$ ", &cursor_x, &cursor_y);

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
            print("$ ", &cursor_x, &cursor_y);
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
            print("$ ", &cursor_x, &cursor_y);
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
