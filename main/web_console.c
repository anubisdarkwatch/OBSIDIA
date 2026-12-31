#include "web_console.h"
#include "boards/board_hal.h"
#include "freq_engine.h"
#include "gfx_engine.h"
#include "lora_mesh.h"
#include "rf_scales.h"
#include "oui_makers.h"
#include "ota_update.h"
#include "scales_cfg.h"
#include "scales_ui.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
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
"<title>OBSIDIA Command Deck</title>"
"<style>"
":root{--bg:#000;--c:#0d0407;--b:#4a0d1b;--red:#ff143c;--glow:#ff4460;--gold:#ffd428;--cyan:#00f8ff;--vio:#d444ff;--ok:#00ff76;--txt:#fff;--ash:#ccd6e8}"
"*{box-sizing:border-box}body{margin:0;background:radial-gradient(circle at 50% 0,#25050d,var(--bg) 65%) fixed;min-height:100vh;color:var(--txt);font:13px/1.45 ui-monospace,Consolas,monospace;padding:12px}"
".w{max-width:1080px;margin:0 auto}.hdr{display:flex;justify-content:space-between;align-items:center;border-bottom:1px solid var(--red);padding-bottom:8px;margin-bottom:12px;gap:8px;flex-wrap:wrap}"
".br{font-size:18px;font-weight:900;letter-spacing:.22em;color:var(--glow)}.sub{color:var(--gold);font-size:11px;letter-spacing:.14em}"
".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(250px,1fr));gap:10px;margin-bottom:12px}"
".card{background:var(--c);border:1px solid var(--b);padding:12px;border-radius:5px;min-width:0}"
".blue{border-color:#007799}.freq{border-color:#7020bb}.red{border-color:#990a22}.mesh{border-color:#00804a}"
".k{color:var(--ash);font-size:10px;letter-spacing:.14em;text-transform:uppercase}.v{font-size:24px;font-weight:800;margin:2px 0}"
".btns{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px}"
"button,input{background:#1d060c;color:var(--txt);border:1px solid var(--b);padding:6px 10px;font:inherit;font-size:11px;border-radius:3px}"
"button{cursor:pointer}button:hover{border-color:var(--gold);color:var(--gold)}button.on{border-color:var(--ok);color:var(--ok)}"
"input{flex:1;min-width:0}table{width:100%;border-collapse:collapse;font-size:11px}td,th{padding:3px 4px;text-align:left;border-bottom:1px solid #2a0810;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;max-width:180px}"
"th{color:var(--ash);font-weight:400;letter-spacing:.1em}.al{color:var(--red)}.wn{color:var(--gold)}.mt{color:var(--cyan)}.mc{color:var(--gold)}.me{color:var(--ok)}"
".scroll{max-height:260px;overflow:auto}.msg{border-bottom:1px solid #102a18;padding:4px 0}.hide{display:none}"
"</style></head><body><div class='w'>"
"<div class='hdr'><div><div class='br'>OBSIDIA</div>"
"<div class='sub'>BLUE TEAM &middot; RED LAB &middot; AUDIO &middot; LORA MESH</div></div>"
"<div id='bd' class='sub'>CONNECTING...</div></div>"
"<div class='grid'>"
"<div class='card blue'><div class='k'>Threat score</div><div id='sc' class='v' style='color:var(--cyan)'>--</div><div id='rf' class='k'></div><div id='ch' class='k wn'></div></div>"
"<div class='card freq'><div class='k'>Audio engine</div><div id='fq' class='v' style='color:var(--gold)'>--</div><div id='fqs' class='k'></div></div>"
"<div class='card red'><div class='k'>Red lab</div><div id='du' class='v' style='color:var(--glow)'>--</div><div id='dus' class='k'></div></div>"
"<div class='card mesh'><div class='k'>LoRa mesh</div><div id='lr' class='v' style='color:var(--ok)'>--</div><div id='lrs' class='k'></div></div>"
"</div>"
"<div class='grid'>"
"<div class='card mesh'><div class='k'>LoRa chat (Meshtastic LongFast + MeshCore public)</div>"
"<div class='btns'><button data-m='0' onclick=\"cmd('lmode=0')\">BOTH</button><button data-m='1' onclick=\"cmd('lmode=1')\">MESHTASTIC</button>"
"<button data-m='2' onclick=\"cmd('lmode=2')\">MESHCORE</button><button data-m='3' onclick=\"cmd('lmode=3')\">OFF</button></div>"
"<form class='btns' onsubmit='return sendMsg()'><input id='tx' maxlength='110' placeholder='message...' autocomplete='off'><button>SEND</button></form>"
"<div id='msgs' class='scroll'></div></div>"
"<div class='card mesh'><div class='k'>LoRa nodes heard</div><div class='scroll'><table><thead><tr><th>NET</th><th>NAME</th><th>RSSI</th><th>SNR</th><th>HOPS</th><th>AGE</th></tr></thead><tbody id='nodes'></tbody></table></div></div>"
"</div>"
"<div class='grid'>"
"<div class='card blue'><div class='k'>BLE watchlist</div><div class='scroll'><table><thead><tr><th>KIND</th><th>LABEL</th><th>MAC</th><th>MAKER</th><th>RSSI</th><th>SEEN</th></tr></thead><tbody id='ble'></tbody></table></div></div>"
"<div class='card red'><div class='k'>Wi-Fi access points</div><div class='scroll'><table><thead><tr><th>SSID</th><th>CH</th><th>AUTH</th><th>MAKER</th><th>RSSI</th><th>FLAGS</th></tr></thead><tbody id='aps'></tbody></table></div></div>"
"</div>"
"<div class='grid'>"
"<div class='card blue'><div class='k'>Drone Remote ID</div><div class='scroll'><table><thead><tr><th>ID</th><th>STATE</th><th>ALT</th><th>HGT</th><th>SPEED</th><th>PILOT</th><th>RSSI</th></tr></thead><tbody id='drn'></tbody></table></div></div>"
"<div class='card blue'><div class='k'>Fake AP watch (one radio, many names)</div><div class='scroll'><table><thead><tr><th>MAC</th><th>NAMES</th><th>CH</th><th>RSSI</th><th>FIRST NAMES</th></tr></thead><tbody id='fak'></tbody></table></div></div>"
"</div>"
"<div class='grid'>"
"<div class='card freq'><div class='k'>DJ phone-mic bridge &amp; TrackID</div>"
"<div class='btns'><button id='micBtn' onclick='toggleMic()'>STREAM PHONE MIC</button>"
"<button onclick=\"cmd('tap=1')\">TAP TEMPO</button><button onclick=\"cmd('key=-1')\">KEY -</button><button onclick=\"cmd('key=1')\">KEY +</button>"
"<button onclick=\"cmd('tag=1')\">TAG TRACKID</button></div></div>"
"<div class='card'><div class='k'>Device</div>"
"<div class='btns'><button onclick=\"cmd('sim=next')\">CYCLE SIM</button><button onclick=\"cmd('scan=1')\">SCAN 2G+5G</button>"
"<button onclick=\"cmd('csi=1')\">ARM/DISARM CSI</button><button onclick=\"cmd('lab=1')\">LAB BEACON</button>"
"<button onclick=\"cmd('aura=1')\">LED AURA</button><button onclick=\"cmd('flip=1')\">FLIP 180</button></div>"
"<div id='scr' class='btns hide'><button onclick=\"cmd('scr=0')\">HOME</button><button onclick=\"cmd('scr=1')\">RADAR</button>"
"<button onclick=\"cmd('scr=2')\">SPEC+CSI</button><button onclick=\"cmd('scr=3')\">WHEEL</button>"
"<button onclick=\"cmd('scr=4')\">LAB</button><button onclick=\"cmd('scr=5')\">SYSTEM</button></div></div>"
"<div class='card'><div class='k'>Firmware update over Wi-Fi</div><div id='uv'>--</div><div class='k' id='us'></div>"
"<form class='btns' onsubmit='return saveWifi()'><input id='ws' maxlength='32' placeholder='home Wi-Fi name' autocomplete='off'>"
"<input id='wp' type='password' maxlength='64' placeholder='password' autocomplete='off'><button>SAVE WI-FI</button></form>"
"<div class='btns'><button onclick=\"upd('check')\">CHECK</button><button onclick=\"upd('install')\">INSTALL UPDATE</button></div>"
"<div class='k'>The device joins this Wi-Fi only to download from the OBSIDIA site, then goes back to scanning. The web deck may drop for a moment.</div></div>"
"</div></div><script>"
"const $=i=>document.getElementById(i);"
"const esc=s=>String(s).replace(/[&<>\"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[c]));"
"const age=s=>s<60?s+'s':s<3600?(s/60|0)+'m':(s/3600|0)+'h';"
"async function cmd(q){try{await fetch('/api/cmd?'+q);}catch(e){}poll();}"
"async function upd(a){try{await fetch('/api/update?do='+a);}catch(e){}updPoll();}"
"async function saveWifi(){const b='ssid='+encodeURIComponent($('ws').value)+'&pass='+encodeURIComponent($('wp').value);"
"try{const r=await(await fetch('/api/update',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b})).json();"
"if(!r.ok)alert(r.err||'not saved');else $('wp').value='';}catch(e){}updPoll();return false;}"
"async function updPoll(){try{const u=await(await fetch('/api/update')).json();"
"$('uv').textContent='RUNNING v'+u.v+(u.l?'  //  SITE v'+u.l:'')+(u.p==6?'  //  '+u.pct+'%':'');"
"$('us').textContent=(u.w?'HOME WI-FI: '+u.w+' // ':'')+(u.m||'');}catch(e){}}updPoll();setInterval(updPoll,1500);"
"async function sendMsg(){const t=$('tx');const v=t.value.trim();if(!v)return false;"
"try{const r=await(await fetch('/api/lora?t='+encodeURIComponent(v))).json();if(r.ok)t.value='';else alert(r.err||'send failed');}catch(e){}poll();return false;}"
"let micOn=false,ac,an,buf,tm;"
"async function toggleMic(){if(micOn){micOn=false;clearInterval(tm);$('micBtn').textContent='STREAM PHONE MIC';return;}"
"try{const st=await navigator.mediaDevices.getUserMedia({audio:true});ac=new AudioContext();const src=ac.createMediaStreamSource(st);"
"an=ac.createAnalyser();an.fftSize=512;src.connect(an);buf=new Uint8Array(an.frequencyBinCount);micOn=true;"
"$('micBtn').textContent='STOP PHONE MIC';"
"tm=setInterval(()=>{an.getByteFrequencyData(buf);let eq=[];for(let i=0;i<12;i++){eq.push(Math.round(buf[i*4+2]*100/255));}"
"let eng=Math.round((eq[0]+eq[1]+eq[2])/3);fetch('/api/audio?e='+eng+'&s='+eng+'&eq='+eq.join(','));},180);}catch(e){alert('Phone mic needs HTTPS or localhost; tap tempo and key work anywhere.');}}"
"const KIND=['BLE','FIND MY','SMARTTAG','TILE','FIND HUB','FLIPPER','DRONE RID','FLOCK','AXON','META RB','TRACKER','MAYBE CAM'];"
"const AUTH=['OPEN','WEP','WPA2','WPA3'];const NET=['MT','MC'];"
"async function poll(){try{const d=await(await fetch('/api/state')).json();"
"$('bd').textContent=d.board+' // AURA '+d.aura+' // UP '+age(d.up);"
"$('sc').textContent=String(d.score).padStart(2,'0');"
"$('rf').textContent='2G:'+d.ap2+' 5G:'+d.ap5+' BLE:'+d.ble+' TRK:'+d.trk+' UAV:'+d.dr.length+' FAKE AP:'+d.fk.length+' TWIN:'+d.tw+' DEAUTH:'+d.dea+'/s';"
"$('ch').textContent=d.chyron||'';"
"$('fq').textContent=(d.bpm/10).toFixed(1)+' BPM '+d.cam+' ('+d.key+')';"
"$('fqs').textContent=d.fsrc+' | '+d.phr+' | TAGS:'+d.tags;"
"$('du').textContent=d.open+' OPEN';"
"$('dus').textContent='PROBES:'+d.prb+' | LAB:'+(d.lab?'TX':'OFF')+' | CSI:'+(d.csi?'ARMED':'OFF');"
"const L=d.lora;$('lr').textContent=L.hw?L.mode:'NO SX1262';"
"$('lrs').textContent='MT:'+L.mt+' MC:'+L.mc+' DUP:'+L.dup+' TXFAIL:'+L.txf+' NOISE:'+L.noise+'dBm'+(L.busy?' | TX...':'');"
"document.querySelectorAll('[data-m]').forEach(b=>b.classList.toggle('on',+b.dataset.m===L.mi));"
"$('msgs').innerHTML=L.msgs.map(m=>'<div class=msg><span class='+(m.o?'me':NET[m.n].toLowerCase())+'>'+(m.o?'TX':NET[m.n])+' '+esc(m.s)+'</span> <span class=k>'+(m.o?'':m.r+'dBm '+m.h+'hop ')+age(m.a)+'</span><br>'+esc(m.t)+'</div>').join('')||'<div class=k>no messages yet</div>';"
"$('nodes').innerHTML=L.nodes.map(n=>'<tr><td class='+NET[n.n].toLowerCase()+'>'+NET[n.n]+'</td><td>'+esc(n.s)+'</td><td>'+n.r+'</td><td>'+n.q+'</td><td>'+n.h+'</td><td>'+age(n.a)+'</td></tr>').join('');"
"$('ble').innerHTML=d.bl.map(b=>'<tr><td class='+(b.sh?'al':b.k?'wn':'')+'>'+(b.sh?'SHADOW ':b.aw?'AWAY ':'')+(KIND[b.k]||'?')+(b.w?' WIFI':'')+'</td><td>'+esc(b.l)+'</td><td>'+b.m+'</td><td>'+esc(b.mk||'')+'</td><td>'+b.r+'</td><td>'+b.c+'</td></tr>').join('');"
"$('aps').innerHTML=d.al.map(a=>'<tr><td class='+(a.tw?'al':'')+'>'+(a.s?esc(a.s):'<i class=k>hidden</i>')+'</td><td>'+a.c+(a.b?' 5G':'')+'</td><td class='+(a.u<2?'al':'')+'>'+AUTH[a.u]+'</td><td>'+esc(a.mk||'')+'</td><td>'+a.r+'</td><td>'+(a.tw?'TWIN ':'')+(a.x?'AX':'')+'</td></tr>').join('');"
"const f1=v=>v===null?'--':v;"
"$('drn').innerHTML=d.dr.map(x=>'<tr><td>'+esc(x.id||x.m)+(x.t?'<br><span class=k>'+esc(x.t)+'</span>':'')+'</td><td class='+(x.e?'al':'')+'>'+(x.e?'EMERGENCY':x.f?'FAULT':x.a?'AIRBORNE':'GROUND')+'</td><td>'+f1(x.alt)+'</td><td>'+f1(x.h)+'</td><td>'+f1(x.v)+'</td><td>'+(x.pd===null?'--':x.pd+'m')+'</td><td>'+x.r+(x.w?' WIFI':' BLE')+'</td></tr>').join('')||'<tr><td colspan=7 class=k>no Remote ID heard</td></tr>';"
"$('fak').innerHTML=d.fk.map(x=>'<tr><td class=al>'+x.m+'</td><td>'+x.n+'</td><td>'+x.c+'</td><td>'+x.r+'</td><td>'+esc(x.a)+', '+esc(x.b)+'</td></tr>').join('')||'<tr><td colspan=5 class=k>clear</td></tr>';"
"$('scr').classList.toggle('hide',!!d.deck);"
"}catch(e){$('bd').textContent='OFFLINE';}}poll();setInterval(poll,1500);"
"</script></body></html>";

