#include "lora_mesh.h"
#include "boards/board_hal.h"
#include "gfx_engine.h"
#include "obsidia_crypto.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "LORA_MESH";

static uint32_t ms_now(void) { return (uint32_t)(esp_timer_get_time() / 1000LL); }

static SemaphoreHandle_t s_mtx = NULL;
static lora_state_t s_st;

const char *lora_mesh_mode_name(lora_mode_t mode)
{
    switch (mode) {
    case LORA_MODE_BOTH:       return "Both";
    case LORA_MODE_MESHTASTIC: return "Meshtastic";
    case LORA_MODE_MESHCORE:   return "MeshCore";
    default:                   return "Off";
    }
}

#if BOARD_HAS_LORA
#include "driver/gpio.h"
#include "driver/spi_master.h"

static spi_device_handle_t s_lora_spi = NULL;
#endif

static uint32_t s_my_node_id = 0x4F425331; /* "OBS1", randomised at init */

/* Pending outgoing chat line (owned by s_mtx, consumed by lora_task) */
static char          s_tx_text[LORA_MAX_TEXT];
static volatile bool s_tx_pending = false;
static TaskHandle_t  s_task = NULL;

#if BOARD_HAS_LORA

/* Default Meshtastic LongFast PSK ("AQ==" -> 16-byte default key) */
static const uint8_t MT_DEFAULT_PSK[16] = {
    0xD4, 0xF1, 0xBB, 0x3A, 0x20, 0x29, 0x07, 0x59,
    0xF0, 0xBC, 0xFF, 0xAB, 0xCF, 0x4E, 0x69, 0x01
};

static bool sx_wait_busy(uint32_t timeout_ms)
{
    uint32_t start = (uint32_t)(esp_timer_get_time() / 1000LL);
    while (gpio_get_level(PIN_LORA_BUSY) != 0) {
        if (((uint32_t)(esp_timer_get_time() / 1000LL) - start) > timeout_ms) return false;
        vTaskDelay(1);
    }
    return true;
}

