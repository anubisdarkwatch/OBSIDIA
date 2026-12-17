/* ==========================================================================
 * OBSIDIA v2.2 — Echo Show 5 (960x480) 60 FPS Cyber-Hacker OS
 * Features:
 *  - 60 FPS Egyptian Hieroglyph Matrix Rain (16 custom pixel-crisp hieroglyphs)
 *  - Fullscreen 5-Pillar Swipeable Carousel (Blue, Red, DJ/Audio, LoRa, System)
 *  - Native Android Bridge (ObsidiaBridge) for BLE Surveillance & Wi-Fi Recon
 *  - Real-Time Far-Field Mic Web Audio DSP (BPM, 24-Key Camelot Wheel, 32-Band RTA)
 *  - Live T-Deck / T-Dongle C5 Wi-Fi Sensor Bridge (Meshtastic + MeshCore + IDS)
 * ========================================================================== */

const PILLARS = [
  { id: 'blue',   title: 'BLUE TEAM',   sub: 'ANTI-SURVEILLANCE // DEFENSE', acc: '#00f8ff', icon: 'assets/icon_blue.jpg',   cta: '[ OPEN BLUE TEAM ]',  tabs: ['SURVEILLANCE', 'WI-FI IDS', 'CSI TRIPWIRE'] },
  { id: 'red',    title: 'RED TEAM',    sub: 'RECON // AUDIT // PROBES',     acc: '#ff143c', icon: 'assets/icon_red.jpg',    cta: '[ OPEN RED TEAM ]',   tabs: ['WI-FI RECON', 'PROBE OSINT', 'LAB BEACON'] },
  { id: 'audio',  title: 'DJ // AUDIO', sub: 'BPM // KEY // LIVE BOOTH',     acc: '#d444ff', icon: 'assets/icon_music.jpg',  cta: '[ OPEN DJ DECK ]',    tabs: ['BPM & KEY DECK', 'SPECTRUM & SPL'] },
  { id: 'lora',   title: 'LORA MESH',   sub: 'MESHTASTIC // MESHCORE',       acc: '#00ff76', icon: 'assets/icon_lora.jpg',   cta: '[ OPEN LORA MESH ]',  tabs: ['MESH CHAT', 'NODES & 915 MHZ'] },
  { id: 'system', title: 'SYSTEM',      sub: 'BRIDGE // RAIN // ECHO-5',     acc: '#ff143c', icon: 'assets/anubis_splash.jpg', cta: '[ OPEN SYSTEM ]',   tabs: ['SYSTEM CONTROL'] },
];

const STATE = {
  view: 'home',       // 'home' | 'tool'
  pillarIdx: 0,
  tabIdx: 0,
  rainMode: 'HIGH',   // 'HIGH' | 'NORMAL' | 'OFF'
  demoMode: !window.ObsidiaBridge,
  bridgeUrl: localStorage.getItem('obsidia_bridge') || 'http://192.168.4.1',
  bridgeLinked: false,
  loraMode: 'BOTH',   // 'BOTH' | 'MESHTASTIC' | 'MESHCORE'
  ble: [],
  aps: [],
  probes: [],
  deauthPps: 0,
  evilTwins: 0,
  csiArmed: false,
  csiWave: new Array(48).fill(18),
  loraMsgs: [],
  loraNodes: [],
  loraNoise: -112,
  // DJ Audio DSP
  micActive: false,
  bpm: 0,
  tapTimes: [],
  camelot: '8A',
  keyName: 'Am',
  mixNeighbors: ['7A', '9A', '8B'],
  splPct: 0,
  beatHit: false,
  chroma: new Array(12).fill(10),
  spectrum: new Array(32).fill(8),
};

// ===== 1. 60 FPS EGYPTIAN HIEROGLYPH MATRIX RAIN =====
const HIEROGLYPHS = [
  [0x1C,0x22,0x22,0x1C,0x08,0x3E,0x08,0x08,0x08], // Ankh
  [0x00,0x3E,0x41,0x5D,0x49,0x3E,0x14,0x22,0x01], // Eye of Horus
  [0x3E,0x08,0x3E,0x08,0x3E,0x1C,0x1C,0x3E,0x7F], // Djed
  [0x08,0x00,0x08,0x1C,0x1C,0x3E,0x3E,0x7F,0x7F], // Pyramid
  [0x22,0x1C,0x3E,0x7F,0x3E,0x7F,0x3E,0x1C,0x22], // Scarab
  [0x00,0x2A,0x55,0x00,0x2A,0x55,0x00,0x2A,0x55], // Water
  [0x0C,0x1E,0x1E,0x1C,0x1C,0x0C,0x08,0x08,0x1C], // Feather
  [0x00,0x1C,0x22,0x49,0x49,0x49,0x22,0x1C,0x00], // Sun
  [0x08,0x08,0x49,0x2A,0x1C,0x2A,0x49,0x08,0x08], // Star
  [0x30,0x58,0x08,0x08,0x08,0x08,0x08,0x14,0x22], // Was Scepter
  [0x00,0x1C,0x22,0x41,0x41,0x22,0x1C,0x7F,0x00], // Shen
  [0x0C,0x1C,0x1E,0x1E,0x1C,0x18,0x18,0x18,0x18], // Reed
  [0x1C,0x22,0x20,0x10,0x08,0x08,0x08,0x08,0x08], // Crook
  [0x00,0x08,0x1C,0x08,0x00,0x63,0x77,0x7F,0x7F], // Horizon
  [0x28,0x28,0x3C,0x3E,0x1C,0x1C,0x18,0x18,0x38], // Jackal
  [0x1C,0x2A,0x3E,0x1C,0x08,0x10,0x1E,0x02,0x3E], // Uraeus
];

