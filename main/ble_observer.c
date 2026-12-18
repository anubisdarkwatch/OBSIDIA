#include "ble_observer.h"
#include "rf_scales.h"

#include <string.h>
#include "esp_log.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"

static const char *TAG = "BLE_OBS";

static uint32_t fnv1a(const uint8_t *d, size_t n)
{
    uint32_t h = 2166136261U;
    for (size_t i = 0; i < n; i++) { h ^= d[i]; h *= 16777619U; }
    return h;
}

static bool has_substr_ci(const uint8_t *buf, uint8_t len, const char *needle)
{
    size_t nlen = strlen(needle);
    if (nlen == 0 || len < nlen) return false;
    for (uint8_t i = 0; i <= len - nlen; i++) {
        bool ok = true;
        for (size_t j = 0; j < nlen; j++) {
            char a = (char)buf[i + j];
            char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

static void parse_adv(const uint8_t addr[6], const uint8_t *data, uint8_t len, int8_t rssi)
{
    ble_kind_t kind = BLE_GENERIC;
    uint32_t fp = 0;
    const char *lbl = "BLE Device";

    size_t pos = 0;
    while (pos + 2 <= len) {
        uint8_t al = data[pos];
        if (al == 0 || pos + 1 + al > len) break;
        uint8_t at = data[pos + 1];
        const uint8_t *v = &data[pos + 2];
        uint8_t vl = (uint8_t)(al - 1);

        if ((at == 0x02 || at == 0x03) && vl >= 2) {
            /* Incomplete / complete list of 16-bit service UUIDs */
            for (uint8_t k = 0; k + 1 < vl; k += 2) {
                uint16_t u = (uint16_t)v[k] | ((uint16_t)v[k + 1] << 8);
                if (u == 0x3081 || u == 0x3082 || u == 0x3083) {
                    kind = BLE_FLIPPER; fp = fnv1a(addr, 6); lbl = "Flipper";
                } else if (u == 0xFEED && kind == BLE_GENERIC) {
                    kind = BLE_TILE; fp = fnv1a(addr, 6); lbl = "Tile Tag";
                } else if (u == 0xFD5A && kind == BLE_GENERIC) {
                    kind = BLE_SMARTTAG; fp = fnv1a(addr, 6); lbl = "SmartTag";
                } else if (u == 0xFD5F && kind == BLE_GENERIC) {
                    kind = BLE_META_GLASSES; fp = fnv1a(addr, 6); lbl = "Meta Glasses";
                }
            }
        } else if (at == 0x16 && vl >= 3) {
            uint16_t u = (uint16_t)v[0] | ((uint16_t)v[1] << 8);
            if (u == 0xFFFA && v[2] == 0x0D) { kind = BLE_DRONE_RID; fp = fnv1a(v, vl > 12 ? 12 : vl); lbl = "Drone RID"; }
            else if (u == 0xFEED) { kind = BLE_TILE;     fp = fnv1a(v, vl > 10 ? 10 : vl); lbl = "Tile Tag"; }
            else if (u == 0xFD5A) { kind = BLE_SMARTTAG; fp = fnv1a(v, vl > 12 ? 12 : vl); lbl = "SmartTag"; }
            /* 0xFEAA is shared with ordinary Eddystone beacons: only frame types 0x40/0x41
             * are Google Find My Device Network trackers. */
            else if (u == 0xFEAA && (v[2] == 0x40 || v[2] == 0x41)) {
                kind = BLE_FMDN; fp = fnv1a(v, vl > 12 ? 12 : vl); lbl = "FindMy Tag";
            }
            else if (u == 0xFD5F) { kind = BLE_META_GLASSES; fp = fnv1a(addr, 6); lbl = "Meta Glasses"; }
            else if (u == 0x3081 || u == 0x3082 || u == 0x3083) { kind = BLE_FLIPPER; fp = fnv1a(addr, 6); lbl = "Flipper"; }
        } else if (at == 0xFF && vl >= 4) {
            uint16_t m = (uint16_t)v[0] | ((uint16_t)v[1] << 8);
            if (m == 0x004C && v[2] == 0x12 && vl >= 5) {
                kind = BLE_AIRTAG;
                fp = fnv1a(&v[2], vl - 2 > 10 ? 10 : (size_t)(vl - 2));
                lbl = "AirTag";
            } else if (m == 0x01AB || m == 0x0D53) {
                kind = BLE_META_GLASSES;
                fp = fnv1a(addr, 6);
                lbl = "Meta Glasses";
            } else if (m == 0x0757) {
                kind = BLE_AXON;
                fp = fnv1a(addr, 6);
                lbl = "Axon Body";
            } else if (m == 0x09C8) {
                kind = BLE_FLOCK;
                fp = fnv1a(addr, 6);
                lbl = "Flock Cam";
            }
        } else if ((at == 0x08 || at == 0x09) && vl >= 3) {
            if (has_substr_ci(v, vl, "flock") || has_substr_ci(v, vl, "fs ext")) {
                kind = BLE_FLOCK; fp = fnv1a(addr, 6); lbl = "Flock Cam";
            } else if (has_substr_ci(v, vl, "axon") || has_substr_ci(v, vl, "taser")) {
                kind = BLE_AXON; fp = fnv1a(addr, 6); lbl = "Axon Body";
            } else if (has_substr_ci(v, vl, "ray-ban") || has_substr_ci(v, vl, "rb meta")) {
                kind = BLE_META_GLASSES; fp = fnv1a(addr, 6); lbl = "Meta Glasses";
            } else if (has_substr_ci(v, vl, "flipper")) {
                kind = BLE_FLIPPER; fp = fnv1a(addr, 6); lbl = "Flipper";
            }
        }
        pos += 1 + al;
    }

    if (kind != BLE_GENERIC || rssi >= -78) {
        rf_scales_ingest_ble(addr, fp, kind, rssi, lbl);
    }
}

static int gap_cb(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    if (ev->type == BLE_GAP_EVENT_DISC) {
        parse_adv(ev->disc.addr.val, ev->disc.data, ev->disc.length_data, ev->disc.rssi);
    }
#if CONFIG_BT_NIMBLE_EXT_ADV
    else if (ev->type == BLE_GAP_EVENT_EXT_DISC) {
        parse_adv(ev->ext_disc.addr.val, ev->ext_disc.data, ev->ext_disc.length_data, ev->ext_disc.rssi);
    }
#endif
    return 0;
}

static void on_sync(void)
{
    uint8_t own = BLE_OWN_ADDR_PUBLIC;
    ble_hs_id_infer_auto(0, &own);
#if CONFIG_BT_NIMBLE_EXT_ADV
    struct ble_gap_ext_disc_params p = { .itvl = 480, .window = 16, .passive = 1 };
    if (ble_gap_ext_disc(own, 0, 0, 0, 0, 0, &p, NULL, gap_cb, NULL) == 0) {
        ESP_LOGI(TAG, "BLE 5.0 Coex-Friendly Observer active");
        return;
    }
#endif
    struct ble_gap_disc_params dp = { .itvl = 480, .window = 16, .passive = 1, .filter_duplicates = 0 };
    ble_gap_disc(own, BLE_HS_FOREVER, &dp, gap_cb, NULL);
}

static void host_task(void *p) { (void)p; nimble_port_run(); nimble_port_freertos_deinit(); }

esp_err_t ble_observer_init(void)
{
    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) return err;
    ble_hs_cfg.sync_cb = on_sync;
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}
