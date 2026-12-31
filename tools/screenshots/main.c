/* Drives the real deck UI (main/obsidia_ui.c) with demo data and saves one frame per screen. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "obsidia_ui.h"
#include "ota_update.h"
#include "boards/board_hal.h"
extern rf_state_t g_rf; extern freq_state_t g_fq; extern lora_state_t g_lr; extern int64_t g_now_us;
uint16_t *gfx_host_fb(void);
static uint32_t now_ms = 120000;

static void ev(input_type_t t, char k){ input_event_t e={t,0,0,k}; g_now_us=(int64_t)now_ms*1000; obsidia_ui_handle_input(&e); now_ms+=5000; }
static void save(const char *name){
  g_now_us=(int64_t)now_ms*1000; obsidia_ui_render(&g_rf,&g_fq,&g_lr,now_ms);
  char p[256]; snprintf(p,sizeof p,"%s/%s.ppm",getenv("OUT"),name); FILE *f=fopen(p,"wb");
  fprintf(f,"P6 %d %d 255\n",SCREEN_W,SCREEN_H); uint16_t *fb=gfx_host_fb();
  for(int i=0;i<SCREEN_W*SCREEN_H;i++){ uint16_t c=fb[i]; unsigned char px[3]={ (c>>11)*255/31, ((c>>5)&63)*255/63, (c&31)*255/31 }; fwrite(px,1,3,f);} fclose(f);
}
static void home(void){ for(int i=0;i<3;i++) ev(IN_HOME,0); }
static void go(int pil,int tool){ home(); ev(IN_KEY,'1'+pil); ev(IN_ACTION,0); if(pil==4) return; for(int i=0;i<tool;i++) ev(IN_NEXT,0); ev(IN_ACTION,0); }
static void ble(int i,unsigned oui,const char*mac3,ble_kind_t k,int rssi,int seen,bool sh,const char*l){ rf_ble_t *b=&g_rf.ble[i]; b->mac[0]=oui>>16;b->mac[1]=oui>>8;b->mac[2]=oui; b->mac[3]=mac3[0];b->mac[4]=mac3[1];b->mac[5]=mac3[2]; b->rand_addr=(oui==0); if(!oui) b->mac[0]=0x5A; b->kind=k;b->rssi=rssi;b->seen=seen;b->is_shadow=sh;b->last_ms=1; strcpy(b->label,l); }
static const unsigned AP_OUI[]={0x50C7BF,0x9C3DCF,0x245A4C,0x60A44C,0x02AB11,0x58EF68,0xF4F26D};
static void ap(int i,const char*s,int ch,int band,int rssi,int auth,bool ax,bool tw){ rf_ap_t*a=&g_rf.aps[i]; a->bssid[0]=AP_OUI[i]>>16;a->bssid[1]=AP_OUI[i]>>8;a->bssid[2]=AP_OUI[i]; strcpy(a->ssid,s);a->channel=ch;a->band=band;a->rssi=rssi;a->auth_lvl=auth; a->auth_mode=(uint8_t)(auth==0?0:auth==1?1:auth==2?3:6);a->is_wifi6=ax;a->flag_twin=tw;a->last_ms=1;a->bssid[3]=0x3a+i;a->bssid[4]=0x91;a->bssid[5]=0x10+i*7; }
static void msg(int i,lora_net_t n,bool out,const char*s,const char*t,int rssi,int snr,int h,int age){ lora_msg_t*m=&g_lr.msgs[i]; m->net=n;m->outgoing=out;strcpy(m->sender,s);strcpy(m->text,t);m->rssi=rssi;m->snr=snr;m->hops=h;m->age_sec=age; }
static void node(int i,lora_net_t n,const char*s,int rssi,int snr,int h,int role,int pk,int age){ lora_node_t*d=&g_lr.nodes[i]; d->net=n;strcpy(d->name,s);d->rssi=rssi;d->snr=snr;d->hops=h;d->role=role;d->pkts=pk;d->age_sec=age; }

int main(void){
  /* --- demo RF data --- */
  g_rf.ap_2g=14; g_rf.ap_5g=6; g_rf.ap_open=2; g_rf.ble_total=11; g_rf.ble_trackers=2; g_rf.ble_drones=1;
  g_rf.threat_score=38; g_rf.uptime_sec=4*3600+17*60; g_rf.sd_mounted=true; g_rf.twin_anom=1; g_rf.deauth_pps=0; g_rf.deauth_total=42;
  strcpy(g_rf.flagged_ssid,"CoffeeHouse_Guest"); g_rf.rf_activity=46; g_rf.jam_channels=1;
  int spec[13]={22,18,30,64,40,72,58,20,26,48,80,30,12}; for(int i=0;i<13;i++) g_rf.spec_2g[i]=spec[i];
  ble(0,0,"\x4f\x2a\x91",BLE_AIRTAG,-58,9,true,"AirTag");
  ble(1,0xA4CF12,"\xc4\x10\x7e",BLE_FLOCK,-71,14,false,"Cam Battery");
  ble(2,0xB41E52,"\x88\x3d\x02",BLE_FLOCK,-79,22,false,"Flock Wi-Fi"); g_rf.ble[2].via=1;
  ble(3,0,"\x21\x9b\xe0",BLE_TILE,-84,3,false,"Tile"); g_rf.ble[3].away=true;
  ble(4,0x3C286D,"\x5a\x5a\x01",BLE_GENERIC,-66,40,false,"Pixel Buds");
  ble(5,0,"\x77\x01\x3c",BLE_META_GLASSES,-90,2,false,"Ray-Ban Meta");
  ble(6,0,"\x19\x44\xa0",BLE_DRONE_RID,-69,31,false,"Drone RID");
  /* decoded Remote ID drones */
  rd_drone_t *d=&g_rf.drones[0]; rd_drone_clear(d); strcpy(d->id,"1581F5FHC236Q00B"); strcpy(d->text,"Roof inspection");
  d->airborne=true; d->located=true; d->lat=37.77490; d->lon=-122.41940; d->pilot=true; d->pilot_lat=37.77310; d->pilot_lon=-122.42110;
  d->alt=184; d->height=118; d->speed=6.5f; d->heading=120; d->rssi=-69; d->last_ms=1; d->mac[0]=0x5A; d->mac[3]=0x19; d->mac[4]=0x44; d->mac[5]=0xA0;
  d=&g_rf.drones[1]; rd_drone_clear(d); strcpy(d->id,"F3411-DEMO-7781"); d->emergency=true; d->airborne=true; d->located=true;
  d->mac[0]=0x60; d->mac[1]=0x60; d->mac[2]=0x1F; d->mac[3]=0x2B; d->mac[4]=0x7C; d->mac[5]=0x55;
  d->lat=37.7801; d->lon=-122.4102; d->alt=92; d->height=61; d->speed=12.0f; d->rssi=-81; d->via=1; d->last_ms=2;
  /* a fake AP */
  rf_fake_t *f=&g_rf.fakes[0]; f->mac[0]=0x02; f->mac[3]=0x6E; f->mac[4]=0x3F; f->mac[5]=0x01; f->channel=6; f->rssi=-58; f->names=7;
  strcpy(f->name[0],"attwifi"); strcpy(f->name[1],"Starbucks WiFi"); f->last_ms=1; g_rf.fake_aps=1;
  ap(0,"CoffeeHouse_Guest",6,0,-48,0,false,true); ap(1,"NETGEAR-5G",36,1,-55,2,true,false);
  ap(2,"Studio Booth",11,0,-61,3,true,false); ap(3,"xfinitywifi",1,0,-67,0,false,false);
  ap(4,"",6,0,-73,2,false,false); ap(5,"Linksys_2F",11,0,-80,1,false,false); ap(6,"DIRECT-HP-Print",6,0,-82,2,false,false);
  g_rf.aps[1].wps=true; g_rf.aps[6].auth_mode=4;   /* NETGEAR-5G with WPS, the printer still on WPA/WPA2 */
  /* deauth watch: a burst over the last few seconds */
  { int dh[RF_DEAUTH_HIST]={0}; dh[22]=1; dh[25]=3; dh[26]=6; dh[27]=4; dh[28]=2; dh[29]=1;
    for(int i=0;i<RF_DEAUTH_HIST;i++) g_rf.deauth_hist[i]=dh[i]; g_rf.deauth_10s=17;
    rf_kick_t *k=&g_rf.kicks[0]; memcpy(k->bssid,g_rf.aps[2].bssid,6); memcpy(k->from,g_rf.aps[2].bssid,6); memset(k->to,0xFF,6);
    k->reason=7; k->channel=11; k->rssi=-63; k->ms=1; }
  /* Home Guard: home saved, one stranger using its name */
  strcpy(g_rf.home_ssid,"Studio Booth"); g_rf.home_radios=2; g_rf.home_checks=214; g_rf.hg_count=2;
  { rf_hg_warn_t *w=&g_rf.hg[0]; w->kind=HG_STRANGER; w->bssid[0]=0x02; w->bssid[2]=0x13; w->bssid[3]=0x37; w->bssid[4]=0xC0; w->bssid[5]=0x01;
    w->channel=6; w->rssi=-52; w->auth=0; w->ms=1;
    w=&g_rf.hg[1]; w->kind=HG_WPS; memcpy(w->bssid,g_rf.aps[2].bssid,6); w->channel=11; w->rssi=-61; w->auth=3; w->wps=true; w->ms=1; }
  /* Zigbee / Thread networks */
  g_rf.mesh_capable=true; g_rf.mesh_listen_ch=20; g_rf.mesh_count=3;
  { int ed[16]={-92,-90,-88,-91,-71,-86,-89,-93,-84,-78,-90,-94,-62,-88,-91,-89}; for(int i=0;i<16;i++) g_rf.ed_dbm[i]=ed[i]; }
  { rf_mesh_t *m=&g_rf.meshes[0]; m->pan=0x1A62; m->channel=15; m->rssi=-71; m->devices=9; m->frames=212; m->last_ms=1;
    m=&g_rf.meshes[1]; m->pan=0xFACE; m->channel=25; m->rssi=-66; m->thread=true; m->devices=4; m->frames=88; m->last_ms=1;
    m=&g_rf.meshes[2]; m->pan=0x0B7E; m->channel=20; m->rssi=-84; m->devices=2; m->frames=17; m->last_ms=1; }
  g_rf.csi_active=true; g_rf.csi_armed=true; g_rf.csi_thresh=55; g_rf.csi_motion=24; g_rf.csi_breaches=3;
  for(int i=0;i<RF_CSI_WAVE_LEN;i++) g_rf.csi_wave[i]=18+(int)(10*sin(i*0.5))+(i>44&&i<52?40:0);
  /* --- demo audio --- */
  g_fq.mic_active=true; g_fq.bpm_x10=1278; g_fq.target_bpm_x10=1240; g_fq.pitch_pct_x100=-297; g_fq.camelot_idx=7; g_fq.key_conf=82;
  g_fq.scale_mask=0xAB5; g_fq.spl=72; g_fq.spl_db=96; g_fq.peak_db=101; g_fq.low_pct=78; g_fq.mid_pct=55; g_fq.high_pct=41;
  int eq[12]={88,80,66,58,52,47,44,50,38,30,24,18}; int ch[12]={60,10,42,12,55,20,8,70,15,48,12,30};
  for(int i=0;i<12;i++){g_fq.eq[i]=eq[i]; g_fq.chroma[i]=ch[i];}
  strcpy(g_fq.last_id_status,"CLIP SAVED: clip_0007.wav");
  g_fq.tag_count=3; for(int i=0;i<3;i++){ g_fq.tags[i].ts_sec=1800+i*420; g_fq.tags[i].bpm_x10=1260+i*10; g_fq.tags[i].camelot_idx=6+i; snprintf(g_fq.tags[i].label,28,"clip_%04d.wav",5+i);}
  /* --- demo LoRa --- */
  g_lr.hw_present=true; g_lr.mode=LORA_MODE_BOTH; g_lr.freq_khz=906875; g_lr.active_rx_net=LORA_NET_MESHTASTIC; g_lr.noise_dbm=-112; g_lr.rx_mt_count=184; g_lr.rx_mc_count=63; g_lr.rx_dupes=41;
  strcpy(g_lr.last_info,"MT NodeInfo: Ridge Relay (!a3f2)");
  msg(0,LORA_NET_MESHCORE,false,"Hilltop","Repeater back up after the storm",-97,6,2,45);
  msg(1,LORA_NET_MESHTASTIC,true,"OBSIDIA-7C4E","Anyone on LongFast tonight?",0,0,0,130);
  msg(2,LORA_NET_MESHTASTIC,false,"Ridge Relay","Loud and clear from the ridge",-104,-3,3,300);
  msg(3,LORA_NET_MESHCORE,false,"KD9-Base","Net check-in at 2100 local",-89,8,1,900);
  g_lr.msg_count=4;
  node(0,LORA_NET_MESHCORE,"Hilltop",-97,6,2,2,31,45); node(1,LORA_NET_MESHTASTIC,"Ridge Relay",-104,-3,3,0,52,300);
  node(2,LORA_NET_MESHCORE,"KD9-Base",-89,8,1,1,17,900); node(3,LORA_NET_MESHTASTIC,"Trail Cam 2",-112,-9,4,0,6,2400);
  g_lr.node_count=4;

  obsidia_ui_init();
  save("00_home_blue");
  ev(IN_KEY,'3'); save("01_home_audio");
  ev(IN_KEY,'4'); save("02_home_lora");
  go(0,0); save("10_surveillance");
  go(0,1); save("13_wifi_ids");
  go(0,2); save("11_drone_rf");
  /* Signal Finder on the top Surveillance row, walking closer */
  go(0,0); save("10_surveillance"); ev(IN_ACTION,0);
  { int walk[]={-88,-86,-87,-84,-82,-83,-79,-77,-78,-74,-72,-70,-71,-67,-66,-63,-64,-61,-59,-60,-57,-55};
    for(unsigned i=0;i<sizeof walk/sizeof *walk;i++){ g_rf.focus_on=true; g_rf.focus_rssi=walk[i]; g_rf.focus_hits++; g_rf.focus_ms=now_ms; obsidia_ui_render(&g_rf,&g_fq,&g_lr,now_ms); now_ms+=400; } }
  g_rf.focus_ms=now_ms; save("14_signal_finder"); ev(IN_HOME,0);
  go(1,0); save("20_wifi_recon");
  go(1,3); save("21_security_check");
  go(0,4); save("15_home_guard");
  /* Watch Mode on the top Surveillance row, after a few checks */
  go(0,0); obsidia_ui_render(&g_rf,&g_fq,&g_lr,now_ms); ev(IN_ACTION,0); ev(IN_ACTION,0); ev(IN_HOME,0);
  for(int i=0;i<7;i++){ if(i<4) g_rf.ble[0].last_ms=now_ms+1000; now_ms+=31000; g_now_us=(int64_t)now_ms*1000; obsidia_ui_render(&g_rf,&g_fq,&g_lr,now_ms); }
  go(0,5); save("16_watch");
  go(0,6); save("17_zigbee_scan");
  go(2,0); save("30_track_id");
  go(2,2); save("32_camelot");
  go(2,3); save("33_soundcheck");
  go(3,0); save("40_mesh_chat");
  go(3,1); save("41_nodes");
  go(4,0);
  /* regression: input stamped a few ms after the frame time must not start the
   * screensaver (if it does, 50_system.png shows the screensaver) */
  { input_event_t e={IN_NONE,0,0,0}; g_now_us=(int64_t)(now_ms+20)*1000; obsidia_ui_handle_input(&e); }
  save("50_system");
  /* SYSTEM > FIRMWARE UPDATE with a new version found, then the download card */
  { extern ota_status_t g_ota; g_ota.phase=OTA_AVAILABLE; strcpy(g_ota.latest,"2.5.0"); strcpy(g_ota.msg,"VERSION 2.5.0 IS READY TO INSTALL");
    for(int i=0;i<8;i++) ev(IN_DOWN,0); save("51_update");
    g_ota.phase=OTA_DOWNLOADING; g_ota.pct=62; strcpy(g_ota.msg,"DOWNLOADING"); go(0,0); save("52_update_progress");
    memset(&g_ota,0,sizeof g_ota); }
  now_ms += 6*60*1000; save("60_screensaver");   /* 6 min idle: default timeout is 5 */
  return 0;
}