const rainCanvas = document.getElementById('rainCanvas');
const rctx = rainCanvas.getContext('2d');
let rainCols = [];

function initRain() {
  rainCanvas.width = window.innerWidth;
  rainCanvas.height = window.innerHeight;
  const colW = 24;
  const n = Math.ceil(rainCanvas.width / colW);
  rainCols = Array.from({ length: n }, (_, i) => ({
    x: i * colW + 4,
    y: Math.random() * rainCanvas.height,
    speed: 1.4 + Math.random() * 2.6,
    len: 7 + Math.floor(Math.random() * 9),
    seed: Math.floor(Math.random() * 999),
  }));
}

function drawGlyph(ctx, x, y, idx, color) {
  const g = HIEROGLYPHS[idx & 15];
  ctx.fillStyle = color;
  for (let r = 0; r < 9; r++) {
    const row = g[r];
    if (!row) continue;
    for (let c = 0; c < 7; c++) {
      if (row & (1 << (6 - c))) ctx.fillRect(x + c * 2, y + r * 2, 2, 2);
    }
  }
}

function tickRain(ts) {
  requestAnimationFrame(tickRain);
  rctx.fillStyle = '#000000';
  rctx.fillRect(0, 0, rainCanvas.width, rainCanvas.height);
  if (STATE.rainMode === 'OFF') return;

  const mult = STATE.rainMode === 'HIGH' ? 1.0 : 0.55;
  const acc = PILLARS[STATE.pillarIdx].acc;
  const cellH = 22;

  for (let i = 0; i < rainCols.length; i++) {
    const col = rainCols[i];
    col.y += col.speed;
    if (col.y - col.len * cellH > rainCanvas.height) {
      col.y = -cellH;
      col.speed = 1.4 + Math.random() * 2.6;
    }
    const headRow = Math.floor(col.y / cellH);
    for (let t = 0; t < col.len; t++) {
      const rr = headRow - t;
      const py = rr * cellH;
      if (py < -cellH || py > rainCanvas.height) continue;
      const gIdx = (col.seed + rr * 7 + (t === 0 ? Math.floor(ts / 140) : 0)) & 15;
      let color;
      if (t === 0) color = (i % 5 === 0) ? acc : '#ff5270';
      else if (t === 1) color = `rgba(255, 20, 60, ${0.85 * mult})`;
      else {
        const fade = Math.max(0.08, (1 - t / col.len) * 0.55 * mult);
        color = `rgba(210, 12, 46, ${fade.toFixed(2)})`;
      }
      drawGlyph(rctx, col.x, py, gIdx, color);
    }
  }
}
window.addEventListener('resize', initRain);
initRain();
requestAnimationFrame(tickRain);

// ===== 2. BOOT SPLASH =====
let splashDone = false;
function runSplash() {
  const fill = document.getElementById('splashFill');
  let pct = 0;
  const iv = setInterval(() => {
    pct += 6;
    fill.style.width = Math.min(100, pct) + '%';
    if (pct >= 100) {
      clearInterval(iv);
      setTimeout(skipSplash, 450);
    }
  }, 85);
}
function skipSplash() {
  if (splashDone) return;
  splashDone = true;
  document.getElementById('splash').classList.add('done');
}
runSplash();

