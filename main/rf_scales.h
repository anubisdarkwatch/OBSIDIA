#pragma once
/*
 * ANUBIS // SCALES OS — Unified MA'AT (Blue Team) & DUAT (Red Team Audit Lab) RF Engine
 */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "rf_decode.h"

#define RF_MAX_APS         40
#define RF_MAX_BLE         24
#define RF_MAX_PROBES      12
#define RF_SPEC_2G_BINS    13
#define RF_SPEC_5G_BINS    16
#define RF_ED_CHANNELS     16
#define RF_CSI_WAVE_LEN    64
#define RF_MAX_DRONES      6
#define RF_MAX_FAKES       4
#define RF_MAX_KICKS       4
#define RF_DEAUTH_HIST     30
#define RF_MAX_HG_WARN     4
#define RF_MAX_MESH        8
#define RF_AP_SSID         "OBSIDIA"

typedef enum {
    SIM_NONE = 0,
    SIM_EVIL_TWIN,
    SIM_DEAUTH_STORM,
    SIM_AIRTAG_DRONE,
    SIM_CSI_BREACH,
    SIM_24G_JAMMER,
    SIM_COUNT
} rf_sim_t;

typedef enum {
    BLE_GENERIC = 0,
    BLE_AIRTAG,
    BLE_SMARTTAG,
    BLE_TILE,
    BLE_FMDN,
    BLE_FLIPPER,
    BLE_DRONE_RID,
    BLE_FLOCK,
    BLE_AXON,
    BLE_META_GLASSES,
    BLE_TAG_OTHER,        /* Chipolo and other item trackers */
    BLE_CAM_MAYBE,        /* radio that fits a roadside camera, but also other devices */
} ble_kind_t;

typedef struct {
    char     ssid[33];
    uint8_t  bssid[6];
    uint8_t  channel;
    uint8_t  band;       /* 0=2.4G, 1=5G */
    int8_t   rssi;
    uint8_t  auth_lvl;   /* 0=OPEN, 1=WEP, 2=WPA2, 3=WPA3 */
    uint8_t  auth_mode;  /* ESP-IDF wifi_auth_mode_t, for the A..F grade */
    bool     wps;        /* WPS switched on */
    bool     is_wifi6;
    bool     flag_twin;
    bool     flag_cam;
    uint64_t last_ms;
} rf_ap_t;

typedef struct {
    uint8_t    mac[6];
    uint32_t   fp;
    ble_kind_t kind;
    int8_t     rssi;
    uint16_t   angle_deg;
    uint32_t   seen;
    uint64_t   last_ms;
    bool       is_shadow;
    bool       away;       /* tracker says it is apart from its owner */
    bool       rand_addr;  /* random (private) address: no maker */
    uint8_t    via;        /* 0 = Bluetooth, 1 = Wi-Fi (camera signs) */
    char       label[14];
} rf_ble_t;

/* A radio that answers to many network names: a fake ("Pineapple") AP */
typedef struct {
    uint8_t  mac[6];
    uint8_t  channel;
    int8_t   rssi;
    uint8_t  names;
    char     name[2][21];
    uint64_t last_ms;
} rf_fake_t;

/* One deauthentication / disassociation frame */
typedef struct {
    uint8_t  to[6], from[6], bssid[6];
    uint16_t reason;
    uint8_t  channel;
    int8_t   rssi;
    bool     disassoc;
    uint64_t ms;
} rf_kick_t;

/* Home Guard warning about the network saved as home */
typedef enum { HG_NONE = 0, HG_WPS, HG_WEAKER, HG_STRANGER } hg_kind_t;
typedef struct {
    uint8_t  kind;        /* hg_kind_t */
    uint8_t  bssid[6];
    uint8_t  channel;
    int8_t   rssi;
    uint8_t  auth;        /* what it uses now (wifi_auth_mode_t) */
    uint8_t  was_auth;    /* what was saved (weaker), else 0 */
    bool     wps;
    uint64_t ms;
} rf_hg_warn_t;

/* A Zigbee or Thread network heard on 802.15.4 (C5 boards) */
typedef struct {
    uint16_t pan;
    uint8_t  channel;
    int8_t   rssi;
    bool     thread;
    uint8_t  devices;     /* distinct short addresses heard */
    uint32_t frames;
    uint64_t last_ms;
} rf_mesh_t;

typedef struct {
    uint8_t  src_mac[6];
    char     ssid[33];
    int8_t   rssi;
    uint64_t last_ms;
} rf_probe_t;

