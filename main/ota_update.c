/* Over-the-air updates from the OBSIDIA GitHub Pages site (see ota_update.h). */
#include "ota_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boards/board_hal.h"
#include "rf_scales.h"

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

static const char *TAG = "OTA";

/* Where releases live. A fork changes this to its own Pages site. */
#define OTA_BASE_URL "https://anubisdarkwatch.github.io/OBSIDIA/firmware/"

#if defined(CONFIG_SCALES_BOARD_TDONGLE_C5)
#define OTA_SLUG "tdongle-c5"
#elif defined(CONFIG_SCALES_BOARD_STICKS3)
#define OTA_SLUG "sticks3"
#elif defined(CONFIG_SCALES_BOARD_CYD)
#define OTA_SLUG "cyd"
#elif defined(CONFIG_SCALES_BOARD_CYD32)
#define OTA_SLUG "cyd-32"
#elif defined(CONFIG_SCALES_BOARD_TDECK)
#define OTA_SLUG "tdeck"
#elif defined(CONFIG_SCALES_BOARD_NM_CYD_C5)
#define OTA_SLUG "nm-cyd-c5"
#else
#define OTA_SLUG "unknown"
#endif

#define NVS_NS        "anubis_sos"
#define BIT_GOT_IP    BIT0
#define BIT_GAVE_UP   BIT1
#define CONNECT_MS    20000
#define MAX_RETRIES   4

static SemaphoreHandle_t  s_mtx;
static EventGroupHandle_t s_ev;
static ota_status_t       s_st;
static volatile bool      s_busy = false;
static volatile bool      s_want_install = false;
static int                s_retries = 0;
static bool               s_handlers = false;

/* ---- status ---------------------------------------------------------------- */
static void set_status(ota_phase_t ph, uint8_t pct, const char *msg)
{
    if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(50)) != pdTRUE) return;
    s_st.phase = ph;
    s_st.pct = pct;
    if (msg) snprintf(s_st.msg, sizeof(s_st.msg), "%s", msg);
    xSemaphoreGive(s_mtx);
}

void ota_update_get(ota_status_t *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!s_mtx || xSemaphoreTake(s_mtx, pdMS_TO_TICKS(30)) != pdTRUE) return;
    *out = s_st;
    xSemaphoreGive(s_mtx);
}

bool ota_update_busy(void) { return s_busy; }

const char *ota_update_version(void)
{
    return esp_app_get_description()->version;
}

/* ---- saved home Wi-Fi ------------------------------------------------------ */
static bool load_wifi(char ssid[33], char pass[65])
{
    nvs_handle_t h;
    ssid[0] = pass[0] = '\0';
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return false;
    size_t ls = 33, lp = 65;
    bool ok = nvs_get_str(h, "sta_ssid", ssid, &ls) == ESP_OK && ssid[0];
    if (ok && nvs_get_str(h, "sta_pass", pass, &lp) != ESP_OK) pass[0] = '\0';
    nvs_close(h);
    return ok;
}

bool ota_update_has_wifi(void)
{
    char s[33], p[65];
    return load_wifi(s, p);
}

void ota_update_wifi_name(char *out, size_t n)
{
    char s[33], p[65];
    if (!out || !n) return;
    if (load_wifi(s, p)) snprintf(out, n, "%s", s);
    else out[0] = '\0';
    memset(p, 0, sizeof(p));
}

bool ota_update_set_wifi(const char *ssid, const char *pass)
{
    if (!ssid) return false;
    size_t ls = strlen(ssid), lp = pass ? strlen(pass) : 0;
    if (ls > 32 || lp > 64 || (lp > 0 && lp < 8)) return false;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t e;
    if (ls == 0) {                                  /* empty name forgets the network */
        nvs_erase_key(h, "sta_ssid");
        nvs_erase_key(h, "sta_pass");
        e = ESP_OK;
    } else {
        e = nvs_set_str(h, "sta_ssid", ssid);
        if (e == ESP_OK) e = nvs_set_str(h, "sta_pass", pass ? pass : "");
    }
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e == ESP_OK && !s_busy) set_status(ls ? OTA_IDLE : OTA_NO_WIFI, 0, ls ? "HOME WI-FI SAVED" : "HOME WI-FI FORGOTTEN");
    return e == ESP_OK;
}