// ===== 3. DEMO TELEMETRY + NATIVE ANDROID BRIDGE + T-DECK BRIDGE =====
function seedDemoData() {
  STATE.ble = [
    { label: 'Apple AirTag', tag: 'SHADOW', mac: 'D4:90:9C:A1:2F:08', rssi: -54, col: '#ff143c' },
    { label: 'Flock Safety Cam', tag: 'FLOCK LPR', mac: '70:B3:D5:1E:90:4A', rssi: -64, col: '#ffa800' },
    { label: 'Axon Body 4', tag: 'AXON CAM', mac: '00:25:DF:88:12:C1', rssi: -71, col: '#00f8ff' },
    { label: 'Meta Ray-Ban', tag: 'META RB', mac: 'B4:6B:FC:33:77:09', rssi: -68, col: '#d444ff' },
    { label: 'Flipper Zero', tag: 'FLIPPER', mac: '80:E1:26:44:9A:11', rssi: -76, col: '#d444ff' },
  ];
  STATE.aps = [
    { ssid: 'OBSIDIA-LAB-5G', bssid: 'A4:CF:12:88:11:02', ch: 6, rssi: -48, auth: 'WPA3' },
    { ssid: 'CoffeeGuest_Free', bssid: 'C0:56:27:44:9B:10', ch: 1, rssi: -61, auth: 'OPEN' },
    { ssid: 'HomeNet_2.4', bssid: 'E8:9F:80:22:3A:7F', ch: 11, rssi: -69, auth: 'WPA2' },
    { ssid: 'LegacyCAM_04', bssid: '34:CE:00:91:55:B2', ch: 3, rssi: -74, auth: 'WEP' },
  ];
  STATE.probes = [
    { ssid: 'DeltaSkyClub_WiFi', mac: '62:A1:4F:10:88:2C', rssi: -59 },
    { ssid: 'StudioBooth_5G', mac: '9A:44:21:7C:19:0E', rssi: -66 },
  ];
  STATE.loraMsgs = [
    { net: 'MT', sender: '!K9ANB', text: 'LongFast: Roof repeater online!', rssi: -88, snr: 8 },
    { net: 'MC', sender: 'DarkOwl', text: 'MeshCore Public: Loud and clear on 910.525', rssi: -96, snr: 5 },
    { net: 'MT', sender: '!Relay4', text: 'Node advert // Hop 1', rssi: -102, snr: 3 },
  ];
  STATE.loraNodes = [
    { net: 'MT', name: '!K9ANB', rssi: -88, snr: 8 },
    { net: 'MC', name: 'DarkOwl', rssi: -96, snr: 5 },
    { net: 'MT', name: '!Relay4', rssi: -102, snr: 3 },
  ];
}
if (STATE.demoMode) seedDemoData();

// Called by MainActivity.java when native Android BLE/Wi-Fi scans arrive
window.onNativeBle = function(jsonStr) {
  try {
    const arr = JSON.parse(jsonStr);
    if (Array.isArray(arr)) { STATE.ble = arr; STATE.demoMode = false; }
  } catch (e) {}
};
window.onNativeWifi = function(jsonStr) {
  try {
    const arr = JSON.parse(jsonStr);
    if (Array.isArray(arr)) { STATE.aps = arr; STATE.demoMode = false; }
  } catch (e) {}
};

// Poll T-Deck / T-Dongle C5 bridge if reachable
async function pollBridge() {
  try {
    const ctrl = new AbortController();
    const t = setTimeout(() => ctrl.abort(), 1400);
    const res = await fetch(`${STATE.bridgeUrl}/api/state`, { signal: ctrl.signal });
    clearTimeout(t);
    if (res.ok) {
      const d = await res.json();
      STATE.bridgeLinked = true;
      if (typeof d.deauth_pps === 'number') STATE.deauthPps = d.deauth_pps;
      if (typeof d.twin_anom === 'number') STATE.evilTwins = d.twin_anom;
      if (typeof d.csi_armed === 'boolean') STATE.csiArmed = d.csi_armed;
    } else {
      STATE.bridgeLinked = false;
    }
  } catch (_) {
    STATE.bridgeLinked = false;
  }
  const b = document.getElementById('bBridge');
  b.textContent = STATE.bridgeLinked ? 'BRIDGE: LINKED' : 'BRIDGE: LOCAL';
  b.className = 'badge ' + (STATE.bridgeLinked ? 'badge-emerald' : '');
}
setInterval(pollBridge, 3500);

// ===== 4. FAR-FIELD MIC WEB AUDIO DSP (BPM + 24-KEY CAMELOT + 32-BAND RTA) =====
let audioCtx = null, analyser = null, freqData = null, prevBass = 0, lastBeatMs = 0;
const KS_MAJOR = [6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88];
const KS_MINOR = [6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17];
const CAM_MAJ = ['8B','3B','10B','5B','12B','7B','2B','9B','4B','11B','6B','1B'];
const CAM_MIN = ['5A','12A','7A','2A','9A','4A','11A','6A','1A','8A','3A','10A'];
const NOTE_NAMES = ['C','Db','D','Eb','E','F','Gb','G','Ab','A','Bb','B'];

async function startMicDsp() {
  if (STATE.micActive) return;
  try {
    const stream = await navigator.mediaDevices.getUserMedia({ audio: true });
    audioCtx = new (window.AudioContext || window.webkitAudioContext)();
    const src = audioCtx.createMediaStreamSource(stream);
    analyser = audioCtx.createAnalyser();
    analyser.fftSize = 2048;
    analyser.smoothingTimeConstant = 0.72;
    src.connect(analyser);
    freqData = new Uint8Array(analyser.frequencyBinCount);
    STATE.micActive = true;
    showToast('FAR-FIELD MIC DSP ACTIVE');
  } catch (e) {
    showToast('MIC PERMISSION NEEDED');
  }
}

