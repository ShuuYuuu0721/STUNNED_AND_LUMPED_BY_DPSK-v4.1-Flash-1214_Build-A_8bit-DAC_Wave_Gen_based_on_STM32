#ifndef WAVEGEN_H
#define WAVEGEN_H

#include <stdint.h>

/* DDS sample rate: TIM2 clock 72 MHz / (ARR + 1 = 1125) = 64 kHz. */
#define WAVEGEN_SAMPLE_RATE_HZ 64000u
#define WAVEGEN_TIMER_ARR      1124u

#define WAVEGEN_FREQ_MIN_HZ    8u
#define WAVEGEN_FREQ_MAX_HZ    1000u
/* Voltage is represented in centivolts: 0..500 == 0.00..5.00 V. */
#define WAVEGEN_PEAK_MAX_CV    500u
#define WAVEGEN_STEP_CV        2u        /* 20 mV = one DAC LSB at VREF 5.12 V */

typedef enum {
    WAVE_SINE = 0,
    WAVE_SQUARE = 1,
    WAVE_TRIANGLE = 2,
    WAVE_SAWTOOTH = 3
} wave_kind_t;

void wavegen_init(void);
uint32_t wavegen_frequency_to_increment(uint32_t freq_hz);
void wavegen_prepare(uint8_t wave, uint16_t peak_cv, uint32_t freq_hz);
void wavegen_start(void);
void wavegen_stop(void);

uint8_t wavegen_running(void);
uint16_t wavegen_peak_cv(void);
uint32_t wavegen_frequency_hz(void);
uint32_t wavegen_phase_increment(void);
uint8_t wavegen_output_code(uint8_t index);
const char *wavegen_name(uint8_t wave);

#endif /* WAVEGEN_H */
