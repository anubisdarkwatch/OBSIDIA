#include "freq_engine.h"
#include "boards/board_hal.h"
#include "input_hal.h"
#include "scales_cfg.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#if BOARD_MIC_TYPE != MIC_NONE
#include "driver/i2s_std.h"
#include "driver/i2c_master.h"
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *TAG = "FREQ";

/* Camelot Wheel Mapping:
 * 0..11 = 1A..12A (Minor keys in Circle of Fifths)
 * 12..23 = 1B..12B (Relative Major keys) */
static const char *CAMELOT_CODE[24] = {
    "1A","2A","3A","4A","5A","6A","7A","8A","9A","10A","11A","12A",
    "1B","2B","3B","4B","5B","6B","7B","8B","9B","10B","11B","12B"
};
static const char *KEY_NAME[24] = {
    "G#m","D#m","A#m","Fm", "Cm", "Gm", "Dm", "Am", "Em", "Bm", "F#m","C#m",
    "B",  "F#", "Db", "Ab", "Eb", "Bb", "F",  "C",  "G",  "D",  "A",  "E"
};
/* Root pitch class (0=C, 1=C#, ..., 11=B) for each Camelot index */
static const uint8_t CAMELOT_ROOT[24] = {
    8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1,
    11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4
};

/* Krumhansl-Schmuckler Major & Minor pitch-class profiles */
static const float KS_MAJ[12] = { 6.35f,2.23f,3.48f,2.33f,4.38f,4.09f,2.52f,5.19f,2.39f,3.66f,2.29f,2.88f };
static const float KS_MIN[12] = { 6.33f,2.68f,3.52f,5.38f,2.60f,3.53f,2.54f,4.75f,3.98f,2.69f,3.34f,3.17f };

/* Standard 7-note scale bitmasks relative to root */
#define MASK_MAJOR_REL 0x0AB5U /* 0,2,4,5,7,9,11 */
#define MASK_MINOR_REL 0x05ADU /* 0,2,3,5,7,8,10 */

static SemaphoreHandle_t s_mtx = NULL;
static freq_state_t      s_st;
static bool              s_mesh_ready = false;
static uint64_t          s_last_mesh_rx_ms = 0;
static uint64_t          s_last_web_rx_ms = 0;
static uint64_t          s_last_tap_ms = 0;
static float             s_bpm_f = 128.0f;
static float             s_phase_f = 0.0f;
static uint64_t          s_drop_until_ms = 0;