function tickAudioDsp() {
  requestAnimationFrame(tickAudioDsp);
  if (STATE.micActive && analyser && freqData) {
    analyser.getByteFrequencyData(freqData);
    const sr = audioCtx.sampleRate;
    const binHz = sr / analyser.fftSize;

    // 32-band RTA + Booth SPL
    let sum = 0;
    for (let i = 0; i < 32; i++) {
      const b0 = Math.floor(Math.pow(1.18, i));
      const b1 = Math.max(b0 + 1, Math.floor(Math.pow(1.18, i + 1)));
      let acc = 0, cnt = 0;
      for (let b = b0; b < b1 && b < freqData.length; b++) { acc += freqData[b]; cnt++; }
      const val = cnt ? Math.round((acc / cnt) * 100 / 255) : 0;
      STATE.spectrum[i] = val;
      sum += val;
    }
    STATE.splPct = Math.min(100, Math.round(sum / 22));

    // Sub-bass onset BPM
    const bass = (freqData[2] + freqData[3] + freqData[4] + freqData[5]) / 4;
    const now = performance.now();
    STATE.beatHit = (bass > 145 && bass - prevBass > 28 && (now - lastBeatMs) > 310);
    if (STATE.beatHit) {
      const dt = now - lastBeatMs;
      lastBeatMs = now;
      if (dt > 320 && dt < 900) {
        const inst = 60000 / dt;
        STATE.bpm = STATE.bpm ? (STATE.bpm * 0.82 + inst * 0.18) : inst;
      }
    }
    prevBass = bass * 0.6 + prevBass * 0.4;

    // 12-semitone Chromagram -> Krumhansl-Schmuckler Camelot Key
    const ch = new Float32Array(12);
    for (let b = 4; b < 180; b++) {
      const hz = b * binHz;
      if (hz < 65 || hz > 2200) continue;
      const midi = Math.round(69 + 12 * Math.log2(hz / 440));
      ch[((midi % 12) + 12) % 12] += freqData[b];
    }
    const mx = Math.max(1, ...ch);
    for (let i = 0; i < 12; i++) STATE.chroma[i] = Math.round((ch[i] / mx) * 100);
    let bestScore = -1e9, bestCam = '8A', bestName = 'Am';
    for (let root = 0; root < 12; root++) {
      let sm = 0, sn = 0;
      for (let i = 0; i < 12; i++) {
        const v = ch[(root + i) % 12];
        sm += v * KS_MAJOR[i];
        sn += v * KS_MINOR[i];
      }
      if (sm > bestScore) { bestScore = sm; bestCam = CAM_MAJ[root]; bestName = NOTE_NAMES[root]; }
      if (sn > bestScore) { bestScore = sn; bestCam = CAM_MIN[root]; bestName = NOTE_NAMES[root] + 'm'; }
    }
    if (STATE.splPct > 14) { STATE.camelot = bestCam; STATE.keyName = bestName; }
  } else if (STATE.demoMode) {
    // Subtle idle animation when mic isn't started yet
    const t = performance.now() / 180;
    for (let i = 0; i < 32; i++) STATE.spectrum[i] = Math.round(16 + 22 * Math.abs(Math.sin(t * 0.4 + i * 0.35)));
    for (let i = 0; i < 12; i++) STATE.chroma[i] = Math.round(18 + 30 * Math.abs(Math.sin(t * 0.3 + i * 0.7)));
  }

  // Draw live spectrum canvas if currently visible
  const sc = document.getElementById('specCanvas');
  if (sc) {
    const ctx = sc.getContext('2d');
    const w = sc.width, h = sc.height;
    ctx.fillStyle = '#000';
    ctx.fillRect(0, 0, w, h);
    const bw = Math.floor((w - 20) / 32);
    for (let i = 0; i < 32; i++) {
      const bh = Math.max(4, Math.round((STATE.spectrum[i] / 100) * (h - 16)));
      ctx.fillStyle = STATE.spectrum[i] > 76 ? '#ff143c' : STATE.spectrum[i] > 48 ? '#ffd428' : '#d444ff';
      ctx.fillRect(10 + i * bw, h - 8 - bh, bw - 3, bh);
      ctx.fillStyle = '#fff';
      ctx.fillRect(10 + i * bw, h - 8 - bh, bw - 3, 2);
    }
  }
}
requestAnimationFrame(tickAudioDsp);

function tapTempo() {
  const now = performance.now();
  STATE.tapTimes = STATE.tapTimes.filter(t => now - t < 2600);
  STATE.tapTimes.push(now);
  if (STATE.tapTimes.length >= 2) {
    let sum = 0;
    for (let i = 1; i < STATE.tapTimes.length; i++) sum += STATE.tapTimes[i] - STATE.tapTimes[i - 1];
    STATE.bpm = 60000 / (sum / (STATE.tapTimes.length - 1));
    render();
  }
}

