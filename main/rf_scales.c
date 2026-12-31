#include "rf_scales.h"
#include "boards/board_hal.h"
#include "freq_engine.h"
#include "scales_cfg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#if BOARD_HAS_802154 && CONFIG_IEEE802154_ENABLED
#include "esp_ieee802154.h"
#endif

static const char *TAG = "RF_SCALES";

static SemaphoreHandle_t s_mtx = NULL;
static SemaphoreHandle_t s_radio_mtx = NULL;
static rf_state_t        s_st;
static uint32_t          s_deauth_win = 0;
static uint32_t          s_wifi_win = 0;
static uint64_t          s_sim_until_ms = 0;
static volatile bool     s_scan_req = false;
static volatile int8_t   s_ap_req = -1;      /* -1 = none, 0 = sentinel, 1 = web deck AP */
static TaskHandle_t      s_rf_task = NULL;
static char              s_ap_pass[20] = "obsidia-0000";
static rd_roster_t       s_roster;           /* fake-AP watch: radios and the names they use */
static uint8_t           s_hop = 0;          /* 2.4 GHz listen-channel rotation between scans */

/* rd_grade() takes wifi_auth_mode_t numbers: keep them in step with ESP-IDF */
_Static_assert(WIFI_AUTH_WPA_PSK == 2 && WIFI_AUTH_WPA_WPA2_PSK == 4 && WIFI_AUTH_WPA3_PSK == 6 &&
               WIFI_AUTH_WPA2_WPA3_PSK == 7 && WIFI_AUTH_OWE == 9 && WIFI_AUTH_DPP == 13 &&
               WIFI_AUTH_WPA3_ENTERPRISE == 14 && WIFI_AUTH_WPA_ENTERPRISE == 16, "rd_grade numbering");

/* Home Guard: the saved network, and findings waiting for a second survey */
#define HG_PENDING 8
typedef struct { uint8_t mac[6], kind; uint8_t hits; uint32_t scan; } hg_pending_t;
static rd_home_t    s_home;
static hg_pending_t s_hg_pend[HG_PENDING];
static uint32_t     s_scan_no = 0;

static void ingest_ble_locked(const uint8_t mac[6], uint32_t fp, ble_kind_t kind, int8_t rssi,
                              const char *label, bool rand_addr, bool away, uint8_t via);
static void ingest_drone_locked(const uint8_t mac[6], int8_t rssi, uint8_t via, const uint8_t *msg);

#if BOARD_HAS_802154 && CONFIG_IEEE802154_ENABLED
static SemaphoreHandle_t s_ed_sem = NULL;
static bool              s_i154_ok = false;
static volatile int8_t   s_last_ed = -95;
static float             s_ed_base[RF_ED_CHANNELS];
/* Frames heard while listening: the ISR copies the start of each, rf_task reads them */
#define I154_SLOTS 16
typedef struct { uint8_t size, bytes[24]; int8_t rssi; } i154_heard_t;
static i154_heard_t      s_i154_ring[I154_SLOTS];
static volatile uint32_t s_i154_head = 0, s_i154_tail = 0, s_i154_frames = 0;
static uint8_t           s_i154_ch = 0;
/* Networks with the short addresses heard in each (only the count is shown) */
#define MESH_SRC 24
typedef struct { rf_mesh_t m; uint8_t nsrc; uint16_t src[MESH_SRC]; } mesh_entry_t;
static mesh_entry_t      s_mesh[RF_MAX_MESH];
#endif

/* CSI state */
#define CSI_BINS 24
static float    s_csi_prev[CSI_BINS];
static bool     s_csi_has_prev = false;
static float    s_csi_ema = 0.0f;
static float    s_csi_base = 0.08f;
static uint8_t  s_csi_mac[6];
static bool     s_csi_locked = false;
static uint32_t s_csi_win = 0;
static uint64_t s_last_breach_ms = 0;

static const uint8_t CAM_OUIS[][3] = {
    {0xD4,0xD9,0x19}, {0x2C,0xAA,0x8E}, {0x7C,0x78,0xB2},
    {0xC0,0x56,0xE3}, {0x44,0x19,0xB6}, {0xE0,0x50,0x8B},
    {0x3C,0xEF,0x8C}, {0x00,0x12,0x17}, {0xB0,0xC5,0x54},
};

static uint64_t now_ms(void) { return (uint64_t)(esp_timer_get_time() / 1000LL); }

static bool is_cam_oui(const uint8_t m[6])
{
    for (size_t i = 0; i < sizeof(CAM_OUIS) / sizeof(CAM_OUIS[0]); i++) {
        if (m[0] == CAM_OUIS[i][0] && m[1] == CAM_OUIS[i][1] && m[2] == CAM_OUIS[i][2]) return true;
    }
    return false;
}