static const uint8_t BROADCAST_MAC[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

static uint64_t now_ms(void) { return (uint64_t)(esp_timer_get_time() / 1000LL); }

const char *freq_camelot_code(uint8_t idx) { return CAMELOT_CODE[idx % 24]; }
const char *freq_key_name(uint8_t idx)     { return KEY_NAME[idx % 24]; }

uint16_t freq_scale_mask_for_key(uint8_t idx)
{
    idx %= 24;
    uint8_t root = CAMELOT_ROOT[idx];
    uint16_t rel = (idx < 12) ? MASK_MINOR_REL : MASK_MAJOR_REL;
    uint16_t out = 0;
    for (int i = 0; i < 12; i++) {
        if (rel & (1U << i)) out |= (uint16_t)(1U << ((i + root) % 12));
    }
    return out;
}

void freq_harmonic_neighbors(uint8_t idx, uint8_t *minus1, uint8_t *plus1, uint8_t *rel)
{
    idx %= 24;
    uint8_t ring = (idx >= 12) ? 12 : 0;
    uint8_t pos  = idx % 12;
    if (minus1) *minus1 = (uint8_t)(ring + ((pos + 11) % 12));
    if (plus1)  *plus1  = (uint8_t)(ring + ((pos + 1) % 12));
    if (rel)    *rel    = (uint8_t)((ring == 0 ? 12 : 0) + pos);
}

const char *freq_phrase_name(freq_phrase_t p)
{
    switch (p) {
        case PHRASE_INTRO:  return "INTRO";
        case PHRASE_GROOVE: return "GROOVE";
        case PHRASE_BUILD:  return "BUILD";
        case PHRASE_DROP:   return "DROP!";
        case PHRASE_BREAK:  return "BREAK";
        default:            return "READY";
    }
}

const char *freq_source_name(freq_source_t s)
{
    switch (s) {
        case FREQ_SRC_MIC:     return "MIC DSP";
        case FREQ_SRC_MESH:    return "MESH RX";
        case FREQ_SRC_WEB_MIC: return "WEB MIC";
        default:               return "TAP/REF";
    }
}

/* =========================================================================
 * ESP-NOW Beat-Commander Wireless Sync Callbacks
 * ========================================================================= */
static void espnow_rx_cb(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    (void)info;
    if (!data || len < (int)sizeof(scales_beat_pkt_t)) return;
    const scales_beat_pkt_t *p = (const scales_beat_pkt_t *)data;
    if (p->magic != 0xA5B3) return;
    if (g_cfg.beat_role == 1) return; /* Forced Conductor ignores follower packets */

    if (s_mtx && xSemaphoreTake(s_mtx, 0) == pdTRUE) {
        s_last_mesh_rx_ms = now_ms();
        s_st.source         = FREQ_SRC_MESH;
        s_st.mesh_rx_locked = true;
        s_st.mesh_rx_pkts++;
        s_st.bpm_x10        = p->bpm_x10;
        s_bpm_f             = (float)p->bpm_x10 * 0.1f;
        s_st.beat_phase     = p->beat_phase;
        s_phase_f           = (float)p->beat_phase / 256.0f;
        s_st.beat_hit       = (p->flags & 0x01) != 0;
        s_st.drop_now       = (p->flags & 0x02) != 0;
        s_st.camelot_idx    = p->camelot_idx % 24;
        s_st.key_conf       = p->key_conf;
        s_st.energy         = p->energy;
        s_st.spl            = p->spl;
        s_st.phrase         = (freq_phrase_t)p->phrase;
        s_st.scale_mask     = p->scale_mask;
        memcpy(s_st.eq, p->eq, FREQ_EQ_BINS);
        xSemaphoreGive(s_mtx);
    }
}

void freq_engine_start_mesh(void)
{
    if (s_mesh_ready) return;
    if (esp_now_init() == ESP_OK) {
        esp_now_register_recv_cb(espnow_rx_cb);
        esp_now_peer_info_t peer = {0};
        memcpy(peer.peer_addr, BROADCAST_MAC, 6);
        peer.channel = 0;
        peer.encrypt = false;
        esp_now_add_peer(&peer);
        s_mesh_ready = true;
        ESP_LOGI(TAG, "Beat-Commander ESP-NOW mesh ready");
    }
}

static void broadcast_mesh_packet(void)
{
    if (!s_mesh_ready) return;
    if (g_cfg.beat_role == 2) return; /* Forced Follower */
    scales_beat_pkt_t pkt;
    if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(10)) == pdTRUE) {
        pkt.magic       = 0xA5B3;
        pkt.ver         = 1;
        pkt.flags       = (s_st.beat_hit ? 1 : 0) | (s_st.drop_now ? 2 : 0);
        pkt.bpm_x10     = s_st.bpm_x10;
        pkt.beat_phase  = s_st.beat_phase;
        pkt.camelot_idx = s_st.camelot_idx;
        pkt.key_conf    = s_st.key_conf;
        pkt.energy      = s_st.energy;
        pkt.spl         = s_st.spl;
        pkt.phrase      = (uint8_t)s_st.phrase;
        pkt.scale_mask  = s_st.scale_mask;
        memcpy(pkt.eq, s_st.eq, FREQ_EQ_BINS);
        s_st.mesh_tx_active = true;
        xSemaphoreGive(s_mtx);
        esp_now_send(BROADCAST_MAC, (const uint8_t *)&pkt, sizeof(pkt));
    }
}

/* =========================================================================
 * ON-CHIP I2S MICROPHONE + GOERTZEL 12-SEMITONE CHROMAGRAM & BPM/DROP DSP
 * ========================================================================= */
#if BOARD_MIC_TYPE != MIC_NONE
static i2s_chan_handle_t s_i2s_rx = NULL;

static void init_mic_codec(void)
{
    /* Reuse shared I2C0 bus from input_hal (prevents pin clash on T-Deck GPIO 18/8) */
    i2c_master_bus_handle_t bus = (i2c_master_bus_handle_t)input_hal_get_i2c_bus();
    if (!bus) {
        i2c_master_bus_config_t bc = {
            .i2c_port = I2C_NUM_0,
            .sda_io_num = PIN_I2C_SDA,
            .scl_io_num = PIN_I2C_SCL,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };
        i2c_new_master_bus(&bc, &bus);
    }
    if (bus) {
#if BOARD_MIC_TYPE == MIC_ES8311
        i2c_device_config_t dc = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = ES8311_I2C_ADDR,
            .scl_speed_hz = 100000,
        };
        i2c_master_dev_handle_t dev = NULL;
        if (i2c_master_bus_add_device(bus, &dc, &dev) == ESP_OK) {
            /* ES8311 minimal wake + ADC PGA enable */
            const uint8_t seq[][2] = {
                {0x00, 0x80}, {0x01, 0x3F}, {0x02, 0x00}, {0x0D, 0x01},
                {0x0E, 0x02}, {0x14, 0x1A}, {0x17, 0xBF}, {0x1C, 0x6A},
            };
            for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
                i2c_master_transmit(dev, seq[i], 2, 20);
            }
            ESP_LOGI(TAG, "ES8311 MEMS Mic codec configured");
        }