// ===== 5. UI RENDERING =====
function showToast(msg) {
  const el = document.getElementById('toast');
  el.textContent = msg;
  el.classList.remove('hidden');
  clearTimeout(window._toastT);
  window._toastT = setTimeout(() => el.classList.add('hidden'), 2000);
}

function ledBarHtml(rssi, col) {
  const pct = Math.max(10, Math.min(100, Math.round((rssi + 100) * 100 / 60)));
  const lit = Math.round(pct / 10);
  let html = `<div class="led-bar" style="--rc:${col}">`;
  for (let i = 0; i < 10; i++) html += `<span class="led-seg ${i < lit ? 'on' : ''}"></span>`;
  return html + '</div>';
}

function getHeroMetrics(p) {
  if (p.id === 'blue') {
    const alerts = STATE.ble.filter(b => b.tag !== 'BLE').length;
    return [
      [alerts, 'ALERTS', alerts > 0 ? '#ff143c' : '#00ff76'],
      [STATE.ble.length, 'BLE LIVE', '#00f8ff'],
      [STATE.deauthPps > 0 ? 'ALERT' : 'ARMED', 'WI-FI IDS', STATE.deauthPps > 0 ? '#ff143c' : '#00ff76'],
    ];
  }
  if (p.id === 'red') {
    const open = STATE.aps.filter(a => a.auth === 'OPEN' || a.auth === 'WEP').length;
    return [
      [STATE.aps.length, 'APs LIVE', '#ffffff'],
      [open, 'OPEN / WEP', '#ffa800'],
      [STATE.probes.length, 'PROBES', '#ff143c'],
    ];
  }
  if (p.id === 'audio') {
    return [
      [STATE.bpm > 20 ? STATE.bpm.toFixed(1) : '--.-', 'BPM', '#ffd428'],
      [`${STATE.camelot} ${STATE.keyName}`, 'KEY', '#d444ff'],
      [`${STATE.splPct}%`, 'BOOTH SPL', STATE.splPct > 85 ? '#ff143c' : '#00ff76'],
    ];
  }
  if (p.id === 'lora') {
    return [
      [STATE.loraMode, 'MODE', '#00ff76'],
      ['915', 'MHZ US', '#ffffff'],
      [STATE.loraNodes.length, 'NODES', '#ffd428'],
    ];
  }
  return [
    [STATE.bridgeLinked ? 'LINKED' : 'LOCAL', 'T-DECK', STATE.bridgeLinked ? '#00ff76' : '#ff143c'],
    [STATE.rainMode, 'GLYPH RAIN', '#ffd428'],
    [STATE.micActive ? 'LIVE' : 'STANDBY', 'MIC ARRAY', '#00f8ff'],
  ];
}

