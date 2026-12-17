#pragma once
/*
 * ANUBIS // SCALEWATCH — Universal 6-Axis IMU & PMIC HAL
 * - Handles M5PM1 (0x6E) power rail & watchdog init on M5Stack StickS3
 * - Drives BMI270 (0x68/0x69) or MPU6886/MPU6050 for live wrist-tilt Scales menu navigation!
 */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    bool   active;       /* True when BMI270 / MPU IMU is online */
    float  tilt_deg;     /* Smooth horizontal tilt (-45..+45 deg; neg=Left MA'AT, pos=Right DUAT) */
    int8_t zone;         /* -1 = MA'AT (Left), 0 = FREQ (Center), +1 = DUAT (Right) */
    bool   flick_select; /* True on a crisp wrist-nod / pitch flick (one-handed select!) */
    bool   shake_home;   /* True on a quick shake gesture */
    float  ax, ay, az;   /* Normalized accel in g */
    float  gx, gy, gz;   /* Angular rate in deg/s */
} imu_state_t;

/* Early I2C0 + M5PM1 power-rail bring-up (call BEFORE gfx_init on StickS3!) */
esp_err_t imu_hal_early_power_init(void);

/* Returns shared I2C0 bus handle created early (or NULL if not created yet) */
void *imu_hal_get_i2c_bus(void);

/* Initializes BMI270 or MPU6886/MPU6050 on shared I2C0 bus */
esp_err_t imu_hal_init(void);

/* Poll IMU at ~30 Hz; updates tilt angle, Scales menu zone (-1/0/+1), and flick gesture */
imu_state_t imu_hal_poll(uint32_t now_ms);
