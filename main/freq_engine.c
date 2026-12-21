#include "freq_engine.h"
#include "boards/board_hal.h"
#include "input_hal.h"
#include "scales_cfg.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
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

static const char *TAG = "OBSIDIA_AUDIO";

/* Camelot Wheel Mapping: 0..11 = 1A..12A (Minor), 12..23 = 1B..12B (Major) */
static const char *CAMELOT_CODE[24] = {
    "1A","2A","3A","4A","5A","6A","7A","8A","9A","10A","11A","12A",
    "1B","2B","3B","4B","5B","6B","7B","8B","9B","10B","11B","12B"
};
static const char *KEY_NAME[24] = {
    "G#m","D#m","A#m","Fm", "Cm", "Gm", "Dm", "Am", "Em", "Bm", "F#m","C#m",
    "B",  "F#", "Db", "Ab", "Eb", "Bb", "F",  "C",  "G",  "D",  "A",  "E"
};
static const uint8_t CAMELOT_ROOT[24] = {
    8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1,
    11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4
};

static const float KS_MAJ[12] = { 6.35f,2.23f,3.48f,2.33f,4.38f,4.09f,2.52f,5.19f,2.39f,3.66f,2.29f,2.88f };
static const float KS_MIN[12] = { 6.33f,2.68f,3.52f,5.38f,2.60f,3.53f,2.54f,4.75f,3.98f,2.69f,3.34f,3.17f };

/* 12-bit scale bitmasks relative to root */
static const uint16_t SCALE_MASKS[SCALE_MODE_COUNT] = {
    0x05ADU, /* Natural Minor:  0,2,3,5,7,8,10 */
    0x0AB5U, /* Major:          0,2,4,5,7,9,11 */
    0x09ADU, /* Harmonic Minor: 0,2,3,5,7,8,11 */
    0x06ADU, /* Dorian:         0,2,3,5,7,9,10 */
    0x05ABU, /* Phrygian:       0,1,3,5,7,8,10 */
    0x04A9U, /* Minor Pent:     0,3,5,7,10     */
};

static SemaphoreHandle_t s_mtx = NULL;
static freq_state_t      s_st;
static uint64_t          s_last_web_rx_ms = 0;
static uint64_t          s_last_tap_ms = 0;
static float             s_bpm_f = 128.0f;
static float             s_phase_f = 0.0f;
static float             s_peak_db_f = 60.0f;
static uint64_t          s_drop_until_ms = 0;

/* 4-second 16kHz PCM ring buffer in PSRAM for 1-Tap TrackID WAV capture */
#define PCM_RING_SAMPLES (16000 * 4)
static int16_t *s_pcm_ring = NULL;
static size_t   s_pcm_head = 0;
static bool     s_pcm_filled = false;

static uint64_t now_ms(void) { return (uint64_t)(esp_timer_get_time() / 1000LL); }

const char *freq_camelot_code(uint8_t idx) { return CAMELOT_CODE[idx % 24]; }
const char *freq_key_name(uint8_t idx)     { return KEY_NAME[idx % 24]; }
uint8_t     freq_camelot_root(uint8_t idx) { return CAMELOT_ROOT[idx % 24]; }

uint8_t freq_camelot_boost(uint8_t idx)
{
    idx %= 24;
    uint8_t ring = (idx >= 12) ? 12 : 0;
    uint8_t pos  = idx % 12;
    return (uint8_t)(ring + ((pos + 2) % 12)); /* +2 on Camelot = Energy Boost (+2 semitones) */
}

uint16_t freq_scale_mask_for_mode(uint8_t root, freq_scale_mode_t mode)
{
    uint16_t rel = SCALE_MASKS[mode % SCALE_MODE_COUNT];
    uint16_t out = 0;
    for (int i = 0; i < 12; i++) {
        if (rel & (1U << i)) out |= (uint16_t)(1U << ((i + root) % 12));
    }
    return out;
}

uint16_t freq_scale_mask_for_key(uint8_t idx)
{
    idx %= 24;
    uint8_t root = CAMELOT_ROOT[idx];
    return freq_scale_mask_for_mode(root, (idx < 12) ? SCALE_NATURAL_MINOR : SCALE_MAJOR);
}

