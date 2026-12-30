#pragma once
/*
 * OBSIDIA radio decoders, ported from HEXDECK (Arsenal.h / Ward.h).
 * Pure C with no hardware calls, so tools/test_decode.c can feed them bytes.
 *
 * Camera signs (rd_camera_frame / rd_camera_advert) come from the flock-you
 * project (MIT, colonelpanichacks) and the researchers it credits; see
 * docs/credits.txt.
 */
#include <stdbool.h>
#include <stdint.h>

/* ---- Bluetooth advertising data ---- */
/* One AD structure: type 0xFF by company ID, or 0x16 by 16-bit UUID. Returns the
 * data after the ID and sets *n, or NULL. */
const uint8_t *rd_field(const uint8_t *p, int size, uint8_t type, uint16_t id, int *n);

/* ---- item trackers ---- */
typedef enum {
    RD_TAG_NONE = 0,
    RD_TAG_APPLE,      /* Find My accessory in "away from owner" mode */
    RD_TAG_TILE,
    RD_TAG_SMARTTAG,
    RD_TAG_FINDHUB,    /* Google Find Hub (FMDN) */
    RD_TAG_CHIPOLO,
    RD_TAG_OTHER,
} rd_tag_t;
/* away: the tag says it is apart from its owner */
rd_tag_t rd_tracker(const uint8_t *p, int size, const char **name, bool *away);

/* ---- drone Remote ID (ASTM F3411 / Open Drone ID) ---- */
#define RD_RID_SIZE 25
typedef struct {
    uint8_t  mac[6];
    char     id[21];          /* serial number or registration */
    char     op[21];          /* operator ID */
    char     text[24];        /* the pilot's own message about the flight */
    uint8_t  ua_type;
    uint8_t  via;             /* 0 = Bluetooth, 1 = Wi-Fi */
    bool     airborne, located, pilot, emergency, faulty;
    double   lat, lon, pilot_lat, pilot_lon;
    float    alt, height, speed, heading;   /* NAN when not sent */
    int8_t   rssi;
    uint64_t last_ms;
} rd_drone_t;

void rd_drone_clear(rd_drone_t *d);
/* Applies one 25-byte message to d. */
void rd_remote_id(rd_drone_t *d, const uint8_t *m);

typedef void (*rd_msg_fn)(const uint8_t *msg, void *ctx);
/* Calls each() for one message, or for every message in a pack. */
int rd_unpack(const uint8_t *p, int n, rd_msg_fn each, void *ctx);
/* Remote ID in a Bluetooth 4 or 5 advert (service 0xFFFA, app code 0x0D). */
int rd_ble_remote_id(const uint8_t *adv, int size, rd_msg_fn each, void *ctx);
/* Remote ID over Wi-Fi: vendor element in a beacon, or a NAN action frame.
 * f is the 802.11 frame without its checksum. */
int rd_wifi_remote_id(const uint8_t *f, int n, rd_msg_fn each, void *ctx);

/* ---- 802.11 management frames ---- */
/* The network name in a beacon or probe response and who sent it. False for
 * other frames and for hidden names. name holds 33 bytes. */
bool rd_announce(const uint8_t *f, int n, uint8_t mac[6], char name[33]);

/* ---- roadside cameras ---- */
typedef enum {
    RD_SIGN_NONE = 0, RD_SIGN_MAKER, RD_SIGN_NAME, RD_SIGN_PATTERN, RD_SIGN_BATTERY,
    RD_SIGN_RAVEN, RD_SIGN_SEARCH, RD_SIGN_SERIAL, RD_SIGN_COUNT
} rd_sign_t;
typedef struct { const char *what, *why; bool likely; } rd_sign_info_t;
extern const rd_sign_info_t rd_signs[RD_SIGN_COUNT];
rd_sign_t rd_camera_frame(const uint8_t *f, int n);      /* Wi-Fi management frame */
rd_sign_t rd_camera_advert(const uint8_t *p, int size);  /* Bluetooth advert */

/* ---- one radio, many names (fake / "Pineapple" access points) ----
 * An honest access point uses one address per network name. A fake one answers
 * to whatever phones ask for, so its address turns up with name after name. */
#define RD_FAKE_MANY   3
#define RD_FAKE_SLOTS  8
#define RD_ROSTER_MAX  32
typedef struct {
    uint8_t  mac[6], channel;
    int8_t   rssi;
    uint8_t  most;                         /* names within one minute, highest so far */
    uint32_t last, key[RD_FAKE_SLOTS], at[RD_FAKE_SLOTS];
    char     name[RD_FAKE_MANY][21];       /* the first names it used */
} rd_radio_t;
typedef struct {
    rd_radio_t list[RD_ROSTER_MAX];
    int count;
} rd_roster_t;
static inline bool rd_radio_caught(const rd_radio_t *r) { return r->most >= RD_FAKE_MANY; }
/* True when this name is the one that gives the radio away. now in ms. */
bool rd_roster_hear(rd_roster_t *ro, const uint8_t mac[6], const char *name, int channel, int rssi, uint32_t now);
void rd_roster_tidy(rd_roster_t *ro, uint32_t now);

/* ---- network grades A..F (from HexDeck's Security Check) ----
 * auth is the ESP-IDF wifi_auth_mode_t number (rf_scales.c asserts the ones used). */
char rd_grade(int auth, bool wps, const char **why);

/* ---- deauthentication / disassociation frames ---- */
typedef struct { uint8_t from[6], to[6], bssid[6]; uint16_t reason; bool disassoc; } rd_kick_t;
bool rd_kick(const uint8_t *f, int n, rd_kick_t *k);
const char *rd_reason_text(uint16_t reason);   /* short words for the 802.11 reason code */

/* ---- Home Guard: your own network, its radios and their security ---- */
#define RD_HOME_RADIOS 8
typedef struct { uint8_t mac[6], auth, wps; } rd_trusted_t;
typedef struct { uint8_t version, count; char name[33]; rd_trusted_t radio[RD_HOME_RADIOS]; } rd_home_t;
typedef enum { RD_SIGHT_OTHER = 0, RD_SIGHT_FINE, RD_SIGHT_WPS, RD_SIGHT_WEAKER, RD_SIGHT_STRANGER } rd_sight_t;
int  rd_home_find(const rd_home_t *h, const uint8_t mac[6]);
/* Compares one surveyed network with what was saved */
rd_sight_t rd_home_judge(const rd_home_t *h, const char *name, const uint8_t mac[6], int auth, bool wps);
/* Adds a radio, or takes over its new settings; the oldest makes room */
void rd_home_trust(rd_home_t *h, const uint8_t mac[6], int auth, bool wps);

/* ---- 802.15.4 (Zigbee / Thread): which network a frame belongs to ----
 * f starts at the frame control field. Thread secures frames at the MAC layer and
 * Zigbee does not, which tells the two apart for data frames. */
typedef struct { uint16_t pan, source; bool thread; } rd_mesh_t;
bool rd_mesh154(const uint8_t *f, int n, rd_mesh_t *m);