function render() {
  const stage = document.getElementById('stage');
  const topLeft = document.getElementById('topLeft');
  const topCenter = document.getElementById('topCenter');
  const p = PILLARS[STATE.pillarIdx];

  if (STATE.view === 'home') {
    topLeft.innerHTML = `<img src="assets/anubis_splash.jpg" class="top-logo" /><span class="brand-name">OBSIDIA</span><span class="brand-ver">ECHO-5</span>`;
    topCenter.innerHTML = '';
    const metrics = getHeroMetrics(p);
    stage.innerHTML = `
      <div class="carousel-wrap" style="--acc:${p.acc}">
        <button class="peek-btn peek-left" onclick="stepPillar(-1)">&lt;</button>
        <div class="cyber-box hero-card" onclick="openPillar()">
          <div class="hero-top-bar"></div>
          <div class="hero-header">
            <div class="medallion-frame"><img src="${p.icon}" class="medallion-img" /></div>
            <div class="hero-info">
              <div class="hero-title">${p.title}</div>
              <div class="hero-sub">${p.sub}</div>
              <div class="hero-metrics">
                ${metrics.map(([v, l, c]) => `
                  <div class="metric-box" style="--mc:${c}">
                    <div class="metric-val">${v}</div>
                    <div class="metric-lbl">${l}</div>
                  </div>
                `).join('')}
              </div>
            </div>
          </div>
          <button class="cta-btn">${p.cta}</button>
        </div>
        <button class="peek-btn peek-right" onclick="stepPillar(1)">&gt;</button>
        <div class="dots">
          ${PILLARS.map((pl, idx) => `<div class="dot ${idx === STATE.pillarIdx ? 'active' : ''}" style="--acc:${pl.acc}" onclick="jumpPillar(${idx})"></div>`).join('')}
        </div>
      </div>`;
    return;
  }

  // Active Tool View
  topLeft.innerHTML = `<button class="back-btn" onclick="goHome()">&lt; BACK</button>`;
  topCenter.innerHTML = `<span style="color:${p.acc}">${p.title}</span>`;

  const tabsHtml = `
    <div class="tool-tabs" style="--acc:${p.acc}">
      ${p.tabs.map((t, i) => `<button class="tab-btn ${i === STATE.tabIdx ? 'active' : ''}" onclick="setTab(${i})">${t}</button>`).join('')}
    </div>`;

  let body = '';
  if (p.id === 'blue') {
    if (STATE.tabIdx === 0) {
      body = `
        <div class="cyber-box alert-strip" style="--acc:#ff143c">
          <span>WATCHLIST ACTIVE // ${STATE.ble.length} TARGETS IN RANGE</span>
          <span style="color:#00f8ff">${window.ObsidiaBridge ? 'NATIVE BLE' : 'DEMO FEED'}</span>
        </div>
        <div class="row-list">
          ${STATE.ble.map(b => `
            <div class="row-item" style="--rc:${b.col || '#00f8ff'}">
              <div class="row-main">
                <div class="row-title">${b.label}</div>
                <div class="row-sub">[${b.tag}] &nbsp;//&nbsp; ${b.mac}</div>
              </div>
              <div class="row-right">
                <div class="rssi-txt">${b.rssi} dBm</div>
                ${ledBarHtml(b.rssi, b.col || '#00f8ff')}
              </div>
            </div>`).join('')}
        </div>`;
    } else if (STATE.tabIdx === 1) {
      body = `
        <div class="cyber-box alert-strip" style="--acc:#00f8ff">
          <span>WI-FI IDS // DEAUTH: ${STATE.deauthPps}/s &nbsp;//&nbsp; EVIL TWINS: ${STATE.evilTwins}</span>
          <span style="color:${STATE.bridgeLinked ? '#00ff76' : '#ffd428'}">${STATE.bridgeLinked ? 'T-DECK LIVE' : 'CONNECT T-DECK BRIDGE'}</span>
        </div>
        <div class="cyber-box" style="--acc:#00f8ff; padding:16px; flex:1;">
          <div style="color:#00f8ff; font-size:13px; letter-spacing:2px; margin-bottom:12px;">2.4 GHZ AIRSPACE MONITOR</div>
          <div style="color:#ccd6e8; font-size:14px; line-height:1.7;">
            Connect Echo Show 5 to your T-Deck's <b>OBSIDIA</b> Wi-Fi AP (<code>192.168.4.1</code>) to stream real-time 802.11 Deauth frames, Evil Twin alerts, and 2.4 GHz channel occupancy onto this 5.5" display.
          </div>
        </div>`;
    } else {
      body = `
        <div class="cyber-box alert-strip" style="--acc:#00ff76">
          <span>WI-FI CSI MOTION TRIPWIRE // ${STATE.csiArmed ? 'ARMED' : 'STANDBY'}</span>
          <button class="sys-btn" style="background:#00ff76" onclick="toggleCsi()">${STATE.csiArmed ? 'DISARM' : 'ARM'}</button>
        </div>`;
    }
  } else if (p.id === 'red') {
    if (STATE.tabIdx === 0) {
      body = `
        <div class="row-list">
          ${STATE.aps.map(a => {
            const c = (a.auth === 'OPEN' || a.auth === 'WEP') ? '#ff143c' : (a.auth === 'WPA3' ? '#00ff76' : '#ffd428');
            return `
              <div class="row-item" style="--rc:${c}">
                <div class="row-main">
                  <div class="row-title">${a.ssid}</div>
                  <div class="row-sub">CH ${a.ch} &nbsp;//&nbsp; ${a.bssid} &nbsp;//&nbsp; <b>${a.auth}</b></div>
                </div>
                <div class="row-right">
                  <div class="rssi-txt">${a.rssi} dBm</div>
                  ${ledBarHtml(a.rssi, c)}
                </div>
              </div>`;
          }).join('')}
        </div>`;
    } else if (STATE.tabIdx === 1) {
      body = `<div class="row-list">${STATE.probes.map(pr => `
        <div class="row-item" style="--rc:#ff143c">
          <div class="row-main"><div class="row-title">${pr.ssid}</div><div class="row-sub">SRC ${pr.mac}</div></div>
          <div class="rssi-txt">${pr.rssi} dBm</div>
        </div>`).join('')}</div>`;
    } else {
      body = `<div class="cyber-box" style="--acc:#ff143c; padding:24px; text-align:center;">
        <div style="font-size:20px; font-weight:700; margin-bottom:10px;">AUTHORIZED IDS LAB BEACON</div>
        <div style="color:#ccd6e8; margin-bottom:18px;">Triggers benign OBSIDIA-LAB beacon via linked T-Deck / T-Dongle C5.</div>
        <button class="sys-btn" onclick="showToast('BEACON TOGGLE SENT')">[ TOGGLE LAB BEACON ]</button>
      </div>`;
    }
  } else if (p.id === 'audio') {
    if (STATE.tabIdx === 0) {
      body = `
        <div class="dj-grid">
          <div class="cyber-box dj-panel" style="--acc:#ffd428" onclick="tapTempo()">
            <div class="dj-label">LIVE BPM (TAP FOR TEMPO)</div>
            <div class="dj-big" style="color:${STATE.beatHit ? '#ffd428' : '#fff'}">${STATE.bpm > 20 ? STATE.bpm.toFixed(1) : '--.-'}</div>
            <button class="sys-btn" style="background:#ffd428" onclick="event.stopPropagation(); startMicDsp()">${STATE.micActive ? 'MIC ARRAY LIVE' : 'START FAR-FIELD MIC'}</button>
          </div>
          <div class="cyber-box dj-panel" style="--acc:#d444ff">
            <div class="dj-label">CAMELOT HARMONIC KEY</div>
            <div class="dj-big" style="color:#d444ff">${STATE.camelot} <span style="font-size:26px;color:#fff">${STATE.keyName}</span></div>
            <div style="color:#ffd428; font-size:13px; letter-spacing:1px;">MIX: ${STATE.mixNeighbors.join(' / ')}</div>
          </div>
          <div class="cyber-box dj-panel" style="--acc:#ff143c">
            <div class="dj-label">LIVE 32-BAND RTA SPECTRUM</div>
            <canvas id="specCanvas" class="spec-canvas" width="340" height="170"></canvas>
            <div style="color:${STATE.splPct > 85 ? '#ff143c' : '#00ff76'}; font-size:13px; font-weight:700;">BOOTH SPL: ${STATE.splPct}% ${STATE.splPct > 85 ? '// REDLINE!' : '// CLEAN'}</div>
          </div>
        </div>`;
    } else {
      body = `
        <div class="cyber-box" style="--acc:#d444ff; padding:16px; flex:1; display:flex; flex-direction:column; gap:12px;">
          <div style="display:flex; justify-content:space-between; align-items:center;">
            <span style="color:#d444ff; font-weight:700; letter-spacing:2px;">FULL-WIDTH 32-BAND BOOTH RTA</span>
            <button class="sys-btn" style="background:#d444ff" onclick="startMicDsp()">${STATE.micActive ? 'MIC LIVE' : 'ENABLE MIC'}</button>
          </div>
          <canvas id="specCanvas" class="spec-canvas" width="880" height="260" style="height:260px;"></canvas>
        </div>`;
    }
  } else if (p.id === 'lora') {
    if (STATE.tabIdx === 0) {
      body = `
        <div class="lora-bar">
          ${[['BOTH','#00ff76'],['MESHTASTIC','#00f8ff'],['MESHCORE','#ffd428']].map(([m,c]) =>
            `<button class="mode-pill ${STATE.loraMode === m ? 'active' : ''}" style="--mc:${c}" onclick="setLoraMode('${m}')">${m}</button>`
          ).join('')}
          <span style="margin-left:auto; color:#00ff76; font-weight:700;">US 915 MHZ // FLOOR ${STATE.loraNoise} dBm</span>
        </div>
        <div class="row-list">
          ${STATE.loraMsgs.map(m => {
            const c = m.net === 'MT' ? '#00f8ff' : '#ffd428';
            return `<div class="row-item" style="--rc:${c}">
              <div class="row-main">
                <div class="row-title"><span style="background:${c};color:#000;padding:1px 6px;margin-right:8px;font-size:12px;">${m.net}</span>${m.sender}</div>
                <div class="row-sub" style="color:#ccd6e8">${m.text}</div>
              </div>
              <div class="rssi-txt">${m.rssi} dBm // SNR +${m.snr}</div>
            </div>`;
          }).join('')}
        </div>
        <div class="chat-compose">
          <input id="chatIn" class="chat-input" placeholder="> TYPE LORA MESSAGE TO BROADCAST VIA T-DECK..." />
          <button class="chat-send" onclick="sendLoraMsg()">TX</button>
        </div>`;
    } else {
      body = `<div class="row-list">${STATE.loraNodes.map(n => {
        const c = n.net === 'MT' ? '#00f8ff' : '#ffd428';
        return `<div class="row-item" style="--rc:${c}">
          <div class="row-main"><div class="row-title">${n.name}</div><div class="row-sub">${n.net === 'MT' ? 'MESHTASTIC 906.875' : 'MESHCORE 910.525'}</div></div>
          <div class="rssi-txt">${n.rssi} dBm // SNR +${n.snr}</div>
        </div>`;
      }).join('')}</div>`;
    }
  } else {
    body = `
      <div class="sys-grid">
        <div class="cyber-box sys-brand" style="--acc:#ff143c">
          <img src="assets/anubis_splash.jpg" class="sys-logo-lg" />
          <div style="font-size:28px; font-weight:700; letter-spacing:5px; text-shadow:2px 2px 0 #ff143c;">OBSIDIA</div>
          <div style="color:#ffd428; font-size:12px; letter-spacing:2px;">ECHO SHOW 5 // CRONOS 960x480</div>
        </div>
        <div class="sys-rows">
          <div class="sys-row">
            <div><div style="font-weight:700;">T-DECK / C5 SENSOR BRIDGE</div><div style="font-size:12px;color:#ccd6e8;">Streams LoRa, Deauth IDS &amp; CSI</div></div>
            <div style="display:flex;gap:8px;"><input id="bridgeIn" class="sys-input" value="${STATE.bridgeUrl}" /><button class="sys-btn" onclick="saveBridge()">SAVE</button></div>
          </div>
          <div class="sys-row">
            <div><div style="font-weight:700;">HIEROGLYPH MATRIX RAIN</div><div style="font-size:12px;color:#ccd6e8;">60 FPS Background Rain Intensity</div></div>
            <button class="sys-btn" style="background:#ffd428" onclick="cycleRain()">${STATE.rainMode}</button>
          </div>
          <div class="sys-row">
            <div><div style="font-weight:700;">FAR-FIELD MIC AUDIO ENGINE</div><div style="font-size:12px;color:#ccd6e8;">Live BPM, Camelot Key &amp; 32-Band RTA</div></div>
            <button class="sys-btn" style="background:#d444ff" onclick="startMicDsp()">${STATE.micActive ? 'ACTIVE' : 'START MIC'}</button>
          </div>
          <div class="sys-row">
            <div><div style="font-weight:700;">DEMO TELEMETRY FEED</div><div style="font-size:12px;color:#ccd6e8;">Sample targets when offline</div></div>
            <button class="sys-btn" style="background:#00f8ff" onclick="toggleDemo()">${STATE.demoMode ? 'ON' : 'OFF'}</button>
          </div>
        </div>
      </div>`;
  }

  stage.innerHTML = tabsHtml + `<div class="work-body">${body}</div>`;
}

