/*
 * STM32F103C8T6 simple waveform generator - interactive front end.
 *
 * Flow: SIN/SQR/TRI/SAW -> peak voltage -> frequency -> ENT confirmation -> output.
 * Any invalid numeric entry displays "WRONG INPUT", clears the entry and stays
 * on that parameter for a new attempt. RESET stops generation at any time and
 * returns to waveform selection. There is intentionally no BACK key or history.
 */
#include "stm32f10x.h"
#include "wavegen.h"
#include "lcd12864.h"
#include "keypad.h"

#define INPUT_MAX 7u

typedef enum {
    ST_SELECT = 0,
    ST_PEAK,
    ST_FREQ,
    ST_CONFIRM,
    ST_RUN
} ui_state_t;

static ui_state_t s_state;
static uint8_t s_wave;
static uint8_t s_error;
static uint8_t s_input_len;
static char s_input[INPUT_MAX + 1u];
static uint16_t s_peak_cv;
static uint32_t s_frequency_hz;

static const char *const k_wave_short[4] = { "SINE", "SQUARE", "TRIANGLE", "SAWTOOTH" };

static void gpio_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN |
                    RCC_APB2ENR_IOPCEN | RCC_APB2ENR_AFIOEN;

    /* PA0..PA7: LCD data outputs, 2 MHz push-pull. */
    GPIOA->CRL = 0x22222222u;
    /* PA8..PA11: keypad rows, outputs. Keep PA12..PA15 at reset state. */
    GPIOA->CRH = (GPIOA->CRH & 0xFFFF0000u) | 0x00002222u;

    /* PB0..PB7: DAC data, outputs. PB8..PB12: LCD controls, outputs. */
    GPIOB->CRL = 0x22222222u;
    /* PB13..PB15: keypad columns, input with pull-up (CNF=10, MODE=00). */
    GPIOB->CRH = 0x88822222u;

    /* PC13/PC14: keypad column 3 / RESET, input with pull-up. */
    GPIOC->CRH = 0x48844444u;

    /* Idle levels before enabling peripherals. */
    GPIOA->BRR = 0x000000FFu;          /* LCD data = 0 */
    GPIOA->BSRR = (0x0Fu << 8);        /* rows high */
    GPIOB->ODR = (uint16_t)((1u << 11) | (1u << 12) | (1u << 13) |
                            (1u << 14) | (1u << 15));  /* /CS idle high, cols pull-up */
    GPIOC->BSRR = (1u << 13) | (1u << 14);
}

static void input_clear(void)
{
    s_input_len = 0u;
    s_input[0] = '\0';
}

static void input_append(char ch)
{
    if (s_input_len < INPUT_MAX) {
        s_input[s_input_len++] = ch;
        s_input[s_input_len] = '\0';
    }
}

/* Strict decimal voltage parser. Result is centivolts, 20 mV grid enforced. */
static uint8_t parse_voltage_cv(const char *text, uint16_t *result)
{
    uint32_t whole = 0u;
    uint32_t frac = 0u;
    uint8_t digits = 0u;
    uint8_t seen_dot = 0u;
    uint8_t frac_digits = 0u;

    if (*text == '\0') {
        return 0u;
    }
    while (*text != '\0') {
        char ch = *text++;
        if (ch >= '0' && ch <= '9') {
            uint32_t digit = (uint32_t)(ch - '0');
            digits = 1u;
            if (seen_dot == 0u) {
                if (whole < 100000u) {
                    whole = whole * 10u + digit;
                }
            } else if (frac_digits < 2u) {
                frac = frac * 10u + digit;
                frac_digits++;
            } else if (digit != 0u) {
                return 0u;             /* more than two significant decimals */
            }
        } else if (ch == '.' && seen_dot == 0u) {
            seen_dot = 1u;
        } else {
            return 0u;
        }
    }
    if (digits == 0u || whole > 500u) {
        return 0u;
    }
    if (frac_digits == 0u) {
        frac = 0u;
    } else if (frac_digits == 1u) {
        frac *= 10u;
    }
    {
        uint32_t cv = whole * 100u + frac;
        if (cv > WAVEGEN_PEAK_MAX_CV || (cv % WAVEGEN_STEP_CV) != 0u) {
            return 0u;
        }
        *result = (uint16_t)cv;
    }
    return 1u;
}