/* ---- chunked JSON writer ------------------------------------------------ */
typedef struct {
    httpd_req_t *req;
    char         buf[768];
    size_t       len;
    esp_err_t    err;
} jw_t;

static void jw_flush(jw_t *w)
{
    if (w->len && w->err == ESP_OK) w->err = httpd_resp_send_chunk(w->req, w->buf, w->len);
    w->len = 0;
}

static void jw_raw(jw_t *w, const char *s, size_t n)
{
    while (n > 0) {
        if (w->len == sizeof(w->buf)) jw_flush(w);
        size_t room = sizeof(w->buf) - w->len;
        size_t c = n < room ? n : room;
        memcpy(w->buf + w->len, s, c);
        w->len += c; s += c; n -= c;
    }
}

static void jw_printf(jw_t *w, const char *fmt, ...)
{
    char tmp[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n >= (int)sizeof(tmp)) n = sizeof(tmp) - 1;
    jw_raw(w, tmp, (size_t)n);
}

/* Emit a quoted, escaped JSON string; non-printable / non-ASCII bytes become '?' */
static void jw_str(jw_t *w, const char *s)
{
    jw_raw(w, "\"", 1);
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { char e[2] = { '\\', (char)c }; jw_raw(w, e, 2); }
        else if (c < 0x20 || c > 0x7E) jw_raw(w, "?", 1);
        else jw_raw(w, (const char *)&c, 1);
    }
    jw_raw(w, "\"", 1);
}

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
    return httpd_resp_send(r, "Redirecting to OBSIDIA", HTTPD_RESP_USE_STRLEN);
}

