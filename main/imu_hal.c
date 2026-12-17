#include "imu_hal.h"
#include "boards/board_hal.h"
#include "input_hal.h"
#include "scales_cfg.h"

#include <math.h>
#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if BOARD_HAS_IMU && defined(PIN_I2C_SDA)
#include "driver/i2c_master.h"
#include "bmi270_config.h"

static const char *TAG = "IMU_HAL";

static i2c_master_bus_handle_t s_early_bus = NULL;
static i2c_master_dev_handle_t s_imu_dev = NULL;

typedef enum {
    IMU_KIND_NONE = 0,
    IMU_KIND_BMI270,
    IMU_KIND_MPU,
} imu_kind_t;

static imu_kind_t  s_kind = IMU_KIND_NONE;
static imu_state_t s_st = {0};
static float       s_tilt_ema = 0.0f;
static uint32_t    s_flick_cool = 0;

static esp_err_t reg_write8(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    return i2c_master_transmit(dev, buf, 2, 30);
}

static esp_err_t reg_read(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *out, size_t n)
{
    return i2c_master_transmit_receive(dev, &reg, 1, out, n, 30);
}

static void reg_bit_on(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t mask)
{
    uint8_t v = 0;
    if (reg_read(dev, reg, &v, 1) == ESP_OK) reg_write8(dev, reg, v | mask);
}

static void reg_bit_off(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t mask)
{
    uint8_t v = 0;
    if (reg_read(dev, reg, &v, 1) == ESP_OK) reg_write8(dev, reg, v & (uint8_t)(~mask));
}

esp_err_t imu_hal_early_power_init(void)
{
    /* Create shared I2C0 bus early on IMU/PMIC boards (StickS3 SDA=47, SCL=48) */
    if (!s_early_bus) {
        i2c_master_bus_config_t bc = {
            .i2c_port = I2C_NUM_0,
            .sda_io_num = PIN_I2C_SDA,
            .scl_io_num = PIN_I2C_SCL,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };
        if (i2c_new_master_bus(&bc, &s_early_bus) != ESP_OK) {
            ESP_LOGW(TAG, "Failed to init early I2C0 bus");
            return ESP_FAIL;
        }
    }

#if defined(CONFIG_SCALES_BOARD_STICKS3)
    /* Official M5Stack StickS3 M5PM1 (0x6E) power-on sequence:
     * Disables PM1 I2C idle sleep & watchdog, and drives PM1 GPIO2 HIGH to power LCD/codec/IMU rail! */
    if (i2c_master_probe(s_early_bus, 0x6E, 40) == ESP_OK) {
        i2c_device_config_t pd = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = 0x6E,
            .scl_speed_hz = 100000,
        };
        i2c_master_dev_handle_t pm1 = NULL;
        if (i2c_master_bus_add_device(s_early_bus, &pd, &pm1) == ESP_OK) {
            reg_write8(pm1, 0x09, 0x00);  /* Disable PM1 I2C idle sleep */
            reg_write8(pm1, 0x0A, 0x00);  /* Disable PM1 watchdog timer */
            reg_bit_off(pm1, 0x16, 0x04); /* PM1 GPIO2 = GPIO function */
            reg_bit_on(pm1,  0x10, 0x04); /* PM1 GPIO2 = Output mode */
            reg_bit_off(pm1, 0x13, 0x04); /* PM1 GPIO2 = Push-pull */
            reg_bit_on(pm1,  0x11, 0x04); /* PM1 GPIO2 = HIGH (LCD + peripheral rail ON!) */
            /* Also configure PM1 GPIO0 as input (matches M5Unified StickS3 Power_Class) */
            reg_bit_off(pm1, 0x16, 0x01);
            reg_bit_off(pm1, 0x10, 0x01);
            i2c_master_bus_rm_device(pm1);
            vTaskDelay(pdMS_TO_TICKS(60));
            ESP_LOGI(TAG, "M5PM1 (0x6E) power rails & watchdog-off latched!");
        }
    } else {
        ESP_LOGW(TAG, "M5PM1 (0x6E) did not ACK on I2C0");
    }
#endif
    return ESP_OK;
}

void *imu_hal_get_i2c_bus(void) { return (void *)s_early_bus; }

