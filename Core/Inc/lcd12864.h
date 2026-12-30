#ifndef LCD12864_H
#define LCD12864_H

#include <stdint.h>

/* AMPIRE128X64 / KS0108 graphical LCD, 8-bit parallel, 128x64 pixels. */
void lcd_init(void);
void lcd_fb_clear(void);
void lcd_fb_draw_text(uint8_t page, uint8_t column, const char *text);
void lcd_fb_draw_center(uint8_t page, const char *text);
void lcd_flush(void);

#endif /* LCD12864_H */
