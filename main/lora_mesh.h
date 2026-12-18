#pragma once
/*
 * OBSIDIA — SX1262 Dual-Mode LoRa Mesh Engine (Meshtastic + MeshCore)
 * Supports US 915 MHz Meshtastic LongFast (906.875 MHz SF11/BW250) and
 * MeshCore Public (910.525 MHz SF7/BW62.5) with time-sliced BOTH mode,
 * live RSSI/SNR, node discovery (NodeInfo / Advert names), duplicate
 * suppression, Meshtastic default-channel + MeshCore Public-channel
 * text decode, and T-Deck QWERTY chat TX on both networks.
 *
 * The radio is owned exclusively by the lora_mesh task: lora_mesh_send_text()
 * only queues the message, so the UI never blocks on time-on-air.
 */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define LORA_MAX_MSGS   12
#define LORA_MAX_NODES  24
#define LORA_MAX_TEXT   120

typedef enum {
    LORA_MODE_BOTH = 0,
    LORA_MODE_MESHTASTIC,
    LORA_MODE_MESHCORE,
    LORA_MODE_OFF,
    LORA_MODE_COUNT
} lora_mode_t;

typedef enum {
    LORA_NET_MESHTASTIC = 0,
    LORA_NET_MESHCORE   = 1,
} lora_net_t;

typedef struct {
    lora_net_t net;
    bool       outgoing;    /* true = sent by this device */
    char       sender[20];
    char       text[LORA_MAX_TEXT];
    int16_t    rssi;
    int8_t     snr;
    uint8_t    hops;
    uint32_t   rx_ms;       /* esp_timer ms when received */
    uint32_t   age_sec;     /* filled in by lora_mesh_get_state() */
} lora_msg_t;

typedef struct {
    lora_net_t net;
    uint32_t   node_id;
    char       name[20];
    int16_t    rssi;
    int8_t     snr;
    uint8_t    hops;
    uint8_t    role;        /* MeshCore advert type: 1=chat 2=repeater 3=room 4=sensor */
    uint32_t   pkts;
    uint32_t   last_ms;
    uint32_t   age_sec;     /* filled in by lora_mesh_get_state() */
} lora_node_t;

typedef struct {
    bool        hw_present;
    lora_mode_t mode;
    lora_net_t  active_rx_net;
    uint32_t    freq_khz;
    int16_t     noise_dbm;
    uint32_t    rx_mt_count;
    uint32_t    rx_mc_count;
    uint32_t    rx_dupes;
    uint32_t    rx_crc_err;
    uint32_t    tx_count;
    uint32_t    tx_fail;
    bool        tx_busy;
    uint32_t    my_node_id;
    char        last_info[48];  /* human-readable summary of the last non-chat packet */
    uint8_t     node_count;
    uint8_t     msg_count;      /* msgs[0] is the newest */
    lora_msg_t  msgs[LORA_MAX_MSGS];
    lora_node_t nodes[LORA_MAX_NODES];
} lora_state_t;

esp_err_t lora_mesh_init(void);
void lora_mesh_get_state(lora_state_t *out);
void lora_mesh_set_mode(lora_mode_t mode);
void lora_mesh_cycle_mode(void);
/* Queues a broadcast text: Meshtastic LongFast and/or MeshCore Public depending on mode. */
esp_err_t lora_mesh_send_text(const char *text);
const char *lora_mesh_mode_name(lora_mode_t mode);
