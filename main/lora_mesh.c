#include "lora_mesh.h"
#include "boards/board_hal.h"
#include "gfx_engine.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "LORA_MESH";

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

/* Compact self-contained AES-128-CTR (zero mbedTLS v3/v4 API drift) */
static const uint8_t AES_SBOX[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};
static const uint8_t AES_RCON[10] = { 0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36 };
static inline uint8_t xtime(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }

static void aes128_encrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16])
{
    uint8_t rk[176];
    memcpy(rk, key, 16);
    for (int i = 16; i < 176; i += 4) {
        uint8_t t[4] = { rk[i-4], rk[i-3], rk[i-2], rk[i-1] };
        if (i % 16 == 0) {
            uint8_t k = t[0];
            t[0] = AES_SBOX[t[1]] ^ AES_RCON[i/16 - 1];
            t[1] = AES_SBOX[t[2]]; t[2] = AES_SBOX[t[3]]; t[3] = AES_SBOX[k];
        }
        for (int j = 0; j < 4; j++) rk[i+j] = rk[i-16+j] ^ t[j];
    }
    uint8_t s[16];
    for (int i = 0; i < 16; i++) s[i] = in[i] ^ rk[i];
    for (int r = 1; r <= 10; r++) {
        for (int i = 0; i < 16; i++) s[i] = AES_SBOX[s[i]];
        uint8_t t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
        t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
        t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
        if (r < 10) {
            for (int c = 0; c < 16; c += 4) {
                uint8_t a = s[c], b = s[c+1], cc = s[c+2], d = s[c+3], e = a ^ b ^ cc ^ d;
                s[c]   ^= e ^ xtime(a ^ b);  s[c+1] ^= e ^ xtime(b ^ cc);
                s[c+2] ^= e ^ xtime(cc ^ d); s[c+3] ^= e ^ xtime(d ^ a);
            }
        }
        for (int i = 0; i < 16; i++) s[i] ^= rk[r * 16 + i];
    }
    memcpy(out, s, 16);
}

static void aes128_ctr_xcrypt(const uint8_t key[16], const uint8_t iv[16],
                              const uint8_t *in, uint8_t *out, size_t len)
{
    uint8_t ctr[16], ks[16];
    memcpy(ctr, iv, 16);
    for (size_t i = 0; i < len; i++) {
        if ((i & 15) == 0) {
            aes128_encrypt_block(key, ctr, ks);
            for (int j = 15; j >= 0; j--) if (++ctr[j] != 0) break;
        }
        out[i] = in[i] ^ ks[i & 15];
    }
}

static spi_device_handle_t s_lora_spi = NULL;
static uint32_t s_my_node_id = 0x4F425331; /* "OBS1" */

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

