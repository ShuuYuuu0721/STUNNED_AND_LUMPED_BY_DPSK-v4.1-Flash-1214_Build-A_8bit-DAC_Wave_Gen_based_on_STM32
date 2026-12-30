#ifndef KEYPAD_H
#define KEYPAD_H

#include <stdint.h>

typedef enum {
    KEY_NONE = 0,
    KEY_0,
    KEY_1,
    KEY_2,
    KEY_3,
    KEY_4,
    KEY_5,
    KEY_6,
    KEY_7,
    KEY_8,
    KEY_9,
    KEY_DOT,
    KEY_ENTER,
    KEY_SIN,
    KEY_SQR,
    KEY_TRI,
    KEY_SAW,
    KEY_RESET
} keypad_key_t;

void keypad_init(void);
keypad_key_t keypad_get_key(void);

#endif /* KEYPAD_H */
