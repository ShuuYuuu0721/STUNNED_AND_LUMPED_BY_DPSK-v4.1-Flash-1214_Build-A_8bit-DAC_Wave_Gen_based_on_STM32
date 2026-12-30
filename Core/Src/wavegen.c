/*
 * Waveform engine for STM32F103C8T6.
 *
 * DAC: external DAC0832, transparent mode, data on PB0..PB7, VREF = +5.12 V.
 * DDS: 32-bit phase accumulator advanced by TIM2 at exactly 64 kHz.
 *      A 256-entry output table is rebuilt only when the user confirms a new
 *      amplitude/waveform, so the ISR performs just one table read per sample.
 */
#include "wavegen.h"
#include "sine_table.h"
#include "stm32f10x.h"

#define DAC_PORT_MASK 0x00FFu
#if defined(WAVEGEN_TEST_MARKER)
#define CYCLE_MARKER_BIT (1u << 12)   /* PA12: verification-only period marker */
#endif

static uint8_t s_output_lut[256];
static volatile uint32_t s_phase;
static volatile uint32_t s_phase_increment;
static volatile uint8_t s_running;
static uint16_t s_peak_cv;
static uint32_t s_frequency_hz;

static uint8_t scale_round(uint16_t amplitude, uint16_t shape, uint16_t denominator)
{
    return (uint8_t)(((uint32_t)amplitude * (uint32_t)shape + (denominator / 2u)) / denominator);
}

void wavegen_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;

    TIM2->CR1 = 0u;
    TIM2->PSC = 0u;
    TIM2->ARR = WAVEGEN_TIMER_ARR;         /* 72 MHz / 1125 = 64 kHz */
    TIM2->EGR = TIM_EGR_UG;                /* load PSC/ARR */
    TIM2->SR = 0u;
    TIM2->DIER = TIM_DIER_UIE;
    NVIC_SetPriority(TIM2_IRQn, 0u);
    NVIC_EnableIRQ(TIM2_IRQn);

    s_running = 0u;
    s_phase = 0u;
    s_phase_increment = 0u;
    s_peak_cv = 0u;
    s_frequency_hz = 0u;
    GPIOB->ODR &= (uint16_t)~DAC_PORT_MASK;
}

uint32_t wavegen_frequency_to_increment(uint32_t freq_hz)
{
    /*
     * inc = round(freq * 2^32 / 64000) = round(freq * 67108.864).
     * For the supported integer range 8..1000 Hz this exact 32-bit form
     * avoids a 64-bit divide in the Cortex-M3 runtime:
     *   freq*67109 - round(freq*136/1000).
     */
    return freq_hz * 67109u - (freq_hz * 136u + 500u) / 1000u;
}

void wavegen_prepare(uint8_t wave, uint16_t peak_cv, uint32_t freq_hz)
{
    uint16_t i;
    uint16_t amplitude = (uint16_t)(peak_cv / WAVEGEN_STEP_CV); /* 0..250 DAC codes */

    if (peak_cv > WAVEGEN_PEAK_MAX_CV) {
        peak_cv = WAVEGEN_PEAK_MAX_CV;
        amplitude = 250u;
    }
    if (freq_hz < WAVEGEN_FREQ_MIN_HZ) {
        freq_hz = WAVEGEN_FREQ_MIN_HZ;
    } else if (freq_hz > WAVEGEN_FREQ_MAX_HZ) {
        freq_hz = WAVEGEN_FREQ_MAX_HZ;
    }

    for (i = 0u; i < 256u; i++) {
        uint16_t code;
        if (amplitude == 0u) {
            code = 0u;
        } else if (wave == WAVE_SQUARE) {
            code = (i < 128u) ? amplitude : 0u;
        } else if (wave == WAVE_TRIANGLE) {
            /*
             * 256-point symmetric triangle with a short full-scale crown.
             * A 32-bit DDS can step by 4 table entries/sample at 1000 Hz;
             * making entries 124..131 full-scale guarantees the peak code is
             * reached even when not every table index is visited.
             */
            uint16_t triangle;
            if (i <= 124u) {
                triangle = (uint16_t)((i * 255u + 62u) / 124u);
            } else if (i < 132u) {
                triangle = 255u;
            } else {
                triangle = (uint16_t)(((255u - i) * 255u + 61u) / 123u);
            }
            code = scale_round(amplitude, triangle, 255u);
        } else if (wave == WAVE_SAWTOOTH) {
            /*
             * Saturate the final four phase bins at full scale. At 1000 Hz
             * only indices 0,4,...,252 are visited, so the reset would
             * otherwise lose the last 3 DAC steps of the ramp peak.
             */
            uint16_t saw = (i >= 252u) ? 255u : (uint16_t)((i * 255u + 126u) / 252u);
            code = scale_round(amplitude, saw, 255u);
        } else {
            /* Sine is the only waveform stored as a 256-entry lookup table. */
            code = scale_round(amplitude, kWavegenSineShape[i], 255u);
        }
        if (code > 250u) {
            code = 250u;
        }
        s_output_lut[i] = (uint8_t)code;
    }

    s_phase = 0u;
    s_phase_increment = wavegen_frequency_to_increment(freq_hz);
    s_peak_cv = peak_cv;
    s_frequency_hz = freq_hz;
}

