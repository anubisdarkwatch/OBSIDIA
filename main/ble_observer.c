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

typedef struct { uint8_t mac[6]; int8_t rssi; } rid_ctx_t;
static void on_rid(const uint8_t *msg, void *ctx)
{
    rid_ctx_t *c = (rid_ctx_t *)ctx;
    rf_scales_ingest_drone(c->mac, c->rssi, 0, msg);
}

/* addr: NimBLE order (least significant byte first). addr_type: BLE_ADDR_* */
static void parse_adv(const uint8_t addr[6], uint8_t addr_type, const uint8_t *data, uint8_t len, int8_t rssi)
{
    uint8_t mac[6];
    for (int i = 0; i < 6; i++) mac[i] = addr[5 - i];          /* display order */
    bool rand_addr = (addr_type == BLE_ADDR_RANDOM || addr_type == BLE_ADDR_RANDOM_ID);

    ble_kind_t kind = BLE_GENERIC;
    uint32_t fp = 0;
    const char *lbl = "BLE Device";
    bool away = false;

    /* 1. Drone Remote ID (ASTM F3411): decoded in full, Bluetooth 4 and 5 */
    rid_ctx_t rc;
    memcpy(rc.mac, mac, 6); rc.rssi = rssi;
    if (rd_ble_remote_id(data, len, on_rid, &rc) > 0) {
        rf_scales_ingest_ble(mac, fnv1a(mac, 6), BLE_DRONE_RID, rssi, "Drone RID", rand_addr, false);
        return;
    }

    /* 2. Item trackers (Find My away mode, Tile, SmartTag, Find Hub, Chipolo...) */
    const char *tname = NULL;
    rd_tag_t tag = rd_tracker(data, len, &tname, &away);
    if (tag != RD_TAG_NONE) {
        switch (tag) {
        case RD_TAG_APPLE:    kind = BLE_AIRTAG;    break;
        case RD_TAG_TILE:     kind = BLE_TILE;      break;
        case RD_TAG_SMARTTAG: kind = BLE_SMARTTAG;  break;
        case RD_TAG_FINDHUB:  kind = BLE_FMDN;      break;
        default:              kind = BLE_TAG_OTHER; break;
        }
        lbl = tname;
        fp = fnv1a(data, len > 12 ? 12 : len);
    }

    /* 3. Roadside camera signs (flock-you): batteries, Raven sensors, serial names */
    if (kind == BLE_GENERIC) {
        rd_sign_t sg = rd_camera_advert(data, len);
        if (sg != RD_SIGN_NONE) {
            kind = rd_signs[sg].likely ? BLE_FLOCK : BLE_CAM_MAYBE;
            lbl = (sg == RD_SIGN_RAVEN) ? "Raven Sensor" : (sg == RD_SIGN_BATTERY) ? "Cam Battery" : "Maybe Camera";
            fp = fnv1a(mac, 6);
        }
    }

    /* 4. Other gear: Flipper, body cams, smart glasses */
    size_t pos = 0;
    while (kind == BLE_GENERIC && pos + 2 <= len) {
        uint8_t al = data[pos];
        if (al == 0 || pos + 1 + al > len) break;
        uint8_t at = data[pos + 1];
        const uint8_t *v = &data[pos + 2];
        uint8_t vl = (uint8_t)(al - 1);

        if ((at == 0x02 || at == 0x03 || at == 0x16) && vl >= 2) {
            int step = (at == 0x16) ? vl : 2;      /* service data: only its own UUID */
            for (uint8_t k = 0; k + 1 < vl; k += step) {
                uint16_t u = (uint16_t)v[k] | ((uint16_t)v[k + 1] << 8);
                if (u == 0x3081 || u == 0x3082 || u == 0x3083) { kind = BLE_FLIPPER; lbl = "Flipper"; }
                else if (u == 0xFD5F) { kind = BLE_META_GLASSES; lbl = "Meta Glasses"; }
            }
        } else if (at == 0xFF && vl >= 2) {
            uint16_t m = (uint16_t)v[0] | ((uint16_t)v[1] << 8);
            if (m == 0x01AB || m == 0x0D53) { kind = BLE_META_GLASSES; lbl = "Meta Glasses"; }
            else if (m == 0x0757) { kind = BLE_AXON; lbl = "Axon Body"; }
        } else if ((at == 0x08 || at == 0x09) && vl >= 3) {
            if (has_substr_ci(v, vl, "axon") || has_substr_ci(v, vl, "taser")) { kind = BLE_AXON; lbl = "Axon Body"; }
            else if (has_substr_ci(v, vl, "ray-ban") || has_substr_ci(v, vl, "rb meta")) { kind = BLE_META_GLASSES; lbl = "Meta Glasses"; }
            else if (has_substr_ci(v, vl, "flipper")) { kind = BLE_FLIPPER; lbl = "Flipper"; }
        }
        if (kind != BLE_GENERIC) fp = fnv1a(mac, 6);
        pos += 1 + al;
    }

    if (kind != BLE_GENERIC || rssi >= -78) {
        rf_scales_ingest_ble(mac, fp, kind, rssi, lbl, rand_addr, away);
    }
}

static int gap_cb(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    if (ev->type == BLE_GAP_EVENT_DISC) {
        parse_adv(ev->disc.addr.val, ev->disc.addr.type, ev->disc.data, ev->disc.length_data, ev->disc.rssi);
    }
#if CONFIG_BT_NIMBLE_EXT_ADV
    else if (ev->type == BLE_GAP_EVENT_EXT_DISC) {
        parse_adv(ev->ext_disc.addr.val, ev->ext_disc.addr.type, ev->ext_disc.data, ev->ext_disc.length_data, ev->ext_disc.rssi);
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