static bool sx_xfer(const uint8_t *tx, uint8_t *rx, size_t len)
{
    if (!s_lora_spi || len == 0) return false;
    if (!sx_wait_busy(50)) return false;
    SemaphoreHandle_t sm = gfx_spi_mutex();
    if (!sm || xSemaphoreTake(sm, pdMS_TO_TICKS(50)) != pdTRUE) return false;
    spi_transaction_t t = {
        .length = len * 8,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t err = spi_device_polling_transmit(s_lora_spi, &t);
    xSemaphoreGive(sm);
    return (err == ESP_OK);
}

static void sx_cmd(uint8_t op, const uint8_t *args, size_t n)
{
    uint8_t buf[24];
    if (n + 1 > sizeof(buf)) return;
    buf[0] = op;
    if (n > 0 && args) memcpy(&buf[1], args, n);
    sx_xfer(buf, NULL, n + 1);
}

static void sx_write_reg(uint16_t addr, const uint8_t *data, size_t n)
{
    uint8_t buf[20];
    if (n + 3 > sizeof(buf)) return;
    buf[0] = 0x0D;
    buf[1] = (uint8_t)(addr >> 8);
    buf[2] = (uint8_t)(addr & 0xFF);
    memcpy(&buf[3], data, n);
    sx_xfer(buf, NULL, n + 3);
}

static bool sx_read_reg(uint16_t addr, uint8_t *out, size_t n)
{
    uint8_t tx[24] = {0};
    uint8_t rx[24] = {0};
    if (n + 4 > sizeof(tx)) return false;
    tx[0] = 0x1D;
    tx[1] = (uint8_t)(addr >> 8);
    tx[2] = (uint8_t)(addr & 0xFF);
    tx[3] = 0x00;
    if (!sx_xfer(tx, rx, n + 4)) return false;
    memcpy(out, &rx[4], n);
    return true;
}

static uint16_t sx_get_irq(void)
{
    uint8_t tx[4] = { 0x12, 0, 0, 0 };
    uint8_t rx[4] = { 0 };
    if (!sx_xfer(tx, rx, 4)) return 0;
    return (uint16_t)((rx[2] << 8) | rx[3]);
}

static void sx_clear_irq(uint16_t mask)
{
    uint8_t a[2] = { (uint8_t)(mask >> 8), (uint8_t)(mask & 0xFF) };
    sx_cmd(0x02, a, 2);
}

static int16_t sx_get_rssi_inst(void)
{
    uint8_t tx[3] = { 0x15, 0, 0 };
    uint8_t rx[3] = { 0 };
    if (!sx_xfer(tx, rx, 3)) return -120;
    return -(int16_t)(rx[2] / 2);
}

static void sx_set_freq(uint32_t freq_hz)
{
    uint32_t frf = (uint32_t)(((uint64_t)freq_hz << 25) / 32000000ULL);
    uint8_t a[4] = {
        (uint8_t)(frf >> 24), (uint8_t)(frf >> 16),
        (uint8_t)(frf >> 8),  (uint8_t)(frf & 0xFF)
    };
    sx_cmd(0x86, a, 4);
}


/* MeshCore "Public" group channel secret (base64 izOH6cXN6mrJ5e26oRXNcg==), channel hash 0x11 */
static const uint8_t MC_PUBLIC_KEY[16] = {
    0x8B, 0x33, 0x87, 0xE9, 0xC5, 0xCD, 0xEA, 0x6A,
    0xC9, 0xE5, 0xED, 0xBA, 0xA1, 0x15, 0xCD, 0x72
};
#define MC_PUBLIC_HASH   0x11
#define MT_LONGFAST_HASH 0x08

/* SX126x opcodes / IRQ bits */
#define SX_IRQ_TX_DONE   0x0001
#define SX_IRQ_RX_DONE   0x0002
#define SX_IRQ_HDR_ERR   0x0020
#define SX_IRQ_CRC_ERR   0x0040
#define SX_IRQ_TIMEOUT   0x0200


static void sx_standby(void)
{
    uint8_t stby = 0x00; /* STDBY_RC */
    sx_cmd(0x80, &stby, 1);
}

static void sx_set_packet_params(uint8_t payload_len)
{
    /* preamble 16, explicit header, CRC on, standard IQ */
    uint8_t pkt[6] = { 0x00, 16, 0x00, payload_len, 0x01, 0x00 };
    sx_cmd(0x8C, pkt, 6);
}

/* Tune the modem for one network and leave it in STDBY (caller decides RX or TX). */
static void sx_setup_net(lora_net_t net)
{
    sx_standby();
    uint8_t pkt_type = 0x01; /* LoRa */
    sx_cmd(0x8A, &pkt_type, 1);

    if (net == LORA_NET_MESHTASTIC) {
        /* US LongFast: 906.875 MHz, SF11, BW250 (0x05), CR4/5 (0x01).
         * Symbol time 8.2 ms < 16 ms, so Low-Data-Rate-Optimise must be OFF
         * (Meshtastic/RadioLib auto rule) or no other node can decode us. */
        sx_set_freq(906875000UL);
        uint8_t mod[4] = { 11, 0x05, 0x01, 0x00 };
        sx_cmd(0x8B, mod, 4);
        uint8_t sw[2] = { 0x24, 0xB4 }; /* Meshtastic sync word 0x2B */
        sx_write_reg(0x0740, sw, 2);
    } else {
        /* MeshCore US/CA recommended: 910.525 MHz, SF7, BW62.5 (0x03), CR4/5, LDRO off */
        sx_set_freq(910525000UL);
        uint8_t mod[4] = { 7, 0x03, 0x01, 0x00 };
        sx_cmd(0x8B, mod, 4);
        uint8_t sw[2] = { 0x14, 0x24 }; /* private sync word 0x12 */
        sx_write_reg(0x0740, sw, 2);
    }
    sx_set_packet_params(255);

    uint8_t buf_base[2] = { 0x00, 0x00 };
    sx_cmd(0x8F, buf_base, 2);

    /* IRQ mask: TxDone | RxDone | HeaderErr | CrcErr | Timeout, all routed to DIO1 */
    uint16_t mask = SX_IRQ_TX_DONE | SX_IRQ_RX_DONE | SX_IRQ_HDR_ERR | SX_IRQ_CRC_ERR | SX_IRQ_TIMEOUT;
    uint8_t dio[8] = { (uint8_t)(mask >> 8), (uint8_t)mask, (uint8_t)(mask >> 8), (uint8_t)mask, 0, 0, 0, 0 };
    sx_cmd(0x08, dio, 8);
    sx_clear_irq(0xFFFF);
}

static void sx_start_rx(void)
{
    sx_set_packet_params(255);
    sx_clear_irq(0xFFFF);
    uint8_t rx_cont[3] = { 0xFF, 0xFF, 0xFF }; /* continuous RX */
    sx_cmd(0x82, rx_cont, 3);
}

static void sx_configure_net(lora_net_t net)
{
    sx_setup_net(net);
    sx_start_rx();
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_st.active_rx_net = net;
        s_st.freq_khz = (net == LORA_NET_MESHTASTIC) ? 906875 : 910525;
        xSemaphoreGive(s_mtx);
    }
}