static int ch5g_bin(uint8_t ch)
{
    static const uint8_t map[RF_SPEC_5G_BINS] = {
        36,40,44,48,52,56,60,64,100,108,116,124,132,140,149,157
    };
    int best = 0, bd = 999;
    for (int i = 0; i < RF_SPEC_5G_BINS; i++) {
        int d = abs((int)ch - (int)map[i]);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static uint8_t auth_lvl(wifi_auth_mode_t m)
{
    switch (m) {
        case WIFI_AUTH_OPEN: return 0;
        case WIFI_AUTH_WEP:  return 1;
        case WIFI_AUTH_WPA_PSK:
        case WIFI_AUTH_WPA2_PSK:
        case WIFI_AUTH_WPA_WPA2_PSK:
        case WIFI_AUTH_WPA2_ENTERPRISE: return 2;
        default: return 3;
    }
}

/* Remote ID messages from one Wi-Fi frame are gathered first (at most a 9-message pack) */
static const uint8_t *s_rid_buf[9];
static void rid_collect(const uint8_t *msg, void *ctx)
{
    int *cnt = (int *)ctx;
    if (*cnt < 9) s_rid_buf[(*cnt)++] = msg;
}

/* Promiscuous RX: catches Deauth/Disassoc (MA'AT), Probe Request SSIDs (DUAT), and channel energy */
static void promisc_cb(void *buf, wifi_promiscuous_pkt_type_t type)
{
    if (!buf) return;
    const wifi_promiscuous_pkt_t *pkt = (const wifi_promiscuous_pkt_t *)buf;
    const uint8_t *p = pkt->payload;
    int len = pkt->rx_ctrl.sig_len;
    uint8_t ch = pkt->rx_ctrl.channel;
    int8_t rssi = (int8_t)pkt->rx_ctrl.rssi;

    s_wifi_win++;
    if (!s_mtx || xSemaphoreTake(s_mtx, 0) != pdTRUE) return;

    uint8_t eng = (uint8_t)(rssi < -95 ? 8 : (rssi > -30 ? 100 : (rssi + 95) * 100 / 65));
    if (ch >= 1 && ch <= RF_SPEC_2G_BINS) {
        if (eng > s_st.spec_2g[ch - 1]) s_st.spec_2g[ch - 1] = eng;
    } else if (ch >= 36 && ch <= 177) {
        int b = ch5g_bin(ch);
        if (eng > s_st.spec_5g[b]) s_st.spec_5g[b] = eng;
    }

    /* Signal Finder on an access point: every frame it sends is a reading */
    if (s_st.focus_on && s_st.focus_is_ap && len >= 16 && memcmp(p + 10, s_st.focus_mac, 6) == 0) {
        s_st.focus_rssi = rssi;
        s_st.focus_hits++;
        s_st.focus_ms = now_ms();
    }

    if (type == WIFI_PKT_MGMT && len >= 28) {
        int n = len - 4;                    /* without the checksum */
        uint8_t from[6];
        char name[33];
        /* Fake AP: one radio announcing many names (our own lab beacons excluded) */
        if (rd_announce(p, n, from, name) &&
            !(from[0] == 0x02 && from[1] == 0xA0 && from[2] == 0xB1 && from[3] == 0x5C && from[4] == 0xA1)) {
            rd_roster_hear(&s_roster, from, name, ch, rssi, (uint32_t)now_ms());
        }
        /* Roadside camera signs (flock-you) */
        rd_sign_t sg = rd_camera_frame(p, n);
        if (sg != RD_SIGN_NONE) {
            bool likely = rd_signs[sg].likely;
            ingest_ble_locked(p + 10, 0, likely ? BLE_FLOCK : BLE_CAM_MAYBE, rssi,
                              likely ? "Flock Wi-Fi" : "Maybe Camera", false, false, 1);
        }
        /* Remote ID over Wi-Fi (beacon vendor element or NAN) */
        if (p[0] == 0x80 || p[0] == 0xD0) {
            int cnt = 0;
            rd_wifi_remote_id(p, n, rid_collect, &cnt);
            for (int i = 0; i < cnt; i++) ingest_drone_locked(p + 10, rssi, 1, s_rid_buf[i]);
        }
    }

    if (type == WIFI_PKT_MGMT && len >= 26) {
        uint8_t sub = (p[0] >> 4) & 0x0F;
        if (sub == 0x0C || sub == 0x0A) {
            /* Deauth / Disassoc: count it, and keep who, where and why */
            s_deauth_win++;
            s_st.deauth_total++;
            rd_kick_t k;
            if (rd_kick(p, len, &k)) {
                memmove(&s_st.kicks[1], &s_st.kicks[0], sizeof(rf_kick_t) * (RF_MAX_KICKS - 1));
                rf_kick_t *e = &s_st.kicks[0];
                memcpy(e->to, k.to, 6); memcpy(e->from, k.from, 6); memcpy(e->bssid, k.bssid, 6);
                e->reason = k.reason; e->disassoc = k.disassoc;
                e->channel = ch; e->rssi = rssi; e->ms = now_ms();
            }
        } else if (sub == 0x04 && len >= 28) {
            /* 802.11 Probe Request (DUAT OSINT Sniffer): IE 0 at offset 24 */
            if (p[24] == 0x00) {
                uint8_t slen = p[25];
                if (slen > 0 && slen <= 32 && 26 + slen <= len) {
                    char ssid[33];
                    memcpy(ssid, &p[26], slen);
                    ssid[slen] = '\0';
                    /* Deduplicate by SSID */
                    int slot = -1;
                    for (int i = 0; i < s_st.probe_count; i++) {
                        if (strcmp(s_st.probes[i].ssid, ssid) == 0) { slot = i; break; }
                    }
                    if (slot < 0) {
                        if (s_st.probe_count < RF_MAX_PROBES) slot = s_st.probe_count++;
                        else {
                            memmove(&s_st.probes[0], &s_st.probes[1], sizeof(rf_probe_t) * (RF_MAX_PROBES - 1));
                            slot = RF_MAX_PROBES - 1;
                        }
                    }
                    memcpy(s_st.probes[slot].src_mac, &p[10], 6);
                    strncpy(s_st.probes[slot].ssid, ssid, 32);
                    s_st.probes[slot].rssi = rssi;
                    s_st.probes[slot].last_ms = now_ms();
                }
            }
        }
    }
    xSemaphoreGive(s_mtx);
}

#if CONFIG_ESP_WIFI_CSI_ENABLED
static void csi_cb(void *ctx, wifi_csi_info_t *info)
{
    (void)ctx;
    if (!info || !info->buf || info->len < 16) return;
    if (!s_mtx || xSemaphoreTake(s_mtx, 0) != pdTRUE) return;

    int8_t rssi = (int8_t)info->rx_ctrl.rssi;
    if (!s_csi_locked) {
        if (rssi >= -80) {
            memcpy(s_csi_mac, info->mac, 6);
            s_csi_locked = true;
            s_csi_has_prev = false;
        } else { xSemaphoreGive(s_mtx); return; }
    } else if (memcmp(s_csi_mac, info->mac, 6) != 0) {
        xSemaphoreGive(s_mtx);
        return;
    }

    int start = info->first_word_invalid ? 4 : 0;
    int pairs = (info->len - start) / 2;
    if (pairs < 8) { xSemaphoreGive(s_mtx); return; }
    int step = pairs / CSI_BINS; if (step < 1) step = 1;
    int used = pairs / step; if (used > CSI_BINS) used = CSI_BINS;

    float amp[CSI_BINS], sum = 0.0f;
    const int8_t *iq = (const int8_t *)(info->buf + start);
    for (int i = 0; i < used; i++) {
        float m = sqrtf((float)iq[i * step * 2] * iq[i * step * 2] +
                        (float)iq[i * step * 2 + 1] * iq[i * step * 2 + 1]);
        amp[i] = m; sum += m;
    }
    if (sum < 1.0f) sum = 1.0f;
    for (int i = 0; i < used; i++) amp[i] /= sum;

    if (s_csi_has_prev) {
        float diff = 0.0f;
        for (int i = 0; i < used; i++) diff += fabsf(amp[i] - s_csi_prev[i]);
        if (diff < s_csi_base * 2.5f) {
            s_csi_base = s_csi_base * 0.96f + diff * 0.04f;
            if (s_csi_base < 0.02f) s_csi_base = 0.02f;
        }
        float sens = 0.6f + (float)g_cfg.csi_sensitivity * 0.16f;
        float sc = ((diff - s_csi_base) / (s_csi_base + 0.05f)) * 45.0f * sens;
        if (sc < 0.0f) sc = 0.0f;
        if (sc > 100.0f) sc = 100.0f;
        s_csi_ema = s_csi_ema * 0.70f + sc * 0.30f;
    }
    memcpy(s_csi_prev, amp, sizeof(float) * used);
    s_csi_has_prev = true;
    s_csi_win++;
    xSemaphoreGive(s_mtx);
}
#endif

#if BOARD_HAS_802154 && CONFIG_IEEE802154_ENABLED
static void IRAM_ATTR i154_ed_cb(int8_t power)
{
    s_last_ed = power;
    BaseType_t w = pdFALSE;
    if (s_ed_sem) { xSemaphoreGiveFromISR(s_ed_sem, &w); if (w) portYIELD_FROM_ISR(); }
}
static void IRAM_ATTR i154_rx_cb(uint8_t *frame, esp_ieee802154_frame_info_t *info)
{
    if (!frame) return;
    s_i154_frames++;
    if (s_i154_head - s_i154_tail < I154_SLOTS) {
        i154_heard_t *h = &s_i154_ring[s_i154_head % I154_SLOTS];
        int n = frame[0] > 2 ? frame[0] - 2 : 0;   /* frame[0] counts the two checksum bytes */
        if (n > 24) n = 24;
        for (int i = 0; i < n; i++) h->bytes[i] = frame[1 + i];
        h->size = (uint8_t)n;
        h->rssi = info ? info->rssi : -100;
        s_i154_head++;
    }
    esp_ieee802154_receive_handle_done(frame);
}

/* rf_task, with s_mtx held: file the frames the ISR kept */
static void mesh_drain_locked(uint8_t channel, uint64_t now)
{
    while (s_i154_tail != s_i154_head) {
        i154_heard_t h = s_i154_ring[s_i154_tail % I154_SLOTS];
        s_i154_tail++;
        rd_mesh_t m;
        if (!rd_mesh154(h.bytes, h.size, &m)) continue;
        int slot = -1, oldest = 0;
        for (int i = 0; i < RF_MAX_MESH; i++) {
            if (s_mesh[i].m.last_ms && s_mesh[i].m.pan == m.pan && s_mesh[i].m.channel == channel) { slot = i; break; }
            if (!s_mesh[i].m.last_ms) { if (slot < 0 || s_mesh[slot].m.last_ms) slot = i; }
            if (s_mesh[i].m.last_ms < s_mesh[oldest].m.last_ms) oldest = i;
        }
        if (slot < 0) slot = oldest;
        mesh_entry_t *e = &s_mesh[slot];
        if (!e->m.last_ms || e->m.pan != m.pan || e->m.channel != channel) {
            memset(e, 0, sizeof(*e));
            e->m.pan = m.pan; e->m.channel = channel; e->m.rssi = h.rssi;
        }
        e->m.rssi = (int8_t)((e->m.rssi * 3 + h.rssi) / 4);
        if (m.thread) e->m.thread = true;
        e->m.frames++;
        e->m.last_ms = now;
        if (m.source != 0xFFFF) {
            bool known = false;
            for (int i = 0; i < e->nsrc; i++) if (e->src[i] == m.source) { known = true; break; }
            if (!known && e->nsrc < MESH_SRC) e->src[e->nsrc++] = m.source;
        }
        e->m.devices = e->nsrc;
    }
    /* publish, newest first; forget networks silent for five minutes */
    int n = 0;
    memset(s_st.meshes, 0, sizeof(s_st.meshes));
    for (int i = 0; i < RF_MAX_MESH; i++) {
        if (s_mesh[i].m.last_ms && now - s_mesh[i].m.last_ms > 300000ULL) memset(&s_mesh[i], 0, sizeof(s_mesh[i]));
        if (!s_mesh[i].m.last_ms) continue;
        int j = n++;
        while (j > 0 && s_st.meshes[j - 1].last_ms < s_mesh[i].m.last_ms) { s_st.meshes[j] = s_st.meshes[j - 1]; j--; }
        s_st.meshes[j] = s_mesh[i].m;
    }
    s_st.mesh_count = (uint8_t)n;
    s_st.mesh_frames = s_i154_frames;
}
#endif

/* Benign Authorized IDS Lab Beacon Frame (DUAT lab test only when armed!) */
static void send_lab_beacon(uint32_t seq)
{
    static const char *LAB_SSIDS[] = {
        "OBSIDIA-LAB",
        "OBSIDIA-LAB-IDS",
        "OBSIDIA-LAB-AUDIT"
    };
    const char *ssid = LAB_SSIDS[seq % 3];
    size_t slen = strlen(ssid);
    uint8_t frame[128];
    memset(frame, 0, sizeof(frame));
    frame[0] = 0x80; /* Beacon */
    memset(&frame[4], 0xFF, 6); /* DA broadcast */
    uint8_t sa[6] = { 0x02, 0xA0, 0xB1, 0x5C, 0xA1, (uint8_t)(0x10 + (seq % 3)) };
    memcpy(&frame[10], sa, 6);
    memcpy(&frame[16], sa, 6);
    frame[32] = 0x64; frame[33] = 0x00; /* 100 TU */
    frame[34] = 0x01; frame[35] = 0x04; /* Cap */
    int p = 36;
    frame[p++] = 0x00; frame[p++] = (uint8_t)slen;
    memcpy(&frame[p], ssid, slen); p += (int)slen;
    const uint8_t rates[] = { 0x01, 0x04, 0x82, 0x84, 0x8B, 0x96, 0x03, 0x01, 0x06 };
    memcpy(&frame[p], rates, sizeof(rates)); p += sizeof(rates);
    esp_wifi_80211_tx(WIFI_IF_STA, frame, p, false);
}

static void upsert_ap_locked(const wifi_ap_record_t *r, uint64_t now)
{
    uint8_t band = (r->primary > 14) ? 1 : 0;
    uint8_t alvl = auth_lvl(r->authmode);
    int slot = -1;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < RF_MAX_APS; i++) {
        if (s_st.aps[i].last_ms > 0 && memcmp(s_st.aps[i].bssid, r->bssid, 6) == 0) {
            slot = i; break;
        }
        if (s_st.aps[i].last_ms == 0) { slot = i; oldest = 0; }
        else if (s_st.aps[i].last_ms < oldest) { oldest = s_st.aps[i].last_ms; slot = i; }
    }
    if (slot < 0) slot = 0;
    rf_ap_t *e = &s_st.aps[slot];
    strncpy(e->ssid, (const char *)r->ssid, 32);
    e->ssid[32] = '\0';
    memcpy(e->bssid, r->bssid, 6);
    e->channel  = r->primary;
    e->band     = band;
    e->rssi     = r->rssi;
    e->auth_lvl = alvl;
    e->auth_mode = (uint8_t)r->authmode;
    e->wps      = r->wps != 0;
    e->is_wifi6 = (r->phy_11ax != 0);
    e->flag_cam = is_cam_oui(r->bssid) && (e->ssid[0] == '\0' || r->rssi > -72);
    e->last_ms  = now;
}

static void evaluate_scales_locked(uint64_t now)
{
    uint16_t c2 = 0, c5 = 0, copen = 0, cams = 0, pairs = 0, anom = 0;
    char top_ssid[33] = {0};

    for (int i = 0; i < RF_MAX_APS; i++) {
        rf_ap_t *a = &s_st.aps[i];
        if (a->last_ms == 0) continue;
        if (now - a->last_ms > 90000ULL) { a->last_ms = 0; continue; }
        a->flag_twin = false;
        if (a->band == 0) c2++; else c5++;
        if (a->auth_lvl <= 1) copen++;
        if (a->flag_cam) cams++;
    }

    for (int i = 0; i < RF_MAX_APS; i++) {
        rf_ap_t *a = &s_st.aps[i];
        if (a->last_ms == 0 || !a->ssid[0]) continue;
        for (int j = i + 1; j < RF_MAX_APS; j++) {
            rf_ap_t *b = &s_st.aps[j];
            if (b->last_ms == 0 || !b->ssid[0]) continue;
            if (strcmp(a->ssid, b->ssid) != 0) continue;
            if (a->band != b->band) {
                pairs++;
                rf_ap_t *a2 = (a->band == 0) ? a : b;
                rf_ap_t *a5 = (a->band == 1) ? a : b;
                if (a5->auth_lvl >= 2 && a2->auth_lvl <= 1) {
                    a2->flag_twin = a5->flag_twin = true;
                    anom++;
                    if (!top_ssid[0]) strncpy(top_ssid, a2->ssid, 32);
                }
            } else if (abs((int)a->auth_lvl - (int)b->auth_lvl) >= 2) {
                a->flag_twin = b->flag_twin = true;
                anom++;
                if (!top_ssid[0]) strncpy(top_ssid, a->ssid, 32);
            }
        }
    }

    uint16_t btot = 0, btag = 0, bdron = 0;
    bool shadow = false;
    for (int i = 0; i < RF_MAX_BLE; i++) {
        rf_ble_t *t = &s_st.ble[i];
        if (t->last_ms == 0) continue;
        if (now - t->last_ms > 45000ULL) { t->last_ms = 0; continue; }
        btot++;
        if (t->kind == BLE_DRONE_RID) continue;
        if (t->kind == BLE_FLOCK || t->kind == BLE_CAM_MAYBE) { if (t->kind == BLE_FLOCK) cams++; continue; }
        if (t->kind != BLE_GENERIC) {
            btag++;
            if (t->seen >= 4 && t->rssi >= -78) { t->is_shadow = true; shadow = true; }
        }
    }

    /* Decoded Remote ID drones: forget after a minute of silence */
    bool emergency = false;
    for (int i = 0; i < RF_MAX_DRONES; i++) {
        rd_drone_t *d = &s_st.drones[i];
        if (d->last_ms == 0) continue;
        if (now - d->last_ms > 60000ULL) { d->last_ms = 0; continue; }
        bdron++;
        if (d->emergency) emergency = true;
    }

    /* Fake APs: radios that used three or more names within a minute */
    rd_roster_tidy(&s_roster, (uint32_t)now);
    memset(s_st.fakes, 0, sizeof(s_st.fakes));
    uint16_t fakes = 0;
    for (int i = 0; i < s_roster.count; i++) {
        const rd_radio_t *r = &s_roster.list[i];
        if (!rd_radio_caught(r)) continue;
        int slot = fakes < RF_MAX_FAKES ? fakes : -1;
        if (slot < 0) {   /* keep the most recently heard */
            for (int k = 0; k < RF_MAX_FAKES; k++)
                if (s_st.fakes[k].last_ms < (uint64_t)r->last && (slot < 0 || s_st.fakes[k].last_ms < s_st.fakes[slot].last_ms)) slot = k;
        }
        fakes++;
        if (slot < 0) continue;
        rf_fake_t *f = &s_st.fakes[slot];
        memcpy(f->mac, r->mac, 6);
        f->channel = r->channel; f->rssi = r->rssi; f->names = r->most;
        snprintf(f->name[0], sizeof(f->name[0]), "%s", r->name[0]);
        snprintf(f->name[1], sizeof(f->name[1]), "%s", r->name[1]);
        f->last_ms = r->last;
    }
    if (s_st.sim_mode == SIM_EVIL_TWIN && fakes == 0) {
        static const uint8_t pm[6] = { 0x02, 0x13, 0x37, 0x6E, 0x3F, 0x01 };
        memcpy(s_st.fakes[0].mac, pm, 6);
        s_st.fakes[0].channel = 6; s_st.fakes[0].rssi = -58; s_st.fakes[0].names = 7;
        snprintf(s_st.fakes[0].name[0], 21, "attwifi");
        snprintf(s_st.fakes[0].name[1], 21, "Starbucks WiFi");
        s_st.fakes[0].last_ms = now;
        fakes = 1;
    }

    if (s_st.sim_mode != SIM_NONE && now > s_sim_until_ms) s_st.sim_mode = SIM_NONE;
    switch (s_st.sim_mode) {
        case SIM_EVIL_TWIN:    anom = anom ? anom : 1; pairs = pairs ? pairs : 2; strncpy(top_ssid, "CORP-GUEST-5G", 32); break;
        case SIM_DEAUTH_STORM: {
            static const uint8_t vb[6] = { 0x02, 0x5A, 0x11, 0xD3, 0x40, 0x07 }, vt[6] = { 0x6E, 0x12, 0x9C, 0x44, 0x01, 0xB2 };
            s_st.deauth_pps = 38; s_st.deauth_10s = 380;
            memcpy(s_st.kicks[0].bssid, vb, 6); memcpy(s_st.kicks[0].from, vb, 6); memcpy(s_st.kicks[0].to, vt, 6);
            s_st.kicks[0].reason = 7; s_st.kicks[0].channel = 6; s_st.kicks[0].rssi = -61; s_st.kicks[0].ms = now;
            break;
        }
        case SIM_AIRTAG_DRONE: btag = btag ? btag : 2; bdron = bdron ? bdron : 1; shadow = true; break;
        case SIM_CSI_BREACH:   s_st.csi_armed = true; s_st.csi_breach = true; s_st.csi_motion = 86; break;
        case SIM_24G_JAMMER:   s_st.jam_channels = 12; break;
        default: break;
    }

    int score = 0;
    if (anom > 0)              score += 45;
    if (s_st.deauth_pps >= 8)  score += 42;
    if (s_st.jam_channels >= 6)score += 40;
    if (s_st.csi_breach)       score += 38;
    if (fakes > 0)             score += 40;
    if (s_st.hg_count > 0)     score += 35;
    if (shadow)                score += 26;
    if (emergency)             score += 30;
    if (bdron > 0)             score += 18;
    if (cams > 0)              score += 18;
    if (score > 100) score = 100;

    int tilt = ((int)c5 - (int)c2) * 5;
    if (anom > 0 || s_st.jam_channels >= 6) tilt -= 50;
    if (s_st.deauth_pps >= 8) tilt += 45;
    if (tilt < -100) tilt = -100;
    if (tilt > 100)  tilt = 100;

    s_st.ap_2g        = c2;
    s_st.ap_5g        = c5;
    s_st.ap_open      = copen;
    s_st.twin_pairs   = pairs;
    s_st.twin_anom    = anom;
    s_st.ble_total    = btot;
    s_st.ble_trackers = btag;
    s_st.ble_drones   = bdron;
    s_st.cam_suspects = cams;
    s_st.fake_aps     = fakes;
    s_st.threat_score = (uint8_t)score;
    s_st.scales_tilt  = (int8_t)tilt;
    strncpy(s_st.flagged_ssid, top_ssid, 32);

    if (anom > 0) {
        snprintf(s_st.chyron, sizeof(s_st.chyron), "!! EVIL TWIN DOWNGRADE: %s !!", top_ssid[0] ? top_ssid : "ROGUE-AP");
    } else if (s_st.hg_count > 0) {
        snprintf(s_st.chyron, sizeof(s_st.chyron), "!! HOME GUARD: %s !!",
                 s_st.hg[0].kind == HG_STRANGER ? "UNKNOWN RADIO USES YOUR NAME" :
                 s_st.hg[0].kind == HG_WEAKER ? "HOME SECURITY GOT WEAKER" : "WPS SWITCHED ON AT HOME");
    } else if (fakes > 0) {
        snprintf(s_st.chyron, sizeof(s_st.chyron), "!! FAKE AP: ONE RADIO, %u NAMES !!", s_st.fakes[0].names);
    } else if (s_st.deauth_pps >= 8) {
        snprintf(s_st.chyron, sizeof(s_st.chyron), "!! DEAUTH STORM: %u PKT/S !!", s_st.deauth_pps);
    } else if (s_st.jam_channels >= 6) {
        snprintf(s_st.chyron, sizeof(s_st.chyron), "!! 2.4GHz JAMMING: %u/16 CH !!", s_st.jam_channels);
    } else if (s_st.csi_breach) {
        snprintf(s_st.chyron, sizeof(s_st.chyron), "!! TOMB GUARD CSI BREACH #%u !!", s_st.csi_breaches);
    } else if (emergency) {
        snprintf(s_st.chyron, sizeof(s_st.chyron), "!! DRONE EMERGENCY BROADCAST !!");
    } else if (shadow) {
        snprintf(s_st.chyron, sizeof(s_st.chyron), "WARN: %u PERSISTENT BLE TRACKER(S)", btag);
    } else {
        snprintf(s_st.chyron, sizeof(s_st.chyron), "SCALEWATCH :: 2G:%u 5G:%u BLE:%u OPEN:%u MAAT BALANCED",
                 c2, c5, btot, copen);
    }
}

/* Clean stop -> reconfigure -> start radio mode switcher (ZERO libnet80211 crashes!) */
static void apply_radio_locked(bool ap_mode)
{
    esp_wifi_scan_stop();
#if CONFIG_ESP_WIFI_CSI_ENABLED
    esp_wifi_set_csi(false);
#endif
    esp_wifi_set_promiscuous(false);
#if BOARD_HAS_802154 && CONFIG_IEEE802154_ENABLED
    if (s_i154_ok) esp_ieee802154_sleep();
#endif
    esp_wifi_stop();
    vTaskDelay(pdMS_TO_TICKS(35));

    if (ap_mode) {
        esp_wifi_set_mode(WIFI_MODE_AP);
        wifi_config_t ap;
        memset(&ap, 0, sizeof(ap));
        /* WPA2 with a per-device passphrase (shown on SYSTEM screen): the web deck can
         * toggle radios and beacons, so it must not be an open network. */
        strncpy((char *)ap.ap.ssid, RF_AP_SSID, sizeof(ap.ap.ssid) - 1);
        ap.ap.ssid_len        = (uint8_t)strlen(RF_AP_SSID);
        strncpy((char *)ap.ap.password, s_ap_pass, sizeof(ap.ap.password) - 1);
        ap.ap.channel         = 6;
        ap.ap.max_connection  = 4;
        ap.ap.beacon_interval = 100;
        ap.ap.dtim_period     = 1;
        ap.ap.csa_count       = 3;
        ap.ap.authmode        = WIFI_AUTH_WPA2_PSK;
        ap.ap.pmf_cfg.capable = true;
        esp_wifi_set_config(WIFI_IF_AP, &ap);
        esp_wifi_start();
        esp_wifi_set_max_tx_power(56);
#if BOARD_HAS_5GHZ && CONFIG_SOC_WIFI_SUPPORT_5G
        esp_wifi_set_band_mode(WIFI_BAND_MODE_2G_ONLY);
#endif
        esp_wifi_set_ps(WIFI_PS_NONE);
        if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(40)) == pdTRUE) {
            s_st.ap_running = true;
            s_st.csi_active = false;
            xSemaphoreGive(s_mtx);
        }
        ESP_LOGI(TAG, "Mode -> WEB DECK AP (%s / %s @ http://192.168.4.1)", RF_AP_SSID, s_ap_pass);
    } else {
        esp_wifi_set_mode(WIFI_MODE_STA);
        esp_wifi_start();
        esp_wifi_set_max_tx_power(56);
#if BOARD_HAS_5GHZ && CONFIG_SOC_WIFI_SUPPORT_5G
        esp_wifi_set_band_mode(WIFI_BAND_MODE_AUTO);
#endif
        esp_wifi_set_ps(WIFI_PS_NONE);

        wifi_promiscuous_filter_t f = { .filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA };
        esp_wifi_set_promiscuous_filter(&f);
        esp_wifi_set_promiscuous_rx_cb(promisc_cb);
        esp_wifi_set_promiscuous(true);

        bool csi_ok = false;
#if CONFIG_ESP_WIFI_CSI_ENABLED
        wifi_csi_config_t cc;
        memset(&cc, 0, sizeof(cc));
#if CONFIG_IDF_TARGET_ESP32C5 || CONFIG_IDF_TARGET_ESP32C6
        cc.enable = 1; cc.acquire_csi_legacy = 1; cc.acquire_csi_ht20 = 1;
        cc.acquire_csi_su = 1; cc.acquire_csi_mu = 1;
#else
        cc.lltf_en = 1; cc.htltf_en = 1; cc.stbc_htltf2_en = 1; cc.ltf_merge_en = 1;
#endif
        csi_ok = (esp_wifi_set_csi_config(&cc) == ESP_OK &&
                  esp_wifi_set_csi_rx_cb(csi_cb, NULL) == ESP_OK &&
                  esp_wifi_set_csi(true) == ESP_OK);
#endif
        /* Bring up Beat-Commander ESP-NOW Mesh */
        freq_engine_start_mesh();

        if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(40)) == pdTRUE) {
            s_st.ap_running = false;
            s_st.csi_active = csi_ok;
            xSemaphoreGive(s_mtx);
        }
        ESP_LOGI(TAG, "Mode -> FULL SENTINEL + BEAT-COMMANDER MESH (CSI=%d)", csi_ok);
    }
}

