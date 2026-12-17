#pragma once
/*
 * ANUBIS // SCALES OS — Universal Multi-Board Hardware Abstraction Layer (HAL)
 * Supports:
 *   1. LilyGo T-Dongle-C5          (ESP32-C5, 160x80 ST7735S, 5G+802.15.4+BLE5, APA102)
 *   2. M5Stack StickS3             (ESP32-S3, 240x135 ST7789P3, ES8311 I2S Mic, BMI270, IR)
 *   3. Classic CYD ESP32-2432S028  (ESP32,    320x240 ILI9341, XPT2046 Touch, RGB LED)
 *   4. LilyGo T-Deck / Plus        (ESP32-S3, 320x240 ST7789, GT911+Trackball+KB, ES7210 Mic, SX1262)
 *   5. RockBase NM-CYD-C5 + RF-HAT (ESP32-C5, 320x240 ST7789, XPT2046 Touch, 5G+802.15.4+RF-HAT)
 */
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

/* Layout tiers */
#define TIER_MICRO   0  /* 160x80  (T-Dongle-C5) */
#define TIER_COMPACT 1  /* 240x135 (M5StickS3) */
#define TIER_DECK    2  /* 320x240 (CYD, T-Deck, NM-CYD-C5) */

/* Display driver types */
#define DISP_ST7735  0
#define DISP_ST7789  1
#define DISP_ILI9341 2

/* LED types */
#define LED_NONE     0
#define LED_APA102   1
#define LED_RGB_GPIO 2
#define LED_WS2812   3

/* Audio mic types */
#define MIC_NONE     0
#define MIC_ES8311   1  /* M5StickS3 I2S + I2C ES8311 codec */
#define MIC_ES7210   2  /* LilyGo T-Deck I2S + I2C ES7210 ADC */

/* Touch controller types */
#define TOUCH_NONE     0
#define TOUCH_XPT2046  1
#define TOUCH_GT911    2

/* =========================================================================
 * 1. LILYGO T-DONGLE-C5 (ESP32-C5)
 * ========================================================================= */
#if defined(CONFIG_SCALES_BOARD_TDONGLE_C5)
#define BOARD_NAME            "T-DONGLE-C5"
#define BOARD_SLUG            "tdongle-c5"
#define BOARD_TIER            TIER_MICRO
#define SCREEN_W              160
#define SCREEN_H              80
#define DISP_DRIVER           DISP_ST7735
#define DISP_SPI_HOST         SPI2_HOST
#define DISP_SPI_HZ           (26 * 1000 * 1000)
#define PIN_LCD_MOSI          2
#define PIN_LCD_MISO          7
#define PIN_LCD_SCLK          6
#define PIN_LCD_CS            10
#define PIN_LCD_DC            3
#define PIN_LCD_RST           1
#define PIN_LCD_BL            0
#define LCD_BL_ACTIVE_LOW     1
#define LCD_COL_OFF           1
#define LCD_ROW_OFF           26
#define LCD_INVERT            1
#define LCD_BGR               1
#define LCD_MADCTL_0          0xA8 /* MV|MY|BGR */
#define LCD_MADCTL_180        0x68 /* MV|MX|BGR */

#define BOARD_LED_TYPE        LED_APA102
#define PIN_LED_CI            4
#define PIN_LED_DI            5

#define BOARD_HAS_SD          1
#define PIN_SD_CS             23
#define SD_SHARES_LCD_SPI     1

#define BOARD_HAS_5GHZ        1
#define BOARD_HAS_802154      1
#define BOARD_HAS_BLE         1
#define BOARD_MIC_TYPE        MIC_NONE
#define BOARD_TOUCH_TYPE      TOUCH_NONE
#define BOARD_HAS_RF_HAT      0
#define BOARD_HAS_LORA        0
#define BOARD_HAS_KEYBOARD    0
#define BOARD_HAS_TRACKBALL   0
#define BOARD_HAS_IR          0
#define BOARD_HAS_IMU         0
#define BOARD_HAS_POWER_EN    0

#define PIN_BTN_A             28
#define PIN_BTN_B             -1

/* =========================================================================
 * 2. M5STACK STICKS3 (ESP32-S3, ES8311 I2S Mic, BMI270 IMU, IR)
 * ========================================================================= */