/* Transmit one frame on `net` and block (in the LoRa task only) until TxDone. */
static bool sx_transmit(lora_net_t net, const uint8_t *frame, size_t len)
{
    if (len == 0 || len > 250) return false;
    sx_setup_net(net);
    sx_set_packet_params((uint8_t)len);

    uint8_t wbuf[256];
    wbuf[0] = 0x0E; wbuf[1] = 0x00; /* WriteBuffer @0 */
    memcpy(&wbuf[2], frame, len);
    if (!sx_xfer(wbuf, NULL, len + 2)) return false;
    sx_clear_irq(0xFFFF);

    /* SetTx with a 6 s safety timeout (units of 15.625 us) */
    uint32_t to = 6000U * 64U;
    uint8_t tx_cmd[3] = { (uint8_t)(to >> 16), (uint8_t)(to >> 8), (uint8_t)to };
    sx_cmd(0x83, tx_cmd, 3);

    /* SF11/BW250 with ~70 bytes is ~0.7 s on air: poll for TxDone instead of guessing */
    uint32_t t0 = ms_now();
    bool ok = false;
    while (ms_now() - t0 < 6500) {
        uint16_t irq = sx_get_irq();
        if (irq & SX_IRQ_TX_DONE) { ok = true; break; }
        if (irq & SX_IRQ_TIMEOUT) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    sx_clear_irq(0xFFFF);
    if (!ok) ESP_LOGW(TAG, "TX on %s timed out", net == LORA_NET_MESHTASTIC ? "Meshtastic" : "MeshCore");
    return ok;
}

static bool sx_hw_init(void)
{
    gpio_config_t out_io = {
        .pin_bit_mask = (1ULL << PIN_LORA_RST),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&out_io);
    gpio_config_t in_io = {
        .pin_bit_mask = (1ULL << PIN_LORA_BUSY) | (1ULL << PIN_LORA_DIO1),
        .mode = GPIO_MODE_INPUT,
    };
    gpio_config(&in_io);

    gpio_set_level(PIN_LORA_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_LORA_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(20));

    spi_device_interface_config_t dev = {
        .clock_speed_hz = 4 * 1000 * 1000,
        .mode = 0,
        .spics_io_num = PIN_LORA_CS,
        .queue_size = 1,
    };
    if (spi_bus_add_device(DISP_SPI_HOST, &dev, &s_lora_spi) != ESP_OK) return false;

    if (!sx_wait_busy(100)) {
        ESP_LOGW(TAG, "SX1262 BUSY stuck high");
        return false;
    }

    uint8_t sw[2] = {0};
    if (!sx_read_reg(0x0740, sw, 2) || (sw[0] == 0x00 && sw[1] == 0x00) || (sw[0] == 0xFF && sw[1] == 0xFF)) {
        ESP_LOGW(TAG, "SX1262 probe failed (reg 0x0740 = %02X %02X)", sw[0], sw[1]);
        return false;
    }

    sx_standby();
    uint8_t reg_mode = 0x01; /* DC-DC */
    sx_cmd(0x96, &reg_mode, 1);
    uint8_t dio2 = 0x01; /* DIO2 drives the RF switch */
    sx_cmd(0x9D, &dio2, 1);
    uint8_t tcxo[4] = { 0x02, 0x00, 0x01, 0x40 }; /* 1.8 V TCXO on DIO3, 5 ms */
    sx_cmd(0x97, tcxo, 4);
    uint8_t cal = 0x7F;
    sx_cmd(0x89, &cal, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
    sx_wait_busy(50);
    uint8_t cal_img[2] = { 0xE1, 0xE9 }; /* 902-928 MHz */
    sx_cmd(0x98, cal_img, 2);
    sx_wait_busy(50);

    /* PA config for SX1262, +17 dBm */
    uint8_t pa[4] = { 0x04, 0x07, 0x00, 0x01 };
    sx_cmd(0x95, pa, 4);
    uint8_t txp[2] = { 17, 0x04 };
    sx_cmd(0x8E, txp, 2);

    /* RX boosted gain (~+2 dB sensitivity, what Meshtastic enables by default) */
    uint8_t boost = 0x96;
    sx_write_reg(0x08AC, &boost, 1);

    ESP_LOGI(TAG, "SX1262 LoRa FOUND (sw=%02X%02X) — Meshtastic + MeshCore ready", sw[0], sw[1]);
    return true;
}

/* =========================================================================
 * State helpers (all under s_mtx)
 * ========================================================================= */
static void sanitize_text(char *dst, size_t dst_sz, const uint8_t *src, size_t n)
{
    size_t o = 0;
    bool last_q = false;
    for (size_t i = 0; i < n && o + 1 < dst_sz; i++) {
        uint8_t c = src[i];
        if (c == 0) break;
        if (c >= 0x20 && c <= 0x7E) { dst[o++] = (char)c; last_q = false; }
        else if (c >= 0x80) {
            /* UTF-8 multi-byte sequence (emoji, accents): collapse to one '?' */
            if ((c & 0xC0) != 0x80 && !last_q) { dst[o++] = '?'; last_q = true; }
        } else if (c == '\n' || c == '\t') { dst[o++] = ' '; last_q = false; }
    }
    dst[o] = '\0';
}

static void push_msg_locked(lora_net_t net, bool outgoing, const char *sender, const char *text,
                            int16_t rssi, int8_t snr, uint8_t hops)
{
    int keep = (s_st.msg_count < LORA_MAX_MSGS) ? s_st.msg_count : LORA_MAX_MSGS - 1;
    memmove(&s_st.msgs[1], &s_st.msgs[0], sizeof(lora_msg_t) * keep);
    if (s_st.msg_count < LORA_MAX_MSGS) s_st.msg_count++;
    lora_msg_t *m = &s_st.msgs[0];
    memset(m, 0, sizeof(*m));
    m->net = net;
    m->outgoing = outgoing;
    snprintf(m->sender, sizeof(m->sender), "%s", sender);
    snprintf(m->text, sizeof(m->text), "%s", text);
    m->rssi = rssi;
    m->snr = snr;
    m->hops = hops;
    m->rx_ms = ms_now();
}

static void push_msg(lora_net_t net, bool outgoing, const char *sender, const char *text,
                     int16_t rssi, int8_t snr, uint8_t hops)
{
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    push_msg_locked(net, outgoing, sender, text, rssi, snr, hops);
    xSemaphoreGive(s_mtx);
}

/* Insert/update a node; evicts the least-recently-heard entry when the table is full. */
static lora_node_t *upsert_node_locked(lora_net_t net, uint32_t id, int16_t rssi, int8_t snr, uint8_t hops)
{
    uint32_t now = ms_now();
    int idx = -1, oldest = 0;
    for (int i = 0; i < s_st.node_count; i++) {
        if (s_st.nodes[i].net == net && s_st.nodes[i].node_id == id) { idx = i; break; }
        if (s_st.nodes[i].last_ms < s_st.nodes[oldest].last_ms) oldest = i;
    }
    if (idx < 0) {
        idx = (s_st.node_count < LORA_MAX_NODES) ? s_st.node_count++ : oldest;
        memset(&s_st.nodes[idx], 0, sizeof(lora_node_t));
        s_st.nodes[idx].net = net;
        s_st.nodes[idx].node_id = id;
        if (net == LORA_NET_MESHTASTIC) snprintf(s_st.nodes[idx].name, sizeof(s_st.nodes[idx].name), "!%08lx", (unsigned long)id);
        else snprintf(s_st.nodes[idx].name, sizeof(s_st.nodes[idx].name), "MC-%08lX", (unsigned long)id);
    }
    lora_node_t *n = &s_st.nodes[idx];
    n->rssi = rssi;
    n->snr = snr;
    n->hops = hops;
    n->pkts++;
    n->last_ms = now;
    return n;
}

static const lora_node_t *find_node_locked(lora_net_t net, uint32_t id)
{
    for (int i = 0; i < s_st.node_count; i++) {
        if (s_st.nodes[i].net == net && s_st.nodes[i].node_id == id) return &s_st.nodes[i];
    }
    return NULL;
}

/* Duplicate suppression: meshes re-flood every packet, so the same frame arrives several times. */
#define DEDUP_SLOTS 48
static uint32_t s_dedup[DEDUP_SLOTS];
static uint8_t  s_dedup_pos = 0;

static bool seen_before(uint32_t key)
{
    if (key == 0) key = 1;
    for (int i = 0; i < DEDUP_SLOTS; i++) if (s_dedup[i] == key) return true;
    s_dedup[s_dedup_pos] = key;
    s_dedup_pos = (uint8_t)((s_dedup_pos + 1) % DEDUP_SLOTS);
    return false;
}

static uint32_t fnv1a(const uint8_t *d, size_t n, uint32_t h)
{
    for (size_t i = 0; i < n; i++) { h ^= d[i]; h *= 16777619U; }
    return h;
}

/* Minimal protobuf walker: returns false at end/garbage. */
typedef struct { uint32_t field; uint8_t wt; uint64_t varint; const uint8_t *ptr; size_t len; } pb_field_t;

static bool pb_read_varint(const uint8_t *b, size_t n, size_t *pos, uint64_t *out)
{
    uint64_t v = 0; int sh = 0;
    while (*pos < n && sh < 64) {
        uint8_t c = b[(*pos)++];
        v |= (uint64_t)(c & 0x7F) << sh;
        if (!(c & 0x80)) { *out = v; return true; }
        sh += 7;
    }
    return false;
}

static bool pb_next(const uint8_t *b, size_t n, size_t *pos, pb_field_t *f)
{
    if (*pos >= n) return false;
    uint64_t tag;
    if (!pb_read_varint(b, n, pos, &tag)) return false;
    f->field = (uint32_t)(tag >> 3);
    f->wt = (uint8_t)(tag & 7);
    f->ptr = NULL; f->len = 0; f->varint = 0;
    switch (f->wt) {
    case 0: return pb_read_varint(b, n, pos, &f->varint);
    case 1: if (*pos + 8 > n) return false; f->ptr = &b[*pos]; f->len = 8; *pos += 8; return true;
    case 5: if (*pos + 4 > n) return false; f->ptr = &b[*pos]; f->len = 4; *pos += 4; return true;
    case 2: {
        uint64_t l;
        if (!pb_read_varint(b, n, pos, &l) || *pos + l > n) return false;
        f->ptr = &b[*pos]; f->len = (size_t)l; *pos += (size_t)l; return true;
    }
    default: return false;
    }
}

static const char *mt_port_name(uint32_t port)
{
    switch (port) {
    case 1:  return "TEXT";
    case 3:  return "POSITION";
    case 4:  return "NODEINFO";
    case 5:  return "ROUTING";
    case 6:  return "ADMIN";
    case 8:  return "WAYPOINT";
    case 67: return "TELEMETRY";
    case 70: return "TRACEROUTE";
    case 71: return "NEIGHBORINFO";
    case 73: return "MAP_REPORT";
    default: return "DATA";
    }
}

/* =========================================================================
 * MESHTASTIC
 * Header (16 B): dest, from, id (LE u32), flags (hop_limit:3 want_ack:1 mqtt:1 hop_start:3),
 *                channel hash, next_hop, relay_node. Payload = AES-CTR(Data protobuf).
 * ========================================================================= */
static void parse_meshtastic(const uint8_t *buf, size_t len, int16_t rssi, int8_t snr)
{
    if (len < 16) return;
    uint32_t from_id = (uint32_t)buf[4] | ((uint32_t)buf[5] << 8) | ((uint32_t)buf[6] << 16) | ((uint32_t)buf[7] << 24);
    uint32_t pkt_id  = (uint32_t)buf[8] | ((uint32_t)buf[9] << 8) | ((uint32_t)buf[10] << 16) | ((uint32_t)buf[11] << 24);
    uint8_t flags = buf[12];
    uint8_t chan  = buf[13];
    uint8_t hop_limit = flags & 0x07, hop_start = (flags >> 5) & 0x07;
    uint8_t hops = (hop_start >= hop_limit) ? (uint8_t)(hop_start - hop_limit) : 0;

    if (from_id == s_my_node_id) return; /* our own packet re-flooded by a neighbour */
    if (seen_before(fnv1a((const uint8_t *)&pkt_id, 4, from_id * 2654435761U))) {
        if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) == pdTRUE) {
            s_st.rx_dupes++;
            /* Still refresh signal of the best path */
            xSemaphoreGive(s_mtx);
        }
        return;
    }

    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    upsert_node_locked(LORA_NET_MESHTASTIC, from_id, rssi, snr, hops);
    xSemaphoreGive(s_mtx);

    if (chan != MT_LONGFAST_HASH) {
        if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
            snprintf(s_st.last_info, sizeof(s_st.last_info), "MT !%08lx private ch 0x%02X",
                     (unsigned long)from_id, chan);
            xSemaphoreGive(s_mtx);
        }
        return;
    }

    size_t pay_len = len - 16;
    if (pay_len > 240) pay_len = 240;
    uint8_t dec[240];
    uint8_t nonce[16] = {0};
    memcpy(&nonce[0], &pkt_id, 4);  /* packet id as u64 LE (upper half zero) */
    memcpy(&nonce[8], &from_id, 4);
    obs_aes128_ctr(MT_DEFAULT_PSK, nonce, &buf[16], dec, pay_len);

    /* Data { portnum = 1 (varint); payload = 2 (bytes) } */
    uint32_t portnum = 0;
    const uint8_t *payload = NULL;
    size_t plen = 0, pos = 0;
    pb_field_t f;
    while (pb_next(dec, pay_len, &pos, &f)) {
        if (f.field == 1 && f.wt == 0) portnum = (uint32_t)f.varint;
        else if (f.field == 2 && f.wt == 2) { payload = f.ptr; plen = f.len; }
    }

    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    const lora_node_t *node = find_node_locked(LORA_NET_MESHTASTIC, from_id);
    char sender[20];
    snprintf(sender, sizeof(sender), "%s", node ? node->name : "?");

    if (portnum == 1 && payload && plen > 0) {
        char txt[LORA_MAX_TEXT];
        sanitize_text(txt, sizeof(txt), payload, plen);
        if (txt[0]) push_msg_locked(LORA_NET_MESHTASTIC, false, sender, txt, rssi, snr, hops);
    } else if (portnum == 4 && payload) {
        /* User { id=1, long_name=2, short_name=3 } */
        size_t up = 0;
        char long_name[20] = {0}, short_name[8] = {0};
        while (pb_next(payload, plen, &up, &f)) {
            if (f.wt != 2) continue;
            if (f.field == 2) sanitize_text(long_name, sizeof(long_name), f.ptr, f.len);
            else if (f.field == 3) sanitize_text(short_name, sizeof(short_name), f.ptr, f.len);
        }
        lora_node_t *n = (lora_node_t *)find_node_locked(LORA_NET_MESHTASTIC, from_id);
        if (n && (long_name[0] || short_name[0])) {
            snprintf(n->name, sizeof(n->name), "%s", long_name[0] ? long_name : short_name);
        }
        snprintf(s_st.last_info, sizeof(s_st.last_info), "MT NODEINFO %s", n ? n->name : sender);
    } else {
        snprintf(s_st.last_info, sizeof(s_st.last_info), "MT %s from %.16s (%u hop)",
                 mt_port_name(portnum), sender, (unsigned)hops);
    }
    xSemaphoreGive(s_mtx);
}