const char *freq_scale_mode_name(freq_scale_mode_t mode)
{
    switch (mode) {
        case SCALE_MAJOR:          return "MAJOR";
        case SCALE_HARMONIC_MINOR: return "HARM MIN";
        case SCALE_DORIAN:         return "DORIAN";
        case SCALE_PHRYGIAN:       return "PHRYGIAN";
        case SCALE_PENTATONIC:     return "PENTATONIC";
        default:                   return "NAT MINOR";
    }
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
        case FREQ_SRC_WEB_MIC: return "WEB MIC";
        default:               return "TAP/REF";
    }
}

/* Beat Commander intentionally removed — clean no-op for legacy callers */
void freq_engine_start_mesh(void) {}

static void update_pitch_calc_locked(void)
{
    if (s_st.bpm_x10 >= 200) {
        float live = (float)s_st.bpm_x10 * 0.1f;
        float tgt  = (float)s_st.target_bpm_x10 * 0.1f;
        float pct  = ((tgt - live) / live) * 100.0f;
        if (pct > 50.0f) pct = 50.0f;
        if (pct < -50.0f) pct = -50.0f;
        s_st.pitch_pct_x100 = (int16_t)(pct * 100.0f);
    } else {
        s_st.pitch_pct_x100 = 0;
    }
}

/* =========================================================================
 * ON-CHIP I2S MICROPHONE + GOERTZEL CHROMAGRAM, BPM & SOUNDCHECK DSP
 * ========================================================================= */
#if BOARD_MIC_TYPE != MIC_NONE
static i2s_chan_handle_t s_i2s_rx = NULL;

static void init_mic_codec(void)
{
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
            ESP_LOGI(TAG, "Live 16kHz Standalone Mic DSP active");
        }
    }
}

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
    uint8_t best_idx = 7;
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
        if (s_st.mic_active && s_i2s_rx) {
            size_t br = 0;
            if (i2s_channel_read(s_i2s_rx, pcm, sizeof(pcm), &br, pdMS_TO_TICKS(40)) == ESP_OK && br >= 256) {
                /* Feed 4-second PSRAM ring buffer for TrackID clip capture */
                if (s_pcm_ring) {
                    size_t ns = br / sizeof(int16_t);
                    for (size_t i = 0; i < ns; i++) {
                        s_pcm_ring[s_pcm_head++] = pcm[i];
                        if (s_pcm_head >= PCM_RING_SAMPLES) { s_pcm_head = 0; s_pcm_filled = true; }
                    }
                }

                float rms_acc = 0.0f;
                for (int i = 0; i < 256; i++) {
                    float v = (float)pcm[i] / 32768.0f;
                    xf[i] = v;
                    rms_acc += v * v;
                }
                float rms = sqrtf(rms_acc / 256.0f);
                float spl_val = fminf(100.0f, rms * 420.0f);
                float db_est = (rms > 0.0005f) ? (108.0f + 20.0f * log10f(rms)) : 48.0f;
                if (db_est < 48.0f) db_est = 48.0f;
                if (db_est > 114.0f) db_est = 114.0f;
                if (db_est > s_peak_db_f) s_peak_db_f = db_est;
                else s_peak_db_f = s_peak_db_f * 0.985f + db_est * 0.015f;

                uint8_t eq_loc[FREQ_EQ_BINS];
                float bass_e = 0.0f;
                int low_s = 0, mid_s = 0, hi_s = 0;
                for (int b = 0; b < FREQ_EQ_BINS; b++) {
                    float m = goertzel_mag(xf, 256, EQ_HZ[b]) * 650.0f;
                    if (b < 2) bass_e += m;
                    if (m > 100.0f) m = 100.0f;
                    eq_loc[b] = (uint8_t)m;
                    if (b < 4) low_s += eq_loc[b];
                    else if (b < 8) mid_s += eq_loc[b];
                    else hi_s += eq_loc[b];
                }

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

                if ((loop % 3) == 0 && spl_val > 6.0f) {
                    for (int n = 0; n < 12; n++) {
                        float c = goertzel_mag(xf, 256, NOTE_HZ[n])
                                + goertzel_mag(xf, 256, NOTE_HZ[n] * 2.0f) * 0.85f;
                        s_chroma_ema[n] = s_chroma_ema[n] * 0.86f + c * 0.14f;
                    }
                }

                uint8_t k_idx = s_st.camelot_idx, k_conf = s_st.key_conf;
                if ((loop % 8) == 0 && spl_val > 8.0f) {
                    classify_camelot_from_chroma(s_chroma_ema, &k_idx, &k_conf);
                }

                if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(15)) == pdTRUE) {
                    s_st.source      = FREQ_SRC_MIC;
                    s_st.bpm_x10     = (uint16_t)(s_bpm_f * 10.0f);
                    update_pitch_calc_locked();
                    s_st.spl         = (uint8_t)spl_val;
                    s_st.spl_db      = (uint8_t)db_est;
                    s_st.peak_db     = (uint8_t)s_peak_db_f;
                    s_st.low_pct     = (uint8_t)(low_s / 4);
                    s_st.mid_pct     = (uint8_t)(mid_s / 4);
                    s_st.high_pct    = (uint8_t)(hi_s / 4);
                    s_st.energy      = (uint8_t)fminf(100.0f, bass_e * 0.8f + spl_val * 0.4f);
                    s_st.beat_hit    = onset || (s_phase_f < 0.14f);
                    s_st.drop_now    = (now < s_drop_until_ms);
                    s_st.camelot_idx = k_idx;
                    s_st.key_conf    = k_conf;
                    s_st.scale_mask  = freq_scale_mask_for_mode(CAMELOT_ROOT[k_idx], s_st.scale_mode);
                    for (int i = 0; i < 12; i++) {
                        s_st.chroma[i] = (uint8_t)fminf(100.0f, s_chroma_ema[i] * 900.0f);
                    }
                    memcpy(s_st.eq, eq_loc, FREQ_EQ_BINS);
                    s_st.phrase = s_st.drop_now ? PHRASE_DROP :
                                  (spl_val > energy_slow * 1.25f && spl_val > 45.0f) ? PHRASE_BUILD :
                                  (spl_val < 18.0f) ? PHRASE_BREAK : PHRASE_GROOVE;
                    xSemaphoreGive(s_mtx);
                }
                continue;
            }
        }
