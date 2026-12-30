/*
 * OBSIDIA radio decoders, ported from HEXDECK (Arsenal.h / Ward.h).
 * See rf_decode.h. No hardware calls.
 */
#include "rf_decode.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static inline uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline int32_t le32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}
static uint32_t fnv(const uint8_t *p, int n)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

/* ---- Bluetooth advertising data ---- */
const uint8_t *rd_field(const uint8_t *p, int size, uint8_t type, uint16_t id, int *n)
{
    for (int at = 0; at + 1 < size;) {
        int length = p[at];
        if (!length || at + 1 + length > size) break;
        if (p[at + 1] == type && length >= 3 && le16(p + at + 2) == id) {
            *n = length - 3;
            return p + at + 4;
        }
        at += 1 + length;
    }
    return NULL;
}

/* ---- item trackers ---- */
rd_tag_t rd_tracker(const uint8_t *p, int size, const char **name, bool *away)
{
    int n;
    const uint8_t *d;
    *away = false;
    if ((d = rd_field(p, size, 0xFF, 0x004C, &n))) {
        /* Apple Find My, type 0x12. 25 bytes means away from the owner's devices;
         * the two-byte form comes from anyone's iPhone or Mac. */
        if (n >= 3 && d[0] == 0x12 && d[1] == 0x19) {
            static const char *kinds[] = { "Find My", "AirTag", "Find My item", "AirPods" };
            *name = kinds[(d[2] >> 4) & 3];
            *away = true;
            return RD_TAG_APPLE;
        }
        return RD_TAG_NONE;
    }
    if (rd_field(p, size, 0x16, 0xFEED, &n) || rd_field(p, size, 0x16, 0xFEEC, &n)) {
        *name = "Tile"; return RD_TAG_TILE;
    }
    if ((d = rd_field(p, size, 0x16, 0xFD5A, &n))) {
        int state = n ? d[0] & 7 : 0;
        *name = "SmartTag"; *away = state >= 1 && state <= 3;
        return RD_TAG_SMARTTAG;
    }
    if ((d = rd_field(p, size, 0x16, 0xFEAA, &n))) {
        /* Find Hub uses frame types 0x40 and 0x41; other values are Eddystone beacons. */
        if (n < 1 || (d[0] != 0x40 && d[0] != 0x41)) return RD_TAG_NONE;
        *name = "Find Hub tag"; *away = d[0] == 0x41;
        return RD_TAG_FINDHUB;
    }
    if ((d = rd_field(p, size, 0x16, 0xFCB2, &n))) {
        *name = "Tracker tag"; *away = n >= 2 && !(d[1] & 1);
        return RD_TAG_OTHER;
    }
    if (rd_field(p, size, 0x16, 0xFE33, &n)) { *name = "Chipolo"; return RD_TAG_CHIPOLO; }
    return RD_TAG_NONE;
}

/* ---- drone Remote ID ---- */
void rd_drone_clear(rd_drone_t *d)
{
    memset(d, 0, sizeof(*d));
    d->alt = d->height = d->speed = d->heading = NAN;
}

static void copy_text(char *out, const uint8_t *p, int room)
{
    int n = 0;
    for (; n < room && p[n]; n++) out[n] = (p[n] >= 32 && p[n] < 127) ? (char)p[n] : '?';
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}
static bool place(const uint8_t *p, double *lat, double *lon)
{
    int32_t a = le32(p), b = le32(p + 4);
    if ((!a && !b) || a > 900000000 || a < -900000000 || b > 1800000000 || b < -1800000000) return false;
    *lat = a * 1e-7; *lon = b * 1e-7;
    return true;
}
static float altitude(const uint8_t *p) { uint16_t v = le16(p); return v ? v * 0.5f - 1000.0f : NAN; }

