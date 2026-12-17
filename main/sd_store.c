#include "sd_store.h"
#include "boards/board_hal.h"
#include "gfx_engine.h"

#include <stdio.h>
#include <sys/stat.h>
#include "esp_log.h"

#if BOARD_HAS_SD
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#endif

static const char *TAG = "SD";
static bool     s_ok = false;
static uint32_t s_cnt = 0;

esp_err_t sd_store_init(void)
{
#if BOARD_HAS_SD
    SemaphoreHandle_t mtx = SD_SHARES_LCD_SPI ? gfx_spi_mutex() : NULL;
    if (mtx) xSemaphoreTake(mtx, portMAX_DELAY);

    spi_host_device_t host_id = DISP_SPI_HOST;
#if !SD_SHARES_LCD_SPI && defined(PIN_SD_SCK)
    host_id = SPI3_HOST;
    spi_bus_config_t sbus = {
        .mosi_io_num = PIN_SD_MOSI, .miso_io_num = PIN_SD_MISO, .sclk_io_num = PIN_SD_SCK,
        .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 4096,
    };
    spi_bus_initialize(host_id, &sbus, SPI_DMA_CH_AUTO);
#endif

    esp_vfs_fat_sdmmc_mount_config_t mc = { .format_if_mount_failed = false, .max_files = 3, .allocation_unit_size = 16384 };
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = host_id;
    host.max_freq_khz = 12000;
    sdspi_device_config_t sc = SDSPI_DEVICE_CONFIG_DEFAULT();
    sc.gpio_cs = PIN_SD_CS;
    sc.host_id = host_id;

    sdmmc_card_t *card = NULL;
    esp_err_t err = esp_vfs_fat_sdspi_mount("/sdcard", &host, &sc, &mc, &card);
    if (err == ESP_OK) {
        s_ok = true;
        mkdir("/sdcard/SCALEWATCH", 0755);
        ESP_LOGI(TAG, "MicroSD mounted at /sdcard/SCALEWATCH");
    } else {
        s_ok = false;
        ESP_LOGI(TAG, "No MicroSD detected — RAM-only mode");
    }
    if (mtx) xSemaphoreGive(mtx);
    rf_scales_set_sd_info(s_ok, s_cnt);
    return err;
#else
    return ESP_OK;
#endif
}

void sd_store_log_tick(const rf_state_t *rf, const freq_state_t *fq)
{
    if (!s_ok || !rf || !fq) return;
    SemaphoreHandle_t mtx = SD_SHARES_LCD_SPI ? gfx_spi_mutex() : NULL;
    if (mtx && xSemaphoreTake(mtx, pdMS_TO_TICKS(80)) != pdTRUE) return;

    FILE *f = fopen("/sdcard/SCALEWATCH/scalewatch_log.jsonl", "a");
    if (f) {
        fprintf(f, "{\"t\":%lu,\"score\":%u,\"ap2\":%u,\"ap5\":%u,\"open\":%u,\"ble\":%u,\"bpm\":%.1f,\"key\":\"%s\"}\n",
                (unsigned long)rf->uptime_sec, rf->threat_score, rf->ap_2g, rf->ap_5g,
                rf->ap_open, rf->ble_total, (float)fq->bpm_x10 * 0.1f, freq_camelot_code(fq->camelot_idx));
        fclose(f);
        s_cnt++;
    }
    if (mtx) xSemaphoreGive(mtx);
    rf_scales_set_sd_info(s_ok, s_cnt);
}

void sd_store_log_trackid(const freq_state_t *fq)
{
    if (!s_ok || !fq) return;
    SemaphoreHandle_t mtx = SD_SHARES_LCD_SPI ? gfx_spi_mutex() : NULL;
    if (mtx && xSemaphoreTake(mtx, pdMS_TO_TICKS(80)) != pdTRUE) return;

    FILE *f = fopen("/sdcard/SCALEWATCH/trackid_setlist.jsonl", "a");
    if (f) {
        fprintf(f, "{\"bpm\":%.1f,\"camelot\":\"%s\",\"key\":\"%s\",\"energy\":%u,\"phrase\":\"%s\"}\n",
                (float)fq->bpm_x10 * 0.1f, freq_camelot_code(fq->camelot_idx),
                freq_key_name(fq->camelot_idx), fq->energy, freq_phrase_name(fq->phrase));
        fclose(f);
    }
    if (mtx) xSemaphoreGive(mtx);
}