/* httpd runs handlers on a single task, so these snapshots can be static */
static rf_state_t   s_rf;
static freq_state_t s_fq;
static lora_state_t s_lr;

static esp_err_t h_state(httpd_req_t *r)
{
    rf_scales_get_state(&s_rf);
    freq_engine_get_state(&s_fq);
    lora_mesh_get_state(&s_lr);

    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    jw_t *w = calloc(1, sizeof(jw_t));
    if (!w) return httpd_resp_send_500(r);
    w->req = r;

    jw_raw(w, "{\"board\":", 9);  jw_str(w, BOARD_NAME);
    jw_raw(w, ",\"aura\":", 8);   jw_str(w, scales_aura_name(g_cfg.aura_mode));
    jw_printf(w, ",\"deck\":%d,\"up\":%lu,\"score\":%u,\"ap2\":%u,\"ap5\":%u,\"ble\":%u,\"trk\":%u,"
                 "\"tw\":%u,\"dea\":%u,\"open\":%u,\"prb\":%u,\"lab\":%d,\"csi\":%d,",
              BOARD_TIER == TIER_DECK, (unsigned long)s_rf.uptime_sec, s_rf.threat_score, s_rf.ap_2g, s_rf.ap_5g,
              s_rf.ble_total, s_rf.ble_trackers, s_rf.twin_anom, s_rf.deauth_pps, s_rf.ap_open,
              s_rf.probe_count, s_rf.beacon_lab_active ? 1 : 0, s_rf.csi_armed ? 1 : 0);
    jw_raw(w, "\"chyron\":", 9);  jw_str(w, s_rf.chyron);
    jw_printf(w, ",\"bpm\":%u,\"cam\":", s_fq.bpm_x10);  jw_str(w, freq_camelot_code(s_fq.camelot_idx));
    jw_raw(w, ",\"key\":", 7);    jw_str(w, freq_key_name(s_fq.camelot_idx));
    jw_raw(w, ",\"fsrc\":", 8);   jw_str(w, freq_source_name(s_fq.source));
    jw_raw(w, ",\"phr\":", 7);    jw_str(w, freq_phrase_name(s_fq.phrase));
    jw_printf(w, ",\"tags\":%u", s_fq.tag_count);

    /* LoRa */
    jw_printf(w, ",\"lora\":{\"hw\":%d,\"mi\":%d,\"mode\":", s_lr.hw_present ? 1 : 0, (int)s_lr.mode);
    jw_str(w, lora_mesh_mode_name(s_lr.mode));
    jw_printf(w, ",\"mt\":%lu,\"mc\":%lu,\"dup\":%lu,\"txf\":%lu,\"noise\":%d,\"busy\":%d,\"msgs\":[",
              (unsigned long)s_lr.rx_mt_count, (unsigned long)s_lr.rx_mc_count, (unsigned long)s_lr.rx_dupes,
              (unsigned long)s_lr.tx_fail, (int)s_lr.noise_dbm, s_lr.tx_busy ? 1 : 0);
    for (int i = 0; i < s_lr.msg_count; i++) {
        const lora_msg_t *m = &s_lr.msgs[i];
        jw_printf(w, "%s{\"n\":%d,\"o\":%d,\"r\":%d,\"h\":%u,\"a\":%lu,\"s\":", i ? "," : "",
                  m->net == LORA_NET_MESHTASTIC ? 0 : 1, m->outgoing ? 1 : 0, (int)m->rssi,
                  (unsigned)m->hops, (unsigned long)m->age_sec);
        jw_str(w, m->sender);
        jw_raw(w, ",\"t\":", 5); jw_str(w, m->text);
        jw_raw(w, "}", 1);
    }
    jw_raw(w, "],\"nodes\":[", 11);
    for (int i = 0; i < s_lr.node_count; i++) {
        const lora_node_t *n = &s_lr.nodes[i];
        jw_printf(w, "%s{\"n\":%d,\"r\":%d,\"q\":%d,\"h\":%u,\"a\":%lu,\"s\":", i ? "," : "",
                  n->net == LORA_NET_MESHTASTIC ? 0 : 1, (int)n->rssi, (int)n->snr,
                  (unsigned)n->hops, (unsigned long)n->age_sec);
        jw_str(w, n->name);
        jw_raw(w, "}", 1);
    }
    jw_raw(w, "]}", 2);

    /* BLE table */
    jw_raw(w, ",\"bl\":[", 7);
    bool first = true;
    for (int i = 0; i < RF_MAX_BLE; i++) {
        const rf_ble_t *b = &s_rf.ble[i];
        if (!b->seen || !b->last_ms) continue;
        jw_printf(w, "%s{\"k\":%d,\"sh\":%d,\"aw\":%d,\"w\":%d,\"r\":%d,\"c\":%lu,\"m\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"l\":",
                  first ? "" : ",", (int)b->kind, b->is_shadow ? 1 : 0, b->away ? 1 : 0, b->via ? 1 : 0,
                  (int)b->rssi, (unsigned long)b->seen,
                  b->mac[0], b->mac[1], b->mac[2], b->mac[3], b->mac[4], b->mac[5]);
        jw_str(w, b->label);
        const char *mk = b->rand_addr ? NULL : (b->via ? oui_maker_radio(b->mac) : oui_maker(b->mac));
        jw_raw(w, ",\"mk\":", 6); jw_str(w, mk ? mk : "");
        jw_raw(w, "}", 1);
        first = false;
    }
    /* AP table */
    jw_raw(w, "],\"al\":[", 8);
    first = true;
    for (int i = 0; i < RF_MAX_APS; i++) {
        const rf_ap_t *a = &s_rf.aps[i];
        if (!a->last_ms) continue;
        jw_printf(w, "%s{\"c\":%u,\"b\":%u,\"u\":%u,\"r\":%d,\"tw\":%d,\"x\":%d,\"s\":", first ? "" : ",",
                  a->channel, a->band, a->auth_lvl > 3 ? 2 : a->auth_lvl, (int)a->rssi,
                  a->flag_twin ? 1 : 0, a->is_wifi6 ? 1 : 0);
        jw_str(w, a->ssid);
        const char *mk = oui_maker_radio(a->bssid);
        jw_raw(w, ",\"mk\":", 6); jw_str(w, mk ? mk : "");
        jw_raw(w, "}", 1);
        first = false;
    }
    /* Remote ID drones */
    jw_raw(w, "],\"dr\":[", 8);
    first = true;
    for (int i = 0; i < RF_MAX_DRONES; i++) {
        const rd_drone_t *d = &s_rf.drones[i];
        if (!d->last_ms) continue;
        char alt[12] = "null", hgt[12] = "null", spd[12] = "null", pd[16] = "null";
        if (!isnan(d->alt))    snprintf(alt, sizeof(alt), "%d", (int)lroundf(d->alt));
        if (!isnan(d->height)) snprintf(hgt, sizeof(hgt), "%d", (int)lroundf(d->height));
        if (!isnan(d->speed))  snprintf(spd, sizeof(spd), "%.1f", (double)d->speed);
        if (d->located && d->pilot) {
            const double rr = 0.017453292519943295;
            double a = sin((d->pilot_lat - d->lat) * rr / 2), b = sin((d->pilot_lon - d->lon) * rr / 2);
            double h = a * a + cos(d->lat * rr) * cos(d->pilot_lat * rr) * b * b;
            snprintf(pd, sizeof(pd), "%d", (int)(12742000.0 * asin(sqrt(h < 1 ? h : 1))));
        }
        jw_printf(w, "%s{\"m\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"e\":%d,\"f\":%d,\"a\":%d,\"w\":%d,\"r\":%d,"
                     "\"alt\":%s,\"h\":%s,\"v\":%s,\"pd\":%s,\"id\":",
                  first ? "" : ",", d->mac[0], d->mac[1], d->mac[2], d->mac[3], d->mac[4], d->mac[5],
                  d->emergency ? 1 : 0, d->faulty ? 1 : 0, d->airborne ? 1 : 0, d->via ? 1 : 0, (int)d->rssi,
                  alt, hgt, spd, pd);
        jw_str(w, d->id);
        jw_raw(w, ",\"t\":", 5); jw_str(w, d->text);
        jw_raw(w, "}", 1);
        first = false;
    }
    /* Fake APs */
    jw_raw(w, "],\"fk\":[", 8);
    first = true;
    for (int i = 0; i < RF_MAX_FAKES; i++) {
        const rf_fake_t *f = &s_rf.fakes[i];
        if (!f->last_ms) continue;
        jw_printf(w, "%s{\"m\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"n\":%u,\"c\":%u,\"r\":%d,\"a\":",
                  first ? "" : ",", f->mac[0], f->mac[1], f->mac[2], f->mac[3], f->mac[4], f->mac[5],
                  (unsigned)f->names, (unsigned)f->channel, (int)f->rssi);
        jw_str(w, f->name[0]);
        jw_raw(w, ",\"b\":", 5); jw_str(w, f->name[1]);
        jw_raw(w, "}", 1);
        first = false;
    }
    jw_raw(w, "]}", 2);
    jw_flush(w);
    esp_err_t err = w->err;
    free(w);
    if (err != ESP_OK) return err;
    return httpd_resp_send_chunk(r, NULL, 0);
}