#elif BOARD_MIC_TYPE == MIC_ES7210
        i2c_device_config_t dc = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = ES7210_I2C_ADDR,
            .scl_speed_hz = 100000,
        };
        i2c_master_dev_handle_t dev = NULL;
        if (i2c_master_bus_add_device(bus, &dc, &dev) == ESP_OK) {
            const uint8_t seq[][2] = {
                {0x00, 0xFF}, {0x00, 0x41}, {0x01, 0x3F}, {0x06, 0x00},
                {0x08, 0x14}, {0x43, 0x1B}, {0x44, 0x1B}, {0x4B, 0x00},
            };
            for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
                i2c_master_transmit(dev, seq[i], 2, 20);
            }
            ESP_LOGI(TAG, "ES7210 Mic ADC configured");
        }
#endif
    }

    i2s_chan_config_t ch_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    if (i2s_new_channel(&ch_cfg, NULL, &s_i2s_rx) == ESP_OK) {
        i2s_std_config_t std_cfg = {
            .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(16000),
            .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
            .gpio_cfg = {
                .mclk = PIN_I2S_MCLK,
                .bclk = PIN_I2S_BCLK,
                .ws   = PIN_I2S_WS,
                .dout = I2S_GPIO_UNUSED,
                .din  = PIN_I2S_DIN,
            },
        };
        if (i2s_channel_init_std_mode(s_i2s_rx, &std_cfg) == ESP_OK &&
            i2s_channel_enable(s_i2s_rx) == ESP_OK) {
            s_st.mic_active = true;
            s_st.source = FREQ_SRC_MIC;
            ESP_LOGI(TAG, "Live 16kHz I2S Microphone DSP active");
        }
    }
}

