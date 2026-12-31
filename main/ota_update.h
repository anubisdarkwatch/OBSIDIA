#pragma once
/* Over-the-air updates pulled from the OBSIDIA GitHub Pages site.
 * The device joins the home Wi-Fi saved from the web console, reads
 * firmware/scalewatch-<board>-app.json and, when that version is newer,
 * writes firmware/scalewatch-<board>-app.bin into the other app slot. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    OTA_IDLE = 0,
    OTA_NO_WIFI,        /* no home Wi-Fi saved yet */
    OTA_CONNECTING,
    OTA_CHECKING,
    OTA_UP_TO_DATE,
    OTA_AVAILABLE,      /* newer version found: install it next */
    OTA_DOWNLOADING,
    OTA_DONE,           /* restarting into the new version */
    OTA_FAILED,
} ota_phase_t;

typedef struct {
    ota_phase_t phase;
    uint8_t     pct;            /* download progress, 0-100 */
    char        latest[16];     /* version on the site, once checked */
    char        msg[48];        /* plain-words status or reason it failed */
} ota_status_t;

void        ota_update_init(void);
const char *ota_update_version(void);          /* running version, e.g. "2.4.0" */
void        ota_update_get(ota_status_t *out);
bool        ota_update_busy(void);
bool        ota_update_has_wifi(void);
void        ota_update_wifi_name(char *out, size_t n);
bool        ota_update_set_wifi(const char *ssid, const char *pass);   /* saved in NVS */
void        ota_update_check(void);            /* look only */
void        ota_update_install(void);          /* look, then install if newer */
void        ota_update_mark_good(void);        /* call once the new version has run a while */