static size_t build_meshtastic_text(const char *text, uint8_t *frame, size_t cap)
{
    size_t tlen = strlen(text);
    if (tlen > 200) tlen = 200;
    if (cap < 16 + 4 + tlen) return 0;

    uint8_t plain[210];
    size_t p = 0;
    plain[p++] = 0x08; plain[p++] = 0x01;             /* portnum = TEXT_MESSAGE_APP */
    plain[p++] = 0x12;                                 /* payload (bytes) */
    if (tlen < 128) plain[p++] = (uint8_t)tlen;
    else { plain[p++] = (uint8_t)(tlen | 0x80); plain[p++] = (uint8_t)(tlen >> 7); }
    memcpy(&plain[p], text, tlen);
    p += tlen;

    uint32_t pkt_id = esp_random();
    memset(frame, 0xFF, 4);                            /* broadcast */
    memcpy(&frame[4], &s_my_node_id, 4);
    memcpy(&frame[8], &pkt_id, 4);
    frame[12] = 0x63;                                  /* hop_limit=3, hop_start=3 */
    frame[13] = MT_LONGFAST_HASH;
    frame[14] = 0x00;                                  /* next_hop: none */
    frame[15] = (uint8_t)(s_my_node_id & 0xFF);        /* relay_node */

    uint8_t nonce[16] = {0};
    memcpy(&nonce[0], &pkt_id, 4);
    memcpy(&nonce[8], &s_my_node_id, 4);
    obs_aes128_ctr(MT_DEFAULT_PSK, nonce, plain, &frame[16], p);
    seen_before(fnv1a((const uint8_t *)&pkt_id, 4, s_my_node_id * 2654435761U));
    return 16 + p;
}