/* ---- Home Guard ---- */
static void home_publish_locked(void)
{
    snprintf(s_st.home_ssid, sizeof(s_st.home_ssid), "%s", s_home.name);
    s_st.home_radios = s_home.count;
}

static void home_save(void)
{
    nvs_handle_t h;
    if (nvs_open("anubis_sos", NVS_READWRITE, &h) != ESP_OK) return;
    if (s_home.name[0]) nvs_set_blob(h, "hguard", &s_home, sizeof(s_home));
    else nvs_erase_key(h, "hguard");
    nvs_commit(h);
    nvs_close(h);
}

static void home_load(void)
{
    nvs_handle_t h;
    if (nvs_open("anubis_sos", NVS_READONLY, &h) != ESP_OK) return;
    rd_home_t t;
    size_t len = sizeof(t);
    if (nvs_get_blob(h, "hguard", &t, &len) == ESP_OK && len == sizeof(t) && t.version == 1 &&
        t.count <= RD_HOME_RADIOS) {
        t.name[32] = '\0';
        s_home = t;
    }
    nvs_close(h);
}

static void hg_drop_locked(int i)
{
    memmove(&s_st.hg[i], &s_st.hg[i + 1], sizeof(rf_hg_warn_t) * (RF_MAX_HG_WARN - 1 - i));
    memset(&s_st.hg[RF_MAX_HG_WARN - 1], 0, sizeof(rf_hg_warn_t));
    s_st.hg_count--;
}