typedef struct {
    /* MA'AT Blue Team Metrics */
    uint16_t ap_2g;
    uint16_t ap_5g;
    uint16_t ap_open;
    uint16_t twin_pairs;
    uint16_t twin_anom;
    uint16_t deauth_pps;
    uint32_t deauth_total;
    uint16_t deauth_10s;                       /* frames in the last ten seconds */
    uint8_t  deauth_hist[RF_DEAUTH_HIST];      /* per second, oldest first */
    rf_kick_t kicks[RF_MAX_KICKS];             /* newest first */
    uint16_t ble_total;
    uint16_t ble_trackers;
    uint16_t ble_drones;
    uint16_t cam_suspects;
    uint16_t fake_aps;
    uint8_t  jam_channels;
    uint8_t  threat_score;    /* 0..100 */
    int8_t   scales_tilt;     /* -100..+100 */
    uint8_t  rf_activity;     /* 0..100 */
    char     flagged_ssid[33];
    char     chyron[96];

    /* Dual-Band Spectrum & 802.15.4 ED */
    uint8_t  spec_2g[RF_SPEC_2G_BINS];
    uint8_t  spec_5g[RF_SPEC_5G_BINS];
    int8_t   ed_dbm[RF_ED_CHANNELS];

    /* CSI Tomb Guard */
    bool     csi_active;
    bool     csi_armed;
    uint8_t  csi_arm_sec;
    bool     csi_breach;
    uint16_t csi_breaches;
    uint8_t  csi_motion;
    uint8_t  csi_thresh;
    uint8_t  csi_wave[RF_CSI_WAVE_LEN];

    /* DUAT Red Team Lab Metrics */
    uint8_t  probe_count;
    rf_probe_t probes[RF_MAX_PROBES];
    bool     beacon_lab_active;
    uint32_t beacon_lab_tx;

    /* Live tables */
    rf_ap_t  aps[RF_MAX_APS];
    rf_ble_t ble[RF_MAX_BLE];
    rd_drone_t drones[RF_MAX_DRONES];   /* decoded Remote ID (Bluetooth + Wi-Fi) */
    rf_fake_t  fakes[RF_MAX_FAKES];

    /* Home Guard */
    char     home_ssid[33];
    uint8_t  home_radios;
    uint32_t home_checks;                      /* surveys compared with home */
    uint8_t  hg_count;
    rf_hg_warn_t hg[RF_MAX_HG_WARN];

    /* Zigbee / Thread (C5 boards) */
    bool     mesh_capable;
    uint8_t  mesh_count;
    uint8_t  mesh_listen_ch;
    uint32_t mesh_frames;
    rf_mesh_t meshes[RF_MAX_MESH];

    /* Signal Finder target */
    bool     focus_on;
    bool     focus_is_ap;
    uint8_t  focus_mac[6];
    uint8_t  focus_channel;
    int8_t   focus_rssi;     /* latest raw reading */
    uint32_t focus_hits;     /* readings so far: the UI samples on change */
    uint64_t focus_ms;

    /* System status */
    bool     ap_running;
    bool     sd_mounted;
    uint32_t sd_records;
    uint32_t uptime_sec;
    uint8_t  reset_reason;
    rf_sim_t sim_mode;
} rf_state_t;

esp_err_t rf_scales_init(void);
void rf_scales_get_state(rf_state_t *out);

/* Controls */
/* Over-the-air update: pause the sentinel and hand the radio over as a plain station
 * (AP kept up when the web deck is on). Every borrow that returns true needs a return. */
bool rf_scales_radio_borrow(uint32_t timeout_ms);
void rf_scales_radio_return(void);
void rf_scales_set_ap(bool enable);          /* non-blocking: applied by the RF task */
bool rf_scales_ap_pending(void);              /* true while an AP switch is queued */
const char *rf_scales_ap_ssid(void);
const char *rf_scales_ap_password(void);      /* per-device WPA2 passphrase */
void rf_scales_csi_toggle(void);
void rf_scales_cycle_sim(void);
void rf_scales_set_sim(rf_sim_t sim);
const char *rf_scales_sim_name(rf_sim_t sim);
void rf_scales_toggle_beacon_lab(void);
void rf_scales_request_scan(void);
void rf_scales_set_sd_info(bool mounted, uint32_t records);

/* Signal Finder: follow one AP (by BSSID, on its channel) or BLE device */
void rf_scales_set_focus(const uint8_t mac[6], bool is_ap, uint8_t channel);
void rf_scales_clear_focus(void);

/* Home Guard: save the network this AP belongs to as home (with its sibling radios
 * of the same protection), forget it, or accept a warning's radio as yours. */
bool rf_scales_home_set(const uint8_t bssid[6]);
void rf_scales_home_clear(void);
void rf_scales_home_trust(const uint8_t bssid[6]);

/* BLE ingestion. mac in display order (most significant byte first). */
void rf_scales_ingest_ble(const uint8_t mac[6], uint32_t fp, ble_kind_t kind,
                          int8_t rssi, const char *label, bool rand_addr, bool away);
/* One 25-byte Remote ID message heard from mac (via: 0 BLE, 1 Wi-Fi) */
void rf_scales_ingest_drone(const uint8_t mac[6], int8_t rssi, uint8_t via, const uint8_t *msg);
