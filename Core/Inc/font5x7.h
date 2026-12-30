#ifndef FONT5X7_H
#define FONT5X7_H

#include <stdint.h>

/* Printable ASCII 0x20..0x7E, five column bytes per glyph, bit 0 = top row. */
extern const uint8_t g_font5x7[95][5];

#endif /* FONT5X7_H */