#elif defined(CONFIG_SCALES_BOARD_STICKS3)
#define BOARD_NAME            "M5-STICKS3"
#define BOARD_SLUG            "sticks3"
#define BOARD_TIER            TIER_COMPACT
#define SCREEN_W              240
#define SCREEN_H              135
#define DISP_DRIVER           DISP_ST7789
#define DISP_SPI_HOST         SPI2_HOST
#define DISP_SPI_HZ           (40 * 1000 * 1000)
#define PIN_LCD_MOSI          39
#define PIN_LCD_MISO          -1
#define PIN_LCD_SCLK          40
#define PIN_LCD_CS            41
#define PIN_LCD_DC            45
#define PIN_LCD_RST           21
#define PIN_LCD_BL            38
#define LCD_BL_ACTIVE_LOW     0
#define LCD_COL_OFF           40
#define LCD_ROW_OFF           52
#define LCD_INVERT            1
#define LCD_BGR               0
#define LCD_MADCTL_0          0x60 /* MV|MX */
#define LCD_MADCTL_180        0xA0 /* MV|MY */

#define BOARD_LED_TYPE        LED_NONE
#define BOARD_HAS_SD          0
#define PIN_SD_CS             -1
#define SD_SHARES_LCD_SPI     0

#define BOARD_HAS_5GHZ        0
#define BOARD_HAS_802154      0
#define BOARD_HAS_BLE         1
#define BOARD_MIC_TYPE        MIC_ES8311
#define PIN_I2C_SDA           47
#define PIN_I2C_SCL           48
#define PIN_I2S_MCLK          18
#define PIN_I2S_BCLK          17
#define PIN_I2S_WS            15
#define PIN_I2S_DIN           16
#define PIN_I2S_DOUT          14
#define ES8311_I2C_ADDR       0x18

#define BOARD_TOUCH_TYPE      TOUCH_NONE
#define BOARD_HAS_RF_HAT      0
#define BOARD_HAS_LORA        0
#define BOARD_HAS_KEYBOARD    0
#define BOARD_HAS_TRACKBALL   0
#define BOARD_HAS_IR          1
#define PIN_IR_TX             42
#define PIN_IR_RX             46
#define BOARD_HAS_IMU         1
#define BMI270_I2C_ADDR       0x68
#define BOARD_HAS_POWER_EN    0  /* StickS3 LCD/periph rail is M5PM1 GPIO2 via I2C 0x6E */

#define PIN_BTN_A             11  /* Front main button */
#define PIN_BTN_B             12  /* Side secondary button */

/* =========================================================================
 * 3. CLASSIC CYD (ESP32-2432S028, ILI9341 320x240, XPT2046 Touch)
 * ========================================================================= */
#elif defined(CONFIG_SCALES_BOARD_CYD)
#define BOARD_NAME            "CYD-2432S028"
#define BOARD_SLUG            "cyd"
#define BOARD_TIER            TIER_DECK
#define SCREEN_W              320
#define SCREEN_H              240
#define DISP_DRIVER           DISP_ILI9341
#define DISP_SPI_HOST         SPI2_HOST
#define DISP_SPI_HZ           (40 * 1000 * 1000)
#define PIN_LCD_MOSI          13
#define PIN_LCD_MISO          12
#define PIN_LCD_SCLK          14
#define PIN_LCD_CS            15
#define PIN_LCD_DC            2
#define PIN_LCD_RST           -1
#define PIN_LCD_BL            21
#define LCD_BL_ACTIVE_LOW     0
#define LCD_COL_OFF           0
#define LCD_ROW_OFF           0
#define LCD_INVERT            0
#define LCD_BGR               1
#define LCD_MADCTL_0          0x28 /* MV|BGR landscape */
#define LCD_MADCTL_180        0xE8 /* MV|MX|MY|BGR */

#define BOARD_LED_TYPE        LED_RGB_GPIO
#define PIN_LED_R             4
#define PIN_LED_G             16
#define PIN_LED_B             17
#define LED_RGB_ACTIVE_LOW    1

#define BOARD_HAS_SD          1
#define PIN_SD_CS             5
#define PIN_SD_SCK            18
#define PIN_SD_MOSI           23
#define PIN_SD_MISO           19
#define SD_SHARES_LCD_SPI     0

#define BOARD_HAS_5GHZ        0
#define BOARD_HAS_802154      0
#define BOARD_HAS_BLE         1
#define BOARD_MIC_TYPE        MIC_NONE
#define BOARD_TOUCH_TYPE      TOUCH_XPT2046
#define TOUCH_SHARES_LCD_SPI  0
#define PIN_TOUCH_CLK         25
#define PIN_TOUCH_CS          33
#define PIN_TOUCH_MOSI        32
#define PIN_TOUCH_MISO        39
#define PIN_TOUCH_IRQ         36