#endif

        /* Standalone Tap-Tempo & Reference Clock (no-mic boards like CYD / T-Dongle) */
        float bps = s_bpm_f / 60.0f;
        s_phase_f += bps * dt;
        bool wrapped = false;
        while (s_phase_f >= 1.0f) { s_phase_f -= 1.0f; wrapped = true; }

        bool web_live = (now - s_last_web_rx_ms) < 2500ULL;
        if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(15)) == pdTRUE) {
            if (!web_live) {
                s_st.source     = FREQ_SRC_TAP;
                s_st.bpm_x10    = (uint16_t)(s_bpm_f * 10.0f);
                update_pitch_calc_locked();
                s_st.beat_phase = (uint8_t)(s_phase_f * 255.0f);
                s_st.beat_hit   = wrapped || (s_phase_f < 0.16f);
                s_st.drop_now   = (now < s_drop_until_ms);
                s_st.scale_mask = freq_scale_mask_for_mode(CAMELOT_ROOT[s_st.camelot_idx], s_st.scale_mode);
                float beat_env = expf(-s_phase_f * 3.8f);
                s_st.energy   = (uint8_t)(28 + 65 * beat_env);
                s_st.spl      = (uint8_t)(22 + 52 * beat_env);
                s_st.spl_db   = (uint8_t)(62 + 24 * beat_env);
                s_st.peak_db  = 86;
                s_st.low_pct  = (uint8_t)(45 + 40 * beat_env);
                s_st.mid_pct  = (uint8_t)(38 + 24 * beat_env);
                s_st.high_pct = (uint8_t)(30 + 18 * beat_env);
                s_st.phrase   = s_st.drop_now ? PHRASE_DROP : PHRASE_GROOVE;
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
    s_st.bpm_x10        = 1280;
    s_st.target_bpm_x10 = 1280;
    s_st.camelot_idx    = 7; /* 8A / Am default */
    s_st.scale_mode     = SCALE_NATURAL_MINOR;
    s_st.key_conf       = 88;
    s_st.spl_db         = 64;
    s_st.peak_db        = 64;
    s_st.scale_mask     = freq_scale_mask_for_key(7);
    s_st.phrase         = PHRASE_GROOVE;
    snprintf(s_st.last_id_status, sizeof(s_st.last_id_status), "READY // TAP TO ID OR CLIP");

#if BOARD_MIC_TYPE != MIC_NONE
    /* Allocate 4-second 16kHz PCM ring buffer in PSRAM (zero internal SRAM cost) */
    s_pcm_ring = (int16_t *)heap_caps_malloc(PCM_RING_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    if (s_pcm_ring) {
        memset(s_pcm_ring, 0, PCM_RING_SAMPLES * sizeof(int16_t));
        ESP_LOGI(TAG, "PSRAM 4s TrackID PCM buffer allocated (%u KB)",
                 (unsigned)((PCM_RING_SAMPLES * sizeof(int16_t)) / 1024));
    }
#endif

    xTaskCreate(freq_dsp_task, "obsidia_audio", 6144, NULL, 5, NULL);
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
        update_pitch_calc_locked();
        s_st.beat_hit = true;
        xSemaphoreGive(s_mtx);
    }
}

void freq_toggle_half_double(void)
{
    if (s_bpm_f < 105.0f) s_bpm_f *= 2.0f;
    else s_bpm_f *= 0.5f;
    if (s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_st.bpm_x10 = (uint16_t)(s_bpm_f * 10.0f);
        update_pitch_calc_locked();
        xSemaphoreGive(s_mtx);
    }
}

void freq_step_target_bpm(int delta_bpm)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    int next = (int)s_st.target_bpm_x10 + delta_bpm * 10;
    if (next < 700) next = 700;
    if (next > 1900) next = 1900;
    s_st.target_bpm_x10 = (uint16_t)next;
    update_pitch_calc_locked();
    xSemaphoreGive(s_mtx);
}

