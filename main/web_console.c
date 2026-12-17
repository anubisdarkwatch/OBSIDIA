#include "web_console.h"
#include "boards/board_hal.h"
#include "freq_engine.h"
#include "gfx_engine.h"
#include "rf_scales.h"
#include "scales_cfg.h"
#include "scales_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

static const char *TAG = "WEB_OS";

static const char HTML_PAGE[] =
"<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>ANUBIS // SCALEWATCH Command Deck</title>"
"<style>"
":root{--bg:#070103;--c:#13050a;--b:#4a0d1b;--red:#ff1133;--glow:#ff4466;--gold:#e2aa24;--cyan:#00d4ff;--vio:#a030ff;--ok:#00e676;--txt:#f0e6e8;--ash:#9a7e85}"
"*{box-sizing:border-box}body{margin:0;background:radial-gradient(circle at 50% 0,#25050d,var(--bg) 65%);color:var(--txt);font:13px/1.45 ui-monospace,Consolas,monospace;padding:12px}"
".w{max-width:960px;margin:0 auto}.hdr{display:flex;justify-content:space-between;align-items:center;border-bottom:1px solid var(--red);padding-bottom:8px;margin-bottom:12px}"
".br{font-size:17px;font-weight:900;letter-spacing:.18em;color:var(--glow)}.sub{color:var(--gold);font-size:11px;letter-spacing:.14em}"
".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:10px;margin-bottom:12px}"
".card{background:var(--c);border:1px solid var(--b);padding:12px;border-radius:5px}"
".card.blue{border-color:#007799}.card.freq{border-color:#7020bb}.card.red{border-color:#990a22}"
".k{color:var(--ash);font-size:10px;letter-spacing:.14em;text-transform:uppercase}.v{font-size:24px;font-weight:800;margin:2px 0}"
".btns{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px}"
"button{background:#1d060c;color:var(--txt);border:1px solid var(--b);padding:6px 10px;font:inherit;font-size:11px;cursor:pointer;border-radius:3px}"
"button:hover{border-color:var(--gold);color:var(--gold)}"
"</style></head><body><div class='w'>"
"<div class='hdr'><div><div class='br'>ANUBIS // SCALEWATCH</div>"
"<div class='sub'>BLUE MA'AT &middot; MUSIC MERET &middot; RED DUAT</div></div>"
"<div id='bd' class='sub'>CONNECTED</div></div>"
"<div class='grid'>"
"<div class='card blue'><div class='k'>MA'AT Blue Team</div><div id='sc' class='v' style='color:var(--cyan)'>00</div><div id='rf' class='k'>2G:0 5G:0 BLE:0</div></div>"
"<div class='card freq'><div class='k'>MERET Musical Scales</div><div id='fq' class='v' style='color:var(--gold)'>128 BPM 8A</div><div id='fqs' class='k'>TAP/REF</div></div>"
"<div class='card red'><div class='k'>DUAT Red Lab</div><div id='du' class='v' style='color:var(--glow)'>0 OPEN</div><div id='dus' class='k'>PROBES:0</div></div>"
"</div>"
"<div class='grid'>"
"<div class='card freq'><div class='k'>DJ Phone-Mic Bridge &amp; TrackID</div>"
"<div class='btns'><button id='micBtn' onclick='toggleMic()'>STREAM PHONE MIC -&gt; BOARD</button>"
"<button onclick=\"cmd('tap=1')\">TAP TEMPO</button><button onclick=\"cmd('key=1')\">KEY +</button>"
"<button onclick=\"cmd('tag=1')\">TAG TRACKID</button></div></div>"
"<div class='card'><div class='k'>Screen &amp; Pillar Remote</div>"
"<div class='btns'><button onclick=\"cmd('scr=0')\">HOME</button><button onclick=\"cmd('scr=1')\">MA'AT RADAR</button>"
"<button onclick=\"cmd('scr=2')\">SPEC+CSI</button><button onclick=\"cmd('scr=3')\">MERET WHEEL</button>"
"<button onclick=\"cmd('scr=4')\">DUAT LAB</button><button onclick=\"cmd('scr=5')\">SYSTEM</button>"
"<button onclick=\"cmd('sim=next')\">CYCLE SIM</button><button onclick=\"cmd('scan=1')\">SCAN 2G+5G</button>"
"<button onclick=\"cmd('flip=1')\">FLIP 180</button></div></div>"
"</div></div><script>"
"async function cmd(q){await fetch('/api/cmd?'+q);poll();}"
"let micOn=false,ac,an,buf,tm;"
"async function toggleMic(){if(micOn){micOn=false;clearInterval(tm);document.getElementById('micBtn').textContent='STREAM PHONE MIC -> BOARD';return;}"
"try{const st=await navigator.mediaDevices.getUserMedia({audio:true});ac=new AudioContext();const src=ac.createMediaStreamSource(st);"
"an=ac.createAnalyser();an.fftSize=512;src.connect(an);buf=new Uint8Array(an.frequencyBinCount);micOn=true;"
"document.getElementById('micBtn').textContent='STOP PHONE MIC STREAM';"
"tm=setInterval(()=>{an.getByteFrequencyData(buf);let eq=[];for(let i=0;i<12;i++){let v=Math.round(buf[i*4+2]*100/255);eq.push(v);}"
"let eng=Math.round((eq[0]+eq[1]+eq[2])/3);fetch('/api/audio?e='+eng+'&s='+eng+'&eq='+eq.join(','));},180);}catch(e){alert('Mic needs HTTPS or localhost; Tap/Key works anywhere!');}}"
"async function poll(){try{const d=await (await fetch('/api/state')).json();"
"document.getElementById('bd').textContent=d.board+' // '+d.aura;"
"document.getElementById('sc').textContent=String(d.score).padStart(2,'0');"
"document.getElementById('rf').textContent='2G:'+d.ap2+' 5G:'+d.ap5+' BLE:'+d.ble+' TW:'+d.tw;"
"document.getElementById('fq').textContent=(d.bpm/10).toFixed(0)+' BPM '+d.cam+' ('+d.key+')';"
"document.getElementById('fqs').textContent=d.fsrc+' | '+d.phr+' | TAGS:'+d.tags;"
"document.getElementById('du').textContent=d.open+' OPEN';"
"document.getElementById('dus').textContent='PROBES:'+d.prb+' | LAB:'+(d.lab?'TX':'OFF');"
"}catch(e){}}poll();setInterval(poll,1200);"
"</script></body></html>";