void rd_remote_id(rd_drone_t *d, const uint8_t *m)
{
    switch (m[0] >> 4) {
    case 0:   /* Basic ID */
        if (m[1] >> 4) { copy_text(d->id, m + 2, 20); d->ua_type = m[1] & 15; }
        break;
    case 1: { /* Location */
        int status = m[1] >> 4;
        d->airborne = status == 2; d->emergency = status == 3; d->faulty = status == 4;
        int angle = m[2] + ((m[1] & 2) ? 180 : 0);
        d->heading = angle <= 360 ? (float)angle : NAN;
        d->speed = m[3] == 255 ? NAN : (m[1] & 1) ? m[3] * 0.75f + 63.75f : m[3] * 0.25f;
        d->located = place(m + 5, &d->lat, &d->lon);
        d->alt = altitude(m + 15);
        if (isnan(d->alt)) d->alt = altitude(m + 13);
        d->height = altitude(m + 17);
        break; }
    case 3: copy_text(d->text, m + 2, 23); break;                      /* Self ID */
    case 4: d->pilot = place(m + 2, &d->pilot_lat, &d->pilot_lon); break; /* System */
    case 5: copy_text(d->op, m + 2, 20); break;                         /* Operator ID */
    }
}

int rd_unpack(const uint8_t *p, int n, rd_msg_fn each, void *ctx)
{
    if (n < RD_RID_SIZE && !(n >= 3 && (p[0] >> 4) == 15)) return 0;
    if ((p[0] >> 4) != 15) { each(p, ctx); return 1; }
    int count = p[2], used = 0;
    if (p[1] != RD_RID_SIZE || count > 9) return 0;
    for (; used < count && 3 + (used + 1) * RD_RID_SIZE <= n; used++) each(p + 3 + used * RD_RID_SIZE, ctx);
    return used;
}

int rd_ble_remote_id(const uint8_t *adv, int size, rd_msg_fn each, void *ctx)
{
    int n;
    const uint8_t *d = rd_field(adv, size, 0x16, 0xFFFA, &n);
    return (d && n >= 2 && d[0] == 0x0D) ? rd_unpack(d + 2, n - 2, each, ctx) : 0;
}

int rd_wifi_remote_id(const uint8_t *f, int n, rd_msg_fn each, void *ctx)
{
    if (n < 38) return 0;
    if (f[0] == 0x80) {
        for (int at = 36; at + 2 <= n; at += 2 + f[at + 1]) {
            int length = f[at + 1];
            if (at + 2 + length > n) break;
            const uint8_t *e = f + at + 2;
            if (f[at] == 0xDD && length >= 5 + 3 && e[0] == 0xFA && e[1] == 0x0B && e[2] == 0xBC && e[3] == 0x0D)
                return rd_unpack(e + 5, length - 5, each, ctx);
        }
    } else if (f[0] == 0xD0) {
        static const uint8_t nan_hdr[] = { 0x04, 0x09, 0x50, 0x6F, 0x9A, 0x13 };
        static const uint8_t service[] = { 0x88, 0x69, 0x19, 0x9D, 0x92, 0x09 };
        if (memcmp(f + 24, nan_hdr, 6)) return 0;
        for (int at = 30; at + 3 <= n;) {
            int length = le16(f + at + 1);
            const uint8_t *a = f + at + 3;
            if (at + 3 + length > n) break;
            /* Service ID, instance, requestor, control, info length, counter, then the pack. */
            if (f[at] == 3 && length > 11 && !memcmp(a, service, 6)) return rd_unpack(a + 11, length - 11, each, ctx);
            at += 3 + length;
        }
    }
    return 0;
}

/* ---- 802.11 ---- */
bool rd_announce(const uint8_t *f, int n, uint8_t mac[6], char name[33])
{
    if (n < 38 || (f[0] != 0x80 && f[0] != 0x50)) return false;
    for (int at = 36; at + 2 <= n; at += 2 + f[at + 1]) {
        int length = f[at + 1];
        if (at + 2 + length > n) return false;
        if (f[at]) continue;
        if (!length || length > 32) return false;
        bool blank = true;
        for (int i = 0; i < length; i++) {
            uint8_t c = f[at + 2 + i];
            blank &= !c;
            name[i] = (c >= 32 && c < 127) ? (char)c : '?';
        }
        name[length] = 0;
        memcpy(mac, f + 16, 6);
        return !blank;
    }
    return false;
}