// ===== 6. NAVIGATION, SWIPE & KEYBOARD =====
function stepPillar(d) { STATE.pillarIdx = (STATE.pillarIdx + PILLARS.length + d) % PILLARS.length; render(); }
function jumpPillar(i) { STATE.pillarIdx = i; render(); }
function openPillar() { STATE.view = 'tool'; STATE.tabIdx = 0; render(); }
function goHome() { STATE.view = 'home'; render(); }
function setTab(i) { STATE.tabIdx = i; render(); }
function setLoraMode(m) { STATE.loraMode = m; showToast('LORA MODE: ' + m); render(); }
function toggleCsi() { STATE.csiArmed = !STATE.csiArmed; showToast(STATE.csiArmed ? 'CSI ARMED' : 'CSI DISARMED'); render(); }
function cycleRain() {
  const order = ['HIGH', 'NORMAL', 'OFF'];
  STATE.rainMode = order[(order.indexOf(STATE.rainMode) + 1) % order.length];
  render();
}
function saveBridge() {
  const v = document.getElementById('bridgeIn').value.trim();
  if (v) { STATE.bridgeUrl = v; localStorage.setItem('obsidia_bridge', v); showToast('BRIDGE SAVED'); pollBridge(); }
}
function toggleDemo() {
  STATE.demoMode = !STATE.demoMode;
  if (STATE.demoMode) seedDemoData();
  else { STATE.ble = []; STATE.aps = []; }
  render();
}
function sendLoraMsg() {
  const el = document.getElementById('chatIn');
  const txt = el ? el.value.trim() : '';
  if (!txt) return;
  STATE.loraMsgs.unshift({ net: STATE.loraMode === 'MESHCORE' ? 'MC' : 'MT', sender: 'OBSIDIA', text: txt, rssi: 0, snr: 0 });
  showToast('LORA TX QUEUED');
  render();
}

// Touch swipe support for Echo Show 5 touchscreen
let touchX0 = 0;
document.addEventListener('touchstart', e => { touchX0 = e.touches[0].clientX; }, { passive: true });
document.addEventListener('touchend', e => {
  const dx = e.changedTouches[0].clientX - touchX0;
  if (STATE.view === 'home' && Math.abs(dx) > 55) stepPillar(dx < 0 ? 1 : -1);
}, { passive: true });

document.addEventListener('keydown', e => {
  if (e.key === 'ArrowRight' && STATE.view === 'home') stepPillar(1);
  else if (e.key === 'ArrowLeft' && STATE.view === 'home') stepPillar(-1);
  else if (e.key === 'Enter' && STATE.view === 'home') openPillar();
  else if (e.key === 'Escape' && STATE.view === 'tool') goHome();
});

setInterval(() => {
  const d = new Date();
  document.getElementById('clock').textContent =
    String(d.getHours()).padStart(2, '0') + ':' + String(d.getMinutes()).padStart(2, '0');
}, 1000);

render();
