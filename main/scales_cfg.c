#include "scales_cfg.h"
#include "boards/board_hal.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *NS = "anubis_sos";
scales_os_cfg_t g_cfg;

void scales_cfg_defaults(scales_os_cfg_t *c)
{
    c->rotation_flip   = 0;
    c->brightness      = 95;
    c->scanlines       = (BOARD_TIER == TIER_MICRO) ? 1 : 0;
    c->aura_mode       = AURA_ADAPTIVE;
    c->ap_enabled      = 0; /* Boot in live Sentinel + Beat-Commander Mesh mode; toggle Web Deck AP anytime */
    c->csi_sensitivity = 5;
    c->lab_audit_armed = 0;
    c->rfhat_slot      = RFHAT_CC1101;
    c->beat_role       = 0; /* AUTO */
}

esp_err_t scales_cfg_load(scales_os_cfg_t *c)
{
    scales_cfg_defaults(c);
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return ESP_ERR_NOT_FOUND;
    size_t len = sizeof(*c);
    esp_err_t err = nvs_get_blob(h, "cfg_v1", c, &len);
    nvs_close(h);
    if (err != ESP_OK || len != sizeof(*c)) {
        scales_cfg_defaults(c);
        return ESP_ERR_NOT_FOUND;
    }
    if (c->brightness < 15 || c->brightness > 100) c->brightness = 95;
    if (c->aura_mode >= AURA_COUNT) c->aura_mode = AURA_ADAPTIVE;
    if (c->rfhat_slot >= RFHAT_COUNT) c->rfhat_slot = RFHAT_CC1101;
    if (c->csi_sensitivity < 1 || c->csi_sensitivity > 10) c->csi_sensitivity = 5;
    return ESP_OK;
}

esp_err_t scales_cfg_save(const scales_os_cfg_t *c)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, "cfg_v1", c, sizeof(*c));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

const char *scales_aura_name(uint8_t mode)
{
    switch (mode) {
        case AURA_ADAPTIVE:       return "ADAPTIVE";
        case AURA_BEAT_STROBE:    return "BEAT SYNC";
        case AURA_CRIMSON_BREATH: return "CRIMSON";
        case AURA_MAAT_GOLD:      return "MAAT GOLD";
        case AURA_STEALTH:        return "STEALTH";
        default:                  return "ADAPTIVE";
    }
}

const char *scales_rfhat_name(uint8_t slot)
{
    switch (slot) {
        case RFHAT_CC1101: return "SW1:CC1101 SUB-G";
        case RFHAT_NRF24:  return "SW2:NRF24 2.4G";
        case RFHAT_PN532:  return "SW3:PN532 NFC";
        case RFHAT_IR:     return "SW4:IR TX/RX";
        case RFHAT_OOK433: return "SW5:433MHz OOK";
        default:           return "SW1:CC1101";
    }
}
