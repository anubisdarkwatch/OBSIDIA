#pragma once
/*
 * ANUBIS // SCALES OS — FREQ Pillar: Musical Scales DSP, Camelot Key Detector,
 * BPM/Phrase/Drop Predictor, TrackID Setlist Bookmarker & Beat-Commander ESP-NOW Mesh.
 */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define FREQ_EQ_BINS      12
#define TRACKID_LOG_MAX   12

typedef enum {
    PHRASE_IDLE = 0,
    PHRASE_INTRO,
    PHRASE_GROOVE,
    PHRASE_BUILD,
    PHRASE_DROP,
    PHRASE_BREAK,
} freq_phrase_t;

typedef enum {
    FREQ_SRC_TAP = 0,     /* Manual tap-tempo & interactive Camelot wheel */
    FREQ_SRC_MIC,         /* Live onboard I2S Mic DSP (StickS3 / T-Deck) */
    FREQ_SRC_MESH,        /* Wireless Beat-Commander ESP-NOW Conductor feed */
    FREQ_SRC_WEB_MIC,     /* Streamed from phone browser Web Audio API */
} freq_source_t;

typedef struct __attribute__((packed)) {
    uint16_t magic;        /* 0xA5B3 */
    uint8_t  ver;          /* 1 */
    uint8_t  flags;        /* bit0=beat_hit, bit1=drop_now */
    uint16_t bpm_x10;      /* e.g. 1280 = 128.0 BPM */
    uint8_t  beat_phase;   /* 0..255 */
    uint8_t  camelot_idx;  /* 0..23 (0..11 = 1A..12A Minor, 12..23 = 1B..12B Major) */
    uint8_t  key_conf;     /* 0..100 */
    uint8_t  energy;       /* 0..100 */
    uint8_t  spl;          /* 0..100 booth loudness */
    uint8_t  phrase;       /* freq_phrase_t */
    uint16_t scale_mask;   /* 12-bit mask of active scale notes (bit0=C .. bit11=B) */
    uint8_t  eq[FREQ_EQ_BINS];
} scales_beat_pkt_t;

typedef struct {
    uint32_t ts_sec;
    uint16_t bpm_x10;
    uint8_t  camelot_idx;
    uint8_t  energy;
    uint8_t  phrase;
} trackid_tag_t;

typedef struct {
    freq_source_t source;
    bool          mic_active;
    bool          mesh_tx_active;
    bool          mesh_rx_locked;
    uint32_t      mesh_rx_pkts;

    uint16_t      bpm_x10;
    uint8_t       beat_phase;   /* 0..255 */
    bool          beat_hit;
    bool          drop_now;
    uint8_t       energy;       /* 0..100 */
    uint8_t       spl;          /* 0..100 */
    freq_phrase_t phrase;

    uint8_t       camelot_idx;  /* 0..23 */
    uint8_t       key_conf;     /* 0..100 */
    uint16_t      scale_mask;   /* 12-bit C..B note mask */
    uint8_t       chroma[12];   /* 0..100 live 12-semitone energy */
    uint8_t       eq[FREQ_EQ_BINS];

    uint8_t       tag_count;
    trackid_tag_t tags[TRACKID_LOG_MAX];
} freq_state_t;

esp_err_t freq_engine_init(void);
void freq_engine_start_mesh(void);
void freq_engine_get_state(freq_state_t *out);

/* Interactive DJ Controls */
void freq_tap_tempo(void);
void freq_step_key(int delta);
void freq_set_camelot(uint8_t idx);
void freq_tag_trackid(void);
void freq_ingest_web_audio(uint16_t bpm_x10, uint8_t camelot_idx, uint8_t energy,
                           uint8_t spl, const uint8_t eq[FREQ_EQ_BINS]);

/* Camelot & Musical Scale Helpers */
const char *freq_camelot_code(uint8_t idx);    /* "1A".."12B" */
const char *freq_key_name(uint8_t idx);        /* "Abm", "Am", "C", ... */
uint16_t    freq_scale_mask_for_key(uint8_t idx);
void        freq_harmonic_neighbors(uint8_t idx, uint8_t *minus1, uint8_t *plus1, uint8_t *rel);
const char *freq_phrase_name(freq_phrase_t p);
const char *freq_source_name(freq_source_t s);