static esp_err_t h_root(httpd_req_t *r)
{
    httpd_resp_set_type(r, "text/html");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_send(r, HTML_PAGE, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t h_404(httpd_req_t *r, httpd_err_code_t e)
{
    (void)e;
    httpd_resp_set_status(r, "302 Temporary Redirect");
    httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
    return httpd_resp_send(r, "Redirecting to ANUBIS // SCALEWATCH", HTTPD_RESP_USE_STRLEN);
}

static esp_err_t h_state(httpd_req_t *r)
{
    static rf_state_t rf;
    static freq_state_t fq;
    rf_scales_get_state(&rf);
    freq_engine_get_state(&fq);

    char buf[512];
    int n = snprintf(buf, sizeof(buf),
        "{\"board\":\"%s\",\"aura\":\"%s\",\"score\":%u,\"ap2\":%u,\"ap5\":%u,\"ble\":%u,"
        "\"tw\":%u,\"open\":%u,\"prb\":%u,\"lab\":%u,\"bpm\":%u,\"cam\":\"%s\",\"key\":\"%s\","
        "\"fsrc\":\"%s\",\"phr\":\"%s\",\"tags\":%u}",
        BOARD_NAME, scales_aura_name(g_cfg.aura_mode), rf.threat_score, rf.ap_2g, rf.ap_5g,
        rf.ble_total, rf.twin_anom, rf.ap_open, rf.probe_count, rf.beacon_lab_active ? 1 : 0,
        fq.bpm_x10, freq_camelot_code(fq.camelot_idx), freq_key_name(fq.camelot_idx),
        freq_source_name(fq.source), freq_phrase_name(fq.phrase), fq.tag_count);
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_send(r, buf, n);
}

static esp_err_t h_cmd(httpd_req_t *r)
{
    char q[128] = {0}, v[32] = {0};
    if (httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK) {
        if (httpd_query_key_value(q, "scr", v, sizeof(v)) == ESP_OK) scales_ui_set_screen((scales_screen_t)atoi(v));
        if (httpd_query_key_value(q, "tap", v, sizeof(v)) == ESP_OK) freq_tap_tempo();
        if (httpd_query_key_value(q, "key", v, sizeof(v)) == ESP_OK) freq_step_key(atoi(v));
        if (httpd_query_key_value(q, "tag", v, sizeof(v)) == ESP_OK) freq_tag_trackid();
        if (httpd_query_key_value(q, "sim", v, sizeof(v)) == ESP_OK) rf_scales_cycle_sim();
        if (httpd_query_key_value(q, "scan", v, sizeof(v)) == ESP_OK) rf_scales_request_scan();
        if (httpd_query_key_value(q, "flip", v, sizeof(v)) == ESP_OK) {
            g_cfg.rotation_flip ^= 1; gfx_apply_config(); scales_cfg_save(&g_cfg);
        }
    }
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":true}");
}

static esp_err_t h_audio(httpd_req_t *r)
{
    char q[160] = {0}, v[96] = {0};
    uint8_t eng = 40, spl = 40, eq[FREQ_EQ_BINS] = {0};
    static freq_state_t cur; freq_engine_get_state(&cur);
    uint16_t bpm = cur.bpm_x10;
    uint8_t cam = cur.camelot_idx;

    if (httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK) {
        if (httpd_query_key_value(q, "e", v, sizeof(v)) == ESP_OK) eng = (uint8_t)atoi(v);
        if (httpd_query_key_value(q, "s", v, sizeof(v)) == ESP_OK) spl = (uint8_t)atoi(v);
        if (httpd_query_key_value(q, "b", v, sizeof(v)) == ESP_OK) bpm = (uint16_t)atoi(v);
        if (httpd_query_key_value(q, "k", v, sizeof(v)) == ESP_OK) cam = (uint8_t)atoi(v);
        if (httpd_query_key_value(q, "eq", v, sizeof(v)) == ESP_OK) {
            char *p = v;
            for (int i = 0; i < FREQ_EQ_BINS && p && *p; i++) {
                eq[i] = (uint8_t)atoi(p);
                p = strchr(p, ',');
                if (p) p++;
            }
        }
    }
    freq_ingest_web_audio(bpm, cam, eng, spl, eq);
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":true}");
}