/* ---- roadside cameras (signs from flock-you, MIT) ---- */
const rd_sign_info_t rd_signs[RD_SIGN_COUNT] = {
    { "", "", false },
    { "Flock camera",   "Maker's own address",     true },
    { "Flock camera",   "Camera's network name",   true },
    { "Flock camera",   "Known search pattern",    true },
    { "Camera battery", "Battery's Bluetooth name", true },
    { "Raven sensor",   "Its Bluetooth services",  true },
    { "Maybe a camera", "Same radio, searching",   false },
    { "Maybe a camera", "Battery-like Bluetooth",  false },
};
static const uint32_t CAMERA_RADIOS[] = {
    0x00037F,0x00F48D,0x083A88,0x145AFC,0x14B5CD,0x24B2B9,0x3C71BF,0x3C9180,0x4827EA,0x5800E3,0x588E81,
    0x5C93A2,0x646E69,0x700894,0x70C94E,0x744CA1,0x803049,0x826BF2,0x9035EA,0x940853,0x9C2F9D,0xA4CF12,
    0xB81EA4,0xB83532,0xC03532,0xD03957,0xD8F3BC,0xE00AF6,0xE04F43,0xE4AAEA,0xE8D0FC,0xEC1BBD,0xF46ADD };

static bool is_hex(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'); }
static bool all_digits(const char *s, int n)
{
    for (int i = 0; i < n; i++) if (s[i] < '0' || s[i] > '9') return false;
    return !s[n];
}
static bool camera_radio(uint32_t maker)
{
    int lo = 0, hi = (int)(sizeof(CAMERA_RADIOS) / sizeof(CAMERA_RADIOS[0])) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (CAMERA_RADIOS[mid] == maker) return true;
        if (CAMERA_RADIOS[mid] < maker) lo = mid + 1; else hi = mid - 1;
    }
    return false;
}
/* The run of elements these cameras end their searches with. */
static bool camera_pattern(const uint8_t *p, int n)
{
    static const uint8_t first[] = { 221, 7, 0x50, 0x6F, 0x9A, 0x16, 3, 1, 3 };
    static const uint8_t last[]  = { 221, 7, 0, 0x50, 0xF2, 8, 0, 0, 0 };
    static const int ids[] = { 45, 191 };
    for (int at = 0; at + 9 <= n; at++) {
        if (memcmp(p + at, first, 9)) continue;
        int i = at + 9;
        for (int k = 0; k < 2; k++) { if (i + 2 > n || p[i] != ids[k]) return false; i += 2 + p[i + 1]; }
        return i + 9 <= n && !memcmp(p + i, last, 9);
    }
    return false;
}

rd_sign_t rd_camera_frame(const uint8_t *f, int n)
{
    if (n < 26 || (f[0] & 0x0C)) return RD_SIGN_NONE;
    const uint8_t *from = f + 10;
    uint32_t maker = (uint32_t)from[0] << 16 | (uint32_t)from[1] << 8 | from[2];
    if (maker == 0xB41E52) return RD_SIGN_MAKER;
    uint8_t mac[6]; char name[33];
    if (rd_announce(f, n, mac, name)) {
        if (strncmp(name, "Flock", 5)) return RD_SIGN_NONE;
        if (!name[5]) return RD_SIGN_NAME;
        if (name[5] != '-' || strlen(name) != 12) return RD_SIGN_NONE;
        for (int i = 6; i < 12; i++) if (!is_hex(name[i])) return RD_SIGN_NONE;
        return RD_SIGN_NAME;
    }
    /* A search for any network at all: the name element is empty. */
    if (f[0] != 0x40 || f[24] || f[25] || !camera_radio(maker)) return RD_SIGN_NONE;
    return camera_pattern(f + 26, n - 26) ? RD_SIGN_PATTERN : RD_SIGN_SEARCH;
}

rd_sign_t rd_camera_advert(const uint8_t *p, int size)
{
    static const uint8_t service[16] = { 0x6F,0x2E,0x17,0xDF,0x14,0x18,0xE5,0x9F,0xA8,0x46,0x32,0x95,0x38,0xBB,0xCC,0xE8 };
    rd_sign_t found = RD_SIGN_NONE;
    for (int at = 0; at + 1 < size;) {
        int length = p[at], n = length - 1;
        if (!length || at + 1 + length > size) break;
        const uint8_t *d = p + at + 2;
        switch (p[at + 1]) {
        case 8: case 9: {
            char name[32] = { 0 };
            memcpy(name, d, n < 31 ? n : 31);
            if ((!strncmp(name, "Penguin-", 8) && all_digits(name + 8, 10)) || !strcmp(name, "FS Ext Battery"))
                return RD_SIGN_BATTERY;
            if (all_digits(name, 10)) found = RD_SIGN_SERIAL;
            break; }
        case 2: case 3:
            for (int i = 0; i + 2 <= n; i += 2) {
                int id = le16(d + i);
                if (id >= 0x3100 && id <= 0x3500 && !(id & 0xFF)) return RD_SIGN_RAVEN;
            }
            break;
        case 6: case 7:
            for (int i = 0; i + 16 <= n; i += 16) if (!memcmp(d + i, service, 16)) return RD_SIGN_BATTERY;
            break;
        case 0xFF:
            if (n >= 2 && le16(d) == 0x09C8) found = RD_SIGN_SERIAL;
            break;
        }
        at += 1 + length;
    }
    return found;
}