static esp_err_t h_cmd(httpd_req_t *r)
{
    char q[128] = {0}, v[32] = {0};
    if (httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK) {
#if BOARD_TIER != TIER_DECK
        if (httpd_query_key_value(q, "scr", v, sizeof(v)) == ESP_OK) scales_ui_set_screen((scales_screen_t)atoi(v));
#endif
        if (httpd_query_key_value(q, "tap", v, sizeof(v)) == ESP_OK) freq_tap_tempo();
        if (httpd_query_key_value(q, "key", v, sizeof(v)) == ESP_OK) freq_step_key(atoi(v) < 0 ? -1 : 1);
        if (httpd_query_key_value(q, "tag", v, sizeof(v)) == ESP_OK) freq_tag_trackid();
        if (httpd_query_key_value(q, "sim", v, sizeof(v)) == ESP_OK) rf_scales_cycle_sim();
        if (httpd_query_key_value(q, "scan", v, sizeof(v)) == ESP_OK) rf_scales_request_scan();
        if (httpd_query_key_value(q, "csi", v, sizeof(v)) == ESP_OK) rf_scales_csi_toggle();
        if (httpd_query_key_value(q, "lab", v, sizeof(v)) == ESP_OK) rf_scales_toggle_beacon_lab();
        if (httpd_query_key_value(q, "lmode", v, sizeof(v)) == ESP_OK) {
            int m = atoi(v);
            if (m >= 0 && m <= (int)LORA_MODE_OFF) lora_mesh_set_mode((lora_mode_t)m);
        }
        if (httpd_query_key_value(q, "aura", v, sizeof(v)) == ESP_OK) {
            g_cfg.aura_mode = (uint8_t)((g_cfg.aura_mode + 1) % AURA_COUNT);
            scales_cfg_save(&g_cfg);
        }
        if (httpd_query_key_value(q, "flip", v, sizeof(v)) == ESP_OK) {
            g_cfg.rotation_flip ^= 1; gfx_apply_config(); scales_cfg_save(&g_cfg);
        }
    }
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":true}");
}

