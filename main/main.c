#include "ble_observer.h"
#include "boards/board_hal.h"
#include "freq_engine.h"
#include "gfx_engine.h"
#include "imu_hal.h"
#include "input_hal.h"
#include "led_aura.h"
#include "lora_mesh.h"
#include "obsidia_ui.h"
#include "ota_update.h"
#include "rf_scales.h"
#include "scales_cfg.h"
#include "scales_ui.h"
#include "sd_store.h"
#include "web_console.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

static const char *TAG = "OBSIDIA";

/* Keep large snapshots static (zero stack bloat across all boards!) */
static rf_state_t   s_rf;
static freq_state_t s_fq;
static lora_state_t s_lr;

void app_main(void)
{
    ESP_LOGI(TAG, "=== OBSIDIA v2 BOOTING ON %s (%dx%d) ===",
             BOARD_NAME, SCREEN_W, SCREEN_H);

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    scales_cfg_load(&g_cfg);

    /* Early M5PM1 power-rail latch on StickS3 BEFORE LCD init */
    imu_hal_early_power_init();

    ESP_ERROR_CHECK(gfx_init());
    ESP_ERROR_CHECK(led_aura_init());
    ESP_ERROR_CHECK(input_hal_init());
    imu_hal_init();

#if BOARD_TIER == TIER_DECK
    obsidia_ui_init();
    obsidia_ui_play_boot();
    obsidia_ui_touch_calibrate(false);   /* first boot, or BOOT held: resistive panels only */
#else
    scales_ui_init();
    scales_ui_play_boot();
#endif

    /* Start Audio DSP, RF Sentinel, BLE 5 Surveillance, SX1262 LoRa Mesh, SD & Web Deck */
    ESP_ERROR_CHECK(freq_engine_init());
    ESP_ERROR_CHECK(rf_scales_init());
    ble_observer_init();
    lora_mesh_init();
    sd_store_init();
    web_console_init();
    ota_update_init();

    uint32_t last_sd_ms = 0;
    bool marked_good = false;

    while (1) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000LL);

        /* A new version that has run for 30 s is kept; one that crashes before rolls back */
        if (!marked_good && now_ms > 30000) { ota_update_mark_good(); marked_good = true; }

        input_event_t ev = input_hal_poll(now_ms);
        imu_state_t imu = imu_hal_poll(now_ms);

#if BOARD_TIER == TIER_DECK
        (void)imu;
        if (ev.type != IN_NONE) {
            obsidia_ui_handle_input(&ev);
        }
#else
        scales_ui_update_imu(&imu);
        if (ev.type != IN_NONE) {
            scales_ui_handle_input(&ev);
        }
#endif

        rf_scales_get_state(&s_rf);
        freq_engine_get_state(&s_fq);
        lora_mesh_get_state(&s_lr);

#if BOARD_TIER == TIER_DECK
        obsidia_ui_render(&s_rf, &s_fq, &s_lr, now_ms);
#else
        scales_ui_render(&s_rf, &s_fq, now_ms);
#endif
#if BOARD_TIER == TIER_DECK
        uint8_t aura_pillar = obsidia_ui_active_pillar();
#else
        uint8_t aura_pillar = scales_ui_active_pillar();
#endif
        led_aura_tick(now_ms, aura_pillar, s_rf.threat_score,
                      s_fq.energy, s_fq.beat_hit, s_fq.drop_now);

        if (now_ms - last_sd_ms >= 5000) {
            last_sd_ms = now_ms;
            sd_store_log_tick(&s_rf, &s_fq);
        }

        vTaskDelay(pdMS_TO_TICKS(33)); /* ~30 FPS */
    }
}