/* Goertzel single-frequency power detector */
static float goertzel_mag(const float *x, int N, float freq_hz)
{
    float w = 2.0f * (float)M_PI * freq_hz / 16000.0f;
    float coeff = 2.0f * cosf(w);
    float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f;
    for (int i = 0; i < N; i++) {
        s0 = x[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    float p = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    return (p > 0.0f) ? sqrtf(p) / (float)N : 0.0f;
}
#endif

static void classify_camelot_from_chroma(const float chroma[12], uint8_t *out_idx, uint8_t *out_conf)
{
    float best = -1e9f, second = -1e9f;
    uint8_t best_idx = 7; /* 8A / Am default */
    for (int k = 0; k < 24; k++) {
        uint8_t root = CAMELOT_ROOT[k];
        const float *tmpl = (k < 12) ? KS_MIN : KS_MAJ;
        float dot = 0.0f;
        for (int p = 0; p < 12; p++) {
            dot += chroma[(p + root) % 12] * tmpl[p];
        }
        if (dot > best) { second = best; best = dot; best_idx = (uint8_t)k; }
        else if (dot > second) { second = dot; }
    }
    *out_idx = best_idx;
    float margin = (best > 1e-4f) ? ((best - second) / best) * 420.0f : 0.0f;
    if (margin > 99.0f) margin = 99.0f;
    if (margin < 15.0f) margin = 15.0f;
    *out_conf = (uint8_t)margin;
}

static void freq_dsp_task(void *arg)
{
    (void)arg;
    static float s_chroma_ema[12] = {0};
    float bass_ema = 10.0f;
    float energy_slow = 20.0f;
    uint64_t last_onset_ms = 0;
    uint64_t last_tick_ms = now_ms();
    uint32_t loop = 0;

#if BOARD_MIC_TYPE != MIC_NONE
    init_mic_codec();
    static int16_t pcm[256];
    static float   xf[256];
    /* Chroma analysis runs on a 2048-sample (128 ms) Hann-windowed history: 7.8 Hz bin
     * width, enough to separate semitones from C4 upward (a 256-sample frame cannot:
     * 62.5 Hz resolution smeared every note of the C3 octave into its neighbours). */
#define CHROMA_N 2048
    static int16_t ring[CHROMA_N];
    static float   hann[CHROMA_N];
    static float   wbuf[CHROMA_N];
    static int     ring_pos = 0;
    static bool    ring_full = false;
    for (int i = 0; i < CHROMA_N; i++) hann[i] = 0.5f - 0.5f * cosf(2.0f * (float)M_PI * (float)i / (float)(CHROMA_N - 1));
    /* Reference octave C3..B3; analysed at x2 (C4) and x4 (C5) */
    static const float NOTE_HZ[12] = {
        130.81f,138.59f,146.83f,155.56f,164.81f,174.61f,
        185.00f,196.00f,207.65f,220.00f,233.08f,246.94f
    };
    static const float EQ_HZ[FREQ_EQ_BINS] = {
        65.0f, 110.0f, 175.0f, 260.0f, 400.0f, 620.0f,
        950.0f, 1450.0f, 2200.0f, 3300.0f, 4800.0f, 6800.0f
    };
#endif

    while (1) {
        loop++;
        uint64_t now = now_ms();
        float dt = (float)(now - last_tick_ms) * 0.001f;
        if (dt <= 0.001f || dt > 0.25f) dt = 0.033f;
        last_tick_ms = now;

#if BOARD_MIC_TYPE != MIC_NONE
        if (s_st.mic_active && s_i2s_rx && (now - s_last_mesh_rx_ms > 2000ULL)) {
            size_t br = 0;
            if (i2s_channel_read(s_i2s_rx, pcm, sizeof(pcm), &br, pdMS_TO_TICKS(40)) == ESP_OK && br >= 256) {
                float rms_acc = 0.0f;
                for (int i = 0; i < 256; i++) {
                    float v = (float)pcm[i] / 32768.0f;
                    xf[i] = v;
                    rms_acc += v * v;
                    ring[ring_pos] = pcm[i];
                    ring_pos = (ring_pos + 1) % CHROMA_N;
                }
                if (ring_pos < 256) ring_full = true;
                float rms = sqrtf(rms_acc / 256.0f);
                float spl_val = fminf(100.0f, rms * 420.0f);

                /* 12-band equalizer + bass onset */
                uint8_t eq_loc[FREQ_EQ_BINS];
                float bass_e = 0.0f;
                for (int b = 0; b < FREQ_EQ_BINS; b++) {
                    float m = goertzel_mag(xf, 256, EQ_HZ[b]) * 650.0f;
                    if (b < 2) bass_e += m;
                    if (m > 100.0f) m = 100.0f;
                    eq_loc[b] = (uint8_t)m;
                }

                /* Sub-bass onset BPM estimator & Drop detector */
                bool onset = (bass_e > bass_ema * 1.55f && bass_e > 16.0f && (now - last_onset_ms) > 310ULL);
                bass_ema = bass_ema * 0.90f + bass_e * 0.10f;
                if (onset) {
                    uint64_t ibi = now - last_onset_ms;
                    last_onset_ms = now;
                    if (ibi >= 330ULL && ibi <= 850ULL) {
                        float inst_bpm = 60000.0f / (float)ibi;
                        while (inst_bpm < 80.0f) inst_bpm *= 2.0f;
                        while (inst_bpm > 170.0f) inst_bpm *= 0.5f;
                        s_bpm_f = s_bpm_f * 0.84f + inst_bpm * 0.16f;
                        s_phase_f = 0.0f;
                    }
                    if (spl_val > energy_slow * 1.45f && spl_val > 58.0f) {
                        s_drop_until_ms = now + 2200ULL;
                    }
                }
                energy_slow = energy_slow * 0.97f + spl_val * 0.03f;

                /* Advance the beat clock between onsets (it previously stayed at 0,
                 * which pinned beat_hit permanently on in mic mode). */
                s_phase_f += (s_bpm_f / 60.0f) * dt;
                while (s_phase_f >= 1.0f) s_phase_f -= 1.0f;

                /* Chromagram (every 4th frame ~ 15 Hz, on the long windowed history) */
                if (ring_full && (loop % 4) == 0 && spl_val > 6.0f) {
                    float mean = 0.0f;
                    for (int i = 0; i < CHROMA_N; i++) mean += (float)ring[(ring_pos + i) % CHROMA_N];
                    mean /= (float)CHROMA_N;
                    for (int i = 0; i < CHROMA_N; i++) {
                        wbuf[i] = ((float)ring[(ring_pos + i) % CHROMA_N] - mean) * (1.0f / 32768.0f) * hann[i];
                    }
                    for (int n = 0; n < 12; n++) {
                        float c = goertzel_mag(wbuf, CHROMA_N, NOTE_HZ[n] * 2.0f)
                                + goertzel_mag(wbuf, CHROMA_N, NOTE_HZ[n] * 4.0f) * 0.8f;
                        s_chroma_ema[n] = s_chroma_ema[n] * 0.80f + c * 0.20f * 2.0f; /* ~same scale as before */
                    }
                }

                uint8_t k_idx = s_st.camelot_idx, k_conf = s_st.key_conf;
                if ((loop % 8) == 0 && spl_val > 8.0f) {
                    classify_camelot_from_chroma(s_chroma_ema, &k_idx, &k_conf);
                }

                if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(15)) == pdTRUE) {
                    s_st.source      = FREQ_SRC_MIC;
                    s_st.bpm_x10     = (uint16_t)(s_bpm_f * 10.0f);
                    s_st.spl         = (uint8_t)spl_val;
                    s_st.energy      = (uint8_t)fminf(100.0f, bass_e * 0.8f + spl_val * 0.4f);
                    s_st.beat_hit    = onset || (s_phase_f < 0.14f);
                    s_st.beat_phase  = (uint8_t)(s_phase_f * 255.0f);
                    s_st.drop_now    = (now < s_drop_until_ms);
                    s_st.camelot_idx = k_idx;
                    s_st.key_conf    = k_conf;
                    s_st.scale_mask  = freq_scale_mask_for_key(k_idx);
                    for (int i = 0; i < 12; i++) {
                        s_st.chroma[i] = (uint8_t)fminf(100.0f, s_chroma_ema[i] * 900.0f);
                    }
                    memcpy(s_st.eq, eq_loc, FREQ_EQ_BINS);
                    s_st.phrase = s_st.drop_now ? PHRASE_DROP :
                                  (spl_val > energy_slow * 1.25f && spl_val > 45.0f) ? PHRASE_BUILD :
                                  (spl_val < 18.0f) ? PHRASE_BREAK : PHRASE_GROOVE;
                    xSemaphoreGive(s_mtx);
                }
                if ((loop % 2) == 0) broadcast_mesh_packet();
                continue;
            }
        }
#endif

        /* Fallback / Follower / Tap-Tempo Beat Phase Clock */
        float bps = s_bpm_f / 60.0f;
        s_phase_f += bps * dt;
        bool wrapped = false;
        while (s_phase_f >= 1.0f) { s_phase_f -= 1.0f; wrapped = true; }

        bool mesh_live = (now - s_last_mesh_rx_ms) < 2500ULL;
        bool web_live  = (now - s_last_web_rx_ms)  < 2500ULL;

        if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(15)) == pdTRUE) {
            if (!mesh_live && !web_live) {
                s_st.source         = FREQ_SRC_TAP;
                s_st.mesh_rx_locked = false;
                s_st.bpm_x10        = (uint16_t)(s_bpm_f * 10.0f);
                s_st.beat_phase     = (uint8_t)(s_phase_f * 255.0f);
                s_st.beat_hit       = wrapped || (s_phase_f < 0.16f);
                s_st.drop_now       = (now < s_drop_until_ms);
                s_st.scale_mask     = freq_scale_mask_for_key(s_st.camelot_idx);
                /* Rhythmic darkwave synthwave bars synced to live BPM clock when in Tap/Ref mode */
                float beat_env = expf(-s_phase_f * 3.8f);
                s_st.energy = (uint8_t)(28 + 65 * beat_env);
                s_st.spl    = (uint8_t)(22 + 52 * beat_env);
                s_st.phrase = s_st.drop_now ? PHRASE_DROP : PHRASE_GROOVE;
                for (int i = 0; i < FREQ_EQ_BINS; i++) {
                    float w = 0.5f + 0.5f * sinf((float)now * 0.004f + (float)i * 0.65f);
                    float boost = (i < 3) ? beat_env : (0.35f + 0.65f * w);
                    bool in_scale = (s_st.scale_mask & (1U << i)) != 0;
                    s_st.eq[i] = (uint8_t)fminf(98.0f, 14.0f + boost * (in_scale ? 78.0f : 38.0f));
                    s_st.chroma[i] = in_scale ? (uint8_t)(55 + 40 * beat_env) : 12;
                }
            }
            xSemaphoreGive(s_mtx);
        }
        vTaskDelay(pdMS_TO_TICKS(33));
    }
}