/* ---- fake access points ---- */
#define FAKE_WINDOW   60000u
#define FAKE_QUIET    90000u
#define FAKE_REMEMBER 600000u

static int names_in_window(const rd_radio_t *r, uint32_t now)
{
    int n = 0;
    for (int i = 0; i < RD_FAKE_SLOTS; i++) n += r->key[i] && now - r->at[i] < FAKE_WINDOW;
    return n;
}

bool rd_roster_hear(rd_roster_t *ro, const uint8_t mac[6], const char *name, int channel, int rssi, uint32_t now)
{
    int i = 0;
    while (i < ro->count && memcmp(ro->list[i].mac, mac, 6)) i++;
    if (i == ro->count) {
        if (ro->count == RD_ROSTER_MAX) {
            /* Make room: the longest silent radio that is not under suspicion. */
            i = -1;
            for (int k = 0; k < RD_ROSTER_MAX; k++)
                if (!rd_radio_caught(&ro->list[k]) && (i < 0 || (int32_t)(ro->list[k].last - ro->list[i].last) < 0)) i = k;
            if (i < 0) return false;
        } else {
            ro->count++;
        }
        memset(&ro->list[i], 0, sizeof(rd_radio_t));
        memcpy(ro->list[i].mac, mac, 6);
        ro->list[i].rssi = (int8_t)rssi;
    }
    rd_radio_t *r = &ro->list[i];
    r->channel = (uint8_t)channel;
    r->rssi = (int8_t)((r->rssi * 3 + rssi) / 4);
    r->last = now;
    uint32_t key = fnv((const uint8_t *)name, (int)strlen(name)) | 1;
    int slot = 0;
    while (slot < RD_FAKE_SLOTS && r->key[slot] != key) slot++;
    if (slot == RD_FAKE_SLOTS) {
        /* An empty slot, or the name heard longest ago. */
        slot = 0;
        for (int k = 0; k < RD_FAKE_SLOTS; k++) {
            if (!r->key[k]) { slot = k; break; }
            if ((int32_t)(r->at[k] - r->at[slot]) < 0) slot = k;
        }
        r->key[slot] = key;
        if (slot < RD_FAKE_MANY) snprintf(r->name[slot], sizeof(r->name[slot]), "%.20s", name);
    }
    r->at[slot] = now;
    bool before = rd_radio_caught(r);
    int cur = names_in_window(r, now);
    if (cur > r->most) r->most = (uint8_t)cur;
    return rd_radio_caught(r) && !before;
}

void rd_roster_tidy(rd_roster_t *ro, uint32_t now)
{
    for (int i = 0; i < ro->count;) {
        uint32_t keep = rd_radio_caught(&ro->list[i]) ? FAKE_REMEMBER : FAKE_QUIET;
        if (now - ro->list[i].last > keep) ro->list[i] = ro->list[--ro->count];
        else i++;
    }
}

/* ---- network grades ---- */
char rd_grade(int auth, bool wps, const char **why)
{
    const char *w = "Security type unknown";
    char g = 'C';
    switch (auth) {
    case 0:  g = 'F'; w = "Open: not encrypted"; break;
    case 1:  g = 'F'; w = "WEP: broken in minutes"; break;
    case 2: case 16: g = 'D'; w = "WPA only: outdated"; break;
    case 4:  g = 'C'; w = "Still accepts old WPA"; break;
    case 8:  g = 'C'; w = "WAPI: rarely updated"; break;
    default:
        if (wps && (auth == 3 || auth == 7)) { g = 'C'; w = "WPS on: guessable PIN"; break; }
        switch (auth) {
        case 3:  g = 'B'; w = "WPA2, fairly safe"; break;
        case 7:  g = 'B'; w = "WPA3, also takes WPA2"; break;
        case 5:  g = 'B'; w = "WPA2 Enterprise"; break;
        case 15: g = 'B'; w = "WPA2/WPA3 Enterprise"; break;
        case 9:  g = 'B'; w = "Encrypted, no password"; break;
        case 6: case 11: case 12: g = 'A'; w = "WPA3"; break;
        case 10: case 14: g = 'A'; w = "WPA3 Enterprise"; break;
        case 13: g = 'A'; w = "DPP: keyed per device"; break;
        default: break;
        }
    }
    if (why) *why = w;
    return g;
}