static void sx_configure_net(lora_net_t net)
{
    uint8_t stby = 0x00; /* STDBY_RC */
    sx_cmd(0x80, &stby, 1);

    uint8_t pkt_type = 0x01; /* LoRa */
    sx_cmd(0x8A, &pkt_type, 1);

    if (net == LORA_NET_MESHTASTIC) {
        /* US 915 LongFast: 906.875 MHz, SF11, BW 250kHz (0x05), CR 4/5 (0x01), LDRO=1 */
        sx_set_freq(906875000UL);
        uint8_t mod[4] = { 11, 0x05, 0x01, 0x01 };
        sx_cmd(0x8B, mod, 4);
        uint8_t pkt[6] = { 0x00, 16, 0x00, 255, 0x01, 0x00 }; /* preamble=16, explicit, CRC=1 */
        sx_cmd(0x8C, pkt, 6);
        uint8_t sw[2] = { 0x24, 0xB4 }; /* Meshtastic sync word 0x2B */
        sx_write_reg(0x0740, sw, 2);
        s_st.freq_khz = 906875;
    } else {
        /* MeshCore US 915 Public: 910.525 MHz, SF7, BW 62.5kHz (0x03), CR 4/5 (0x01), LDRO=0 */
        sx_set_freq(910525000UL);
        uint8_t mod[4] = { 7, 0x03, 0x01, 0x00 };
        sx_cmd(0x8B, mod, 4);
        uint8_t pkt[6] = { 0x00, 16, 0x00, 255, 0x01, 0x00 };
        sx_cmd(0x8C, pkt, 6);
        uint8_t sw[2] = { 0x14, 0x24 }; /* MeshCore private sync word 0x12 */
        sx_write_reg(0x0740, sw, 2);
        s_st.freq_khz = 910525;
    }

    uint8_t buf_base[2] = { 0x00, 0x00 };
    sx_cmd(0x8F, buf_base, 2);

    /* Enable RxDone + TxDone + CrcErr + Timeout IRQs */
    uint8_t dio[8] = { 0x02, 0x63, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00 };
    sx_cmd(0x08, dio, 8);
    sx_clear_irq(0xFFFF);

    /* Enter Continuous RX (0xFFFFFF) */
    uint8_t rx_cont[3] = { 0xFF, 0xFF, 0xFF };
    sx_cmd(0x82, rx_cont, 3);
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

    /* Hardware reset pulse */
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

    /* Probe SX1262 sync word register (defaults to 0x14 0x24 after reset) */
    uint8_t sw[2] = {0};
    if (!sx_read_reg(0x0740, sw, 2) || (sw[0] == 0x00 && sw[1] == 0x00) || (sw[0] == 0xFF && sw[1] == 0xFF)) {
        ESP_LOGW(TAG, "SX1262 probe failed (reg 0x0740 = %02X %02X)", sw[0], sw[1]);
        return false;
    }

    uint8_t stby = 0x00;
    sx_cmd(0x80, &stby, 1);
    uint8_t reg_mode = 0x01; /* DC-DC */
    sx_cmd(0x96, &reg_mode, 1);
    uint8_t dio2 = 0x01; /* DIO2 as RF switch */
    sx_cmd(0x9D, &dio2, 1);
    uint8_t tcxo[4] = { 0x02, 0x00, 0x01, 0x40 }; /* 1.8V TCXO, 5ms */
    sx_cmd(0x97, tcxo, 4);
    uint8_t cal = 0x7F;
    sx_cmd(0x89, &cal, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
    uint8_t cal_img[2] = { 0xE1, 0xE9 }; /* 902-928 MHz US915 */
    sx_cmd(0x98, cal_img, 2);

    /* PA config for SX1262 (+17 dBm safe TX) */
    uint8_t pa[4] = { 0x04, 0x07, 0x00, 0x01 };
    sx_cmd(0x95, pa, 4);
    uint8_t txp[2] = { 17, 0x04 };
    sx_cmd(0x8E, txp, 2);

    ESP_LOGI(TAG, "SX1262 LoRa FOUND (sw=%02X%02X) — Meshtastic + MeshCore ready!", sw[0], sw[1]);
    return true;
}

static void push_msg(lora_net_t net, const char *sender, const char *text, int16_t rssi, int8_t snr)
{
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    if (s_st.msg_count >= LORA_MAX_MSGS) {
        memmove(&s_st.msgs[1], &s_st.msgs[0], sizeof(lora_msg_t) * (LORA_MAX_MSGS - 1));
    } else {
        if (s_st.msg_count > 0) {
            memmove(&s_st.msgs[1], &s_st.msgs[0], sizeof(lora_msg_t) * s_st.msg_count);
        }
        s_st.msg_count++;
    }
    lora_msg_t *m = &s_st.msgs[0];
    m->net = net;
    snprintf(m->sender, sizeof(m->sender), "%s", sender);
    snprintf(m->text, sizeof(m->text), "%s", text);
    m->rssi = rssi;
    m->snr = snr;
    m->age_sec = 0;
    xSemaphoreGive(s_mtx);
}

static void upsert_node(lora_net_t net, uint32_t id, const char *name, int16_t rssi, int8_t snr)
{
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000LL);
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    int idx = -1;
    for (int i = 0; i < s_st.node_count; i++) {
        if (s_st.nodes[i].net == net && s_st.nodes[i].node_id == id) { idx = i; break; }
    }
    if (idx < 0) {
        if (s_st.node_count < LORA_MAX_NODES) idx = s_st.node_count++;
        else idx = LORA_MAX_NODES - 1;
    }
    s_st.nodes[idx].net = net;
    s_st.nodes[idx].node_id = id;
    if (name && name[0]) snprintf(s_st.nodes[idx].name, sizeof(s_st.nodes[idx].name), "%s", name);
    else if (s_st.nodes[idx].name[0] == 0) snprintf(s_st.nodes[idx].name, sizeof(s_st.nodes[idx].name), "!%04X", (unsigned)(id & 0xFFFF));
    s_st.nodes[idx].rssi = rssi;
    s_st.nodes[idx].snr = snr;
    s_st.nodes[idx].last_ms = now;
    xSemaphoreGive(s_mtx);
}