/* ---- joining the home Wi-Fi ------------------------------------------------ */
static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)data;
    if (!s_busy) return;                            /* the RF engine owns the radio otherwise */
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (++s_retries <= MAX_RETRIES) esp_wifi_connect();
        else xEventGroupSetBits(s_ev, BIT_GAVE_UP);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(s_ev, BIT_GOT_IP);
    }
}

static void leave_home(void)
{
    s_retries = MAX_RETRIES + 1;                    /* no reconnect from the event handler */
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(100));
    rf_scales_radio_return();
}

static bool join_home(void)
{
    char ssid[33], pass[65];
    if (!load_wifi(ssid, pass)) { set_status(OTA_NO_WIFI, 0, "SET HOME WI-FI IN THE WEB CONSOLE"); return false; }
    set_status(OTA_CONNECTING, 0, "JOINING HOME WI-FI");
    if (!rf_scales_radio_borrow(5000)) { set_status(OTA_FAILED, 0, "RADIO BUSY, TRY AGAIN"); return false; }

    wifi_config_t wc;
    memset(&wc, 0, sizeof(wc));
    memcpy(wc.sta.ssid, ssid, strlen(ssid));
    memcpy(wc.sta.password, pass, strlen(pass));
    memset(pass, 0, sizeof(pass));
    wc.sta.threshold.authmode = wc.sta.password[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    wc.sta.pmf_cfg.capable = true;
    wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wc.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    memset(&wc, 0, sizeof(wc));

    s_retries = 0;
    xEventGroupClearBits(s_ev, BIT_GOT_IP | BIT_GAVE_UP);
    esp_wifi_connect();
    EventBits_t b = xEventGroupWaitBits(s_ev, BIT_GOT_IP | BIT_GAVE_UP, pdFALSE, pdFALSE, pdMS_TO_TICKS(CONNECT_MS));
    if (b & BIT_GOT_IP) return true;
    leave_home();
    set_status(OTA_FAILED, 0, "COULD NOT JOIN HOME WI-FI");
    return false;
}

/* ---- version file ---------------------------------------------------------- */
static int ver_cmp(const char *a, const char *b)
{
    int x[3] = { 0 }, y[3] = { 0 };
    sscanf(a, "%d.%d.%d", &x[0], &x[1], &x[2]);
    sscanf(b, "%d.%d.%d", &y[0], &y[1], &y[2]);
    for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

/* Reads {"version":"x.y.z", ...} for this board. */
static bool fetch_latest(char out[16])
{
    esp_http_client_config_t cfg = {
        .url = OTA_BASE_URL "scalewatch-" OTA_SLUG "-app.json",
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
        .buffer_size = 1024,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return false;
    bool ok = false;
    char body[256] = { 0 };
    if (esp_http_client_open(c, 0) == ESP_OK) {
        esp_http_client_fetch_headers(c);
        int st = esp_http_client_get_status_code(c);
        int n = 0, r;
        while (n < (int)sizeof(body) - 1 && (r = esp_http_client_read(c, body + n, sizeof(body) - 1 - n)) > 0) n += r;
        body[n] = '\0';
        const char *v = strstr(body, "\"version\"");
        if (st == 200 && v && (v = strchr(v + 9, '"'))) {
            v++;
            int i = 0;
            while (v[i] && v[i] != '"' && i < 15) { out[i] = v[i]; i++; }
            out[i] = '\0';
            ok = i > 0;
        }
        ESP_LOGI(TAG, "version file: HTTP %d, latest %s", st, ok ? out : "?");
    }
    esp_http_client_cleanup(c);
    return ok;
}

/* ---- download -------------------------------------------------------------- */
static bool download_and_switch(void)
{
    esp_http_client_config_t http = {
        .url = OTA_BASE_URL "scalewatch-" OTA_SLUG "-app.bin",
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .keep_alive_enable = true,
        .buffer_size = 2048,
    };
    esp_https_ota_config_t oc = { .http_config = &http };
    esp_https_ota_handle_t h = NULL;
    set_status(OTA_DOWNLOADING, 0, "DOWNLOADING");
    if (esp_https_ota_begin(&oc, &h) != ESP_OK) { set_status(OTA_FAILED, 0, "DOWNLOAD DID NOT START"); return false; }

    esp_app_desc_t nd;
    if (esp_https_ota_get_img_desc(h, &nd) != ESP_OK ||
        strncmp(nd.project_name, esp_app_get_description()->project_name, sizeof(nd.project_name)) != 0) {
        esp_https_ota_abort(h);
        set_status(OTA_FAILED, 0, "WRONG FILE ON THE SITE");
        return false;
    }
    int total = esp_https_ota_get_image_size(h);
    esp_err_t e;
    while ((e = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        int got = esp_https_ota_get_image_len_read(h);
        if (total > 0) set_status(OTA_DOWNLOADING, (uint8_t)((int64_t)got * 100 / total), NULL);
    }
    if (e != ESP_OK || !esp_https_ota_is_complete_data_received(h)) {
        esp_https_ota_abort(h);
        set_status(OTA_FAILED, 0, "DOWNLOAD CUT OFF");
        return false;
    }
    if (esp_https_ota_finish(h) != ESP_OK) { set_status(OTA_FAILED, 0, "FILE FAILED ITS CHECK"); return false; }
    set_status(OTA_DONE, 100, "RESTARTING INTO THE NEW VERSION");
    return true;
}

/* ---- worker ---------------------------------------------------------------- */
static void ota_task(void *arg)
{
    (void)arg;
    bool install = s_want_install;
    if (join_home()) {
        char latest[16] = { 0 };
        set_status(OTA_CHECKING, 0, "CHECKING FOR AN UPDATE");
        if (!fetch_latest(latest)) {
            set_status(OTA_FAILED, 0, "COULD NOT REACH THE UPDATE SITE");
        } else {
            if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(50)) == pdTRUE) {
                snprintf(s_st.latest, sizeof(s_st.latest), "%s", latest);
                xSemaphoreGive(s_mtx);
            }
            if (ver_cmp(latest, ota_update_version()) <= 0) {
                set_status(OTA_UP_TO_DATE, 0, "YOU HAVE THE LATEST VERSION");
            } else if (!install) {
                char m[48];
                snprintf(m, sizeof(m), "VERSION %s IS READY TO INSTALL", latest);
                set_status(OTA_AVAILABLE, 0, m);
            } else if (download_and_switch()) {
                vTaskDelay(pdMS_TO_TICKS(1500));
                esp_restart();
            }
        }
        leave_home();
    }
    s_busy = false;
    vTaskDelete(NULL);
}

static void start(bool install)
{
    if (s_busy || !s_mtx) return;
    s_busy = true;
    s_want_install = install;
    if (xTaskCreate(ota_task, "obs_ota", 8192, NULL, 4, NULL) != pdPASS) {
        s_busy = false;
        set_status(OTA_FAILED, 0, "OUT OF MEMORY");
    }
}

void ota_update_check(void)   { start(false); }
void ota_update_install(void) { start(true); }

void ota_update_mark_good(void)
{
    const esp_partition_t *p = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (p && esp_ota_get_state_partition(p, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "new version %s marked good", ota_update_version());
    }
}

void ota_update_init(void)
{
    s_mtx = xSemaphoreCreateMutex();
    s_ev = xEventGroupCreate();
    s_st.phase = ota_update_has_wifi() ? OTA_IDLE : OTA_NO_WIFI;
    snprintf(s_st.msg, sizeof(s_st.msg), "%s", s_st.phase == OTA_NO_WIFI ? "SET HOME WI-FI IN THE WEB CONSOLE" : "");
    if (!s_handlers) {
        esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_event, NULL);
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
        s_handlers = true;
    }
    ESP_LOGI(TAG, "running %s on %s, updates from " OTA_BASE_URL, ota_update_version(), OTA_SLUG);
}
