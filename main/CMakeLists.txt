set(EXTRA_REQS "")
if(IDF_TARGET STREQUAL "esp32c5" OR IDF_TARGET STREQUAL "esp32c6")
    list(APPEND EXTRA_REQS ieee802154)
endif()

idf_component_register(
    SRCS
        "main.c"
        "scales_cfg.c"
        "gfx_engine.c"
        "led_aura.c"
        "input_hal.c"
        "imu_hal.c"
        "freq_engine.c"
        "rf_scales.c"
        "ble_observer.c"
        "lora_mesh.c"
        "obsidia_crypto.c"
        "rf_decode.c"
        "oui_makers.c"
        "obsidia_ui.c"
        "scales_ui.c"
        "sd_store.c"
        "web_console.c"
    INCLUDE_DIRS
        "."
    REQUIRES
        nvs_flash
        mbedtls
        esp_wifi
        esp_event
        esp_netif
        esp_http_server
        esp_timer
        bt
        esp_driver_gpio
        esp_driver_ledc
        esp_driver_spi
        esp_driver_i2c
        esp_driver_i2s
        esp_driver_rmt
        fatfs
        sdmmc
        ${EXTRA_REQS}
)
