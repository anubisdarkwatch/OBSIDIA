/* Drives the real deck UI (main/obsidia_ui.c) with demo data and saves one frame per screen. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "obsidia_ui.h"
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
static void ble(int i,const char*mac3,ble_kind_t k,int rssi,int seen,bool sh,const char*l){ rf_ble_t *b=&g_rf.ble[i]; b->mac[3]=mac3[0];b->mac[4]=mac3[1];b->mac[5]=mac3[2]; b->kind=k;b->rssi=rssi;b->seen=seen;b->is_shadow=sh;b->last_ms=1; strcpy(b->label,l); }
static void ap(int i,const char*s,int ch,int band,int rssi,int auth,bool ax,bool tw){ rf_ap_t*a=&g_rf.aps[i]; strcpy(a->ssid,s);a->channel=ch;a->band=band;a->rssi=rssi;a->auth_lvl=auth;a->is_wifi6=ax;a->flag_twin=tw;a->last_ms=1;a->bssid[3]=0x3a+i;a->bssid[4]=0x91;a->bssid[5]=0x10+i*7; }
static void msg(int i,lora_net_t n,bool out,const char*s,const char*t,int rssi,int snr,int h,int age){ lora_msg_t*m=&g_lr.msgs[i]; m->net=n;m->outgoing=out;strcpy(m->sender,s);strcpy(m->text,t);m->rssi=rssi;m->snr=snr;m->hops=h;m->age_sec=age; }
static void node(int i,lora_net_t n,const char*s,int rssi,int snr,int h,int role,int pk,int age){ lora_node_t*d=&g_lr.nodes[i]; d->net=n;strcpy(d->name,s);d->rssi=rssi;d->snr=snr;d->hops=h;d->role=role;d->pkts=pk;d->age_sec=age; }

int main(void){
  /* --- demo RF data --- */
  g_rf.ap_2g=14; g_rf.ap_5g=6; g_rf.ap_open=2; g_rf.ble_total=11; g_rf.ble_trackers=2; g_rf.ble_drones=1;
  g_rf.threat_score=38; g_rf.uptime_sec=4*3600+17*60; g_rf.sd_mounted=true; g_rf.twin_anom=1; g_rf.deauth_pps=0; g_rf.deauth_total=42;
  strcpy(g_rf.flagged_ssid,"CoffeeHouse_Guest"); g_rf.rf_activity=46; g_rf.jam_channels=1;
  int spec[13]={22,18,30,64,40,72,58,20,26,48,80,30,12}; for(int i=0;i<13;i++) g_rf.spec_2g[i]=spec[i];
  ble(0,"\x4f\x2a\x91",BLE_AIRTAG,-58,9,true,"AirTag");
  ble(1,"\xc4\x10\x7e",BLE_DRONE_RID,-71,14,false,"DJI Mini 4");
  ble(2,"\x88\x3d\x02",BLE_FLOCK,-79,22,false,"Flock LPR");
  ble(3,"\x21\x9b\xe0",BLE_TILE,-84,3,false,"Tile");
  ble(4,"\x5a\x5a\x01",BLE_GENERIC,-66,40,false,"Pixel Buds");
  ble(5,"\x77\x01\x3c",BLE_META_GLASSES,-90,2,false,"Ray-Ban Meta");
  ap(0,"CoffeeHouse_Guest",6,0,-48,0,false,true); ap(1,"NETGEAR-5G",36,1,-55,2,true,false);
  ap(2,"Studio Booth",11,0,-61,3,true,false); ap(3,"xfinitywifi",1,0,-67,0,false,false);
  ap(4,"",6,0,-73,2,false,false); ap(5,"Linksys_2F",11,0,-80,1,false,false); ap(6,"DIRECT-HP-Print",6,0,-82,2,false,false);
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
  go(0,2); save("11_drone_rf");
  go(1,0); save("20_wifi_recon");
  go(2,0); save("30_track_id");
  go(2,2); save("32_camelot");
  go(2,3); save("33_soundcheck");
  go(3,0); save("40_mesh_chat");
  go(3,1); save("41_nodes");
  go(4,0); save("50_system");
  return 0;
}