static uint8_t parse_frequency_hz(const char *text, uint32_t *result)
{
    uint32_t value = 0u;
    uint8_t digits = 0u;

    if (*text == '\0') {
        return 0u;
    }
    while (*text != '\0') {
        char ch = *text++;
        if (ch < '0' || ch > '9') {
            return 0u;
        }
        digits = 1u;
        if (value <= WAVEGEN_FREQ_MAX_HZ) {
            value = value * 10u + (uint32_t)(ch - '0');
        }
    }
    if (digits == 0u || value < WAVEGEN_FREQ_MIN_HZ || value > WAVEGEN_FREQ_MAX_HZ) {
        return 0u;
    }
    *result = value;
    return 1u;
}

static uint8_t append_string(char *dst, uint8_t pos, const char *src)
{
    while (*src != '\0') {
        dst[pos++] = *src++;
    }
    return pos;
}

static void make_peak_line(char *out, const char *prefix, uint16_t cv)
{
    uint8_t p = append_string(out, 0u, prefix);
    out[p++] = ' ';
    out[p++] = (char)('0' + (cv / 100u));
    out[p++] = '.';
    out[p++] = (char)('0' + ((cv / 10u) % 10u));
    out[p++] = (char)('0' + (cv % 10u));
    out[p++] = ' ';
    out[p++] = 'V';
    out[p] = '\0';
}

static void make_wave_freq_line(char *out, uint8_t wave, uint32_t hz)
{
    char digits[6];
    uint8_t n = 0u;
    uint8_t p = append_string(out, 0u, k_wave_short[wave & 3u]);
    out[p++] = ' ';
    do {
        digits[n++] = (char)('0' + (hz % 10u));
        hz /= 10u;
    } while (hz != 0u && n < sizeof(digits));
    while (n > 0u) {
        out[p++] = digits[--n];
    }
    out[p++] = ' ';
    out[p++] = 'H';
    out[p++] = 'Z';
    out[p] = '\0';
}

static void draw_input_line(uint8_t page, const char *prefix)
{
    char line[18];
    uint8_t p = append_string(line, 0u, prefix);
    p = append_string(line, p, s_input);
    line[p++] = '_';
    line[p] = '\0';
    lcd_fb_draw_text(page, 0u, line);
}

static void ui_draw(void)
{
    char line[18];

    lcd_fb_clear();
    switch (s_state) {
    case ST_SELECT:
        lcd_fb_draw_center(0u, "WAVE GENERATOR");
        lcd_fb_draw_center(2u, "SELECT WAVEFORM");
        lcd_fb_draw_center(4u, "SIN SQR TRI SAW");
        lcd_fb_draw_center(6u, "PRESS A WAVE KEY");
        break;

    case ST_PEAK:
        if (s_error != 0u) {
            lcd_fb_draw_center(0u, "WRONG INPUT");
            lcd_fb_draw_center(2u, "VALUE CLEARED");
            lcd_fb_draw_center(4u, "0.00 - 5.00 V");
            draw_input_line(6u, "VOLT=");
        } else {
            lcd_fb_draw_center(0u, "PEAK VOLTAGE");
            lcd_fb_draw_center(2u, "0.00 - 5.00 V");
            lcd_fb_draw_center(3u, "STEP 0.02 V");
            draw_input_line(5u, "VOLT=");
            lcd_fb_draw_center(7u, "ENT=CONFIRM");
        }
        break;

    case ST_FREQ:
        if (s_error != 0u) {
            lcd_fb_draw_center(0u, "WRONG INPUT");
            lcd_fb_draw_center(2u, "FREQ CLEARED");
            lcd_fb_draw_center(4u, "8 - 1000 HZ");
            draw_input_line(6u, "FREQ=");
        } else {
            lcd_fb_draw_center(0u, "FREQUENCY");
            lcd_fb_draw_center(2u, "8 - 1000 HZ");
            lcd_fb_draw_center(3u, "INTEGER VALUE");
            draw_input_line(5u, "FREQ=");
            lcd_fb_draw_center(7u, "ENT=CONFIRM");
        }
        break;

    case ST_CONFIRM:
        lcd_fb_draw_center(0u, "CONFIRM OUTPUT");
        make_wave_freq_line(line, s_wave, s_frequency_hz);
        lcd_fb_draw_center(2u, line);
        make_peak_line(line, "PEAK", s_peak_cv);
        lcd_fb_draw_text(4u, 2u, line);
        lcd_fb_draw_center(6u, "ENT=RUN RST=EXIT");
        break;

    case ST_RUN:
    default:
        lcd_fb_draw_center(0u, "OUTPUT ACTIVE");
        make_wave_freq_line(line, s_wave, s_frequency_hz);
        lcd_fb_draw_center(2u, line);
        make_peak_line(line, "PEAK", s_peak_cv);
        lcd_fb_draw_text(4u, 2u, line);
        lcd_fb_draw_center(6u, "RESET = STOP");
        break;
    }
    lcd_flush();
}

