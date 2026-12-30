/*
 * 4x4 matrix keypad + dedicated RESET button.
 * Rows: PA8..PA11 (drive one row low at a time).
 * Cols: PB13..PB15 and PC13 (input with internal pull-up, active low).
 * RESET: PC14 input with internal pull-up, active low.
 */
#include "keypad.h"
#include "stm32f10x.h"

#define ROW_MASK       ((1u << 8) | (1u << 9) | (1u << 10) | (1u << 11))

static const uint8_t k_keymap[4][4] = {
    { KEY_1, KEY_2, KEY_3, KEY_SIN },
    { KEY_4, KEY_5, KEY_6, KEY_SQR },
    { KEY_7, KEY_8, KEY_9, KEY_TRI },
    { KEY_0, KEY_DOT, KEY_ENTER, KEY_SAW }
};

void keypad_init(void)
{
    /* Rows PA8..PA11 are configured as outputs in main.c. Start high. */
    GPIOA->BSRR = ROW_MASK;

    /* Column pull-ups are selected by ODR=1 while pins are inputs. */
    GPIOB->BSRR = (1u << 13) | (1u << 14) | (1u << 15);
    GPIOC->BSRR = (1u << 13) | (1u << 14);
}

static void keypad_delay_ms(uint16_t ms)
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

static keypad_key_t keypad_scan_raw(void)
{
    uint8_t row;
    uint8_t cols;

    if ((GPIOC->IDR & (1u << 14)) == 0u) {
        return KEY_RESET;
    }

    for (row = 0u; row < 4u; row++) {
        /* BSRR bits 0..15 set pins. ROW_MASK therefore drives all rows high. */
        GPIOA->BSRR = ROW_MASK;
        GPIOA->BRR = (row == 0u) ? (1u << 8) :
                     (row == 1u) ? (1u << 9) :
                     (row == 2u) ? (1u << 10) : (1u << 11);
        /* Small settle time (input capacitance and switch matrix). */
        __NOP(); __NOP(); __NOP(); __NOP();
        __NOP(); __NOP(); __NOP(); __NOP();

        cols = 0u;
        if ((GPIOB->IDR & (1u << 13)) == 0u) cols |= 1u;
        if ((GPIOB->IDR & (1u << 14)) == 0u) cols |= 2u;
        if ((GPIOB->IDR & (1u << 15)) == 0u) cols |= 4u;
        if ((GPIOC->IDR & (1u << 13)) == 0u) cols |= 8u;

        if (cols != 0u) {
            GPIOA->BSRR = ROW_MASK;
            if (cols & 1u) return (keypad_key_t)k_keymap[row][0];
            if (cols & 2u) return (keypad_key_t)k_keymap[row][1];
            if (cols & 4u) return (keypad_key_t)k_keymap[row][2];
            return (keypad_key_t)k_keymap[row][3];
        }
    }
    GPIOA->BSRR = ROW_MASK;
    return KEY_NONE;
}

keypad_key_t keypad_get_key(void)
{
    keypad_key_t key;
    keypad_key_t again;

    for (;;) {
        key = keypad_scan_raw();
        if (key != KEY_NONE) {
            keypad_delay_ms(15u);
            again = keypad_scan_raw();
            if (again != key) {
                continue;
            }
            while (keypad_scan_raw() == key) {
                /* Wait for release; TIM2 keeps generating during this wait. */
            }
            keypad_delay_ms(15u);
            return key;
        }
    }
}