/* =========================================================================
 * MESHCORE
 * Header byte: route(2) | payload_type(4) | version(2); transport codes (4 B) on
 * TRANSPORT_* routes; path_len (low 6 bits = hops, top 2 bits = hash size-1); path; payload.
 * ========================================================================= */
#define MC_ROUTE_TFLOOD  0
#define MC_ROUTE_FLOOD   1
#define MC_ROUTE_DIRECT  2
#define MC_ROUTE_TDIRECT 3
#define MC_PT_TXT_MSG    2
#define MC_PT_ACK        3
#define MC_PT_ADVERT     4
#define MC_PT_GRP_TXT    5

static const char *mc_type_name(uint8_t t)
{
    static const char *N[16] = { "REQ","RESP","TXT","ACK","ADVERT","GRP_TXT","GRP_DATA","ANON_REQ",
                                 "PATH","TRACE","MULTIPART","T11","T12","T13","T14","RAW" };
    return N[t & 15];
}

static void parse_meshcore(const uint8_t *buf, size_t len, int16_t rssi, int8_t snr)
{
    if (len < 2) return;
    uint8_t hdr = buf[0];
    uint8_t route = hdr & 0x03;
    uint8_t ptype = (hdr >> 2) & 0x0F;
    size_t pos = 1;
    if (route == MC_ROUTE_TFLOOD || route == MC_ROUTE_TDIRECT) pos += 4;
    if (pos >= len) return;
    uint8_t pl = buf[pos++];
    uint8_t hops = pl & 0x3F;
    size_t path_bytes = (size_t)hops * (size_t)((pl >> 6) + 1);
    if (pos + path_bytes > len) return;
    pos += path_bytes;
    const uint8_t *pay = &buf[pos];
    size_t plen = len - pos;

    /* MeshCore dedups on (type, payload) since the path grows as it floods */
    if (seen_before(fnv1a(pay, plen, 2166136261U ^ ptype))) {
        if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) == pdTRUE) { s_st.rx_dupes++; xSemaphoreGive(s_mtx); }
        return;
    }

    if (ptype == MC_PT_ADVERT && plen >= 32 + 4 + 64 + 1) {
        /* pub_key[32] timestamp[4] signature[64] flags[1] [lat lon 8] [f1 2] [f2 2] [name] */
        uint32_t nid = ((uint32_t)pay[0] << 24) | ((uint32_t)pay[1] << 16) | ((uint32_t)pay[2] << 8) | pay[3];
        uint8_t aflags = pay[100];
        size_t p = 101;
        if (aflags & 0x10) p += 8;
        if (aflags & 0x20) p += 2;
        if (aflags & 0x40) p += 2;
        char name[20] = {0};
        if ((aflags & 0x80) && p < plen) sanitize_text(name, sizeof(name), &pay[p], plen - p);
        static const char *ROLE[5] = { "?", "chat", "repeater", "room", "sensor" };
        uint8_t role = aflags & 0x0F;

        if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
            lora_node_t *n = upsert_node_locked(LORA_NET_MESHCORE, nid, rssi, snr, hops);
            n->role = role;
            if (name[0]) snprintf(n->name, sizeof(n->name), "%s", name);
            snprintf(s_st.last_info, sizeof(s_st.last_info), "MC ADVERT %.18s (%s)",
                     n->name, ROLE[role < 5 ? role : 0]);
            xSemaphoreGive(s_mtx);
        }
        return;
    }

    if (ptype == MC_PT_GRP_TXT && plen >= 1 + 2 + 16 && ((plen - 3) % 16) == 0 && pay[0] == MC_PUBLIC_HASH) {
        /* channel_hash[1] mac[2] AES-128-ECB(ts[4] flags[1] "name: text") */
        uint8_t secret[32] = {0};
        memcpy(secret, MC_PUBLIC_KEY, 16);
        uint8_t mac[32];
        obs_hmac_sha256(secret, 32, &pay[3], plen - 3, mac);
        if (mac[0] == pay[1] && mac[1] == pay[2]) {
            uint8_t plain[192];
            size_t clen = plen - 3;
            if (clen > sizeof(plain)) clen = sizeof(plain);
            for (size_t i = 0; i + 16 <= clen; i += 16) obs_aes128_decrypt_block(MC_PUBLIC_KEY, &pay[3 + i], &plain[i]);
            if (clen > 5) {
                char line[LORA_MAX_TEXT + 20];
                sanitize_text(line, sizeof(line), &plain[5], clen - 5);
                char sender[20] = "Public";
                const char *body = line;
                char *colon = strstr(line, ": ");
                if (colon && colon - line < (int)sizeof(sender)) {
                    size_t sl = (size_t)(colon - line);
                    memcpy(sender, line, sl);
                    sender[sl] = '\0';
                    body = colon + 2;
                }
                push_msg(LORA_NET_MESHCORE, false, sender, body, rssi, snr, hops);
                return;
            }
        }
    }

    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
        snprintf(s_st.last_info, sizeof(s_st.last_info), "MC %s %uB (%u hop)",
                 mc_type_name(ptype), (unsigned)len, (unsigned)hops);
        xSemaphoreGive(s_mtx);
    }
}