/* Compares one survey with home. A change has to show up in two surveys in a row. */
static void home_check_locked(const wifi_ap_record_t *recs, int n, uint64_t now)
{
    if (!s_home.name[0]) return;
    s_scan_no++;
    s_st.home_checks++;
    for (int i = 0; i < n; i++) {
        const wifi_ap_record_t *r = &recs[i];
        rd_sight_t sg = rd_home_judge(&s_home, (const char *)r->ssid, r->bssid, r->authmode, r->wps != 0);
        if (sg == RD_SIGHT_OTHER || sg == RD_SIGHT_FINE) continue;
        uint8_t kind = (sg == RD_SIGHT_STRANGER) ? HG_STRANGER : (sg == RD_SIGHT_WEAKER) ? HG_WEAKER : HG_WPS;
        int p = -1, free_p = -1;
        for (int k = 0; k < HG_PENDING; k++) {
            if (s_hg_pend[k].hits && !memcmp(s_hg_pend[k].mac, r->bssid, 6)) { p = k; break; }
            if (!s_hg_pend[k].hits || s_scan_no - s_hg_pend[k].scan > 2) free_p = (free_p < 0) ? k : free_p;
        }
        if (p < 0) {
            if (free_p < 0) continue;
            p = free_p;
            memcpy(s_hg_pend[p].mac, r->bssid, 6);
            s_hg_pend[p].hits = 0;
            s_hg_pend[p].kind = 0;
            s_hg_pend[p].scan = 0;
        }
        hg_pending_t *pd = &s_hg_pend[p];
        pd->hits = (pd->kind == kind && pd->scan + 1 == s_scan_no) ? (uint8_t)(pd->hits + 1) : 1;
        pd->kind = kind;
        pd->scan = s_scan_no;
        if (pd->hits < 2) continue;
        /* confirmed: add or refresh the warning */
        int w = -1;
        for (int k = 0; k < s_st.hg_count; k++) if (!memcmp(s_st.hg[k].bssid, r->bssid, 6)) { w = k; break; }
        if (w < 0) {
            if (s_st.hg_count == RF_MAX_HG_WARN) hg_drop_locked(RF_MAX_HG_WARN - 1);
            memmove(&s_st.hg[1], &s_st.hg[0], sizeof(rf_hg_warn_t) * (RF_MAX_HG_WARN - 1));
            w = 0;
            s_st.hg_count++;
        }
        rf_hg_warn_t *e = &s_st.hg[w];
        int t = rd_home_find(&s_home, r->bssid);
        e->kind = kind;
        memcpy(e->bssid, r->bssid, 6);
        e->channel = r->primary;
        e->rssi = r->rssi;
        e->auth = (uint8_t)r->authmode;
        e->was_auth = (t >= 0) ? s_home.radio[t].auth : 0;
        e->wps = r->wps != 0;
        e->ms = now;
    }
    /* a warning about a radio gone quiet for ten minutes is dropped */
    for (int k = s_st.hg_count - 1; k >= 0; k--) if (now - s_st.hg[k].ms > 600000ULL) hg_drop_locked(k);
}