#define BOARD_HAS_RF_HAT      0
#define BOARD_HAS_LORA        0
#define BOARD_HAS_KEYBOARD    0
#define BOARD_HAS_TRACKBALL   0
#define BOARD_HAS_IR          0
#define BOARD_HAS_IMU         0
#define BOARD_HAS_POWER_EN    0

#define PIN_BTN_A             0
#define PIN_BTN_B             -1

/* =========================================================================
 * 3B. CYD 3.2" CAP (ESP32-2432S032 V1.2, ST7789 IPS 320x240, GT911 Touch, BL=27)
 * Verified against RayScout/cyd-hud (cyd_32_cap)
 * ========================================================================= */
#elif defined(CONFIG_SCALES_BOARD_CYD32)
#define BOARD_NAME            "CYD-3.2-CAP"
#define BOARD_SLUG            "cyd-32"
#define BOARD_TIER            TIER_DECK
#define SCREEN_W              320
#define SCREEN_H              240
#define DISP_DRIVER           DISP_ST7789
#define DISP_SPI_HOST         SPI2_HOST
#define DISP_SPI_HZ           (40 * 1000 * 1000)
#define PIN_LCD_MOSI          13
#define PIN_LCD_MISO          12
#define PIN_LCD_SCLK          14
#define PIN_LCD_CS            15
#define PIN_LCD_DC            2
#define PIN_LCD_RST           -1
#define PIN_LCD_BL            27
#define LCD_BL_ACTIVE_LOW     0
#define LCD_COL_OFF           0
#define LCD_ROW_OFF           0
#define LCD_INVERT            1
#define LCD_BGR               0
#define LCD_MADCTL_0          0x60 /* MV|MX landscape (rot 1) */
#define LCD_MADCTL_180        0xA0 /* MV|MY landscape (rot 3) */

#define BOARD_LED_TYPE        LED_RGB_GPIO
#define PIN_LED_R             4
#define PIN_LED_G             16
#define PIN_LED_B             17
#define LED_RGB_ACTIVE_LOW    1

#define BOARD_HAS_SD          1
#define PIN_SD_CS             5
#define PIN_SD_SCK            18
#define PIN_SD_MOSI           23
#define PIN_SD_MISO           19
#define SD_SHARES_LCD_SPI     0

#define BOARD_HAS_5GHZ        0
#define BOARD_HAS_802154      0
#define BOARD_HAS_BLE         1
#define BOARD_MIC_TYPE        MIC_NONE
#define BOARD_TOUCH_TYPE      TOUCH_GT911
#define TOUCH_SHARES_LCD_SPI  0
#define PIN_I2C_SDA           33
#define PIN_I2C_SCL           32
#define PIN_TOUCH_RST         25
#define PIN_TOUCH_INT         21
#define GT911_I2C_ADDR        0x5D
#define GT911_PORTRAIT_RAW    1

#define BOARD_HAS_RF_HAT      0
#define BOARD_HAS_LORA        0
#define BOARD_HAS_KEYBOARD    0
#define BOARD_HAS_TRACKBALL   0
#define BOARD_HAS_IR          0
#define BOARD_HAS_IMU         0
#define BOARD_HAS_POWER_EN    0

#define PIN_BTN_A             0
#define PIN_BTN_B             -1

/* =========================================================================
 * 4. LILYGO T-DECK / T-DECK PLUS (ESP32-S3, 320x240 ST7789, Touch+KB+Mic+LoRa)
 * ========================================================================= */
#elif defined(CONFIG_SCALES_BOARD_TDECK)
#define BOARD_NAME            "LILYGO T-DECK"
#define BOARD_SLUG            "tdeck"
#define BOARD_TIER            TIER_DECK
#define SCREEN_W              320
#define SCREEN_H              240
#define DISP_DRIVER           DISP_ST7789
#define DISP_SPI_HOST         SPI2_HOST
#define DISP_SPI_HZ           (40 * 1000 * 1000)
#define PIN_LCD_MOSI          41
#define PIN_LCD_MISO          38
#define PIN_LCD_SCLK          40
#define PIN_LCD_CS            12
#define PIN_LCD_DC            11
#define PIN_LCD_RST           -1
#define PIN_LCD_BL            42
#define LCD_BL_ACTIVE_LOW     0
#define LCD_COL_OFF           0
#define LCD_ROW_OFF           0
#define LCD_INVERT            1
#define LCD_BGR               0
#define LCD_MADCTL_0          0x60 /* MV|MX landscape */
#define LCD_MADCTL_180        0xA0 /* MV|MY */