static size_t build_meshcore_text(const char *text, uint8_t *frame, size_t cap)
{
    /* plaintext: timestamp[4 LE] flags[1]=0 (plain text, attempt 0) "OBSIDIA-xxxx: text" */
    uint8_t plain[176] = {0};
    uint32_t ts = 1767225600U + (uint32_t)(esp_timer_get_time() / 1000000LL); /* no RTC: 2026-01-01 + uptime */
    memcpy(plain, &ts, 4);
    plain[4] = 0;
    int n = snprintf((char *)&plain[5], sizeof(plain) - 5, "OBSIDIA-%04X: %s",
                     (unsigned)(s_my_node_id & 0xFFFF), text);
    if (n < 0) return 0;
    size_t used = 5 + (size_t)n;
    if (used > sizeof(plain)) used = sizeof(plain);
    size_t clen = (used + 15) & ~(size_t)15;
    if (cap < 2 + 3 + clen) return 0;

    frame[0] = (uint8_t)(MC_ROUTE_FLOOD | (MC_PT_GRP_TXT << 2)); /* version 0 */
    frame[1] = 0;                                                /* path_len */
    uint8_t *pay = &frame[2];
    pay[0] = MC_PUBLIC_HASH;
    for (size_t i = 0; i < clen; i += 16) obs_aes128_encrypt_block(MC_PUBLIC_KEY, &plain[i], &pay[3 + i]);
    uint8_t secret[32] = {0};
    memcpy(secret, MC_PUBLIC_KEY, 16);
    uint8_t mac[32];
    obs_hmac_sha256(secret, 32, &pay[3], clen, mac);
    pay[1] = mac[0];
    pay[2] = mac[1];
    seen_before(fnv1a(pay, 3 + clen, 2166136261U ^ MC_PT_GRP_TXT));
    return 2 + 3 + clen;
}

