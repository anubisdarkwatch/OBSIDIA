#!/usr/bin/env python3
"""
ANUBIS // SCALES OS — Pixel-Accurate Multi-Tier Visual Preview & Animated GIF Generator
Renders exact layouts matching main/scales_ui.c across Micro (160x80), Compact (240x135),
and Deck (320x240) tiers using the real Anubis Darkwatch brand artwork.
"""
import math
import os
import shutil
from PIL import Image, ImageDraw, ImageEnhance

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(ROOT, "assets")
DOCS = os.path.join(ROOT, "docs")
DOCS_ASSETS = os.path.join(DOCS, "assets")
os.makedirs(DOCS_ASSETS, exist_ok=True)

# Exact RGB palette matching gfx_engine.h
COL_VOID         = (7, 1, 3)
COL_BG           = (14, 3, 9)
COL_CARD         = (24, 9, 18)
COL_CARD_HI      = (38, 13, 28)
COL_BORDER       = (74, 29, 54)
COL_CRIMSON      = (255, 17, 51)
COL_CRIMSON_GLOW = (255, 69, 100)
COL_CRIMSON_DIM  = (138, 12, 34)
COL_CRIMSON_DEEP = (46, 5, 14)
COL_GOLD         = (226, 170, 36)
COL_GOLD_BRIGHT  = (255, 209, 102)
COL_GOLD_DIM     = (120, 86, 20)
COL_CYAN         = (0, 212, 255)
COL_CYAN_GLOW    = (110, 238, 255)
COL_CYAN_DIM     = (0, 96, 128)
COL_CYAN_DEEP    = (6, 36, 52)
COL_VIOLET       = (160, 48, 255)
COL_GREEN        = (48, 235, 130)
COL_BONE         = (242, 230, 236)
COL_ASH          = (154, 134, 148)
COL_WHITE        = (255, 255, 255)

# Classic crisp 5x7 pixel font matching gfx_engine.c
FONT5X7 = {
    ' ': [0x00,0x00,0x00,0x00,0x00],
    '!': [0x00,0x00,0x5F,0x00,0x00],
    '#': [0x14,0x7F,0x14,0x7F,0x14],
    '%': [0x23,0x13,0x08,0x64,0x62],
    '&': [0x36,0x49,0x55,0x22,0x50],
    "'": [0x00,0x05,0x03,0x00,0x00],
    '(': [0x00,0x1C,0x22,0x41,0x00],
    ')': [0x00,0x41,0x22,0x1C,0x00],
    '+': [0x08,0x08,0x3E,0x08,0x08],
    ',': [0x00,0x50,0x30,0x00,0x00],
    '-': [0x08,0x08,0x08,0x08,0x08],
    '.': [0x00,0x60,0x60,0x00,0x00],
    '/': [0x20,0x10,0x08,0x04,0x02],
    '0': [0x3E,0x51,0x49,0x45,0x3E],
    '1': [0x00,0x42,0x7F,0x40,0x00],
    '2': [0x42,0x61,0x51,0x49,0x46],
    '3': [0x21,0x41,0x45,0x4B,0x31],
    '4': [0x18,0x14,0x12,0x7F,0x10],
    '5': [0x27,0x45,0x45,0x45,0x39],
    '6': [0x3C,0x4A,0x49,0x49,0x30],
    '7': [0x01,0x71,0x09,0x05,0x03],
    '8': [0x36,0x49,0x49,0x49,0x36],
    '9': [0x06,0x49,0x49,0x29,0x1E],
    ':': [0x00,0x36,0x36,0x00,0x00],
    '<': [0x08,0x14,0x22,0x41,0x00],
    '>': [0x41,0x22,0x14,0x08,0x00],
    '?': [0x02,0x01,0x51,0x09,0x06],
    '|': [0x00,0x00,0x7F,0x00,0x00],
    '[': [0x00,0x7F,0x41,0x41,0x00],
    ']': [0x00,0x41,0x41,0x7F,0x00],
    '_': [0x40,0x40,0x40,0x40,0x40],
    'A': [0x7E,0x11,0x11,0x11,0x7E],
    'B': [0x7F,0x49,0x49,0x49,0x36],
    'C': [0x3E,0x41,0x41,0x41,0x22],
    'D': [0x7F,0x41,0x41,0x22,0x1C],
    'E': [0x7F,0x49,0x49,0x49,0x41],
    'F': [0x7F,0x09,0x09,0x09,0x01],
    'G': [0x3E,0x41,0x49,0x49,0x7A],
    'H': [0x7F,0x08,0x08,0x08,0x7F],
    'I': [0x00,0x41,0x7F,0x41,0x00],
    'J': [0x20,0x40,0x41,0x3F,0x01],
    'K': [0x7F,0x08,0x14,0x22,0x41],
    'L': [0x7F,0x40,0x40,0x40,0x40],
    'M': [0x7F,0x02,0x0C,0x02,0x7F],
    'N': [0x7F,0x04,0x08,0x10,0x7F],
    'O': [0x3E,0x41,0x41,0x41,0x3E],
    'P': [0x7F,0x09,0x09,0x09,0x06],
    'Q': [0x3E,0x41,0x51,0x21,0x5E],
    'R': [0x7F,0x09,0x19,0x29,0x46],
    'S': [0x46,0x49,0x49,0x49,0x31],
    'T': [0x01,0x01,0x7F,0x01,0x01],
    'U': [0x3F,0x40,0x40,0x40,0x3F],
    'V': [0x1F,0x20,0x40,0x20,0x1F],
    'W': [0x3F,0x40,0x38,0x40,0x3F],
    'X': [0x63,0x14,0x08,0x14,0x63],
    'Y': [0x07,0x08,0x70,0x08,0x07],
    'Z': [0x61,0x51,0x49,0x45,0x43],
    'b': [0x7F,0x48,0x44,0x44,0x38],
    'd': [0x38,0x44,0x44,0x48,0x7F],
    'm': [0x7C,0x04,0x18,0x04,0x78],
    's': [0x48,0x54,0x54,0x54,0x20],
    'z': [0x44,0x64,0x54,0x4C,0x44],
}