static void handle_reset(void)
{
    wavegen_stop();
    s_state = ST_SELECT;
    s_error = 0u;
    input_clear();
    ui_draw();
}

static void handle_input_key(char ch)
{
    if (s_error != 0u) {
        s_error = 0u;
        input_clear();
    }
    input_append(ch);
    ui_draw();
}

static void ui_process_key(keypad_key_t key)
{
    if (key == KEY_RESET) {
        handle_reset();
        return;
    }

    switch (s_state) {
    case ST_SELECT:
        if (key == KEY_SIN) {
            s_wave = WAVE_SINE;
        } else if (key == KEY_SQR) {
            s_wave = WAVE_SQUARE;
        } else if (key == KEY_TRI) {
            s_wave = WAVE_TRIANGLE;
        } else if (key == KEY_SAW) {
            s_wave = WAVE_SAWTOOTH;
        } else {
            break;
        }
        s_state = ST_PEAK;
        s_error = 0u;
        input_clear();
        ui_draw();
        break;

    case ST_PEAK:
        if (key >= KEY_0 && key <= KEY_DOT) {
            handle_input_key((key == KEY_DOT) ? '.' : (char)('0' + (int)(key - KEY_0)));
        } else if (key == KEY_ENTER) {
            uint16_t cv;
            if (parse_voltage_cv(s_input, &cv) != 0u) {
                s_peak_cv = cv;
                s_state = ST_FREQ;
                s_error = 0u;
                input_clear();
            } else {
                s_error = 1u;
                input_clear();
            }
            ui_draw();
        }
        break;

    case ST_FREQ:
        if (key >= KEY_0 && key <= KEY_DOT) {
            handle_input_key((key == KEY_DOT) ? '.' : (char)('0' + (int)(key - KEY_0)));
        } else if (key == KEY_ENTER) {
            uint32_t hz;
            if (parse_frequency_hz(s_input, &hz) != 0u) {
                s_frequency_hz = hz;
                s_state = ST_CONFIRM;
                s_error = 0u;
                input_clear();
            } else {
                s_error = 1u;
                input_clear();
            }
            ui_draw();
        }
        break;

    case ST_CONFIRM:
        if (key == KEY_ENTER) {
            wavegen_prepare(s_wave, s_peak_cv, s_frequency_hz);
            s_state = ST_RUN;
            s_error = 0u;
            ui_draw();
            wavegen_start();
        }
        break;

    case ST_RUN:
    default:
        /* Only RESET changes anything while the waveform is active. */
        break;
    }
}