static void do_pending_tx(void)
{
    char text[LORA_MAX_TEXT];
    lora_mode_t mode;
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    snprintf(text, sizeof(text), "%s", s_tx_text);
    s_tx_pending = false;
    s_st.tx_busy = true;
    mode = s_st.mode;
    xSemaphoreGive(s_mtx);

    uint8_t frame[250];
    bool any_ok = false, any_fail = false;
    if (mode == LORA_MODE_BOTH || mode == LORA_MODE_MESHTASTIC) {
        size_t n = build_meshtastic_text(text, frame, sizeof(frame));
        if (n && sx_transmit(LORA_NET_MESHTASTIC, frame, n)) any_ok = true; else any_fail = true;
    }
    if (mode == LORA_MODE_BOTH || mode == LORA_MODE_MESHCORE) {
        size_t n = build_meshcore_text(text, frame, sizeof(frame));
        if (n && sx_transmit(LORA_NET_MESHCORE, frame, n)) any_ok = true; else any_fail = true;
    }

    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_st.tx_busy = false;
        if (any_ok) s_st.tx_count++;
        if (any_fail) s_st.tx_fail++;
        lora_net_t shown = (mode == LORA_MODE_MESHCORE) ? LORA_NET_MESHCORE : LORA_NET_MESHTASTIC;
        push_msg_locked(shown, true, any_ok ? "You" : "You (TX FAIL)", text, 0, 0, 0);
        xSemaphoreGive(s_mtx);
    }
}