static void parse_meshtastic(const uint8_t *buf, uint8_t len, int16_t rssi, int8_t snr)
{
    if (len < 16) return;
    uint32_t from_id = (uint32_t)buf[4] | ((uint32_t)buf[5] << 8) | ((uint32_t)buf[6] << 16) | ((uint32_t)buf[7] << 24);
    uint32_t pkt_id  = (uint32_t)buf[8] | ((uint32_t)buf[9] << 8) | ((uint32_t)buf[10] << 16) | ((uint32_t)buf[11] << 24);
    char sender[16];
    snprintf(sender, sizeof(sender), "!%04X", (unsigned)(from_id & 0xFFFF));
    upsert_node(LORA_NET_MESHTASTIC, from_id, NULL, rssi, snr);

    size_t pay_len = len - 16;
    if (pay_len > 128) pay_len = 128;
    uint8_t dec[128] = {0};
    uint8_t nonce[16] = {0};
    memcpy(&nonce[0], &pkt_id, 4);
    memcpy(&nonce[8], &from_id, 4);

    aes128_ctr_xcrypt(MT_DEFAULT_PSK, nonce, &buf[16], dec, pay_len);

    /* Quick protobuf scan for Data { portnum(1)=varint, payload(2)=bytes } */
    uint32_t portnum = 0;
    const uint8_t *payload = NULL;
    size_t plen = 0;
    size_t pos = 0;
    while (pos < pay_len) {
        uint8_t tag = dec[pos++];
        uint8_t field = tag >> 3;
        uint8_t wt = tag & 0x07;
        if (wt == 0) {
            uint32_t val = 0; int sh = 0;
            while (pos < pay_len) {
                uint8_t b = dec[pos++];
                val |= (uint32_t)(b & 0x7F) << sh;
                if (!(b & 0x80)) break;
                sh += 7;
            }
            if (field == 1) portnum = val;
        } else if (wt == 2) {
            uint32_t slen = 0; int sh = 0;
            while (pos < pay_len) {
                uint8_t b = dec[pos++];
                slen |= (uint32_t)(b & 0x7F) << sh;
                if (!(b & 0x80)) break;
                sh += 7;
            }
            if (pos + slen > pay_len) break;
            if (field == 2) { payload = &dec[pos]; plen = slen; }
            pos += slen;
        } else {
            break;
        }
    }

    if (portnum == 1 && payload && plen > 0 && plen < 63) {
        char txt[64];
        size_t n = (plen < 63) ? plen : 63;
        bool printable = true;
        for (size_t i = 0; i < n; i++) {
            if (payload[i] < 0x20 || payload[i] > 0x7E) { printable = false; break; }
            txt[i] = (char)payload[i];
        }
        txt[n] = '\0';
        if (printable) {
            push_msg(LORA_NET_MESHTASTIC, sender, txt, rssi, snr);
            return;
        }
    }
    char info[64];
    snprintf(info, sizeof(info), "LongFast pkt (%uB, port %u, SNR %+d)",
             (unsigned)len, (unsigned)portnum, (int)snr);
    push_msg(LORA_NET_MESHTASTIC, sender, info, rssi, snr);
}