static void url_decode(char *s);

static void json_esc(char *out, size_t n, const char *in)
{
    size_t o = 0;
    for (; *in && o + 7 < n; in++) {
        unsigned char c = (unsigned char)*in;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c < 0x20) o += (size_t)snprintf(out + o, n - o, "\\u%04x", c);
        else out[o++] = (char)c;
    }
    out[o] = '\0';
}

/* GET /api/update[?do=check|install] -> status. POST /api/update ssid=..&pass=.. -> save home Wi-Fi */
static esp_err_t h_update(httpd_req_t *r)
{
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    if (r->method == HTTP_POST) {
        char body[160] = { 0 }, ssid[100] = { 0 }, pass[200] = { 0 };
        int len = r->content_len < (int)sizeof(body) - 1 ? r->content_len : (int)sizeof(body) - 1, got = 0;
        while (got < len) {
            int n = httpd_req_recv(r, body + got, len - got);
            if (n <= 0) return httpd_resp_send_500(r);
            got += n;
        }
        httpd_query_key_value(body, "ssid", ssid, sizeof(ssid));
        httpd_query_key_value(body, "pass", pass, sizeof(pass));
        url_decode(ssid);
        url_decode(pass);
        bool ok = ota_update_set_wifi(ssid, pass);
        memset(pass, 0, sizeof(pass));
        memset(body, 0, sizeof(body));
        return httpd_resp_sendstr(r, ok ? "{\"ok\":true}" :
                                  "{\"ok\":false,\"err\":\"Name up to 32 characters, password empty or 8-64\"}");
    }
    char q[48] = { 0 }, v[16] = { 0 };
    if (httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK && httpd_query_key_value(q, "do", v, sizeof(v)) == ESP_OK) {
        if (!strcmp(v, "check")) ota_update_check();
        else if (!strcmp(v, "install")) ota_update_install();
    }
    ota_status_t st;
    ota_update_get(&st);
    char wn[33], we[80], me[80], out[320];
    ota_update_wifi_name(wn, sizeof(wn));
    json_esc(we, sizeof(we), wn);
    json_esc(me, sizeof(me), st.msg);
    snprintf(out, sizeof(out), "{\"v\":\"%s\",\"l\":\"%s\",\"p\":%d,\"pct\":%u,\"w\":\"%s\",\"m\":\"%s\",\"busy\":%s}",
             ota_update_version(), st.latest, (int)st.phase, (unsigned)st.pct, we, me, ota_update_busy() ? "true" : "false");
    return httpd_resp_sendstr(r, out);
}