void wavegen_start(void)
{
    if (s_phase_increment == 0u) {
        return;
    }
    TIM2->CR1 &= ~TIM_CR1_CEN;
    TIM2->SR = 0u;
    s_phase = 0u;
#if !defined(WAVEGEN_TEST_MARKER)
    GPIOB->ODR = (uint16_t)((GPIOB->ODR & (uint16_t)~DAC_PORT_MASK) | s_output_lut[0]);
#endif
    TIM2->CNT = 0u;
    TIM2->DIER = TIM_DIER_UIE;
    NVIC_ClearPendingIRQ(TIM2_IRQn);
    s_running = 1u;
    TIM2->CR1 |= TIM_CR1_CEN;
}

void wavegen_stop(void)
{
    TIM2->CR1 &= ~TIM_CR1_CEN;
    TIM2->DIER = 0u;
    TIM2->SR = 0u;
    NVIC_ClearPendingIRQ(TIM2_IRQn);
    s_running = 0u;
    GPIOB->ODR &= (uint16_t)~DAC_PORT_MASK;   /* return output to 0.00 V */
}

uint8_t wavegen_running(void)
{
    return s_running;
}

uint16_t wavegen_peak_cv(void)
{
    return s_peak_cv;
}

uint32_t wavegen_frequency_hz(void)
{
    return s_frequency_hz;
}

uint32_t wavegen_phase_increment(void)
{
    return s_phase_increment;
}

uint8_t wavegen_output_code(uint8_t index)
{
    return s_output_lut[index];
}

const char *wavegen_name(uint8_t wave)
{
    switch (wave) {
    case WAVE_SINE:     return "SINE WAVE";
    case WAVE_SQUARE:   return "SQUARE WAVE";
    case WAVE_TRIANGLE: return "TRIANGLE WAVE";
    default:            return "SAWTOOTH WAVE";
    }
}

/* TIM2 update interrupt: one 8-bit DAC sample at 64 kHz. */
void TIM2_IRQHandler(void)
{
    if ((TIM2->SR & TIM_SR_UIF) != 0u) {
#if defined(WAVEGEN_TEST_MARKER)
        uint32_t old_phase = s_phase;
        TIM2->SR = (uint16_t)~TIM_SR_UIF;
        s_phase += s_phase_increment;
        if (s_phase < old_phase) {
            GPIOA->ODR ^= CYCLE_MARKER_BIT;   /* one toggle per DDS cycle */
        }
#else
        uint8_t code;
        TIM2->SR = (uint16_t)~TIM_SR_UIF; /* rc_w0: clear UIF only */
        s_phase += s_phase_increment;
        code = s_output_lut[(uint8_t)(s_phase >> 24)];
        /* PB8..PB15 carry LCD controls and keypad pull-ups; preserve them. */
        GPIOB->ODR = (uint16_t)((GPIOB->ODR & 0xFF00u) | code);
#endif
    }
}