#define BOARD_LED_TYPE        LED_NONE
#define BOARD_HAS_SD          1
#define PIN_SD_CS             39
#define SD_SHARES_LCD_SPI     1

#define BOARD_HAS_5GHZ        0
#define BOARD_HAS_802154      0
#define BOARD_HAS_BLE         1
#define BOARD_MIC_TYPE        MIC_ES7210
#define PIN_I2C_SDA           18
#define PIN_I2C_SCL           8
#define PIN_I2S_MCLK          48
#define PIN_I2S_BCLK          47
#define PIN_I2S_WS            21
#define PIN_I2S_DIN           14
#define PIN_I2S_DOUT          -1
#define ES7210_I2C_ADDR       0x40

#define BOARD_TOUCH_TYPE      TOUCH_GT911
#define GT911_I2C_ADDR        0x5D
#define PIN_TOUCH_IRQ         16
#define PIN_TOUCH_INT         16

#define BOARD_HAS_RF_HAT      0
#define BOARD_HAS_LORA        1
#define PIN_LORA_CS           9
#define PIN_LORA_RST          17
#define PIN_LORA_BUSY         13
#define PIN_LORA_DIO1         45

#define BOARD_HAS_KEYBOARD    1
#define TDECK_KB_I2C_ADDR     0x55
#define BOARD_HAS_TRACKBALL   1
#define PIN_TB_UP             3
#define PIN_TB_LEFT           2
#define PIN_TB_DOWN           15
#define PIN_TB_RIGHT          1

#define BOARD_HAS_IR          0
#define BOARD_HAS_IMU         0
#define BOARD_HAS_POWER_EN    1
#define PIN_POWER_EN          10  /* T-Deck BOARD_POWERON (MUST drive HIGH!) */

#define PIN_BTN_A             0   /* Trackball center click / BOOT */
#define PIN_BTN_B             -1

/* =========================================================================
 * 5. ROCKBASE NM-CYD-C5 + NM-RF-HAT (ESP32-C5, 320x240 ST7789, 5G + RF-HAT)
 * ========================================================================= */
#elif defined(CONFIG_SCALES_BOARD_NM_CYD_C5)
#define BOARD_NAME            "NM-CYD-C5"
#define BOARD_SLUG            "nm-cyd-c5"
#define BOARD_TIER            TIER_DECK
#define SCREEN_W              320
#define SCREEN_H              240
#define DISP_DRIVER           DISP_ST7789
#define DISP_SPI_HOST         SPI2_HOST
#define DISP_SPI_HZ           (40 * 1000 * 1000)
#define PIN_LCD_MOSI          7
#define PIN_LCD_MISO          2
#define PIN_LCD_SCLK          6
#define PIN_LCD_CS            23
#define PIN_LCD_DC            24
#define PIN_LCD_RST           -1
#define PIN_LCD_BL            25
#define LCD_BL_ACTIVE_LOW     0
#define LCD_COL_OFF           0
#define LCD_ROW_OFF           0
#define LCD_INVERT            1
#define LCD_BGR               0
#define LCD_MADCTL_0          0x60 /* MV|MX landscape */
#define LCD_MADCTL_180        0xA0 /* MV|MY */

#define BOARD_LED_TYPE        LED_WS2812
#define PIN_LED_WS2812        27

#define BOARD_HAS_SD          1
#define PIN_SD_CS             10
#define SD_SHARES_LCD_SPI     1

#define BOARD_HAS_5GHZ        1
#define BOARD_HAS_802154      1
#define BOARD_HAS_BLE         1
#define BOARD_MIC_TYPE        MIC_NONE
#define BOARD_TOUCH_TYPE      TOUCH_XPT2046
#define TOUCH_SHARES_LCD_SPI  1
#define PIN_TOUCH_CS          1
#define PIN_TOUCH_IRQ         -1

/* RockBase NM-RF-HAT 6-pos DIP Switch Expansion (shared SPI2 + IR/OOK) */
#define BOARD_HAS_RF_HAT      1
#define PIN_RFHAT_IR_TX       22
#define PIN_RFHAT_IR_RX       27

#define BOARD_HAS_LORA        0
#define BOARD_HAS_KEYBOARD    0
#define BOARD_HAS_TRACKBALL   0
#define BOARD_HAS_IR          1
#define BOARD_HAS_IMU         0
#define BOARD_HAS_POWER_EN    0

#define PIN_BTN_A             28
#define PIN_BTN_B             -1

#else
#error "No SCALES OS board selected in Kconfig!"
#endif