/* /api/lora?t=<urlencoded text> — queue a LoRa text on the active network(s) */
static void url_decode(char *s)
{
    char *o = s;
    for (; *s; s++) {
        if (*s == '+') *o++ = ' ';
        else if (*s == '%' && s[1] && s[2]) {
            char h[3] = { s[1], s[2], 0 };
            *o++ = (char)strtol(h, NULL, 16);
            s += 2;
        } else *o++ = *s;
    }
    *o = '\0';
}

static esp_err_t h_lora(httpd_req_t *r)
{
    char q[400] = {0}, t[340] = {0};
    httpd_resp_set_type(r, "application/json");
    if (httpd_req_get_url_query_str(r, q, sizeof(q)) != ESP_OK ||
        httpd_query_key_value(q, "t", t, sizeof(t)) != ESP_OK) {
        return httpd_resp_sendstr(r, "{\"ok\":false,\"err\":\"missing text\"}");
    }
    url_decode(t);
    if (!t[0]) return httpd_resp_sendstr(r, "{\"ok\":false,\"err\":\"empty\"}");
    esp_err_t e = lora_mesh_send_text(t);
    if (e == ESP_OK) return httpd_resp_sendstr(r, "{\"ok\":true}");
    return httpd_resp_sendstr(r, e == ESP_ERR_INVALID_STATE
                                 ? "{\"ok\":false,\"err\":\"radio busy, off or not fitted\"}"
                                 : "{\"ok\":false,\"err\":\"send failed\"}");
}