static void run_scan_locked(uint64_t now)
{
    wifi_scan_config_t sc = {
        .channel = 0, .show_hidden = true,
        .scan_type = WIFI_SCAN_TYPE_PASSIVE, .scan_time.passive = 0,
    };
    if (esp_wifi_scan_start(&sc, true) == ESP_OK) {
        uint16_t n = 0;
        esp_wifi_scan_get_ap_num(&n);
        if (n > 28) n = 28;
        if (n > 0) {
            wifi_ap_record_t *recs = calloc(n, sizeof(wifi_ap_record_t));
            if (recs) {
                if (esp_wifi_scan_get_ap_records(&n, recs) == ESP_OK &&
                    xSemaphoreTake(s_mtx, pdMS_TO_TICKS(80)) == pdTRUE) {
                    for (uint16_t i = 0; i < n; i++) {
                        upsert_ap_locked(&recs[i], now);
                        if (i == n - 1) home_check_locked(recs, n, now);
                        int r = recs[i].rssi;
                        uint8_t lvl = (uint8_t)(r < -95 ? 12 : (r > -30 ? 100 : (r + 95) * 100 / 65));
                        if (recs[i].primary >= 1 && recs[i].primary <= RF_SPEC_2G_BINS) {
                            if (lvl > s_st.spec_2g[recs[i].primary - 1]) s_st.spec_2g[recs[i].primary - 1] = lvl;
                        } else if (recs[i].primary >= 36) {
                            int b = ch5g_bin(recs[i].primary);
                            if (lvl > s_st.spec_5g[b]) s_st.spec_5g[b] = lvl;
                        }
                    }
                    xSemaphoreGive(s_mtx);
                }
                free(recs);
            }
        }
    }
}

