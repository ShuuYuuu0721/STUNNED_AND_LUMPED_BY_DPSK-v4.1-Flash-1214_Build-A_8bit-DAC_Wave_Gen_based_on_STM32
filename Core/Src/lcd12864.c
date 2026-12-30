/*
 * AMPIRE128X64 graphical LCD (two KS0108 controllers, 128x64 pixels).
 *
 * Data bus : PA0..PA7 -> DB0..DB7
 * RS       : PB8
 * R/W      : PB9
 * E        : PB10 (falling edge latches)
 * /CS1     : PB11 (active low, left 64 columns)
 * /CS2     : PB12 (active low, right 64 columns)
 * /RST     : tied high
 *
 * The AMPIRE model uses active-low chip selects (its INVERT property lists
 * CS1/CS2), unlike the generic KS0108 datasheet convention. Each controller
 * owns 8 pages x 64 columns; data bits are written top-to-bottom in a page.
 */
#include "lcd12864.h"
#include "font5x7.h"
#include "stm32f10x.h"

#define LCD_RS   (1u << 8)
#define LCD_RW   (1u << 9)
#define LCD_E    (1u << 10)
#define LCD_CS1  (1u << 11)
#define LCD_CS2  (1u << 12)
#define LCD_ALL  (LCD_RS | LCD_RW | LCD_E | LCD_CS1 | LCD_CS2)

static uint8_t s_fb[8][128];

static void lcd_delay_us(uint32_t us)
{
    SysTick->LOAD = (SystemCoreClock / 1000000u) - 1u;
    SysTick->VAL = 0u;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    while (us-- > 0u) {
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0u) {
        }
    }
    SysTick->CTRL = 0u;
}

static void lcd_delay_ms(uint16_t ms)
{
    SysTick->LOAD = (SystemCoreClock / 1000u) - 1u;
    SysTick->VAL = 0u;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    while (ms-- > 0u) {
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0u) {
        }
    }
    SysTick->CTRL = 0u;
}

static void lcd_select(uint8_t chip)
{
    GPIOB->BSRR = LCD_CS1 | LCD_CS2;   /* both inactive (high) */
    if (chip == 0u) {
        GPIOB->BRR = LCD_CS1;
    } else {
        GPIOB->BRR = LCD_CS2;
    }
}

static void lcd_write_byte(uint8_t chip, uint8_t rs, uint8_t value)
{
    /* RS/RW and chip select are set up before E rises. */
    lcd_select(chip);
    if (rs != 0u) {
        GPIOB->BSRR = LCD_RS;
    } else {
        GPIOB->BRR = LCD_RS;
    }
    GPIOB->BRR = LCD_RW | LCD_E;

    /* Update only PA0..PA7; PB0..PB7 carries DAC data and is not touched here. */
    GPIOA->ODR = (uint16_t)((GPIOA->ODR & 0xFF00u) | value);
    lcd_delay_us(1u);

    GPIOB->BSRR = LCD_E;
    lcd_delay_us(2u);
    GPIOB->BRR = LCD_E;
    lcd_delay_us(80u);                 /* KS0108 command/data execution time */
}

static void lcd_command(uint8_t chip, uint8_t command)
{
    lcd_write_byte(chip, 0u, command);
}

void lcd_fb_clear(void)
{
    uint8_t p, c;
    for (p = 0u; p < 8u; p++) {
        for (c = 0u; c < 128u; c++) {
            s_fb[p][c] = 0u;
        }
    }
}

void lcd_fb_draw_text(uint8_t page, uint8_t column, const char *text)
{
    if (page >= 8u || column >= 16u) {
        return;
    }
    while (*text != '\0' && column < 16u) {
        uint8_t ch = (uint8_t)*text++;
        uint8_t glyph = 0u;
        uint8_t i;
        uint8_t base = (uint8_t)(column * 8u);
        if (ch >= 32u && ch <= 126u) {
            glyph = (uint8_t)(ch - 32u);
        }
        for (i = 0u; i < 5u; i++) {
            s_fb[page][base + i] = g_font5x7[glyph][i];
        }
        s_fb[page][base + 5u] = 0u;
        s_fb[page][base + 6u] = 0u;
        s_fb[page][base + 7u] = 0u;
        column++;
    }
}

void lcd_fb_draw_center(uint8_t page, const char *text)
{
    uint8_t len = 0u;
    while (text[len] != '\0' && len < 16u) {
        len++;
    }
    lcd_fb_draw_text(page, (uint8_t)((16u - len) / 2u), text);
}

void lcd_flush(void)
{
    uint8_t chip, page, c;

    for (page = 0u; page < 8u; page++) {
        for (chip = 0u; chip < 2u; chip++) {
            lcd_command(chip, (uint8_t)(0xB8u | page)); /* page address */
            lcd_command(chip, 0x40u);                   /* column 0 */
            for (c = 0u; c < 64u; c++) {
                lcd_write_byte(chip, 1u, s_fb[page][(uint8_t)(chip * 64u + c)]);
            }
        }
    }
    GPIOB->BSRR = LCD_CS1 | LCD_CS2;                    /* deselect both */
}

void lcd_init(void)
{
    /* PA0..PA7 push-pull 2 MHz, PB8..PB12 controls push-pull 2 MHz. */
    lcd_delay_ms(20u);

    lcd_command(0u, 0x3Eu);            /* display OFF */
    lcd_command(1u, 0x3Eu);
    lcd_command(0u, 0xC0u);            /* start line 0 */
    lcd_command(1u, 0xC0u);
    lcd_command(0u, 0xB8u);            /* page 0 */
    lcd_command(1u, 0xB8u);
    lcd_command(0u, 0x40u);            /* column 0 */
    lcd_command(1u, 0x40u);

    lcd_fb_clear();
    lcd_flush();

    lcd_command(0u, 0x3Fu);            /* display ON */
    lcd_command(1u, 0x3Fu);
}
