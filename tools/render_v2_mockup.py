#!/usr/bin/env python3
"""
Render a pixel-accurate 320x240 T-Deck UI mockup for ANUBIS // SCALEWATCH v2
(Soft-Rounded Obsidian + Warm Gold & Accent Palette, Arial Rounded MT Bold + Calibri,
Nano Banana sculpted 3D glass medallions, 2-Level Carousel, Meshtastic + MeshCore).
"""
import os
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 320, 240

ART_DIR = r"C:\Users\dwaind\.gemini\antigravity\brain\a3c0dd48-86b3-4a8a-809a-cef5af515287"
ICONS = {
    "blue":   os.path.join(ART_DIR, "blue_team_anti_surveillance_icon_1797015815293.jpg"),
    "red":    os.path.join(ART_DIR, "red_team_recon_emblem_1797015817510.jpg"),
    "music":  os.path.join(ART_DIR, "dj_live_audio_icon_1797015817983.jpg"),
    "lora":   os.path.join(ART_DIR, "lora_mesh_medallion_icon_1797015820507.jpg"),
    "anubis": os.path.join(ART_DIR, "anubis_brand_icon_1797015816509.jpg"),
}

# Palette (kept from v2, softened surfaces)
BG       = (11, 13, 18)       # Deep warm obsidian
SURFACE  = (20, 24, 34)       # Soft card base
SURFACE2 = (28, 34, 48)       # Elevated pill
BORDER   = (52, 62, 82)       # Soft border
TEXT     = (246, 248, 252)    # Crisp off-white
MUTED    = (146, 160, 184)    # Soft slate
DIM      = (72, 84, 106)      # Inactive dot

GOLD     = (245, 188, 66)     # Anubis brand gold
CYAN     = (0, 224, 255)      # Blue Team
CRIMSON  = (255, 58, 92)      # Red Team
VIOLET   = (184, 98, 255)     # DJ / Audio
EMERALD  = (22, 232, 138)     # LoRa / RF
AMBER    = (255, 174, 48)     # Warning

def font_round(size):
    for p in ("C:/Windows/Fonts/ARLRDBD.TTF", "C:/Windows/Fonts/calibrib.ttf"):
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()

def font_soft(size, bold=False):
    p = "C:/Windows/Fonts/calibrib.ttf" if bold else "C:/Windows/Fonts/calibri.ttf"
    if os.path.exists(p):
        return ImageFont.truetype(p, size)
    return font_round(size)

F_TITLE = font_round(19)
F_HEAD  = font_round(13)
F_NUM   = font_round(13)
F_BTN   = font_round(11)
F_SUB   = font_soft(12, False)
F_BODY  = font_soft(12, False)
F_SMALL = font_round(10)
F_TINY  = font_round(9)

def blend(c1, c2, t):
    return tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3))