esp_err_t freq_engine_init(void)
{
    s_mtx = xSemaphoreCreateMutex();
    memset(&s_st, 0, sizeof(s_st));
    s_st.bpm_x10     = 1280;
    s_st.camelot_idx = 7; /* 8A / Am default */
    s_st.key_conf    = 88;
    s_st.scale_mask  = freq_scale_mask_for_key(7);
    s_st.phrase      = PHRASE_GROOVE;

    xTaskCreate(freq_dsp_task, "freq_dsp", 8192, NULL, 5, NULL);
    return ESP_OK;
}

void freq_engine_get_state(freq_state_t *out)
{
    if (!out || !s_mtx) return;
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(25)) == pdTRUE) {
        memcpy(out, &s_st, sizeof(freq_state_t));
        xSemaphoreGive(s_mtx);
    }
}

void freq_tap_tempo(void)
{
    uint64_t now = now_ms();
    uint64_t diff = now - s_last_tap_ms;
    s_last_tap_ms = now;
    if (diff >= 320ULL && diff <= 1100ULL) {
        float nbpm = 60000.0f / (float)diff;
        s_bpm_f = s_bpm_f * 0.4f + nbpm * 0.6f;
        if (s_bpm_f < 65.0f) s_bpm_f = 65.0f;
        if (s_bpm_f > 185.0f) s_bpm_f = 185.0f;
    }
    s_phase_f = 0.0f;
    if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_st.bpm_x10 = (uint16_t)(s_bpm_f * 10.0f);
        s_st.beat_hit = true;
        xSemaphoreGive(s_mtx);
    }
    broadcast_mesh_packet();
}