static bool init_bmi270(i2c_master_bus_handle_t bus, uint8_t addr)
{
    i2c_device_config_t dc = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    i2c_master_dev_handle_t dev = NULL;
    if (i2c_master_bus_add_device(bus, &dc, &dev) != ESP_OK) return false;

    uint8_t id = 0;
    reg_read(dev, 0x00, &id, 1); /* dummy wake read */
    vTaskDelay(pdMS_TO_TICKS(2));
    if (reg_read(dev, 0x00, &id, 1) != ESP_OK || id != 0x24) {
        i2c_master_bus_rm_device(dev);
        return false;
    }

    /* Soft reset + disable Advanced Power Save */
    reg_write8(dev, 0x7E, 0xB6);
    vTaskDelay(pdMS_TO_TICKS(5));
    reg_write8(dev, 0x7C, 0x00); /* PWR_CONF: APS off */
    vTaskDelay(pdMS_TO_TICKS(2));
    reg_write8(dev, 0x59, 0x00); /* INIT_CTRL = 0 (prepare config upload) */

    /* Upload official 8 KB Bosch BMI270 config in 256-byte chunks */
    static uint8_t chunk[257];
    size_t total = sizeof(bmi270_config_file);
    for (size_t off = 0; off < total; off += 256) {
        size_t n = (total - off > 256) ? 256 : (total - off);
        uint8_t addr_reg[3] = { 0x5B, (uint8_t)((off >> 1) & 0x0F), (uint8_t)(off >> 5) };
        if (i2c_master_transmit(dev, addr_reg, 3, 40) != ESP_OK) {
            i2c_master_bus_rm_device(dev);
            return false;
        }
        chunk[0] = 0x5E; /* INIT_DATA */
        memcpy(&chunk[1], &bmi270_config_file[off], n);
        if (i2c_master_transmit(dev, chunk, n + 1, 80) != ESP_OK) {
            i2c_master_bus_rm_device(dev);
            return false;
        }
    }

    reg_write8(dev, 0x59, 0x01); /* INIT_CTRL = 1 (complete init) */
    uint8_t istat = 0;
    for (int retry = 0; retry < 20; retry++) {
        vTaskDelay(pdMS_TO_TICKS(10));
        if (reg_read(dev, 0x21, &istat, 1) == ESP_OK && (istat & 0x0F) == 0x01) break;
    }
    if ((istat & 0x0F) != 0x01) {
        ESP_LOGW(TAG, "BMI270 init status=0x%02X", istat);
        i2c_master_bus_rm_device(dev);
        return false;
    }

    /* Enable Accel (100Hz, +-4g) + Gyro (100Hz, +-1000dps) + Temp */
    reg_write8(dev, 0x7D, 0x0E); /* PWR_CTRL: ACC + GYR + TEMP */
    reg_write8(dev, 0x40, 0xA8); /* ACC_CONF: 100Hz perf */
    reg_write8(dev, 0x41, 0x01); /* ACC_RANGE: +-4g (8192 LSB/g) */
    reg_write8(dev, 0x42, 0xA9); /* GYR_CONF: 100Hz perf */
    reg_write8(dev, 0x43, 0x01); /* GYR_RANGE: +-1000 dps */
    reg_write8(dev, 0x7C, 0x02); /* PWR_CONF: FIFO off, fast power-up */

    s_imu_dev = dev;
    s_kind = IMU_KIND_BMI270;
    s_st.active = true;
    ESP_LOGI(TAG, "BMI270 6-axis Gyro+Accel online at 0x%02X!", addr);
    return true;
}

static bool init_mpu(i2c_master_bus_handle_t bus, uint8_t addr)
{
    i2c_device_config_t dc = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    i2c_master_dev_handle_t dev = NULL;
    if (i2c_master_bus_add_device(bus, &dc, &dev) != ESP_OK) return false;

    uint8_t who = 0;
    if (reg_read(dev, 0x75, &who, 1) != ESP_OK || (who != 0x19 && who != 0x68 && who != 0x70)) {
        i2c_master_bus_rm_device(dev);
        return false;
    }
    reg_write8(dev, 0x6B, 0x01); /* Wake MPU, PLL clock */
    vTaskDelay(pdMS_TO_TICKS(10));
    reg_write8(dev, 0x1C, 0x08); /* +-4g */
    reg_write8(dev, 0x1B, 0x10); /* +-1000 dps */

    s_imu_dev = dev;
    s_kind = IMU_KIND_MPU;
    s_st.active = true;
    ESP_LOGI(TAG, "MPU6886/6050 6-axis IMU online at 0x%02X (WHO=0x%02X)", addr, who);
    return true;
}