void freq_step_key(int delta)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    int next = ((int)s_st.camelot_idx + delta) % 24;
    if (next < 0) next += 24;
    s_st.camelot_idx = (uint8_t)next;
    s_st.scale_mode  = (next < 12) ? SCALE_NATURAL_MINOR : SCALE_MAJOR;
    s_st.scale_mask  = freq_scale_mask_for_mode(CAMELOT_ROOT[next], s_st.scale_mode);
    s_st.key_conf    = 95;
    xSemaphoreGive(s_mtx);
}

void freq_set_camelot(uint8_t idx)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    s_st.camelot_idx = idx % 24;
    s_st.scale_mode  = (s_st.camelot_idx < 12) ? SCALE_NATURAL_MINOR : SCALE_MAJOR;
    s_st.scale_mask  = freq_scale_mask_for_mode(CAMELOT_ROOT[s_st.camelot_idx], s_st.scale_mode);
    s_st.key_conf    = 95;
    xSemaphoreGive(s_mtx);
}

void freq_cycle_scale_mode(void)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
    s_st.scale_mode = (freq_scale_mode_t)((s_st.scale_mode + 1) % SCALE_MODE_COUNT);
    s_st.scale_mask = freq_scale_mask_for_mode(CAMELOT_ROOT[s_st.camelot_idx], s_st.scale_mode);
    xSemaphoreGive(s_mtx);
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
    snprintf(t->label, sizeof(t->label), "ID #%u (%s)", (unsigned)s_st.tag_count, freq_camelot_code(t->camelot_idx));
    s_drop_until_ms = now_ms() + 900ULL;
    xSemaphoreGive(s_mtx);
}

void freq_set_last_id_status(const char *status, const char *tag_label)
{
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(30)) != pdTRUE) return;
    if (status) snprintf(s_st.last_id_status, sizeof(s_st.last_id_status), "%s", status);
    if (tag_label && s_st.tag_count > 0) {
        snprintf(s_st.tags[s_st.tag_count - 1].label, sizeof(s_st.tags[0].label), "%s", tag_label);
    }
    xSemaphoreGive(s_mtx);
}

size_t freq_copy_recent_pcm(int16_t *dst, size_t max_samples)
{
    if (!dst || !s_pcm_ring || max_samples == 0) return 0;
    size_t avail = s_pcm_filled ? PCM_RING_SAMPLES : s_pcm_head;
    if (avail == 0) return 0;
    size_t n = (avail < max_samples) ? avail : max_samples;
    size_t start = (s_pcm_head + PCM_RING_SAMPLES - n) % PCM_RING_SAMPLES;
    size_t first = PCM_RING_SAMPLES - start;
    if (first >= n) {
        memcpy(dst, &s_pcm_ring[start], n * sizeof(int16_t));
    } else {
        memcpy(dst, &s_pcm_ring[start], first * sizeof(int16_t));
        memcpy(&dst[first], &s_pcm_ring[0], (n - first) * sizeof(int16_t));
    }
    return n;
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
        update_pitch_calc_locked();
    }
    s_st.camelot_idx = camelot_idx % 24;
    s_st.scale_mask  = freq_scale_mask_for_mode(CAMELOT_ROOT[s_st.camelot_idx], s_st.scale_mode);
    s_st.energy      = energy;
    s_st.spl         = spl;
    s_st.key_conf    = 92;
    if (eq) memcpy(s_st.eq, eq, FREQ_EQ_BINS);
    xSemaphoreGive(s_mtx);
}