/* ---- deauthentication / disassociation ---- */
bool rd_kick(const uint8_t *f, int n, rd_kick_t *k)
{
    if (n < 26 || (f[0] != 0xC0 && f[0] != 0xA0)) return false;
    memcpy(k->to, f + 4, 6); memcpy(k->from, f + 10, 6); memcpy(k->bssid, f + 16, 6);
    k->reason = (f[1] & 0x40) ? 0 : (uint16_t)(f[24] | (f[25] << 8));   /* 802.11w: reason is encrypted */
    k->disassoc = (f[0] == 0xA0);
    return true;
}

const char *rd_reason_text(uint16_t r)
{
    switch (r) {
    case 0:  return "PROTECTED";
    case 1:  return "UNSPECIFIED";
    case 2:  return "AUTH EXPIRED";
    case 3:  return "LEAVING";
    case 4:  return "INACTIVE";
    case 5:  return "AP FULL";
    case 6:  return "NOT AUTHED";
    case 7:  return "NOT ASSOCIATED";
    case 8:  return "LEFT BSS";
    case 15: return "HANDSHAKE TIMEOUT";
    case 23: return "802.1X FAILED";
    default: return "OTHER";
    }
}

/* ---- Home Guard ---- */
int rd_home_find(const rd_home_t *h, const uint8_t mac[6])
{
    for (int i = 0; i < h->count; i++) if (!memcmp(h->radio[i].mac, mac, 6)) return i;
    return -1;
}

rd_sight_t rd_home_judge(const rd_home_t *h, const char *name, const uint8_t mac[6], int auth, bool wps)
{
    if (!h->name[0] || strcmp(h->name, name)) return RD_SIGHT_OTHER;
    int i = rd_home_find(h, mac);
    if (i < 0) return RD_SIGHT_STRANGER;
    if (rd_grade(auth, false, NULL) > rd_grade(h->radio[i].auth, false, NULL)) return RD_SIGHT_WEAKER;
    return (wps && !h->radio[i].wps) ? RD_SIGHT_WPS : RD_SIGHT_FINE;
}

void rd_home_trust(rd_home_t *h, const uint8_t mac[6], int auth, bool wps)
{
    int i = rd_home_find(h, mac);
    if (i < 0) {
        if (h->count == RD_HOME_RADIOS) {
            memmove(h->radio, h->radio + 1, (RD_HOME_RADIOS - 1) * sizeof(rd_trusted_t));
            h->count--;
        }
        i = h->count++;
    }
    memcpy(h->radio[i].mac, mac, 6);
    h->radio[i].auth = (uint8_t)auth;
    h->radio[i].wps = wps ? 1 : 0;
}

/* ---- 802.15.4 ---- */
bool rd_mesh154(const uint8_t *f, int n, rd_mesh_t *m)
{
    if (n < 5) return false;
    int fcf = f[0] | (f[1] << 8), type = fcf & 7, dst = (fcf >> 10) & 3, src = (fcf >> 14) & 3;
    if (type == 2 || type > 3) return false;          /* acks and reserved types name no network */
    int at = 3;
    uint16_t pan = 0xFFFF, source = 0xFFFF;
    if (dst) {
        if (at + 2 > n) return false;
        pan = (uint16_t)(f[at] | (f[at + 1] << 8));
        at += 2 + (dst == 3 ? 8 : 2);
    }
    if (src) {
        if (!(fcf & 0x40)) {                          /* no PAN ID compression: own source PAN */
            if (at + 2 > n) return false;
            pan = (uint16_t)(f[at] | (f[at + 1] << 8));
            at += 2;
        }
        if (src == 2 && at + 2 <= n) source = (uint16_t)(f[at] | (f[at + 1] << 8));
    }
    if (pan == 0xFFFF) return false;
    m->pan = pan; m->source = source; m->thread = (fcf & 8) != 0;
    return true;
}