static void lora_task(void *arg)
{
    (void)arg;
    uint32_t last_switch = ms_now();
    uint32_t last_rssi   = 0;
    lora_net_t cur_net   = LORA_NET_MESHTASTIC;
    lora_mode_t prev_mode = s_st.mode;

    sx_configure_net(cur_net);

    while (1) {
        uint32_t now = ms_now();
        lora_mode_t mode = s_st.mode;

        if (mode == LORA_MODE_OFF) {
            if (prev_mode != LORA_MODE_OFF) { sx_standby(); prev_mode = mode; }
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(200));
            continue;
        }

        if (s_tx_pending) {
            do_pending_tx();
            sx_configure_net(cur_net);
            last_switch = ms_now();
        }

        if (mode != prev_mode) {
            prev_mode = mode;
            cur_net = (mode == LORA_MODE_MESHCORE) ? LORA_NET_MESHCORE : LORA_NET_MESHTASTIC;
            sx_configure_net(cur_net);
            last_switch = now;
        } else if (mode == LORA_MODE_BOTH && (now - last_switch) >= 4500 &&
                   gpio_get_level(PIN_LORA_DIO1) == 0) {
            /* Only hop networks when no packet is pending in the RX buffer */
            cur_net = (cur_net == LORA_NET_MESHTASTIC) ? LORA_NET_MESHCORE : LORA_NET_MESHTASTIC;
            sx_configure_net(cur_net);
            last_switch = now;
        }

        uint16_t irq = sx_get_irq();
        if (irq & (SX_IRQ_CRC_ERR | SX_IRQ_HDR_ERR)) {
            if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) == pdTRUE) { s_st.rx_crc_err++; xSemaphoreGive(s_mtx); }
        }
        if ((irq & SX_IRQ_RX_DONE) && !(irq & SX_IRQ_CRC_ERR)) {
            uint8_t bs_tx[4] = { 0x13, 0, 0, 0 }, bs_rx[4] = { 0 };
            sx_xfer(bs_tx, bs_rx, 4);
            uint8_t plen = bs_rx[2];
            uint8_t ptr  = bs_rx[3];

            uint8_t ps_tx[5] = { 0x14, 0, 0, 0, 0 }, ps_rx[5] = { 0 };
            sx_xfer(ps_tx, ps_rx, 5);
            int16_t rssi = -(int16_t)(ps_rx[2] / 2);
            int8_t  snr  = (int8_t)((int8_t)ps_rx[3] / 4);

            if (plen > 0) {
                static uint8_t rtx[259], rrx[259];
                memset(rtx, 0, sizeof(rtx));
                rtx[0] = 0x1E; rtx[1] = ptr; rtx[2] = 0x00;
                if (sx_xfer(rtx, rrx, (size_t)plen + 3)) {
                    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) == pdTRUE) {
                        if (cur_net == LORA_NET_MESHTASTIC) s_st.rx_mt_count++; else s_st.rx_mc_count++;
                        xSemaphoreGive(s_mtx);
                    }
                    if (cur_net == LORA_NET_MESHTASTIC) parse_meshtastic(&rrx[3], plen, rssi, snr);
                    else parse_meshcore(&rrx[3], plen, rssi, snr);
                }
            }
            /* Stay on this network a little longer: a burst of flood repeats usually follows */
            last_switch = now > 1500 ? now - 1500 : 0;
        }
        if (irq) sx_clear_irq(0xFFFF);

        if (now - last_rssi >= 800) {
            last_rssi = now;
            int16_t nf = sx_get_rssi_inst();
            if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) == pdTRUE) {
                s_st.noise_dbm = (int16_t)((s_st.noise_dbm * 3 + nf) / 4);
                xSemaphoreGive(s_mtx);
            }
        }

        /* Sleep until DIO1 activity or a queued TX; short timeout keeps polling robust */
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(40));
    }
}
#endif

esp_err_t lora_mesh_init(void)
{
    s_mtx = xSemaphoreCreateMutex();
    memset(&s_st, 0, sizeof(s_st));
    s_st.mode = LORA_MODE_BOTH;
    s_st.freq_khz = 906875;
    s_st.noise_dbm = -112;
    s_my_node_id = 0x4F420000UL | (esp_random() & 0xFFFFUL);
    s_st.my_node_id = s_my_node_id;
    snprintf(s_st.last_info, sizeof(s_st.last_info), "Listening...");

#if BOARD_HAS_LORA
    if (sx_hw_init()) {
        s_st.hw_present = true;
        xTaskCreatePinnedToCore(lora_task, "lora_mesh", 6144, NULL, 4, &s_task, 0);
    }
#endif
    return ESP_OK;
}

void lora_mesh_get_state(lora_state_t *out)
{
    if (!out || !s_mtx) return;
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) == pdTRUE) {
        *out = s_st;
        xSemaphoreGive(s_mtx);
        uint32_t now = ms_now();
        for (int i = 0; i < out->msg_count; i++) out->msgs[i].age_sec = (now - out->msgs[i].rx_ms) / 1000U;
        for (int i = 0; i < out->node_count; i++) out->nodes[i].age_sec = (now - out->nodes[i].last_ms) / 1000U;
    }
}

void lora_mesh_set_mode(lora_mode_t mode)
{
    if (mode >= LORA_MODE_COUNT || !s_mtx) return;
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_st.mode = mode;
        xSemaphoreGive(s_mtx);
    }
    if (s_task) xTaskNotifyGive(s_task);
}

void lora_mesh_cycle_mode(void)
{
    lora_mesh_set_mode((lora_mode_t)((s_st.mode + 1) % LORA_MODE_COUNT));
}

esp_err_t lora_mesh_send_text(const char *text)
{
    if (!text || !text[0]) return ESP_ERR_INVALID_ARG;
    if (!s_st.hw_present) return ESP_ERR_INVALID_STATE;
    if (s_st.mode == LORA_MODE_OFF) return ESP_ERR_INVALID_STATE;
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return ESP_ERR_TIMEOUT;
    if (s_tx_pending || s_st.tx_busy) { xSemaphoreGive(s_mtx); return ESP_ERR_INVALID_STATE; }
    snprintf(s_tx_text, sizeof(s_tx_text), "%s", text);
    s_tx_pending = true;
    xSemaphoreGive(s_mtx);
    if (s_task) xTaskNotifyGive(s_task);
    return ESP_OK;
}