def blend(c1, c2, a):
    return tuple(int((c1[i] * (255 - a) + c2[i] * a) // 255) for i in range(3))

def load_brand_sprite(filename, w, h, boost=True):
    src = os.path.join(ASSETS, filename)
    im = Image.open(src).convert("RGBA")
    if boost:
        rgb = im.convert("RGB")
        rgb = ImageEnhance.Brightness(rgb).enhance(1.75)
        rgb = ImageEnhance.Contrast(rgb).enhance(1.30)
        rgb = ImageEnhance.Color(rgb).enhance(1.35)
        r, g, b = rgb.split()
        a = im.split()[3]
        im = Image.merge("RGBA", (r, g, b, a))
    im.thumbnail((w, h), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    canvas.paste(im, ((w - im.width) // 2, (h - im.height) // 2), im)
    return canvas

class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.img = Image.new("RGB", (w, h), COL_VOID)
        self.d = ImageDraw.Draw(self.img)

    def px(self, x, y, col, a=255):
        if 0 <= x < self.w and 0 <= y < self.h:
            if a < 255:
                bg = self.img.getpixel((x, y))
                col = blend(bg, col, a)
            self.img.putpixel((x, y), col)

    def rect(self, x, y, w, h, col):
        self.d.rectangle([x, y, x + w - 1, y + h - 1], outline=col)

    def fill(self, x, y, w, h, col):
        if w > 0 and h > 0:
            self.d.rectangle([x, y, x + w - 1, y + h - 1], fill=col)

    def grad_v(self, x, y, w, h, c_top, c_bot):
        for j in range(max(0, h)):
            a = int(j * 255 / max(1, h - 1))
            self.d.line([x, y + j, x + w - 1, y + j], fill=blend(c_top, c_bot, a))

    def grad_h(self, x, y, w, h, c_l, c_r):
        for i in range(max(0, w)):
            a = int(i * 255 / max(1, w - 1))
            self.d.line([x + i, y, x + i, y + h - 1], fill=blend(c_l, c_r, a))

    def glass_card(self, x, y, w, h, accent, active=False):
        top = blend(COL_CARD_HI, accent, 55 if active else 22)
        bot = COL_CARD
        self.grad_v(x + 1, y + 1, w - 2, h - 2, top, bot)
        self.rect(x, y, w, h, accent if active else COL_BORDER)
        self.d.line([x + 3, y, x + w - 4, y], fill=accent)

    def glow_dot(self, cx, cy, r, core, glow):
        for dy in range(-r * 2, r * 2 + 1):
            for dx in range(-r * 2, r * 2 + 1):
                d = math.hypot(dx, dy)
                if d <= r:
                    self.px(cx + dx, cy + dy, core)
                elif d <= r * 2.2:
                    a = int((1.0 - (d - r) / (r * 1.2)) * 145)
                    self.px(cx + dx, cy + dy, glow, max(0, a))

    def text(self, x, y, s, col, scale=1):
        cx = x
        for ch in s:
            key = ch if ch in FONT5X7 else ch.upper()
            glyph = FONT5X7.get(key, FONT5X7[' '])
            for c_idx, colbits in enumerate(glyph):
                for r_idx in range(7):
                    if colbits & (1 << r_idx):
                        self.fill(cx + c_idx * scale, y + r_idx * scale, scale, scale, col)
            cx += 6 * scale

    def text_center(self, cx, y, s, col, scale=1):
        w = len(s) * 6 * scale - scale
        self.text(cx - w // 2, y, s, col, scale)

    def text_right(self, rx, y, s, col, scale=1):
        w = len(s) * 6 * scale
        self.text(rx - w, y, s, col, scale)

    def ring_arc(self, cx, cy, r_in, r_out, d0, d1, col):
        r0_2, r1_2 = r_in * r_in, r_out * r_out
        for dy in range(-r_out, r_out + 1):
            for dx in range(-r_out, r_out + 1):
                d2 = dx * dx + dy * dy
                if r0_2 <= d2 <= r1_2:
                    ang = math.degrees(math.atan2(dy, dx))
                    if ang < -90.0:
                        ang += 360.0
                    if d0 <= ang <= d1:
                        self.px(cx + dx, cy + dy, col)

    def blit_rgba(self, x, y, sprite):
        self.img.paste(sprite, (x, y), sprite)

def draw_camelot_wheel(cv, cx, cy, r_out, active_idx, beat_pulse):
    r_mid = int(r_out * 0.64)
    r_in  = int(r_out * 0.32)
    ring = 12 if active_idx >= 12 else 0
    pos  = active_idx % 12
    m1   = ring + ((pos + 11) % 12)
    p1   = ring + ((pos + 1) % 12)
    rel  = (12 if ring == 0 else 0) + pos
    codes = ["1A","2A","3A","4A","5A","6A","7A","8A","9A","10A","11A","12A",
             "1B","2B","3B","4B","5B","6B","7B","8B","9B","10B","11B","12B"]
    names = ["G#m","D#m","A#m","Fm","Cm","Gm","Dm","Am","Em","Bm","F#m","C#m",
             "B","F#","Db","Ab","Eb","Bb","F","C","G","D","A","E"]

    for sector in range(12):
        d0 = -90.0 + sector * 30.0 + 2.0
        d1 = -90.0 + (sector + 1) * 30.0 - 2.0
        ia = sector
        ca = COL_CARD_HI
        if ia == active_idx: ca = COL_GOLD_BRIGHT if beat_pulse else COL_CRIMSON_GLOW
        elif ia in (m1, p1): ca = COL_CYAN
        elif ia == rel:      ca = COL_VIOLET
        cv.ring_arc(cx, cy, r_in, r_mid - 2, d0, d1, ca)

        ib = 12 + sector
        cb = COL_CARD
        if ib == active_idx: cb = COL_GOLD_BRIGHT if beat_pulse else COL_CRIMSON_GLOW
        elif ib in (m1, p1): cb = COL_CYAN
        elif ib == rel:      cb = COL_VIOLET
        cv.ring_arc(cx, cy, r_mid, r_out, d0, d1, cb)

    cv.d.ellipse([cx - r_in + 2, cy - r_in + 2, cx + r_in - 2, cy + r_in - 2], fill=COL_VOID,
                 outline=COL_GOLD_BRIGHT if beat_pulse else COL_GOLD)
    cv.text_center(cx, cy - 7, codes[active_idx], COL_GOLD_BRIGHT, 1)
    cv.text_center(cx, cy + 1, names[active_idx], COL_BONE, 1)

def draw_piano(cv, x, y, w, h, active_notes, hot_notes):
    is_sharp = [0,1,0,1,0,0,1,0,1,0,1,0]
    kw = max(4, w // 12)
    for n in range(12):
        kx = x + n * kw
        in_sc = n in active_notes
        hot = n in hot_notes
        kh = int(h * 0.62) if is_sharp[n] else h
        if in_sc:
            fill = COL_GOLD_BRIGHT if hot else (COL_CRIMSON_GLOW if is_sharp[n] else COL_CRIMSON)
        else:
            fill = COL_VOID if is_sharp[n] else COL_CARD_HI
        cv.fill(kx + 1, y, kw - 2, kh, fill)
        cv.rect(kx, y, kw, kh, COL_GOLD if in_sc else COL_BORDER)

def draw_scales(cv, fx, fy, half_len, tilt_deg, pulse):
    rad = math.radians(tilt_deg)
    ph = int(half_len * 0.55)
    cv.d.line([fx, fy, fx, fy + ph], fill=COL_GOLD)
    cv.d.line([fx - 1, fy + 2, fx - 1, fy + ph], fill=COL_GOLD_DIM)
    cv.d.line([fx - 12, fy + ph, fx + 12, fy + ph], fill=COL_GOLD)
    cv.d.line([fx - 16, fy + ph + 1, fx + 16, fy + ph + 1], fill=COL_GOLD_DIM)
    cv.glow_dot(fx, fy - 2, 3, COL_GOLD_BRIGHT if pulse else COL_GOLD, COL_CRIMSON_GLOW)
    lx = fx - int(math.cos(rad) * half_len)
    ly = fy - int(math.sin(rad) * half_len)
    rx = fx + int(math.cos(rad) * half_len)
    ry = fy + int(math.sin(rad) * half_len)
    cv.d.line([lx, ly, rx, ry], fill=COL_GOLD_BRIGHT, width=2)
    chain = int(half_len * 0.32)
    pw = int(half_len * 0.30)
    cv.d.line([lx, ly, lx - pw, ly + chain], fill=COL_ASH)
    cv.d.line([lx, ly, lx + pw, ly + chain], fill=COL_ASH)
    cv.d.line([lx - pw - 2, ly + chain, lx + pw + 2, ly + chain], fill=COL_CYAN, width=2)
    cv.glow_dot(lx, ly + chain - 4, 3, COL_CYAN_GLOW, COL_CYAN)
    cv.d.line([rx, ry, rx - pw, ry + chain], fill=COL_ASH)
    cv.d.line([rx, ry, rx + pw, ry + chain], fill=COL_ASH)
    cv.d.line([rx - pw - 2, ry + chain, rx + pw + 2, ry + chain], fill=COL_CRIMSON_GLOW, width=2)
    cv.glow_dot(rx, ry + chain - 4, 3, COL_CRIMSON_GLOW, COL_CRIMSON)

def draw_chrome(cv, tier, title, accent, act_tab=0, beat=False, bpm=128, cam="8A"):
    hh = 20 if tier == "deck" else 12
    cv.grad_h(0, 0, cv.w, hh, COL_CARD_HI, COL_BG)
    cv.d.line([0, hh, cv.w, hh], fill=accent)
    cv.glow_dot(7, hh // 2, 2, COL_GOLD_BRIGHT if beat else accent, accent)
    cv.text(15, (hh - 7) // 2, title, COL_BONE, 1)
    if tier in ("deck", "compact"):
        cv.text_right(cv.w - 6, (hh - 7) // 2, f"{bpm}BPM {cam}", COL_GOLD_BRIGHT if beat else COL_VIOLET, 1)
    else:
        px = cv.w - 38
        for i in range(6):
            cv.fill(px + i * 6, 4, 4, 3, accent if i == act_tab else COL_CRIMSON_DEEP)
    if tier == "deck":
        dy = cv.h - 26
        cv.grad_v(0, dy, cv.w, 26, COL_CARD_HI, COL_VOID)
        cv.d.line([0, dy, cv.w, dy], fill=COL_BORDER)
        tabs = [("SCALES", COL_GOLD_BRIGHT), ("MA'AT", COL_CYAN), ("MERET", COL_VIOLET), ("DUAT", COL_CRIMSON_GLOW)]
        for i, (t, col) in enumerate(tabs):
            tx = i * 80
            if i == act_tab:
                cv.fill(tx + 2, dy + 2, 76, 22, blend(COL_CARD, col, 65))
                cv.d.line([tx + 6, dy + 1, tx + 74, dy + 1], fill=col)
            cv.text_center(tx + 40, dy + 9, t, COL_WHITE if i == act_tab else col, 1)

# --- DECK 320x240 SCREENS ---
CREST_DECK    = load_brand_sprite("anubis-icon.png", 68, 84)
CREST_COMPACT = load_brand_sprite("anubis-icon.png", 48, 58)
CREST_MICRO   = load_brand_sprite("anubis-icon.png", 34, 44)
BANNER_DECK   = load_brand_sprite("anubis-banner.png", 296, 108)

def render_deck_boot(step=18):
    cv = Canvas(320, 240)
    if step < 12:
        p = (step + 1) / 12.0
        bw = int(314 * p)
        cv.d.line([3, 3, 3 + bw, 3], fill=COL_CRIMSON)
        cv.d.line([317 - bw, 236, 317, 236], fill=COL_GOLD)
        cv.blit_rgba(22, (240 - 84) // 2, CREST_DECK)
        cv.text(102, 90, "ANUBIS", COL_CRIMSON_GLOW, 3)
        cv.d.line([102, 114, 102 + int(206 * p), 114], fill=COL_GOLD_BRIGHT)
        cv.text(102, 119, "SCALEWATCH", COL_GOLD_BRIGHT, 2)
        cv.text(102, 139, "T-DECK / CYD / NM-C5", COL_CYAN, 1)
        for b in range(18):
            w = 0.5 + 0.5 * math.sin(step * 0.6 + b * 0.55)
            bh = 4 + int(w * 28 * p)
            cv.grad_v(102 + b * 11, 224 - bh, 8, bh, COL_GOLD_BRIGHT, COL_VIOLET)
    else:
        cv.blit_rgba((320 - 296) // 2, 42, BANNER_DECK)
        cv.text_center(54,  172, "MAAT BLUE", COL_CYAN, 1)
        cv.text_center(160, 172, "MERET DJ", COL_GOLD_BRIGHT, 1)
        cv.text_center(266, 172, "DUAT RED", COL_CRIMSON_GLOW, 1)
        cv.fill(8, 226, 290, 4, COL_CRIMSON)
        cv.fill(282, 226, 16, 4, COL_GOLD_BRIGHT)
    return cv.img

def render_deck_home(t=0.0):
    cv = Canvas(320, 240)
    beat = (int(t * 4) % 2) == 0
    draw_chrome(cv, "deck", "ANUBIS // SCALEWATCH", COL_GOLD, 0, beat)
    cv.blit_rgba(12, 26, CREST_DECK)
    draw_scales(cv, 195, 58, 58, -5.0 + 7.0 * math.sin(t * 2.4), beat)

    cv.glass_card(8, 114, 98, 92, COL_CYAN, True)
    cv.text_center(57, 121, "MA'AT BLUE", COL_CYAN_GLOW, 1)
    cv.text(20, 136, "42", COL_GOLD_BRIGHT, 2)
    cv.text(52, 140, "THREAT", COL_ASH, 1)
    cv.text(15, 160, "2G:18 5G:11", COL_BONE, 1)
    cv.text(15, 173, "BLE:14 TW:1", COL_GOLD_BRIGHT, 1)
    cv.text_center(57, 190, "[RADAR/SPEC]", COL_CYAN, 1)

    cv.glass_card(111, 114, 98, 92, COL_VIOLET, beat)
    cv.text_center(160, 121, "MERET SCALES", COL_GOLD_BRIGHT, 1)
    cv.text_center(160, 134, "8A", COL_CRIMSON_GLOW, 2)
    cv.text_center(160, 154, "Am", COL_BONE, 1)
    cv.text(122, 167, "128.0 BPM", COL_GOLD_BRIGHT, 1)
    cv.text_center(160, 180, "MIC DSP", COL_CYAN, 1)
    cv.text_center(160, 192, "DROP!" if beat else "GROOVE", COL_GOLD_BRIGHT if beat else COL_VIOLET, 1)

    cv.glass_card(214, 114, 98, 92, COL_CRIMSON, False)
    cv.text_center(263, 121, "DUAT RED", COL_CRIMSON_GLOW, 1)
    cv.text(226, 136, "03", COL_CRIMSON_GLOW, 2)
    cv.text(258, 140, "OPEN", COL_ASH, 1)
    cv.text(221, 160, "PROBES:09", COL_BONE, 1)
    cv.text(221, 173, "RF-HAT OK", COL_GOLD, 1)
    cv.text_center(263, 190, "[RECON/LAB]", COL_CRIMSON_GLOW, 1)
    return cv.img

def render_deck_freq(t=0.0, cam_idx=7):
    cv = Canvas(320, 240)
    beat = (int(t * 4) % 2) == 0
    acc = COL_GOLD_BRIGHT if beat else COL_VIOLET
    draw_chrome(cv, "deck", "MERET // MUSICAL SCALES", acc, 2, beat, 128, "8A" if cam_idx == 7 else "9A")
    top_y = 24
    draw_camelot_wheel(cv, 74, top_y + 68, 56, cam_idx, beat)

    cv.glass_card(140, top_y + 4, 174, 82, acc, beat)
    cv.text(148, top_y + 10, "128", COL_GOLD_BRIGHT, 3)
    cv.text(208, top_y + 12, "BPM", COL_ASH, 1)
    cv.text(208, top_y + 24, "DROP!" if beat else "GROOVE", COL_GOLD_BRIGHT if beat else COL_CRIMSON_GLOW, 1)
    cv.text_right(308, top_y + 12, "MIC DSP", COL_CYAN, 1)
    cv.text(148, top_y + 42, "KEY: Am (8A) 94%", COL_BONE, 1)
    cv.text(148, top_y + 54, "MIX: 7A  9A  8B", COL_CYAN_GLOW, 1)
    spl = 76 + int(14 * math.sin(t * 6))
    cv.fill(148, top_y + 68, 156, 8, COL_VOID)
    cv.grad_h(148, top_y + 68, int(spl * 156 / 100), 8, COL_GREEN, COL_CRIMSON_GLOW if spl > 82 else COL_GOLD_BRIGHT)
    cv.rect(148, top_y + 68, 156, 8, COL_BORDER)

    for i in range(12):
        w = 0.5 + 0.5 * math.sin(t * 5.0 + i * 0.65)
        bh = 6 + int(w * 36)
        cv.grad_v(142 + i * 14, top_y + 134 - bh, 11, bh, COL_GOLD_BRIGHT, COL_VIOLET)

    # A minor scale notes: A(9), B(11), C(0), D(2), E(4), F(5), G(7)
    draw_piano(cv, 8, top_y + 140, 216, 40, {0,2,4,5,7,9,11}, {9,0,4} if beat else {9,7})
    cv.glass_card(230, top_y + 140, 84, 40, COL_GOLD, True)
    cv.text_center(272, top_y + 148, "TAG ID", COL_GOLD_BRIGHT, 1)
    cv.text(242, top_y + 162, "SET:04", COL_BONE, 1)
    return cv.img

def render_deck_radar(t=0.0):
    cv = Canvas(320, 240)
    draw_chrome(cv, "deck", "MA'AT // EYE RADAR", COL_CYAN, 1, False)
    top_y, h = 24, 188
    rad = 66
    cx, cy = rad + 10, top_y + h // 2
    cv.d.ellipse([cx - rad, cy - rad, cx + rad, cy + rad], outline=COL_CYAN_DIM)
    cv.d.ellipse([cx - 44, cy - 44, cx + 44, cy + 44], outline=COL_CYAN_DEEP)
    cv.d.ellipse([cx - 22, cy - 22, cx + 22, cy + 22], outline=COL_CYAN_DEEP)
    cv.d.line([cx - rad, cy, cx + rad, cy], fill=COL_CYAN_DEEP)
    cv.d.line([cx, cy - rad, cx, cy + rad], fill=COL_CYAN_DEEP)
    sw = (t * 140.0) % 360.0
    for tr in range(10):
        a = math.radians(sw - tr * 4.5)
        al = 210 - tr * 20
        sc = COL_CYAN_GLOW if tr == 0 else COL_CYAN
        for d in range(3, rad + 1, 2):
            cv.px(cx + int(math.cos(a) * d), cy + int(math.sin(a) * d), sc, al)
    cv.glow_dot(cx, cy, 2, COL_GOLD_BRIGHT, COL_CYAN)
    blips = [(42, 34, COL_CRIMSON_GLOW), (165, 22, COL_GOLD_BRIGHT), (285, 48, COL_CRIMSON_GLOW),
             (110, 50, COL_CYAN_GLOW), (220, 38, COL_CYAN_GLOW), (320, 26, COL_CYAN_GLOW)]
    for ang, dist, col in blips:
        bx = cx + int(math.cos(math.radians(ang)) * dist)
        by = cy + int(math.sin(math.radians(ang)) * dist)
        cv.glow_dot(bx, by, 2, col, col)

    rx, rw = cx + rad + 8, 320 - (cx + rad + 8) - 4
    cv.glass_card(rx, top_y + 2, rw, h - 4, COL_CYAN, True)
    cv.text(rx + 6, top_y + 7,  "MAAT:48", COL_CYAN_GLOW, 1)
    cv.text(rx + 6, top_y + 18, "BLE :14", COL_BONE, 1)
    cv.text(rx + 6, top_y + 29, "TAGS:02", COL_CRIMSON_GLOW, 1)
    cv.text(rx + 6, top_y + 40, "UAV :01", COL_GOLD_BRIGHT, 1)
    cv.d.line([rx + 5, top_y + 52, rx + rw - 5, top_y + 52], fill=COL_CYAN_DIM)
    cv.text(rx + 6, top_y + 58, "2.4G:18  5G:11", COL_BONE, 1)
    cv.text(rx + 6, top_y + 70, "TWINS:2 ANOM:1", COL_CRIMSON_GLOW, 1)
    cv.text(rx + 6, top_y + 82, "DEAUTH:0/s", COL_ASH, 1)
    cv.text(rx + 6, top_y + 98, "TOP: AIRTAG -54dB", COL_GOLD_BRIGHT, 1)
    cv.text(rx + 6, top_y + 114, "UAV: DJI-RID -62", COL_CYAN_GLOW, 1)
    return cv.img

def render_deck_duat(t=0.0):
    cv = Canvas(320, 240)
    draw_chrome(cv, "deck", "DUAT // AUDIT LAB", COL_CRIMSON_GLOW, 3, False)
    top_y, h = 24, 188
    cv.glass_card(6, top_y + 2, 152, h - 4, COL_CRIMSON, True)
    cv.text(12, top_y + 7, "TARGETS (OPEN:3)", COL_GOLD_BRIGHT, 1)
    rows = [
        ("FREE_CLUB_WF OPN -48dB", COL_CRIMSON_GLOW),
        ("DARKWATCH_5G 5G  -52dB", COL_CYAN),
        ("GUEST_LOUNGE OPN -61dB", COL_CRIMSON_GLOW),
        ("STUDIO_BOOTH 5G  -58dB", COL_CYAN),
        ("ANUBIS_MESH  2G  -64dB", COL_BONE),
        ("CAFE_OPEN    OPN -72dB", COL_CRIMSON_GLOW),
        ("VENUE_PA_5G  5G  -66dB", COL_CYAN),
        ("BACKSTAGE_2G 2G  -74dB", COL_BONE),
    ]
    for i, (txt, col) in enumerate(rows):
        cv.text(12, top_y + 21 + i * 19, txt, col, 1)

    cv.glass_card(164, top_y + 2, 150, 96, COL_GOLD, False)
    cv.text(170, top_y + 7, "PROBES OSINT (9)", COL_GOLD_BRIGHT, 1)
    probes = ["XFINITY_VIP", "DELTA_SKYCLUB", "HOME_5G_STUDIO", "DJ_BOOTH_LINK", "AIRPORT_FREE"]
    for i, p in enumerate(probes):
        cv.text(170, top_y + 21 + i * 14, f"> {p}", COL_BONE, 1)

    cv.glass_card(164, top_y + 104, 150, h - 106, COL_CRIMSON_GLOW, True)
    cv.text(170, top_y + 109, "NM-RF-HAT DIP", COL_GOLD_BRIGHT, 1)
    cv.text(170, top_y + 125, "SW1: CC1101 SUB-GHZ", COL_CYAN_GLOW, 1)
    cv.text(170, top_y + 141, "TAP HERE: CYCLE DIP", COL_ASH, 1)
    return cv.img

# --- COMPACT 240x135 (M5StickS3) ---
def render_compact_home():
    cv = Canvas(240, 135)
    draw_chrome(cv, "compact", "ANUBIS // SCALEWATCH", COL_GOLD, 0, True)
    cv.blit_rgba(4, 16, CREST_COMPACT)
    draw_scales(cv, 146, 36, 44, -4.0, True)
    cv.glass_card(4, 78, 74, 52, COL_CYAN, False)
    cv.text_center(41, 83, "MAAT", COL_CYAN_GLOW, 1)
    cv.text(12, 96, "38", COL_GREEN, 2)
    cv.text(10, 117, "2G:14 B:11", COL_ASH, 1)

    cv.glass_card(82, 78, 76, 52, COL_VIOLET, True)
    cv.text_center(120, 83, "MERET", COL_GOLD_BRIGHT, 1)
    cv.text_center(120, 95, "8A", COL_CRIMSON_GLOW, 2)
    cv.text(90, 117, "128 Am", COL_BONE, 1)

    cv.glass_card(162, 78, 74, 52, COL_CRIMSON, False)
    cv.text_center(199, 83, "DUAT", COL_CRIMSON_GLOW, 1)
    cv.text(172, 96, "02", COL_GOLD_BRIGHT, 2)
    cv.text(168, 117, "PRB:6 IR", COL_ASH, 1)
    return cv.img

def render_compact_freq():
    cv = Canvas(240, 135)
    draw_chrome(cv, "compact", "MERET // CONDUCTOR", COL_GOLD_BRIGHT, 2, True)
    top_y, bot_y = 14, 133
    draw_camelot_wheel(cv, 48, top_y + 46, 40, 7, True)
    cv.glass_card(96, top_y + 2, 140, 62, COL_VIOLET, True)
    cv.text(102, top_y + 7, "128", COL_GOLD_BRIGHT, 2)
    cv.text(146, top_y + 9, "BPM", COL_ASH, 1)
    cv.text_right(232, top_y + 9, "DROP!", COL_CRIMSON_GLOW, 1)
    cv.text(102, top_y + 28, "MIX:7A 9A 8B", COL_CYAN_GLOW, 1)
    cv.text(102, top_y + 40, "MIC DSP TAGS:3", COL_BONE, 1)
    cv.grad_h(102, top_y + 52, 102, 6, COL_GREEN, COL_CRIMSON_GLOW)
    draw_piano(cv, 96, top_y + 68, 140, 24, {0,2,4,5,7,9,11}, {9,0,4})
    for i in range(12):
        bh = 5 + int((0.5 + 0.5 * math.sin(i * 0.7)) * 18)
        cv.grad_v(8 + i * 7, bot_y - 2 - bh, 5, bh, COL_GOLD_BRIGHT, COL_VIOLET)
    return cv.img

# --- MICRO 160x80 (LilyGo T-Dongle-C5) ---
def render_micro_home():
    cv = Canvas(160, 80)
    draw_chrome(cv, "micro", "SCALEWATCH", COL_GOLD, 0, True)
    cv.blit_rgba(3, 15, CREST_MICRO)
    cv.glass_card(41, 14, 116, 26, COL_GOLD, True)
    cv.text(45, 17, "B:34", COL_CYAN, 1)
    cv.text(79, 17, "8A", COL_GOLD_BRIGHT, 1)
    cv.text(105, 17, "R:03", COL_CRIMSON_GLOW, 1)
    cv.text(45, 29, "2G:16 5G:9 128", COL_BONE, 1)
    for i in range(12):
        bh = 4 + int((0.5 + 0.5 * math.sin(i * 0.75)) * 15)
        col = COL_GOLD_BRIGHT if bh > 15 else (COL_CYAN if i < 6 else COL_CRIMSON_GLOW)
        cv.fill(43 + i * 9, 62 - bh, 7, bh, col)
    cv.fill(0, 67, 160, 13, COL_CRIMSON_DEEP)
    cv.d.line([0, 66, 160, 66], fill=COL_CRIMSON)
    cv.text(4, 69, "SCALEWATCH // 5G+BLE5+MESH", COL_GOLD_BRIGHT, 1)
    return cv.img

def render_micro_freq():
    cv = Canvas(160, 80)
    draw_chrome(cv, "micro", "MERET MESH", COL_VIOLET, 3, True)
    top_y = 14
    draw_camelot_wheel(cv, 30, top_y + 30, 25, 7, True)
    cv.text(62, top_y + 2, "128", COL_GOLD_BRIGHT, 2)
    cv.text(104, top_y + 4, "BPM", COL_ASH, 1)
    cv.text_right(157, top_y + 4, "DROP!", COL_CRIMSON_GLOW, 1)
    cv.text(62, top_y + 21, "MIX:7A 9A 8B", COL_CYAN, 1)
    for i in range(12):
        bh = 4 + int((0.5 + 0.5 * math.sin(i * 0.8 + 1.0)) * 14)
        cv.grad_v(62 + i * 8, top_y + 50 - bh, 6, bh, COL_GOLD_BRIGHT, COL_VIOLET)
    draw_piano(cv, 62, top_y + 53, 96, 11, {0,2,4,5,7,9,11}, {9,0})
    return cv.img

def frame_screen(im, scale, label, border_col):
    sw, sh = im.width * scale, im.height * scale
    up = im.resize((sw, sh), Image.Resampling.NEAREST)
    pad = 12
    box = Image.new("RGB", (sw + pad * 2, sh + pad * 2 + 24), (16, 6, 12))
    d = ImageDraw.Draw(box)
    d.rounded_rectangle([0, 0, box.width - 1, box.height - 1], radius=10, outline=border_col, width=2)
    box.paste(up, (pad, pad))
    cv = Canvas(box.width, 20)
    cv.fill(0, 0, box.width, 20, (16, 6, 12))
    cv.text_center(box.width // 2, 6, label, COL_GOLD_BRIGHT, 1)
    box.paste(cv.img, (0, sh + pad + 2))
    return box

def main():
    # Copy brand artwork into docs/assets for Web Flasher
    for f in ("anubis-icon.png", "anubis-banner.png"):
        src = os.path.join(ASSETS, f)
        if os.path.exists(src):
            shutil.copy2(src, os.path.join(DOCS_ASSETS, f))

    # 1. Build Multi-Tier Composite Showcase (preview-all-tiers.png)
    d_home  = frame_screen(render_deck_home(0.2),  2, "DECK 320x240 // SCALES LAUNCHER", COL_GOLD)
    d_freq  = frame_screen(render_deck_freq(0.2),  2, "DECK 320x240 // CAMELOT + PIANO + BPM", COL_VIOLET)
    d_radar = frame_screen(render_deck_radar(0.6), 2, "DECK 320x240 // MA'AT EYE RADAR", COL_CYAN)
    d_duat  = frame_screen(render_deck_duat(0.2),  2, "DECK 320x240 // DUAT LAB + NM-RF-HAT", COL_CRIMSON)

    c_home  = frame_screen(render_compact_home(),  2, "COMPACT 240x135 (STICKS3) // LAUNCHER", COL_GOLD)
    c_freq  = frame_screen(render_compact_freq(),  2, "COMPACT 240x135 (STICKS3) // MIC CONDUCTOR", COL_VIOLET)

    m_home  = frame_screen(render_micro_home(),    2, "MICRO 160x80 (T-DONGLE-C5) // ORACLE", COL_GOLD)
    m_freq  = frame_screen(render_micro_freq(),    2, "MICRO 160x80 (T-DONGLE-C5) // MESH RX", COL_VIOLET)

    row_deck_w = d_home.width * 2 + 48
    row_bot_w  = c_home.width * 2 + m_home.width + 64
    W = max(row_deck_w, row_bot_w)
    bot_h = max(c_home.height, m_home.height * 2 + 12)
    H = 60 + d_home.height * 2 + 32 + bot_h + 24
    sheet = Image.new("RGB", (W, H), COL_VOID)
    # Header bar
    hdr = Canvas(W, 44)
    hdr.grad_h(0, 0, W, 44, COL_CARD_HI, COL_VOID)
    hdr.text_center(W // 2, 12, "ANUBIS // SCALEWATCH — UNIVERSAL MULTI-BOARD VISUAL ARCHITECTURE", COL_GOLD_BRIGHT, 2)
    sheet.paste(hdr.img, (0, 0))

    # Deck 2x2 grid (centered)
    dx0 = (W - (d_home.width * 2 + 16)) // 2
    sheet.paste(d_home,  (dx0, 56))
    sheet.paste(d_freq,  (dx0 + d_home.width + 16, 56))
    sheet.paste(d_radar, (dx0, 72 + d_home.height))
    sheet.paste(d_duat,  (dx0 + d_home.width + 16, 72 + d_home.height))

    # Bottom row: Compact + Micro side-by-side (centered, zero clipping)
    by = 88 + d_home.height * 2
    bx0 = (W - (c_home.width * 2 + m_home.width + 32)) // 2
    cy_off = (bot_h - c_home.height) // 2
    sheet.paste(c_home, (bx0, by + cy_off))
    sheet.paste(c_freq, (bx0 + c_home.width + 16, by + cy_off))
    mx = bx0 + c_home.width * 2 + 32
    sheet.paste(m_home, (mx, by))
    sheet.paste(m_freq, (mx, by + m_home.height + 12))

    out_all = os.path.join(DOCS, "preview-all-tiers.png")
    sheet.save(out_all)
    print(f"Saved {out_all} ({sheet.size})")

    # 2. Build Smooth Animated GIF Showcase (scales-os-demo.gif)
    frames = []
    for s in range(0, 18, 3):
        frames.append(render_deck_boot(s).resize((640, 480), Image.Resampling.NEAREST))
    for i in range(6):
        frames.append(render_deck_home(i * 0.28).resize((640, 480), Image.Resampling.NEAREST))
    for i in range(8):
        frames.append(render_deck_freq(i * 0.25, 7 if i < 5 else 8).resize((640, 480), Image.Resampling.NEAREST))
    for i in range(6):
        frames.append(render_deck_radar(i * 0.35).resize((640, 480), Image.Resampling.NEAREST))
    for i in range(4):
        frames.append(render_deck_duat(i * 0.3).resize((640, 480), Image.Resampling.NEAREST))

    out_gif = os.path.join(DOCS, "scalewatch-demo.gif")
    frames[0].save(out_gif, save_all=True, append_images=frames[1:], duration=210, loop=0)
    print(f"Saved {out_gif} ({len(frames)} frames)")

if __name__ == "__main__":
    main()
