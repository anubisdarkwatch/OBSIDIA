#pragma once
/*
 * ANUBIS // SCALES OS — Universal Multi-Board Input HAL
 * Abstracts 1-button (T-Dongle-C5), 2-button (StickS3), XPT2046 Touch (CYD / NM-CYD-C5),
 * and GT911 Touch + Trackball + I2C QWERTY Keyboard (LilyGo T-Deck).
 */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum {
    IN_NONE = 0,
    IN_NEXT,        /* Cycle screen / move right */
    IN_PREV,        /* Move left */
    IN_ACTION,      /* Context action / open */
    IN_HOME,        /* Return / back */
    IN_HOLD,        /* Long hold */
    IN_TAP,         /* Touchscreen tap at (x, y) */
    IN_SWIPE_LEFT,  /* Touchscreen swipe left (next card) */
    IN_SWIPE_RIGHT, /* Touchscreen swipe right (prev card) */
    IN_KEY,         /* Physical QWERTY character (T-Deck) */
    IN_UP,          /* Trackball up / swipe down: scroll list up */
    IN_DOWN,        /* Trackball down / swipe up: scroll list down */
} input_type_t;

typedef struct {
    input_type_t type;
    int16_t      x;
    int16_t      y;
    char         key;
} input_event_t;

esp_err_t input_hal_init(void);
input_event_t input_hal_poll(uint32_t now_ms);
/* Returns shared i2c_master_bus_handle_t (as void*) on boards with I2C peripherals (StickS3, T-Deck) */
void *input_hal_get_i2c_bus(void);

/* Resistive touch calibration (XPT2046 boards). raw_touch returns an averaged raw
 * sample while the panel is pressed. A calibration maps raw -> screen: screen x
 * comes from raw X (or raw Y when swap is set), xa/xb are the raw values at screen
 * x = CAL_MARGIN and x = SCREEN_W - 1 - CAL_MARGIN, ya/yb likewise for y. */
#define TOUCH_CAL_MARGIN 30
bool input_hal_has_resistive_touch(void);
bool input_hal_touch_raw(uint16_t *rx, uint16_t *ry);
uint16_t input_hal_touch_last_z(void);   /* last pressure reading, for diagnostics */
bool input_hal_touch_calibrated(void);
void input_hal_touch_set_cal(int16_t xa, int16_t xb, int16_t ya, int16_t yb, bool swap);