static void parse_meshcore(const uint8_t *buf, uint8_t len, int16_t rssi, int8_t snr)
{
    if (len < 4) return;
    uint8_t hdr = buf[0];
    uint8_t ptype = (hdr >> 2) & 0x0F;
    uint8_t path_len = buf[1];
    uint8_t off = (uint8_t)(2 + path_len);
    if (off >= len) off = 2;

    uint32_t nid = ((uint32_t)buf[off] << 8) | buf[(off + 1 < len) ? (off + 1) : off];
    char sender[16];
    snprintf(sender, sizeof(sender), "MC-%04X", (unsigned)(nid & 0xFFFF));

    if (ptype == 4) {
        /* MeshCore Node Advert — try to extract printable node name near end */
        char nbuf[16] = {0};
        for (int i = len - 1; i >= off + 4 && i > len - 18; i--) {
            if (buf[i] >= 0x20 && buf[i] <= 0x7E) {
                int s = i;
                while (s > off + 4 && buf[s - 1] >= 0x20 && buf[s - 1] <= 0x7E) s--;
                int l = i - s + 1;
                if (l >= 3 && l < 15) {
                    memcpy(nbuf, &buf[s], l);
                    nbuf[l] = '\0';
                    break;
                }
            }
        }
        upsert_node(LORA_NET_MESHCORE, nid, nbuf[0] ? nbuf : NULL, rssi, snr);
        char info[64];
        snprintf(info, sizeof(info), "Node advert (%s) SNR %+d", nbuf[0] ? nbuf : sender, (int)snr);
        push_msg(LORA_NET_MESHCORE, nbuf[0] ? nbuf : sender, info, rssi, snr);
    } else {
        upsert_node(LORA_NET_MESHCORE, nid, NULL, rssi, snr);
        char info[64];
        snprintf(info, sizeof(info), "MeshCore frame type=%u (%uB, SNR %+d)",
                 (unsigned)ptype, (unsigned)len, (int)snr);
        push_msg(LORA_NET_MESHCORE, sender, info, rssi, snr);
    }
}

static void lora_task(void *arg)
{
    uint32_t last_switch = (uint32_t)(esp_timer_get_time() / 1000LL);
    uint32_t last_rssi   = 0;
    lora_net_t cur_net   = LORA_NET_MESHTASTIC;
    lora_mode_t prev_mode = s_st.mode;

    sx_configure_net(cur_net);
    s_st.active_rx_net = cur_net;

    while (1) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000LL);
        lora_mode_t mode = s_st.mode;

        if (mode == LORA_MODE_OFF) {
            vTaskDelay(pdMS_TO_TICKS(150));
            continue;
        }

        if (mode != prev_mode) {
            prev_mode = mode;
            cur_net = (mode == LORA_MODE_MESHCORE) ? LORA_NET_MESHCORE : LORA_NET_MESHTASTIC;
            sx_configure_net(cur_net);
            s_st.active_rx_net = cur_net;
            last_switch = now;
        } else if (mode == LORA_MODE_BOTH && (now - last_switch) >= 4500) {
            cur_net = (cur_net == LORA_NET_MESHTASTIC) ? LORA_NET_MESHCORE : LORA_NET_MESHTASTIC;
            sx_configure_net(cur_net);
            s_st.active_rx_net = cur_net;
            last_switch = now;
        }

        /* Poll IRQ status */
        uint16_t irq = sx_get_irq();
        if (irq & 0x0002) { /* RxDone */
            uint8_t bs_tx[4] = { 0x13, 0, 0, 0 };
            uint8_t bs_rx[4] = { 0 };
            sx_xfer(bs_tx, bs_rx, 4);
            uint8_t plen = bs_rx[2];
            uint8_t ptr  = bs_rx[3];

            uint8_t ps_tx[5] = { 0x14, 0, 0, 0, 0 };
            uint8_t ps_rx[5] = { 0 };
            sx_xfer(ps_tx, ps_rx, 5);
            int16_t rssi = -(int16_t)(ps_rx[2] / 2);
            int8_t  snr  = (int8_t)((int8_t)ps_rx[3] / 4);

            if (plen > 0 && plen < 220 && !(irq & 0x0040)) {
                uint8_t rtx[224] = {0};
                uint8_t rrx[224] = {0};
                rtx[0] = 0x1E; rtx[1] = ptr; rtx[2] = 0x00;
                if (sx_xfer(rtx, rrx, plen + 3)) {
                    if (cur_net == LORA_NET_MESHTASTIC) {
                        s_st.rx_mt_count++;
                        parse_meshtastic(&rrx[3], plen, rssi, snr);
                    } else {
                        s_st.rx_mc_count++;
                        parse_meshcore(&rrx[3], plen, rssi, snr);
                    }
                }
            }
            sx_clear_irq(0xFFFF);
        }

        if (now - last_rssi >= 800) {
            last_rssi = now;
            s_st.noise_dbm = sx_get_rssi_inst();
        }

        vTaskDelay(pdMS_TO_TICKS(60));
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