static void dns_task(void *arg)
{
    (void)arg;
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) { vTaskDelete(NULL); return; }
    int yes = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(s, (struct sockaddr *)&a, sizeof(a)) < 0) { close(s); vTaskDelete(NULL); return; }
    uint8_t buf[256];
    while (1) {
        struct sockaddr_in cli; socklen_t cl = sizeof(cli);
        int len = recvfrom(s, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&cli, &cl);
        if (len < 12) continue;
        buf[2] = 0x81; buf[3] = 0x80; buf[6] = 0; buf[7] = 1; buf[8] = buf[9] = buf[10] = buf[11] = 0;
        static const uint8_t ans[16] = { 0xC0,0x0C, 0,1, 0,1, 0,0,0,30, 0,4, 192,168,4,1 };
        if (len + 16 <= (int)sizeof(buf)) {
            memcpy(&buf[len], ans, 16);
            sendto(s, buf, len + 16, 0, (struct sockaddr *)&cli, cl);
        }
    }
}

esp_err_t web_console_init(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.lru_purge_enable = true;
    cfg.max_uri_handlers = 10;
    httpd_handle_t srv = NULL;
    if (httpd_start(&srv, &cfg) != ESP_OK) return ESP_FAIL;

    httpd_uri_t ur = { .uri = "/",          .method = HTTP_GET, .handler = h_root };
    httpd_uri_t us = { .uri = "/api/state", .method = HTTP_GET, .handler = h_state };
    httpd_uri_t uc = { .uri = "/api/cmd",   .method = HTTP_GET, .handler = h_cmd };
    httpd_uri_t ua = { .uri = "/api/audio", .method = HTTP_GET, .handler = h_audio };
    httpd_register_uri_handler(srv, &ur);
    httpd_register_uri_handler(srv, &us);
    httpd_register_uri_handler(srv, &uc);
    httpd_register_uri_handler(srv, &ua);
    httpd_register_err_handler(srv, HTTPD_404_NOT_FOUND, h_404);
    xTaskCreate(dns_task, "scales_dns", 4096, NULL, 4, NULL);
    ESP_LOGI(TAG, "SCALES OS Web Deck + Phone-Mic Bridge ready");
    return ESP_OK;
}
