#ifndef VGA_H
#define VGA_H

#include <stdint.h>
#include <stddef.h>

#define VGA ((volatile uint16_t *)0xB8000)
#define VGA_COLOR_YELLOW 0x0E
#define WIDTH  80
#define HEIGHT 25

void vga_putc(char ch, size_t *cx, size_t *cy);
void print(const char *s, size_t *cx, size_t *cy);
void print_dec(uint32_t val, size_t *cx, size_t *cy);
void print_hex8(uint8_t v, size_t *cx, size_t *cy);

#endif