#if BOARD_HAS_LORA
    s_my_node_id = 0x4F420000UL | (esp_random() & 0xFFFFUL);
    if (sx_hw_init()) {
        s_st.hw_present = true;
        xTaskCreatePinnedToCore(lora_task, "lora_mesh", 4096, NULL, 3, NULL, 0);
    } else {
        s_st.hw_present = false;
    }
#endif
    return ESP_OK;
}

void lora_mesh_get_state(lora_state_t *out)
{
    if (!out) return;
    if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) == pdTRUE) {
        *out = s_st;
        xSemaphoreGive(s_mtx);
    }
}

void lora_mesh_set_mode(lora_mode_t mode)
{
    if (mode >= LORA_MODE_COUNT) return;
    s_st.mode = mode;
}

void lora_mesh_cycle_mode(void)
{
    s_st.mode = (lora_mode_t)((s_st.mode + 1) % LORA_MODE_COUNT);
}

esp_err_t lora_mesh_send_text(const char *text)
{
    if (!text || !text[0]) return ESP_ERR_INVALID_ARG;
#if BOARD_HAS_LORA
    if (!s_st.hw_present) return ESP_ERR_INVALID_STATE;
    size_t tlen = strlen(text);
    if (tlen > 58) tlen = 58;

    /* Build Meshtastic LongFast broadcast TEXT_MESSAGE_APP packet */
    uint8_t plain[64];
    size_t p = 0;
    plain[p++] = 0x08; plain[p++] = 0x01; /* portnum = TEXT_MESSAGE_APP (1) */
    plain[p++] = 0x12; plain[p++] = (uint8_t)tlen;
    memcpy(&plain[p], text, tlen);
    p += tlen;

    uint32_t pkt_id = esp_random();
    uint8_t frame[80];
    frame[0] = 0xFF; frame[1] = 0xFF; frame[2] = 0xFF; frame[3] = 0xFF; /* broadcast */
    memcpy(&frame[4], &s_my_node_id, 4);
    memcpy(&frame[8], &pkt_id, 4);
    frame[12] = 0x63; /* hop_limit=3, want_ack=0, hop_start=3 */
    frame[13] = 0x08; /* LongFast default channel hash */
    frame[14] = 0x00;
    frame[15] = 0x00;

    uint8_t nonce[16] = {0};
    memcpy(&nonce[0], &pkt_id, 4);
    memcpy(&nonce[8], &s_my_node_id, 4);
    aes128_ctr_xcrypt(MT_DEFAULT_PSK, nonce, plain, &frame[16], p);

    size_t total = 16 + p;
    sx_configure_net(LORA_NET_MESHTASTIC);
    uint8_t pkt[6] = { 0x00, 16, 0x00, (uint8_t)total, 0x01, 0x00 };
    sx_cmd(0x8C, pkt, 6);

    uint8_t wbuf[84];
    wbuf[0] = 0x0E; wbuf[1] = 0x00;
    memcpy(&wbuf[2], frame, total);
    sx_xfer(wbuf, NULL, total + 2);
    sx_clear_irq(0xFFFF);

    uint8_t tx_cmd[3] = { 0x00, 0x00, 0x00 };
    sx_cmd(0x83, tx_cmd, 3);
    vTaskDelay(pdMS_TO_TICKS(180));
    sx_configure_net(s_st.active_rx_net);

    s_st.tx_count++;
    push_msg(LORA_NET_MESHTASTIC, "You", text, 0, 0);
    return ESP_OK;
#else
    return ESP_ERR_NOT_SUPPORTED;
#endif
}