static void rf_task(void *arg)
{
    (void)arg;
    uint32_t tick = 0;
    for (int i = 0; i < RF_ED_CHANNELS; i++) {
        s_st.ed_dbm[i] = -94;
#if BOARD_HAS_802154 && CONFIG_IEEE802154_ENABLED
        s_ed_base[i] = -94.0f;
#endif
    }

    while (1) {
        tick++;
        uint64_t now = now_ms();

        /* 0. Pending Sentinel <-> Web Deck AP switch (requested from UI / web) */
        if (s_ap_req >= 0 && xSemaphoreTake(s_radio_mtx, pdMS_TO_TICKS(200)) == pdTRUE) {
            bool want = (s_ap_req == 1);
            s_ap_req = -1;
            apply_radio_locked(want);
            xSemaphoreGive(s_radio_mtx);
        }

        /* 1. Dual-band Wi-Fi scan in Sentinel Mode (or on-demand) */
        bool do_scan = false;
        if (s_scan_req) { s_scan_req = false; do_scan = true; }
        else if (!s_st.ap_running && (tick % 7) == 2 && !(s_st.focus_on && s_st.focus_is_ap)) { do_scan = true; }

        if (do_scan && xSemaphoreTake(s_radio_mtx, pdMS_TO_TICKS(80)) == pdTRUE) {
            if (s_st.ap_running) {
                apply_radio_locked(false);
                run_scan_locked(now);
                apply_radio_locked(true);
            } else {
                run_scan_locked(now);
            }
            xSemaphoreGive(s_radio_mtx);
        }

        /* 1b. Between scans: sit on the Signal Finder AP's channel, or rotate the 2.4 GHz
         *     listen channel so deauths, fake APs, cameras and Wi-Fi Remote ID are heard on
         *     every channel (not while the CSI tripwire is locked onto one AP). */
        if (!s_st.ap_running && xSemaphoreTake(s_radio_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
            static const uint8_t HOP[] = { 1, 6, 11, 2, 7, 12, 3, 8, 13, 4, 9, 5, 10 };
            if (s_st.focus_on && s_st.focus_is_ap && s_st.focus_channel)
                esp_wifi_set_channel(s_st.focus_channel, WIFI_SECOND_CHAN_NONE);
            else if (!s_st.csi_armed)
                esp_wifi_set_channel(HOP[s_hop++ % sizeof(HOP)], WIFI_SECOND_CHAN_NONE);
            xSemaphoreGive(s_radio_mtx);
        }

        /* 2. Authorized DUAT Beacon IDS Lab (only when armed + Sentinel Mode) */
        if (s_st.beacon_lab_active && g_cfg.lab_audit_armed && !s_st.ap_running) {
            for (int k = 0; k < 3; k++) send_lab_beacon(tick * 3 + k);
            if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
                s_st.beacon_lab_tx += 3;
                xSemaphoreGive(s_mtx);
            }
        }

        /* 3. IEEE 802.15.4 16-ch ED sweep (C5 boards only, Sentinel Mode) */
        uint8_t jam_cnt = 0;
#if BOARD_HAS_802154 && CONFIG_IEEE802154_ENABLED
        if (s_i154_ok && !s_st.ap_running && xSemaphoreTake(s_radio_mtx, pdMS_TO_TICKS(50)) == pdTRUE) {
            for (uint8_t ch = 11; ch <= 26; ch++) {
                esp_ieee802154_set_channel(ch);
                xSemaphoreTake(s_ed_sem, 0);
                int8_t v = s_st.ed_dbm[ch - 11];
                if (esp_ieee802154_energy_detect(120) == ESP_OK &&
                    xSemaphoreTake(s_ed_sem, pdMS_TO_TICKS(18)) == pdTRUE) {
                    v = s_last_ed;
                }
                if (s_st.sim_mode == SIM_24G_JAMMER) v = (int8_t)(-45 + ((tick + ch * 5) % 12));
                s_st.ed_dbm[ch - 11] = v;
                if (tick <= 4) s_ed_base[ch - 11] = (float)v;
                else {
                    float d = (float)v - s_ed_base[ch - 11];
                    if (d >= 14.0f) jam_cnt++;
                    if (d < 8.0f) s_ed_base[ch - 11] = s_ed_base[ch - 11] * 0.96f + (float)v * 0.04f;
                }
            }
            /* then listen on one channel for Zigbee / Thread frames: a full round is 16 s */
            s_i154_ch = (uint8_t)(11 + (tick % 16));
            esp_ieee802154_set_channel(s_i154_ch);
            esp_ieee802154_receive();
            vTaskDelay(pdMS_TO_TICKS(120));
            esp_ieee802154_sleep();
            xSemaphoreGive(s_radio_mtx);
            if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(40)) == pdTRUE) {
                mesh_drain_locked(s_i154_ch, now);
                s_st.mesh_listen_ch = s_i154_ch;
                xSemaphoreGive(s_mtx);
            }
        }
#endif

        /* 4. Spectrum decay, CSI roll & Scales fusion */
        if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(60)) == pdTRUE) {
            s_st.uptime_sec = (uint32_t)(now / 1000ULL);
            s_st.deauth_pps = (uint16_t)s_deauth_win;
            memmove(&s_st.deauth_hist[0], &s_st.deauth_hist[1], RF_DEAUTH_HIST - 1);
            s_st.deauth_hist[RF_DEAUTH_HIST - 1] = (uint8_t)(s_deauth_win > 255 ? 255 : s_deauth_win);
            s_deauth_win = 0;
            {
                uint32_t sum = 0;
                for (int i = RF_DEAUTH_HIST - 10; i < RF_DEAUTH_HIST; i++) sum += s_st.deauth_hist[i];
                s_st.deauth_10s = (uint16_t)(sum > 65535 ? 65535 : sum);
            }
            uint32_t act = s_wifi_win * 2; s_wifi_win = 0;
            if (act > 100) act = 100;
            s_st.rf_activity = (uint8_t)((s_st.rf_activity * 2 + act) / 3);
            s_st.jam_channels = jam_cnt;

            for (int i = 0; i < RF_SPEC_2G_BINS; i++) {
                int ed_lvl = (s_st.ed_dbm[(i * RF_ED_CHANNELS) / RF_SPEC_2G_BINS] + 98) * 100 / 60;
                if (ed_lvl < 5) ed_lvl = 5;
                if (ed_lvl > 100) ed_lvl = 100;
                uint8_t dec = (uint8_t)((s_st.spec_2g[i] * 78) / 100);
                s_st.spec_2g[i] = (dec > ed_lvl) ? dec : (uint8_t)ed_lvl;
            }
            for (int i = 0; i < RF_SPEC_5G_BINS; i++) {
                uint8_t dec = (uint8_t)((s_st.spec_5g[i] * 82) / 100);
                if (dec < 5) dec = 5;
                s_st.spec_5g[i] = dec;
            }

            if (s_csi_win == 0) s_csi_ema *= 0.80f;
            s_csi_win = 0;
            uint8_t mot = (uint8_t)fminf(100.0f, fmaxf(0.0f, s_csi_ema));
            if (s_st.sim_mode == SIM_CSI_BREACH) {
                mot = (uint8_t)(65 + 30 * (0.5f + 0.5f * sinf((float)tick * 1.3f)));
            }
            s_st.csi_motion = mot;
            s_st.csi_thresh = (uint8_t)(80 - g_cfg.csi_sensitivity * 5);
            memmove(&s_st.csi_wave[0], &s_st.csi_wave[1], RF_CSI_WAVE_LEN - 1);
            s_st.csi_wave[RF_CSI_WAVE_LEN - 1] = mot;

            if (s_st.csi_armed) {
                if (s_st.csi_arm_sec > 0) { s_st.csi_arm_sec--; s_st.csi_breach = false; }
                else if (mot >= s_st.csi_thresh) {
                    s_st.csi_breach = true;
                    if (now - s_last_breach_ms > 3000ULL) { s_st.csi_breaches++; s_last_breach_ms = now; }
                } else if (now - s_last_breach_ms > 4000ULL) { s_st.csi_breach = false; }
            } else { s_st.csi_breach = false; }

            evaluate_scales_locked(now);
            xSemaphoreGive(s_mtx);
        }
        /* 1 s tick, woken early by AP/scan requests */
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
    }
}

