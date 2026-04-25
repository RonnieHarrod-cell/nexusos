#pragma once
#include <stdint.h>
#include <stdarg.h>

// =============================================================================
// NexusOS Framebuffer Console
// =============================================================================

void fb_init(uint64_t base, uint32_t width, uint32_t height,
             uint32_t pitch, uint32_t format);

void fb_clear(uint32_t colour);
void fb_putpixel(int x, int y, uint32_t colour);
void fb_putchar(char c);
void fb_puts(const char *s);
void fb_printf(const char *fmt, ...);
void fb_set_colour(uint32_t fg, uint32_t bg);