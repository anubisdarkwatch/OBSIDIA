/* Host stubs for tools/screenshots: just enough to compile the UI off-device. */
#include <string.h>
#include <stdio.h>
#include "rf_scales.h"
#include "freq_engine.h"
#include "lora_mesh.h"
#include "scales_cfg.h"
#include "esp_timer.h"
int64_t g_now_us = 0;
int64_t esp_timer_get_time(void){ return g_now_us; }
scales_os_cfg_t g_cfg = { .brightness = 80, .aura_mode = 0, .csi_sensitivity = 6 };
esp_err_t scales_cfg_save(const scales_os_cfg_t *c){(void)c;return 0;}
const char *scales_aura_name(uint8_t m){ static const char *n[]={"ADAPTIVE","BEAT SYNC","CRIMSON","MAAT GOLD","STEALTH"}; return n[m%5]; }
rf_state_t g_rf; freq_state_t g_fq; lora_state_t g_lr;
void rf_scales_get_state(rf_state_t *o){ *o = g_rf; }
void freq_engine_get_state(freq_state_t *o){ *o = g_fq; }
void rf_scales_set_ap(bool e){(void)e;} bool rf_scales_ap_pending(void){return false;}
const char *rf_scales_ap_ssid(void){return "OBSIDIA";} const char *rf_scales_ap_password(void){return "obsidia-7c4e";}
void rf_scales_csi_toggle(void){} void rf_scales_cycle_sim(void){} void rf_scales_toggle_beacon_lab(void){}
const char *rf_scales_sim_name(rf_sim_t s){ return s ? "SIM" : "LIVE"; }
void freq_cycle_scale_mode(void){} void freq_set_last_id_status(const char*a,const char*b){(void)a;(void)b;}
void freq_step_key(int d){(void)d;} void freq_step_target_bpm(int d){(void)d;} void freq_tag_trackid(void){}
void freq_tap_tempo(void){} void freq_toggle_half_double(void){}
void lora_mesh_cycle_mode(void){} esp_err_t lora_mesh_send_text(const char *t){(void)t;return 0;} void lora_mesh_set_mode(lora_mode_t m){(void)m;}
bool sd_store_save_track_clip(const freq_state_t *f, char *o, size_t n){(void)f; if(o&&n) o[0]=0; return false;}
void rf_scales_set_focus(const uint8_t mac[6], bool is_ap, uint8_t ch){ (void)mac;(void)is_ap;(void)ch; g_rf.focus_on=true; }
void rf_scales_clear_focus(void){ g_rf.focus_on=false; }
bool input_hal_has_resistive_touch(void){ return false; }
bool input_hal_touch_raw(uint16_t *rx, uint16_t *ry){ (void)rx; (void)ry; return false; }
bool input_hal_touch_calibrated(void){ return true; }
void input_hal_touch_set_cal(int16_t xa, int16_t xb, int16_t ya, int16_t yb, bool swap){ (void)xa;(void)xb;(void)ya;(void)yb;(void)swap; }
int gpio_get_level(int pin){ (void)pin; return 1; }
uint16_t input_hal_touch_last_z(void){ return 0; }
bool rf_scales_home_set(const uint8_t b[6]){ (void)b; return true; }
void rf_scales_home_clear(void){}
void rf_scales_home_trust(const uint8_t b[6]){ (void)b; }
#include "ota_update.h"
const char *ota_update_version(void){ return "2.4.0"; }
ota_status_t g_ota;
void ota_update_get(ota_status_t *o){ *o=g_ota; }
bool ota_update_busy(void){ return false; }
bool ota_update_has_wifi(void){ return true; }
void ota_update_check(void){}
void ota_update_install(void){}