static uint8_t clamp100(int v) { return (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v); }

static esp_err_t h_audio(httpd_req_t *r)
{
    char q[160] = {0}, v[96] = {0};
    uint8_t eng = 40, spl = 40, eq[FREQ_EQ_BINS] = {0};
    freq_engine_get_state(&s_fq);
    uint16_t bpm = s_fq.bpm_x10;
    uint8_t cam = s_fq.camelot_idx;

    if (httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK) {
        if (httpd_query_key_value(q, "e", v, sizeof(v)) == ESP_OK) eng = clamp100(atoi(v));
        if (httpd_query_key_value(q, "s", v, sizeof(v)) == ESP_OK) spl = clamp100(atoi(v));
        if (httpd_query_key_value(q, "b", v, sizeof(v)) == ESP_OK) {
            int b = atoi(v);
            if (b >= 600 && b <= 2000) bpm = (uint16_t)b;
        }
        if (httpd_query_key_value(q, "k", v, sizeof(v)) == ESP_OK) {
            int k = atoi(v);
            if (k >= 0 && k < 24) cam = (uint8_t)k;
        }
        if (httpd_query_key_value(q, "eq", v, sizeof(v)) == ESP_OK) {
            char *p = v;
            for (int i = 0; i < FREQ_EQ_BINS && p && *p; i++) {
                eq[i] = clamp100(atoi(p));
                p = strchr(p, ',');
                if (p) p++;
            }
        }
    }
    freq_ingest_web_audio(bpm, cam, eng, spl, eq);
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":true}");
}