void freq_step_key(int delta)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    int next = ((int)s_st.camelot_idx + delta) % 24;
    if (next < 0) next += 24;
    s_st.camelot_idx = (uint8_t)next;
    s_st.scale_mask  = freq_scale_mask_for_key((uint8_t)next);
    s_st.key_conf    = 95;
    xSemaphoreGive(s_mtx);
    broadcast_mesh_packet();
}

void freq_set_camelot(uint8_t idx)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    s_st.camelot_idx = idx % 24;
    s_st.scale_mask  = freq_scale_mask_for_key(s_st.camelot_idx);
    s_st.key_conf    = 95;
    xSemaphoreGive(s_mtx);
    broadcast_mesh_packet();
}

void freq_tag_trackid(void)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(30)) != pdTRUE) return;
    if (s_st.tag_count >= TRACKID_LOG_MAX) {
        memmove(&s_st.tags[0], &s_st.tags[1], sizeof(trackid_tag_t) * (TRACKID_LOG_MAX - 1));
        s_st.tag_count = TRACKID_LOG_MAX - 1;
    }
    trackid_tag_t *t = &s_st.tags[s_st.tag_count++];
    t->ts_sec      = (uint32_t)(now_ms() / 1000ULL);
    t->bpm_x10     = s_st.bpm_x10;
    t->camelot_idx = s_st.camelot_idx;
    t->energy      = s_st.energy;
    t->phrase      = (uint8_t)s_st.phrase;
    s_drop_until_ms = now_ms() + 900ULL;
    xSemaphoreGive(s_mtx);
    ESP_LOGI(TAG, "TrackID tagged: %.1f BPM | %s (%s)",
             (float)t->bpm_x10 * 0.1f, freq_camelot_code(t->camelot_idx), freq_key_name(t->camelot_idx));
}

void freq_ingest_web_audio(uint16_t bpm_x10, uint8_t camelot_idx, uint8_t energy,
                           uint8_t spl, const uint8_t eq[FREQ_EQ_BINS])
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    s_last_web_rx_ms = now_ms();
    s_st.source      = FREQ_SRC_WEB_MIC;
    if (bpm_x10 >= 600 && bpm_x10 <= 2000) {
        s_st.bpm_x10 = bpm_x10;
        s_bpm_f = (float)bpm_x10 * 0.1f;
    }
    s_st.camelot_idx = camelot_idx % 24;
    s_st.scale_mask  = freq_scale_mask_for_key(s_st.camelot_idx);
    s_st.energy      = energy;
    s_st.spl         = spl;
    s_st.key_conf    = 92;
    if (eq) memcpy(s_st.eq, eq, FREQ_EQ_BINS);
    xSemaphoreGive(s_mtx);
    broadcast_mesh_packet();
}