def load_icon_rgba(key, size, threshold=18):
    """Load Nano Banana emblem, auto-crop pure black border, smooth black->alpha key."""
    im = Image.open(ICONS[key]).convert("RGBA")
    px = im.load()
    w, h = im.size
    # Find tight bounding box of non-black pixels
    minx, miny, maxx, maxy = w, h, 0, 0
    for y in range(0, h, 2):
        for x in range(0, w, 2):
            r, g, b, _ = px[x, y]
            if max(r, g, b) > threshold + 6:
                if x < minx: minx = x
                if y < miny: miny = y
                if x > maxx: maxx = x
                if y > maxy: maxy = y
    if maxx > minx and maxy > miny:
        pad = int(max(maxx - minx, maxy - miny) * 0.03)
        minx = max(0, minx - pad)
        miny = max(0, miny - pad)
        maxx = min(w, maxx + pad)
        maxy = min(h, maxy + pad)
        # Keep square aspect
        bw, bh = maxx - minx, maxy - miny
        side = max(bw, bh)
        cx, cy = (minx + maxx) // 2, (miny + maxy) // 2
        x1 = max(0, cx - side // 2)
        y1 = max(0, cy - side // 2)
        im = im.crop((x1, y1, min(w, x1 + side), min(h, y1 + side)))

    im = im.resize((size, size), Image.Resampling.LANCZOS)
    px = im.load()
    for y in range(size):
        for x in range(size):
            r, g, b, _ = px[x, y]
            lum = max(r, g, b)
            if lum <= threshold:
                px[x, y] = (0, 0, 0, 0)
            elif lum < threshold + 24:
                a = int(255 * (lum - threshold) / 24.0)
                px[x, y] = (r, g, b, a)
    return im

CACHE = {}
def get_icon(key, size):
    k = (key, size)
    if k not in CACHE:
        CACHE[k] = load_icon_rgba(key, size)
    return CACHE[k]

def add_soft_glow(base_img, cx, cy, radius, color, strength=0.22):
    glow = Image.new("RGBA", base_img.size, (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse([cx - radius, cy - radius, cx + radius, cy + radius],
               fill=(color[0], color[1], color[2], int(255 * strength)))
    glow = glow.filter(ImageFilter.GaussianBlur(radius * 0.55))
    return Image.alpha_composite(base_img.convert("RGBA"), glow)

def draw_top_bar(img, draw, title="ScaleWatch", back=False, accent=GOLD):
    draw.rectangle([0, 0, W, 26], fill=(15, 18, 26))
    if back:
        draw.rounded_rectangle([7, 4, 62, 22], radius=9, fill=SURFACE2, outline=(56, 68, 90))
        draw.text((15, 7), "< Back", fill=TEXT, font=F_TINY)
        draw.text((70, 6), title, fill=accent, font=F_HEAD)
    else:
        crest = get_icon("anubis", 20)
        img.paste(crest, (8, 3), crest)
        draw.text((31, 6), "ScaleWatch", fill=TEXT, font=F_HEAD)

    # Rounded capsule status pills on right
    rx = W - 8
    # Soft rounded battery capsule
    draw.rounded_rectangle([rx-22, 8, rx-2, 18], radius=4, outline=MUTED, width=1)
    draw.rounded_rectangle([rx-20, 10, rx-7, 16], radius=2, fill=EMERALD)

    badges = [("SD", GOLD), ("LoRa", EMERALD), ("BT", CYAN)]
    bx = rx - 28
    for lbl, col in badges:
        bw = int(draw.textlength(lbl, font=F_TINY)) + 10
        bx -= (bw + 4)
        draw.rounded_rectangle([bx, 6, bx+bw, 20], radius=7,
                               fill=blend(BG, col, 0.16), outline=blend(BG, col, 0.45))
        draw.text((bx+5, 8), lbl, fill=col, font=F_TINY)

def draw_page_dots(draw, count, active, accent):
    y = H - 11
    spacing = 14
    start_x = W // 2 - ((count - 1) * spacing) // 2
    for i in range(count):
        cx = start_x + i * spacing
        if i == active:
            draw.rounded_rectangle([cx-9, y-3, cx+9, y+3], radius=3, fill=accent)
        else:
            draw.ellipse([cx-3, y-3, cx+3, y+3], fill=DIM)

def render_home_card(title, subtitle, accent, icon_key, stats, action_label, active_idx, total=5):
    img = Image.new("RGBA", (W, H), BG + (255,))
    # Subtle ambient glow behind hero icon area
    img = add_soft_glow(img, 76, 86, 44, accent, strength=0.28)
    draw = ImageDraw.Draw(img)
    draw_top_bar(img, draw)

    # Soft rounded peek cards on left/right edges
    draw.rounded_rectangle([-24, 48, 15, 204], radius=16, fill=SURFACE, outline=(34, 42, 58))
    draw.rounded_rectangle([W-15, 48, W+24, 204], radius=16, fill=SURFACE, outline=(34, 42, 58))

    # Main soft-rounded hero card
    cx1, cy1, cx2, cy2 = 24, 34, W - 24, 214
    draw.rounded_rectangle([cx1, cy1, cx2, cy2], radius=20,
                           fill=blend(SURFACE, accent, 0.04),
                           outline=blend(BORDER, accent, 0.55), width=2)

    # Nano Banana sculpted 3D medallion
    icon = get_icon(icon_key, 64)
    img.paste(icon, (cx1 + 12, cy1 + 12), icon)

    # Rounded Title + Friendly Subtitle
    draw.text((cx1 + 84, cy1 + 21), title, fill=TEXT, font=F_TITLE)
    draw.text((cx1 + 84, cy1 + 46), subtitle, fill=MUTED, font=F_SUB)

    # 3 Soft-rounded telemetry pills
    py1, py2 = cy1 + 86, cy1 + 130
    pw = (cx2 - cx1 - 24 - 12) // 3
    for i, (val, lbl, col) in enumerate(stats):
        px1 = cx1 + 12 + i * (pw + 6)
        px2 = px1 + pw
        draw.rounded_rectangle([px1, py1, px2, py2], radius=12,
                               fill=(14, 17, 25), outline=(38, 46, 64), width=1)
        vw = draw.textlength(val, font=F_NUM)
        lw = draw.textlength(lbl, font=F_TINY)
        draw.text((px1 + (pw - vw) / 2, py1 + 7), val, fill=col, font=F_NUM)
        draw.text((px1 + (pw - lw) / 2, py1 + 26), lbl, fill=MUTED, font=F_TINY)

    # Full-pill rounded CTA button
    bx1, by1, bx2, by2 = cx1 + 14, cy2 - 38, cx2 - 14, cy2 - 10
    draw.rounded_rectangle([bx1, by1, bx2, by2], radius=14,
                           fill=blend(BG, accent, 0.24), outline=accent, width=1)
    tw = draw.textlength(action_label, font=F_BTN)
    draw.text(((bx1 + bx2 - tw) / 2, by1 + 8), action_label, fill=TEXT, font=F_BTN)

    draw_page_dots(draw, total, active_idx, accent)
    return img.convert("RGB")

def render_blue_active():
    """Active Blue Team Anti-Surveillance screen (AirTag, Flock, Axon, Meta Glasses)."""
    img = Image.new("RGBA", (W, H), BG + (255,))
    draw = ImageDraw.Draw(img)
    draw_top_bar(img, draw, title="Surveillance Watch", back=True, accent=CYAN)

    # Soft pill alert banner
    draw.rounded_rectangle([10, 32, W-10, 58], radius=13,
                           fill=blend(BG, CRIMSON, 0.18), outline=blend(BG, CRIMSON, 0.7), width=1)
    draw.ellipse([19, 41, 27, 49], fill=CRIMSON)
    draw.text((33, 39), "2 Alerts Nearby  •  Scanning", fill=TEXT, font=F_SMALL)

    rows = [
        ("Apple AirTag",      "Following",  "-54 dBm", 0.88, CRIMSON),
        ("Flock Safety Cam",  "LPR Camera", "-66 dBm", 0.68, AMBER),
        ("Axon Body 4",       "Bodycam",    "-74 dBm", 0.52, CYAN),
        ("Meta Ray-Ban",      "Glasses",    "-69 dBm", 0.62, VIOLET),
    ]
    y = 65
    for name, tag, rssi, pct, col in rows:
        draw.rounded_rectangle([10, y, W-10, y+38], radius=12, fill=SURFACE, outline=(38, 46, 62))
        # Soft rounded dot accent
        draw.ellipse([19, y+14, 27, y+22], fill=col)
        draw.text((34, y+5), name, fill=TEXT, font=F_HEAD)
        sw = int(draw.textlength(tag, font=F_TINY)) + 12
        draw.rounded_rectangle([34, y+22, 34+sw, y+34], radius=6,
                               fill=blend(BG, col, 0.2), outline=blend(BG, col, 0.5))
        draw.text((40, y+23), tag, fill=col, font=F_TINY)

        draw.text((W-64, y+5), rssi, fill=col, font=F_SMALL)
        bx1, bx2 = W-106, W-18
        draw.rounded_rectangle([bx1, y+24, bx2, y+31], radius=4, fill=(13, 16, 22))
        fw = max(8, int((bx2 - bx1) * pct))
        draw.rounded_rectangle([bx1, y+24, bx1+fw, y+31], radius=4, fill=col)
        y += 42
    return img.convert("RGB")

def render_lora_dual():
    """Active LoRa Dual-Mode screen (Meshtastic + MeshCore like SquachWatch)."""
    img = Image.new("RGBA", (W, H), BG + (255,))
    draw = ImageDraw.Draw(img)
    draw_top_bar(img, draw, title="LoRa Mesh", back=True, accent=EMERALD)

    # Mode selector pills: BOTH | Meshtastic | MeshCore
    pills = [("Both", True, EMERALD), ("Meshtastic", False, CYAN), ("MeshCore", False, GOLD)]
    px = 10
    for lbl, on, col in pills:
        pw = int(draw.textlength(lbl, font=F_SMALL)) + 20
        draw.rounded_rectangle([px, 32, px+pw, 54], radius=11,
                               fill=blend(BG, col, 0.28) if on else SURFACE,
                               outline=col if on else (44, 54, 72), width=1)
        draw.text((px+10, 37), lbl, fill=TEXT if on else MUTED, font=F_SMALL)
        px += pw + 6
    draw.text((W-62, 38), "US 915", fill=EMERALD, font=F_SMALL)

    # Chat / Node feed cards
    msgs = [
        ("MT", CYAN,    "K9ANB",   "LongFast: Roof node online!", "-88 dBm"),
        ("MC", GOLD,    "DarkOwl", "Public: Anyone on MeshCore?", "-96 dBm"),
        ("MT", CYAN,    "Relay-4", "Node advert • Hop 1 • SNR +7", "-102 dBm"),
    ]
    y = 62
    for net, col, sender, msg, rssi in msgs:
        draw.rounded_rectangle([10, y, W-10, y+42], radius=12, fill=SURFACE, outline=(38, 46, 62))
        # Network pill
        draw.rounded_rectangle([18, y+7, 42, y+21], radius=7, fill=blend(BG, col, 0.22), outline=col)
        draw.text((23, y+9), net, fill=col, font=F_TINY)
        draw.text((48, y+6), sender, fill=TEXT, font=F_HEAD)
        draw.text((W-64, y+7), rssi, fill=MUTED, font=F_TINY)
        draw.text((18, y+24), msg, fill=MUTED, font=F_BODY)
        y += 47

    # Bottom QWERTY quick-compose bar
    draw.rounded_rectangle([10, H-32, W-10, H-8], radius=12, fill=SURFACE2, outline=blend(BORDER, EMERALD, 0.5))
    draw.text((22, H-26), "Type on T-Deck keyboard to send...", fill=MUTED, font=F_BODY)
    draw.rounded_rectangle([W-58, H-29, W-14, H-11], radius=9, fill=EMERALD)
    draw.text((W-49, H-25), "Send", fill=BG, font=F_TINY)
    return img.convert("RGB")

def main():
    screens = [
        ("1. HOME — BLUE TEAM (Rounded + Nano Banana)", render_home_card(
            "Blue Team", "Anti-Surveillance & Defense", CYAN, "blue",
            [("2", "Alerts", CRIMSON), ("14", "Devices", CYAN), ("Active", "Wi-Fi IDS", EMERALD)],
            "Open Blue Team", 0
        )),
        ("2. HOME — RED TEAM (Rounded + Nano Banana)", render_home_card(
            "Red Team", "Authorized Recon & Audit", CRIMSON, "red",
            [("23", "Networks", TEXT), ("3", "Open AP", AMBER), ("19", "Probes", CRIMSON)],
            "Open Red Team", 1
        )),
        ("3. HOME — DJ / AUDIO (Rounded + Nano Banana)", render_home_card(
            "DJ / Audio", "BPM, Key & Live Booth", VIOLET, "music",
            [("128.0", "BPM", GOLD), ("8A Am", "Key", VIOLET), ("-6 dB", "Booth", EMERALD)],
            "Open DJ Deck", 2
        )),
        ("4. HOME — LORA MESH (Meshtastic + MeshCore)", render_home_card(
            "LoRa Mesh", "Meshtastic & MeshCore", EMERALD, "lora",
            [("Both", "Mode", EMERALD), ("915", "MHz US", TEXT), ("6", "Nodes", GOLD)],
            "Open LoRa Mesh", 3
        )),
        ("5. BLUE TEAM — SURVEILLANCE WATCH", render_blue_active()),
        ("6. LORA MESH — DUAL MESHTASTIC + MESHCORE", render_lora_dual()),
    ]

    cols, rows = 3, 2
    pad = 24
    hdr = 24
    title_h = 48
    out_w = cols * W + (cols + 1) * pad
    out_h = title_h + rows * (H + hdr) + (rows + 1) * pad

    sheet = Image.new("RGB", (out_w, out_h), (7, 9, 13))
    sd = ImageDraw.Draw(sheet)
    sd.text((pad, 13), "Anubis // ScaleWatch v2  —  Rounded T-Deck Carousel + Nano Banana + Dual LoRa", fill=GOLD, font=F_TITLE)

    for idx, (cap, img) in enumerate(screens):
        r, c = divmod(idx, cols)
        x = pad + c * (W + pad)
        y = title_h + pad + r * (H + hdr + pad)
        sd.text((x, y), cap, fill=MUTED, font=F_SMALL)
        sd.rounded_rectangle([x-3, y+hdr-3, x+W+3, y+hdr+H+3], radius=12, outline=(52, 62, 82), width=2)
        sheet.paste(img, (x, y + hdr))

    out_path = os.path.join(ART_DIR, "scalewatch-v2-rounded-mockup.png")
    sheet.save(out_path)
    print(f"Saved rounded mockup to {out_path} ({out_w}x{out_h})")

if __name__ == "__main__":
    main()