/* Captive-portal DNS: answer every A query with 192.168.4.1 */
static void dns_task(void *arg)
{
    (void)arg;
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) { vTaskDelete(NULL); return; }
    int yes = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(s, (struct sockaddr *)&a, sizeof(a)) < 0) { close(s); vTaskDelete(NULL); return; }
    uint8_t buf[300];
    while (1) {
        struct sockaddr_in cli; socklen_t cl = sizeof(cli);
        int len = recvfrom(s, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&cli, &cl);
        if (len < 17) continue;
        if (buf[2] & 0x80) continue;                    /* ignore responses */
        if (buf[4] != 0 || buf[5] != 1) continue;       /* exactly one question */
        /* walk the QNAME to find QTYPE */
        int p = 12;
        while (p < len && buf[p] != 0) p += buf[p] + 1;
        if (p + 5 > len) continue;
        uint16_t qtype = (uint16_t)((buf[p + 1] << 8) | buf[p + 2]);
        len = p + 5;                                    /* drop any EDNS additional records */
        buf[2] = 0x81; buf[3] = 0x80;
        buf[8] = buf[9] = buf[10] = buf[11] = 0;
        if (qtype == 1) {                               /* A record: point at the deck */
            static const uint8_t ans[16] = { 0xC0,0x0C, 0,1, 0,1, 0,0,0,30, 0,4, 192,168,4,1 };
            buf[6] = 0; buf[7] = 1;
            memcpy(&buf[len], ans, 16);
            len += 16;
        } else {                                        /* AAAA etc: empty NOERROR answer */
            buf[6] = 0; buf[7] = 0;
        }
        sendto(s, buf, len, 0, (struct sockaddr *)&cli, cl);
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
    httpd_uri_t ul = { .uri = "/api/lora",  .method = HTTP_GET, .handler = h_lora };
    httpd_register_uri_handler(srv, &ur);
    httpd_register_uri_handler(srv, &us);
    httpd_register_uri_handler(srv, &uc);
    httpd_register_uri_handler(srv, &ua);
    httpd_register_uri_handler(srv, &ul);
    httpd_uri_t ug = { .uri = "/api/update", .method = HTTP_GET,  .handler = h_update };
    httpd_uri_t up = { .uri = "/api/update", .method = HTTP_POST, .handler = h_update };
    httpd_register_uri_handler(srv, &ug);
    httpd_register_uri_handler(srv, &up);
    httpd_register_err_handler(srv, HTTPD_404_NOT_FOUND, h_404);
    xTaskCreate(dns_task, "obs_dns", 4096, NULL, 4, NULL);
    ESP_LOGI(TAG, "OBSIDIA web deck + phone-mic bridge ready");
    return ESP_OK;
}