esp_err_t rf_scales_init(void)
{
    s_mtx = xSemaphoreCreateMutex();
    s_radio_mtx = xSemaphoreCreateMutex();
    memset(&s_st, 0, sizeof(s_st));
    s_st.csi_thresh   = (uint8_t)(80 - g_cfg.csi_sensitivity * 5);
    s_st.reset_reason = (uint8_t)esp_reset_reason();
    home_load();
    home_publish_locked();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t wc = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wc));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

#if BOARD_HAS_802154 && CONFIG_IEEE802154_ENABLED
    s_ed_sem = xSemaphoreCreateBinary();
    esp_ieee802154_event_cb_list_t cbs = { .rx_done_cb = i154_rx_cb, .ed_done_cb = i154_ed_cb };
    if (esp_ieee802154_event_callback_list_register(cbs) == ESP_OK &&
        esp_ieee802154_enable() == ESP_OK) {
        esp_ieee802154_set_rx_when_idle(false);
        esp_ieee802154_set_promiscuous(true);      /* hear every network's frames, never ack */
        esp_ieee802154_sleep();
        s_i154_ok = true;
        s_st.mesh_capable = true;
    }
#endif

    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(s_ap_pass, sizeof(s_ap_pass), "obsidia-%02x%02x", mac[4], mac[5]);

    apply_radio_locked(g_cfg.ap_enabled != 0);
    xTaskCreate(rf_task, "rf_scales", 8192, NULL, 5, &s_rf_task);
    return ESP_OK;
}

void rf_scales_get_state(rf_state_t *out)
{
    if (!out || !s_mtx) return;
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(30)) == pdTRUE) {
        memcpy(out, &s_st, sizeof(rf_state_t));
        xSemaphoreGive(s_mtx);
    }
}

bool rf_scales_radio_borrow(uint32_t timeout_ms)
{
    if (!s_radio_mtx) return false;
    esp_wifi_scan_stop();
    if (xSemaphoreTake(s_radio_mtx, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) return false;
#if CONFIG_ESP_WIFI_CSI_ENABLED
    esp_wifi_set_csi(false);
#endif
    esp_wifi_set_promiscuous(false);
#if BOARD_HAS_802154 && CONFIG_IEEE802154_ENABLED
    if (s_i154_ok) esp_ieee802154_sleep();
#endif
    esp_wifi_stop();
    vTaskDelay(pdMS_TO_TICKS(35));
    esp_wifi_set_mode(s_st.ap_running ? WIFI_MODE_APSTA : WIFI_MODE_STA);
#if BOARD_HAS_5GHZ && CONFIG_SOC_WIFI_SUPPORT_5G
    esp_wifi_set_band_mode(WIFI_BAND_MODE_AUTO);
#endif
    esp_wifi_start();
    esp_wifi_set_ps(WIFI_PS_NONE);
    return true;
}

void rf_scales_radio_return(void)
{
    if (!s_radio_mtx) return;
    apply_radio_locked(s_st.ap_running);
    xSemaphoreGive(s_radio_mtx);
}

void rf_scales_set_ap(bool enable)
{
    /* Never block the caller (UI loop / HTTP handler): abort any running scan and let
     * rf_task perform the radio reconfiguration on its next wake-up. */
    g_cfg.ap_enabled = enable ? 1 : 0;
    scales_cfg_save(&g_cfg);
    s_ap_req = enable ? 1 : 0;
    esp_wifi_scan_stop();
    if (s_rf_task) xTaskNotifyGive(s_rf_task);
}

bool rf_scales_ap_pending(void) { return s_ap_req >= 0; }
const char *rf_scales_ap_ssid(void) { return RF_AP_SSID; }
const char *rf_scales_ap_password(void) { return s_ap_pass; }

void rf_scales_csi_toggle(void)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(40)) != pdTRUE) return;
    s_st.csi_armed = !s_st.csi_armed;
    s_st.csi_arm_sec = s_st.csi_armed ? 5 : 0;
    if (!s_st.csi_armed) s_st.csi_breach = false;
    xSemaphoreGive(s_mtx);
}

void rf_scales_set_sim(rf_sim_t sim)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(40)) != pdTRUE) return;
    s_st.sim_mode = sim;
    s_sim_until_ms = now_ms() + 25000ULL;
    xSemaphoreGive(s_mtx);
    if (sim == SIM_AIRTAG_DRONE) {
        uint8_t m1[6] = {0xFA,0x12,0xAA,0x31,0x9B,0x01};
        uint8_t m2[6] = {0xD4,0xFF,0x34,0x11,0x22,0x88};
        for (int i = 0; i < 4; i++) rf_scales_ingest_ble(m1, 0xA17A6001, BLE_AIRTAG, -52, "AirTag", true, true);
        rf_scales_ingest_ble(m2, 0xD801E001, BLE_DRONE_RID, -62, "Drone RID", false, false);
        /* a decoded drone: Basic ID, airborne Location, Self ID */
        uint8_t msg[RD_RID_SIZE] = { 0x02, 0x12 };
        memcpy(msg + 2, "SIM-1581F5FHC", 13);
        rf_scales_ingest_drone(m2, -62, 0, msg);
        memset(msg, 0, sizeof(msg));
        msg[0] = 0x12; msg[1] = 0x20; msg[2] = 120; msg[3] = 36;
        const int32_t lat = 377749000, lon = -1224194000;
        for (int i = 0; i < 4; i++) { msg[5 + i] = (uint8_t)((uint32_t)lat >> (8 * i)); msg[9 + i] = (uint8_t)((uint32_t)lon >> (8 * i)); }
        msg[15] = 0x40; msg[16] = 0x09;  /* 2368 -> 184 m */
        msg[17] = 0xF0; msg[18] = 0x08;  /* 2288 -> 144 m */
        rf_scales_ingest_drone(m2, -62, 0, msg);
        memset(msg, 0, sizeof(msg));
        msg[0] = 0x32; memcpy(msg + 2, "SIM: roof survey", 16);
        rf_scales_ingest_drone(m2, -62, 0, msg);
    }
}

void rf_scales_cycle_sim(void)
{
    rf_scales_set_sim((rf_sim_t)((s_st.sim_mode + 1) % SIM_COUNT));
}

const char *rf_scales_sim_name(rf_sim_t sim)
{
    switch (sim) {
        case SIM_EVIL_TWIN:    return "SIM:TWIN";
        case SIM_DEAUTH_STORM: return "SIM:DEAUTH";
        case SIM_AIRTAG_DRONE: return "SIM:TAG/UAV";
        case SIM_CSI_BREACH:   return "SIM:BREACH";
        case SIM_24G_JAMMER:   return "SIM:JAMMER";
        default:               return "LIVE RF";
    }
}