int main(void)
{
    gpio_init();
#if defined(WAVEGEN_TEST_MARKER)
    /* PA12 is a verification-only cycle marker, not present in normal builds. */
    GPIOA->CRH = (GPIOA->CRH & ~(0xFu << 16)) | (0x2u << 16);
    GPIOA->BRR = (1u << 12);
#endif
    wavegen_init();
#if !defined(WAVEGEN_TEST_QUIET)
    lcd_init();
#endif
    keypad_init();

#if defined(WAVEGEN_TEST_WAVE) && defined(WAVEGEN_TEST_PEAK_CV) && defined(WAVEGEN_TEST_FREQ_HZ)
    /* Verification build only: directly arm a known case and hold the output. */
    s_wave = (uint8_t)(WAVEGEN_TEST_WAVE);
    s_peak_cv = (uint16_t)(WAVEGEN_TEST_PEAK_CV);
    s_frequency_hz = (uint32_t)(WAVEGEN_TEST_FREQ_HZ);
    s_state = ST_RUN;
    s_error = 0u;
    input_clear();
    wavegen_prepare(s_wave, s_peak_cv, s_frequency_hz);
#if !defined(WAVEGEN_TEST_QUIET)
    ui_draw();
#endif
#if defined(WAVEGEN_TEST_START)
    /* Verification-only edge that separates startup traffic from output samples. */
    GPIOA->CRH = (GPIOA->CRH & ~(0xFu << 16)) | (0x2u << 16);
    GPIOA->BSRR = (1u << 12);
#endif
    wavegen_start();
    for (;;) {
        __NOP();
    }
#elif defined(WAVEGEN_TEST_UI_SCRIPT)
    /* Verification build: feed the same key handler without physical switches. */
    s_state = ST_SELECT;
    s_error = 0u;
    s_wave = WAVE_SINE;
    s_peak_cv = 0u;
    s_frequency_hz = 0u;
    input_clear();
    wavegen_stop();
    ui_draw();

#if WAVEGEN_TEST_UI_SCRIPT == 1
    /* Select SINE, type 10 V, then ENTER: must show WRONG INPUT + VALUE CLEARED. */
    ui_process_key(KEY_SIN);
    ui_process_key(KEY_1);
    ui_process_key(KEY_0);
    ui_process_key(KEY_ENTER);
#elif WAVEGEN_TEST_UI_SCRIPT == 2
    /* SINE -> 1.20 V -> 677 Hz -> ENTER to run. */
    ui_process_key(KEY_SIN);
    ui_process_key(KEY_1);
    ui_process_key(KEY_DOT);
    ui_process_key(KEY_2);
    ui_process_key(KEY_0);
    ui_process_key(KEY_ENTER);
    ui_process_key(KEY_6);
    ui_process_key(KEY_7);
    ui_process_key(KEY_7);
    ui_process_key(KEY_ENTER);
    ui_process_key(KEY_ENTER);
#elif WAVEGEN_TEST_UI_SCRIPT == 3
    /* SQUARE -> 5.00 V -> 2000 Hz, then ENTER: must show WRONG INPUT + FREQ CLEARED. */
    ui_process_key(KEY_SQR);
    ui_process_key(KEY_5);
    ui_process_key(KEY_DOT);
    ui_process_key(KEY_0);
    ui_process_key(KEY_0);
    ui_process_key(KEY_ENTER);
    ui_process_key(KEY_2);
    ui_process_key(KEY_0);
    ui_process_key(KEY_0);
    ui_process_key(KEY_0);
    ui_process_key(KEY_ENTER);
#elif WAVEGEN_TEST_UI_SCRIPT == 4
    /* Start a valid output and then RESET: must return to waveform selection. */
    ui_process_key(KEY_SIN);
    ui_process_key(KEY_1);
    ui_process_key(KEY_DOT);
    ui_process_key(KEY_2);
    ui_process_key(KEY_0);
    ui_process_key(KEY_ENTER);
    ui_process_key(KEY_6);
    ui_process_key(KEY_7);
    ui_process_key(KEY_7);
    ui_process_key(KEY_ENTER);
    ui_process_key(KEY_ENTER);
    ui_process_key(KEY_RESET);
#endif
    for (;;) {
        __NOP();
    }
#else
    s_state = ST_SELECT;
    s_error = 0u;
    s_wave = WAVE_SINE;
    s_peak_cv = 0u;
    s_frequency_hz = 0u;
    input_clear();
    wavegen_stop();
    ui_draw();

    for (;;) {
        ui_process_key(keypad_get_key());
    }
#endif
}
