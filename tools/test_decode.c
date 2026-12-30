/* Host unit test for main/rf_decode.c and main/oui_makers.c:
 *   cc -O2 -Wall -Werror -Imain tools/test_decode.c main/rf_decode.c main/oui_makers.c -lm -o /tmp/td && /tmp/td */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "rf_decode.h"
#include "oui_makers.h"

static int fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fail++; } } while (0)

static rd_drone_t g_d;
static int g_msgs;
static void on_msg(const uint8_t *m, void *ctx) { (void)ctx; rd_remote_id(&g_d, m); g_msgs++; }

static void put32(uint8_t *p, int32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)((uint32_t)v >> (8 * i)); }

int main(void)
{
    /* --- maker names --- */
    const uint8_t pi[3] = { 0xB8, 0x27, 0xEB }, esp[3] = { 0x24, 0x0A, 0xC4 }, rnd[3] = { 0x5A, 0x11, 0x22 };
    CHECK(oui_maker(pi) && strstr(oui_maker(pi), "Raspberry"));
    CHECK(oui_maker(esp) && strstr(oui_maker(esp), "Espressif"));
    CHECK(oui_maker(rnd) == NULL);                         /* private bit set */
    const uint8_t pi_la[3] = { 0xBA, 0x27, 0xEB };
    CHECK(oui_maker_radio(pi_la) && strstr(oui_maker_radio(pi_la), "Raspberry"));

    /* --- trackers --- */
    const char *name = NULL; bool away = false;
    uint8_t airtag[] = { 0x1E, 0xFF, 0x4C, 0x00, 0x12, 0x19, 0x10, 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24 };
    CHECK(rd_tracker(airtag, sizeof(airtag), &name, &away) == RD_TAG_APPLE && !strcmp(name, "AirTag") && away);
    uint8_t iphone[] = { 0x07, 0xFF, 0x4C, 0x00, 0x12, 0x02, 0x00, 0x01 };
    CHECK(rd_tracker(iphone, sizeof(iphone), &name, &away) == RD_TAG_NONE);   /* nearby-owner form */
    uint8_t chipolo[] = { 0x03, 0x03, 0x33, 0xFE, 0x05, 0x16, 0x33, 0xFE, 0x01, 0x02 };
    CHECK(rd_tracker(chipolo, sizeof(chipolo), &name, &away) == RD_TAG_CHIPOLO);
    uint8_t eddy[] = { 0x05, 0x16, 0xAA, 0xFE, 0x10, 0x00 };
    CHECK(rd_tracker(eddy, sizeof(eddy), &name, &away) == RD_TAG_NONE);       /* plain Eddystone URL */

    /* --- Remote ID over Bluetooth 4: one Location message --- */
    uint8_t adv[31] = { 0x1E, 0x16, 0xFA, 0xFF, 0x0D, 0x00 };
    uint8_t *m = adv + 6;
    m[0] = 0x12;                     /* type 1 (location), version 2 */
    m[1] = (2 << 4);                 /* airborne */
    m[2] = 90; m[3] = 40;            /* heading 90, speed 10 m/s */
    put32(m + 5, 515000000); put32(m + 9, -1200000);
    m[15] = (uint8_t)2400; m[16] = (uint8_t)(2400 >> 8);   /* geodetic alt 200 m */
    m[17] = (uint8_t)2240; m[18] = (uint8_t)(2240 >> 8);   /* height 120 m */
    rd_drone_clear(&g_d); g_msgs = 0;
    CHECK(rd_ble_remote_id(adv, sizeof(adv), on_msg, NULL) == 1);
    CHECK(g_d.airborne && g_d.located && fabs(g_d.lat - 51.5) < 1e-6 && fabs(g_d.lon + 0.12) < 1e-6);
    CHECK(fabsf(g_d.speed - 10.0f) < 0.01f && fabsf(g_d.alt - 200.0f) < 0.01f && fabsf(g_d.height - 120.0f) < 0.01f);

    /* --- Remote ID over Wi-Fi beacon: a pack with Basic ID + Self ID --- */
    uint8_t f[160] = { 0x80 };
    int n = 36;
    f[n++] = 0; f[n++] = 3; f[n++] = 'U'; f[n++] = 'A'; f[n++] = 'V';
    f[n++] = 0xDD; f[n++] = (uint8_t)(5 + 3 + 2 * RD_RID_SIZE);
    f[n++] = 0xFA; f[n++] = 0x0B; f[n++] = 0xBC; f[n++] = 0x0D; f[n++] = 0x01;   /* OUI, type, counter */
    f[n++] = 0xF2; f[n++] = RD_RID_SIZE; f[n++] = 2;                             /* pack header */
    uint8_t *b = f + n; memset(b, 0, 2 * RD_RID_SIZE);
    b[0] = 0x02; b[1] = 0x12; memcpy(b + 2, "1581F5FHC23", 11);
    b[RD_RID_SIZE] = 0x32; memcpy(b + RD_RID_SIZE + 2, "Survey flight", 13);
    n += 2 * RD_RID_SIZE;
    rd_drone_clear(&g_d); g_msgs = 0;
    CHECK(rd_wifi_remote_id(f, n, on_msg, NULL) == 2);
    CHECK(!strcmp(g_d.id, "1581F5FHC23") && !strcmp(g_d.text, "Survey flight"));

    /* --- network name in a beacon --- */
    uint8_t mac[6]; char ssid[33];
    f[16] = 0xAA; f[21] = 0x55;
    CHECK(rd_announce(f, n, mac, ssid) && !strcmp(ssid, "UAV") && mac[0] == 0xAA && mac[5] == 0x55);

    /* --- camera signs --- */
    uint8_t cf[64] = { 0x80 };
    cf[36] = 0; cf[37] = 12; memcpy(cf + 38, "Flock-A1B2C3", 12);
    CHECK(rd_camera_frame(cf, 50) == RD_SIGN_NAME);
    memcpy(cf + 38, "Flock-A1B2CZ", 12);
    CHECK(rd_camera_frame(cf, 50) == RD_SIGN_NONE);
    uint8_t batt[] = { 0x0F, 0x09, 'F','S',' ','E','x','t',' ','B','a','t','t','e','r','y' };
    CHECK(rd_camera_advert(batt, sizeof(batt)) == RD_SIGN_BATTERY);
    uint8_t raven[] = { 0x03, 0x03, 0x00, 0x32 };
    CHECK(rd_camera_advert(raven, sizeof(raven)) == RD_SIGN_RAVEN);

    /* --- fake access point: one radio, three names in a minute --- */
    static rd_roster_t ro;
    const uint8_t evil[6] = { 0x02, 0x13, 0x37, 0, 0, 1 }, honest[6] = { 0x00, 0x11, 0x22, 0, 0, 2 };
    CHECK(!rd_roster_hear(&ro, honest, "Home", 6, -50, 1000));
    CHECK(!rd_roster_hear(&ro, honest, "Home", 6, -50, 2000));
    CHECK(!rd_roster_hear(&ro, evil, "Starbucks", 1, -60, 1000));
    CHECK(!rd_roster_hear(&ro, evil, "attwifi", 1, -60, 5000));
    CHECK(rd_roster_hear(&ro, evil, "xfinitywifi", 1, -60, 9000));
    CHECK(!rd_roster_hear(&ro, evil, "Hotel", 1, -60, 9500));          /* already caught */
    CHECK(ro.count == 2 && rd_radio_caught(&ro.list[1]) && !strcmp(ro.list[1].name[0], "Starbucks"));
    rd_roster_tidy(&ro, 9000 + 100000);
    CHECK(ro.count == 1);                                               /* honest one forgotten */

    /* --- network grades --- */
    const char *why = NULL;
    CHECK(rd_grade(0, false, &why) == 'F' && !strcmp(why, "Open: not encrypted"));
    CHECK(rd_grade(2, false, NULL) == 'D');
    CHECK(rd_grade(4, false, NULL) == 'C');
    CHECK(rd_grade(3, false, NULL) == 'B' && rd_grade(3, true, &why) == 'C' && !strcmp(why, "WPS on: guessable PIN"));
    CHECK(rd_grade(6, true, NULL) == 'A');                              /* WPS does not hurt WPA3-only */
    CHECK(rd_grade(7, false, NULL) == 'B');

    /* --- deauth frame --- */
    uint8_t da[26] = { 0xC0, 0x00 };
    memset(da + 4, 0x11, 6); memset(da + 10, 0x22, 6); memset(da + 16, 0x33, 6); da[24] = 7;
    rd_kick_t k;
    CHECK(rd_kick(da, 26, &k) && k.reason == 7 && !k.disassoc && k.to[0] == 0x11 && k.bssid[5] == 0x33);
    da[1] = 0x40;
    CHECK(rd_kick(da, 26, &k) && k.reason == 0);                        /* protected (802.11w) */
    da[0] = 0x80;
    CHECK(!rd_kick(da, 26, &k));

    /* --- Home Guard --- */
    static rd_home_t home;
    const uint8_t r1[6] = { 0xA0, 0, 0, 0, 0, 1 }, r2[6] = { 0xA0, 0, 0, 0, 0, 2 }, rx[6] = { 0xEE, 0, 0, 0, 0, 9 };
    snprintf(home.name, sizeof(home.name), "Casa");
    rd_home_trust(&home, r1, 3, false);
    rd_home_trust(&home, r2, 3, false);
    CHECK(home.count == 2);
    CHECK(rd_home_judge(&home, "Other", rx, 0, false) == RD_SIGHT_OTHER);
    CHECK(rd_home_judge(&home, "Casa", r1, 3, false) == RD_SIGHT_FINE);
    CHECK(rd_home_judge(&home, "Casa", rx, 3, false) == RD_SIGHT_STRANGER);
    CHECK(rd_home_judge(&home, "Casa", r2, 0, false) == RD_SIGHT_WEAKER);
    CHECK(rd_home_judge(&home, "Casa", r2, 3, true) == RD_SIGHT_WPS);
    CHECK(rd_home_judge(&home, "Casa", r2, 6, false) == RD_SIGHT_FINE);  /* stronger is fine */
    rd_home_trust(&home, r2, 3, true);
    CHECK(home.count == 2 && rd_home_judge(&home, "Casa", r2, 3, true) == RD_SIGHT_FINE);
    for (int i = 0; i < 10; i++) { uint8_t m2[6] = { 0xB0, 0, 0, 0, 0, (uint8_t)i }; rd_home_trust(&home, m2, 3, false); }
    CHECK(home.count == RD_HOME_RADIOS && rd_home_find(&home, r1) < 0);  /* oldest made room */

    /* --- 802.15.4 networks --- */
    rd_mesh_t mz;
    const uint8_t zb[] = { 0x41, 0x88, 0x01, 0x34, 0x12, 0xFF, 0xFF, 0x00, 0x00 };   /* data, short dst/src, PAN 0x1234 compressed */
    CHECK(rd_mesh154(zb, sizeof(zb), &mz) && mz.pan == 0x1234 && mz.source == 0x0000 && !mz.thread);
    const uint8_t th[] = { 0x49, 0x88, 0x05, 0xCD, 0xAB, 0xFF, 0xFF, 0x01, 0x6C };   /* same, security bit set */
    CHECK(rd_mesh154(th, sizeof(th), &mz) && mz.pan == 0xABCD && mz.source == 0x6C01 && mz.thread);
    const uint8_t ack[] = { 0x02, 0x00, 0x07, 0x00, 0x00 };
    CHECK(!rd_mesh154(ack, sizeof(ack), &mz));
    const uint8_t bcn_req[] = { 0x03, 0x08, 0x09, 0xFF, 0xFF, 0xFF, 0xFF, 0x07 };    /* broadcast PAN: no network */
    CHECK(!rd_mesh154(bcn_req, sizeof(bcn_req), &mz));

    if (fail) { printf("%d decode test(s) FAILED\n", fail); return 1; }
    printf("decode tests passed\n");
    return 0;
}