esp_err_t imu_hal_init(void)
{
    i2c_master_bus_handle_t bus = (i2c_master_bus_handle_t)input_hal_get_i2c_bus();
    if (!bus) bus = s_early_bus;
    if (!bus) return ESP_ERR_INVALID_STATE;

    if (init_bmi270(bus, 0x68) || init_bmi270(bus, 0x69)) return ESP_OK;
    if (init_mpu(bus, 0x68) || init_mpu(bus, 0x69))       return ESP_OK;

    ESP_LOGI(TAG, "No BMI270/MPU IMU detected on I2C0");
    return ESP_OK;
}

imu_state_t imu_hal_poll(uint32_t now_ms)
{
    s_st.flick_select = false;
    s_st.shake_home = false;
    if (!s_st.active || !s_imu_dev) return s_st;

    int16_t raw_a[3] = {0}, raw_g[3] = {0};
    bool ok = false;

    if (s_kind == IMU_KIND_BMI270) {
        uint8_t buf[12] = {0};
        if (reg_read(s_imu_dev, 0x0C, buf, 12) == ESP_OK) {
            raw_a[0] = (int16_t)((buf[1]  << 8) | buf[0]);
            raw_a[1] = (int16_t)((buf[3]  << 8) | buf[2]);
            raw_a[2] = (int16_t)((buf[5]  << 8) | buf[4]);
            raw_g[0] = (int16_t)((buf[7]  << 8) | buf[6]);
            raw_g[1] = (int16_t)((buf[9]  << 8) | buf[8]);
            raw_g[2] = (int16_t)((buf[11] << 8) | buf[10]);
            ok = true;
        }
    } else if (s_kind == IMU_KIND_MPU) {
        uint8_t buf[14] = {0};
        if (reg_read(s_imu_dev, 0x3B, buf, 14) == ESP_OK) {
            raw_a[0] = (int16_t)((buf[0]  << 8) | buf[1]);
            raw_a[1] = (int16_t)((buf[2]  << 8) | buf[3]);
            raw_a[2] = (int16_t)((buf[4]  << 8) | buf[5]);
            raw_g[0] = (int16_t)((buf[8]  << 8) | buf[9]);
            raw_g[1] = (int16_t)((buf[10] << 8) | buf[11]);
            raw_g[2] = (int16_t)((buf[12] << 8) | buf[13]);
            ok = true;
        }
    }

    if (!ok) return s_st;

    s_st.ax = (float)raw_a[0] / 8192.0f;
    s_st.ay = (float)raw_a[1] / 8192.0f;
    s_st.az = (float)raw_a[2] / 8192.0f;
    s_st.gx = (float)raw_g[0] / 32.8f;
    s_st.gy = (float)raw_g[1] / 32.8f;
    s_st.gz = (float)raw_g[2] / 32.8f;

    /* Compute natural wrist tilt along landscape screen X-axis (flips with rotation_flip!) */
    float lateral = g_cfg.rotation_flip ? -s_st.ay : s_st.ay;
    float vertical = sqrtf(s_st.ax * s_st.ax + s_st.az * s_st.az) + 0.001f;
    float deg = atan2f(lateral, vertical) * (180.0f / 3.14159265f);
    if (deg < -45.0f) deg = -45.0f;
    if (deg >  45.0f) deg =  45.0f;
    s_tilt_ema = s_tilt_ema * 0.72f + deg * 0.28f;
    s_st.tilt_deg = s_tilt_ema;

    /* Hysteresis zone detector: -1 (Left MA'AT), 0 (Center FREQ), +1 (Right DUAT) */
    if (s_st.zone == 0) {
        if (s_tilt_ema <= -15.0f)      s_st.zone = -1;
        else if (s_tilt_ema >= 15.0f)  s_st.zone =  1;
    } else if (s_st.zone == -1) {
        if (s_tilt_ema >= -8.0f)       s_st.zone =  0;
    } else if (s_st.zone == 1) {
        if (s_tilt_ema <= 8.0f)        s_st.zone =  0;
    }

    /* Crisp wrist-nod / pitch flick selects the tilted Scale pan one-handed! */
    if (now_ms > s_flick_cool) {
        if (fabsf(s_st.gx) > 210.0f && fabsf(s_st.gz) < 160.0f) {
            s_st.flick_select = true;
            s_flick_cool = now_ms + 750;
        }
    }
    return s_st;
}

#else
esp_err_t imu_hal_early_power_init(void) { return ESP_OK; }
void *imu_hal_get_i2c_bus(void) { return NULL; }
esp_err_t imu_hal_init(void) { return ESP_OK; }
imu_state_t imu_hal_poll(uint32_t now_ms)
{
    (void)now_ms;
    imu_state_t z = {0};
    return z;
}
#endif