void rf_scales_toggle_beacon_lab(void)
{
    if (!g_cfg.lab_audit_armed) {
        g_cfg.lab_audit_armed = 1;
        scales_cfg_save(&g_cfg);
    }
    if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(40)) == pdTRUE) {
        s_st.beacon_lab_active = !s_st.beacon_lab_active;
        xSemaphoreGive(s_mtx);
    }
}

void rf_scales_request_scan(void) { s_scan_req = true; if (s_rf_task) xTaskNotifyGive(s_rf_task); }

void rf_scales_set_sd_info(bool mounted, uint32_t records)
{
    if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(30)) == pdTRUE) {
        s_st.sd_mounted = mounted;
        s_st.sd_records = records;
        xSemaphoreGive(s_mtx);
    }
}

static void ingest_ble_locked(const uint8_t mac[6], uint32_t fp, ble_kind_t kind, int8_t rssi,
                              const char *label, bool rand_addr, bool away, uint8_t via)
{
    uint64_t now = now_ms();
    int slot = -1;
    for (int i = 0; i < RF_MAX_BLE; i++) {
        if (s_st.ble[i].last_ms == 0) continue;
        if ((fp && s_st.ble[i].fp == fp && s_st.ble[i].kind == kind) ||
            memcmp(s_st.ble[i].mac, mac, 6) == 0) { slot = i; break; }
    }
    if (slot < 0) {
        uint64_t oldest = UINT64_MAX; slot = 0;
        for (int i = 0; i < RF_MAX_BLE; i++) {
            if (s_st.ble[i].last_ms == 0) { slot = i; break; }
            uint64_t sc = s_st.ble[i].last_ms + (s_st.ble[i].kind != BLE_GENERIC ? 30000ULL : 0ULL);
            if (sc < oldest) { oldest = sc; slot = i; }
        }
        memset(&s_st.ble[slot], 0, sizeof(rf_ble_t));
        memcpy(s_st.ble[slot].mac, mac, 6);
        s_st.ble[slot].fp = fp;
        s_st.ble[slot].angle_deg = (uint16_t)(((mac[4] * 37U) + (mac[5] * 13U) + (fp & 0xFF)) % 360U);
    }
    rf_ble_t *t = &s_st.ble[slot];
    /* a rotating tracker keeps its slot via fp: follow its newest address */
    memcpy(t->mac, mac, 6);
    t->kind = kind;
    t->rssi = (t->seen == 0) ? rssi : (int8_t)((t->rssi * 3 + rssi) / 4);
    t->seen++;
    t->last_ms = now;
    t->rand_addr = rand_addr;
    t->away = away;
    t->via = via;
    if (label && label[0]) snprintf(t->label, sizeof(t->label), "%s", label);

    /* Signal Finder on a Bluetooth device (or a camera found over Wi-Fi) */
    if (s_st.focus_on && !s_st.focus_is_ap && memcmp(s_st.focus_mac, mac, 6) == 0) {
        s_st.focus_rssi = rssi;
        s_st.focus_hits++;
        s_st.focus_ms = now;
    }
}

void rf_scales_ingest_ble(const uint8_t mac[6], uint32_t fp, ble_kind_t kind,
                          int8_t rssi, const char *label, bool rand_addr, bool away)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) != pdTRUE) return;
    ingest_ble_locked(mac, fp, kind, rssi, label, rand_addr, away, 0);
    xSemaphoreGive(s_mtx);
}

static void ingest_drone_locked(const uint8_t mac[6], int8_t rssi, uint8_t via, const uint8_t *msg)
{
    int slot = -1, free_slot = -1, oldest = 0;
    for (int i = 0; i < RF_MAX_DRONES; i++) {
        rd_drone_t *d = &s_st.drones[i];
        if (d->last_ms && memcmp(d->mac, mac, 6) == 0) { slot = i; break; }
        if (!d->last_ms && free_slot < 0) free_slot = i;
        if (d->last_ms < s_st.drones[oldest].last_ms) oldest = i;
    }
    if (slot < 0) {
        slot = free_slot >= 0 ? free_slot : oldest;
        rd_drone_clear(&s_st.drones[slot]);
        memcpy(s_st.drones[slot].mac, mac, 6);
    }
    rd_drone_t *d = &s_st.drones[slot];
    rd_remote_id(d, msg);
    d->rssi = (d->last_ms == 0) ? rssi : (int8_t)((d->rssi * 3 + rssi) / 4);
    d->via = via;
    d->last_ms = now_ms();
}

void rf_scales_ingest_drone(const uint8_t mac[6], int8_t rssi, uint8_t via, const uint8_t *msg)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) != pdTRUE) return;
    ingest_drone_locked(mac, rssi, via, msg);
    xSemaphoreGive(s_mtx);
}

void rf_scales_set_focus(const uint8_t mac[6], bool is_ap, uint8_t channel)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(40)) != pdTRUE) return;
    memcpy(s_st.focus_mac, mac, 6);
    s_st.focus_is_ap = is_ap;
    s_st.focus_channel = channel;
    s_st.focus_rssi = -100;
    s_st.focus_hits = 0;
    s_st.focus_ms = 0;
    s_st.focus_on = true;
    xSemaphoreGive(s_mtx);
    if (s_rf_task) xTaskNotifyGive(s_rf_task);
}

void rf_scales_clear_focus(void)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(40)) != pdTRUE) return;
    s_st.focus_on = false;
    xSemaphoreGive(s_mtx);
}

/* ---- Home Guard controls (UI / web task) ---- */
bool rf_scales_home_set(const uint8_t bssid[6])
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(60)) != pdTRUE) return false;
    const rf_ap_t *pick = NULL;
    for (int i = 0; i < RF_MAX_APS; i++)
        if (s_st.aps[i].last_ms && !memcmp(s_st.aps[i].bssid, bssid, 6)) { pick = &s_st.aps[i]; break; }
    if (!pick || !pick->ssid[0]) { xSemaphoreGive(s_mtx); return false; }
    memset(&s_home, 0, sizeof(s_home));
    s_home.version = 1;
    snprintf(s_home.name, sizeof(s_home.name), "%s", pick->ssid);
    rd_home_trust(&s_home, pick->bssid, pick->auth_mode, pick->wps);
    /* mesh and dual-band routers: radios of the same name with the same kind of protection */
    char g = rd_grade(pick->auth_mode, false, NULL);
    for (int i = 0; i < RF_MAX_APS; i++) {
        const rf_ap_t *a = &s_st.aps[i];
        if (!a->last_ms || a == pick || strcmp(a->ssid, pick->ssid)) continue;
        if (rd_grade(a->auth_mode, false, NULL) == g) rd_home_trust(&s_home, a->bssid, a->auth_mode, a->wps);
    }
    memset(s_hg_pend, 0, sizeof(s_hg_pend));
    memset(s_st.hg, 0, sizeof(s_st.hg));
    s_st.hg_count = 0;
    s_st.home_checks = 0;
    home_publish_locked();
    xSemaphoreGive(s_mtx);
    home_save();
    return true;
}

void rf_scales_home_clear(void)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(60)) != pdTRUE) return;
    memset(&s_home, 0, sizeof(s_home));
    memset(s_hg_pend, 0, sizeof(s_hg_pend));
    memset(s_st.hg, 0, sizeof(s_st.hg));
    s_st.hg_count = 0;
    s_st.home_checks = 0;
    home_publish_locked();
    xSemaphoreGive(s_mtx);
    home_save();
}

void rf_scales_home_trust(const uint8_t bssid[6])
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(60)) != pdTRUE) return;
    for (int k = 0; k < s_st.hg_count; k++) {
        if (memcmp(s_st.hg[k].bssid, bssid, 6)) continue;
        rd_home_trust(&s_home, bssid, s_st.hg[k].auth, s_st.hg[k].wps);
        hg_drop_locked(k);
        break;
    }
    for (int k = 0; k < HG_PENDING; k++) if (!memcmp(s_hg_pend[k].mac, bssid, 6)) s_hg_pend[k].hits = 0;
    home_publish_locked();
    xSemaphoreGive(s_mtx);
    home_save();
}
