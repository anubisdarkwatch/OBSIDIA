#include "sd_store.h"
#include "boards/board_hal.h"
#include "gfx_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#if BOARD_HAS_SD
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#endif

static const char *TAG = "SD";
static bool     s_ok = false;
static uint32_t s_cnt = 0;
static uint32_t s_clip_idx = 0;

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

    esp_vfs_fat_sdmmc_mount_config_t mc = { .format_if_mount_failed = false, .max_files = 4, .allocation_unit_size = 16384 };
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
        mkdir("/sdcard/OBSIDIA", 0755);
        mkdir("/sdcard/OBSIDIA/clips", 0755);
        ESP_LOGI(TAG, "MicroSD mounted at /sdcard/OBSIDIA");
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

    FILE *f = fopen("/sdcard/OBSIDIA/obsidia_log.jsonl", "a");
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

    uint32_t sec = (uint32_t)(esp_timer_get_time() / 1000000LL);
    FILE *f = fopen("/sdcard/OBSIDIA/setlist.jsonl", "a");
    if (f) {
        fprintf(f, "{\"t\":%lu,\"bpm\":%.1f,\"camelot\":\"%s\",\"key\":\"%s\",\"energy\":%u,\"spl_db\":%u}\n",
                (unsigned long)sec, (float)fq->bpm_x10 * 0.1f, freq_camelot_code(fq->camelot_idx),
                freq_key_name(fq->camelot_idx), fq->energy, fq->spl_db);
        fclose(f);
    }
    /* YouTube / Mixcloud chapter-ready export */
    FILE *c = fopen("/sdcard/OBSIDIA/setlist_chapters.txt", "a");
    if (c) {
        fprintf(c, "%02lu:%02lu:%02lu - Track ID [%.1f BPM | %s %s]\n",
                (unsigned long)(sec / 3600), (unsigned long)((sec / 60) % 60), (unsigned long)(sec % 60),
                (float)fq->bpm_x10 * 0.1f, freq_camelot_code(fq->camelot_idx), freq_key_name(fq->camelot_idx));
        fclose(c);
    }
    if (mtx) xSemaphoreGive(mtx);
}

bool sd_store_save_track_clip(const freq_state_t *fq, char *out_name, size_t out_sz)
{
    if (!s_ok || !fq) return false;
    const size_t max_samp = 16000 * 4;
    int16_t *buf = (int16_t *)heap_caps_malloc(max_samp * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    if (!buf) {
        sd_store_log_trackid(fq);
        return false;
    }
    size_t n = freq_copy_recent_pcm(buf, max_samp);
    if (n < 4000) {
        free(buf);
        sd_store_log_trackid(fq);
        return false;
    }

    s_clip_idx++;
    char fname[24];
    snprintf(fname, sizeof(fname), "clip_%04lu.wav", (unsigned long)s_clip_idx);
    char full[64];
    snprintf(full, sizeof(full), "/sdcard/OBSIDIA/clips/%s", fname);

    SemaphoreHandle_t mtx = SD_SHARES_LCD_SPI ? gfx_spi_mutex() : NULL;
    if (mtx && xSemaphoreTake(mtx, pdMS_TO_TICKS(250)) != pdTRUE) {
        free(buf);
        return false;
    }

    bool ok = false;
    FILE *f = fopen(full, "wb");
    if (f) {
        uint32_t data_bytes = (uint32_t)(n * sizeof(int16_t));
        uint32_t riff_size  = 36 + data_bytes;
        uint32_t sr         = 16000;
        uint32_t byte_rate  = sr * 2;
        uint16_t fmt = 1, ch = 1, align = 2, bits = 16;
        uint32_t fmt_sz = 16;

        fwrite("RIFF", 1, 4, f); fwrite(&riff_size, 4, 1, f); fwrite("WAVE", 1, 4, f);
        fwrite("fmt ", 1, 4, f); fwrite(&fmt_sz, 4, 1, f); fwrite(&fmt, 2, 1, f);
        fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&byte_rate, 4, 1, f);
        fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
        fwrite("data", 1, 4, f); fwrite(&data_bytes, 4, 1, f);
        fwrite(buf, sizeof(int16_t), n, f);
        fclose(f);
        ok = true;
    }
    if (mtx) xSemaphoreGive(mtx);
    free(buf);

    sd_store_log_trackid(fq);
    if (ok && out_name && out_sz > 0) snprintf(out_name, out_sz, "%s", fname);
    return ok;
}
