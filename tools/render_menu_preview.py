#!/usr/bin/env python3
"""Renders the new ANUBIS // SCALEWATCH interactive menu flow & pop-up modal previews."""
import os, math
from PIL import Image, ImageDraw
import render_previews as rp

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(ROOT, "docs")

def draw_top_chrome(cv, title, accent, is_home=False, show_dock=True, act_tab=0, help_on=False):
    cv.grad_h(0, 0, 320, 22, rp.COL_CARD_HI, rp.COL_BG)
    cv.d.line([0, 22, 320, 22], fill=accent)
    if not is_home:
        cv.d.rounded_rectangle([3, 2, 57, 19], radius=3, fill=rp.COL_CARD, outline=accent)
        cv.text_center(30, 7, "< HOME", rp.COL_GOLD_BRIGHT, 1)
        cv.text_center(158, 7, title, rp.COL_BONE, 1)
    else:
        cv.glow_dot(9, 11, 2, rp.COL_GOLD_BRIGHT, accent)
        cv.text(18, 7, title, rp.COL_BONE, 1)
        cv.d.rounded_rectangle([254, 2, 290, 19], radius=3, fill=rp.COL_CARD, outline=rp.COL_BORDER)
        cv.text_center(272, 7, "SYS", rp.COL_ASH, 1)
    cv.d.rounded_rectangle([294, 2, 317, 19], radius=3, fill=rp.COL_GOLD if help_on else rp.COL_CARD, outline=rp.COL_GOLD_BRIGHT)
    cv.text_center(306, 7, "?", rp.COL_VOID if help_on else rp.COL_GOLD_BRIGHT, 1)
    if show_dock:
        dy = 214
        cv.grad_v(0, dy, 320, 26, rp.COL_CARD_HI, rp.COL_VOID)
        cv.d.line([0, dy, 320, dy], fill=rp.COL_BORDER)
        tabs = [("SCALES", rp.COL_GOLD_BRIGHT), ("MA'AT", rp.COL_CYAN), ("MERET", rp.COL_VIOLET), ("DUAT", rp.COL_CRIMSON_GLOW)]
        for i, (t, col) in enumerate(tabs):
            tx = i * 80
            if i == act_tab:
                cv.fill(tx + 2, dy + 2, 76, 22, rp.blend(rp.COL_CARD, col, 68))
                cv.d.line([tx + 6, dy + 1, tx + 74, dy + 1], fill=col)
            cv.text_center(tx + 40, dy + 9, t, rp.COL_WHITE if i == act_tab else col, 1)

def blit_black_key(cv, x, y, img_path):
    im = Image.open(img_path).convert("RGB")
    px = im.load()
    for j in range(im.height):
        for i in range(im.width):
            r, g, b = px[i, j]
            if r == 0 and g == 0 and b == 0:
                continue
            cv.px(x + i, y + j, (r, g, b))

def draw_ornate_scales(cv, fx, fy, half_len, tilt_deg, tier="deck"):
    assets = os.path.join(ROOT, "assets")
    pil_p = os.path.join(assets, f"scales_pillar_{tier}.png")
    ml_p  = os.path.join(assets, f"scales_pan_maat_{tier}.png")
    dr_p  = os.path.join(assets, f"scales_pan_duat_{tier}.png")
    pil = Image.open(pil_p)
    ml  = Image.open(ml_p)
    rad = math.radians(tilt_deg)
    c, s = math.cos(rad), math.sin(rad)

    pil_x = fx - pil.width // 2
    pil_y = fy - int(pil.height * 0.30)
    blit_black_key(cv, pil_x, pil_y, pil_p)

    lx, ly = fx - int(c * half_len), fy - int(s * half_len)
    rx, ry = fx + int(c * half_len), fy + int(s * half_len)

    cv.d.line([lx, ly + 2, rx, ry + 2], fill=rp.COL_GOLD_DIM)
    cv.d.line([lx, ly + 1, rx, ry + 1], fill=rp.COL_GOLD)
    cv.d.line([lx, ly,     rx, ry],     fill=rp.COL_GOLD_BRIGHT)
    cv.d.line([lx, ly - 1, rx, ry - 1], fill=rp.COL_GOLD)
    r0 = 4 if tier == "deck" else 3
    cv.d.ellipse([fx - r0, fy - r0, fx + r0, fy + r0], fill=rp.COL_GOLD, outline=rp.COL_GOLD_BRIGHT)
    cv.d.ellipse([lx - 3, ly - 3, lx + 3, ly + 3], fill=rp.COL_GOLD_BRIGHT, outline=rp.COL_GOLD_DIM)
    cv.d.ellipse([rx - 3, ry - 3, rx + 3, ry + 3], fill=rp.COL_GOLD_BRIGHT, outline=rp.COL_GOLD_DIM)

    drop = 14 if tier == "deck" else 8
    rim_w = int(ml.width * 0.42)
    rim_dy = int(ml.height * 0.66)

    lpx, lpy = lx - ml.width // 2, ly + drop
    lry = lpy + rim_dy
    cv.d.line([lx, ly + 2, lx - rim_w, lry], fill=rp.COL_GOLD)
    cv.d.line([lx, ly + 2, lx + rim_w, lry], fill=rp.COL_GOLD)
    blit_black_key(cv, lpx, lpy, ml_p)

    rpx, rpy = rx - ml.width // 2, ry + drop
    rry = rpy + rim_dy
    cv.d.line([rx, ry + 2, rx - rim_w, rry], fill=rp.COL_GOLD)
    cv.d.line([rx, ry + 2, rx + rim_w, rry], fill=rp.COL_GOLD)
    blit_black_key(cv, rpx, rpy, dr_p)

def render_new_home():
    cv = rp.Canvas(320, 240)
    draw_top_chrome(cv, "ANUBIS // SCALEWATCH", rp.COL_GOLD, is_home=True, show_dock=False)
    cv.blit_rgba(12, 30, rp.CREST_DECK)
    draw_ornate_scales(cv, 202, 52, 68, -4.0, "deck")

    cv.glass_card(7, 124, 98, 92, rp.COL_CYAN, True)
    cv.text_center(56, 132, "MA'AT", rp.COL_CYAN_GLOW, 2)
    cv.text_center(56, 152, "BLUE TEAM", rp.COL_BONE, 1)
    cv.d.line([17, 165, 95, 165], fill=rp.COL_CYAN_DIM)
    cv.text_center(56, 171, "RADAR + CSI", rp.COL_ASH, 1)
    cv.text(18, 188, "THREAT: 42", rp.COL_GREEN, 1)
    cv.text_center(56, 202, "[ ENTER ]", rp.COL_CYAN_GLOW, 1)

    cv.glass_card(111, 124, 98, 92, rp.COL_VIOLET, True)
    cv.text_center(160, 132, "MERET", rp.COL_GOLD_BRIGHT, 2)
    cv.text_center(160, 152, "MUSIC & DJ", rp.COL_BONE, 1)
    cv.d.line([121, 165, 199, 165], fill=rp.COL_VIOLET)
    cv.text_center(160, 171, "KEY + BPM", rp.COL_ASH, 1)
    cv.text(122, 188, "128BPM  8A", rp.COL_GOLD_BRIGHT, 1)
    cv.text_center(160, 202, "[ ENTER ]", rp.COL_GOLD_BRIGHT, 1)

    cv.glass_card(215, 124, 98, 92, rp.COL_CRIMSON, False)
    cv.text_center(264, 132, "DUAT", rp.COL_CRIMSON_GLOW, 2)
    cv.text_center(264, 152, "RED TEAM", rp.COL_BONE, 1)
    cv.d.line([225, 165, 303, 165], fill=rp.COL_CRIMSON_DIM)
    cv.text_center(264, 171, "RECON + LAB", rp.COL_ASH, 1)
    cv.text(226, 188, "OPEN AP:03", rp.COL_CRIMSON_GLOW, 1)
    cv.text_center(264, 202, "[ ENTER ]", rp.COL_CRIMSON_GLOW, 1)

    cv.fill(0, 221, 320, 19, rp.COL_CARD)
    cv.d.line([0, 221, 320, 221], fill=rp.COL_BORDER)
    cv.text_center(160, 227, "TAP A SCALE PAN TO CHOOSE  |  [?] GUIDE", rp.COL_GOLD_BRIGHT, 1)
    return cv.img

def draw_tile(cv, x, y, w, h, acc, title, s1, s2, badge, glow=False):
    cv.glass_card(x, y, w, h, acc, glow)
    cv.text(x + 10, y + 10, title, rp.COL_WHITE, 1)
    cv.d.line([x + 10, y + 22, x + w - 10, y + 22], fill=acc)
    cv.text(x + 10, y + 29, s1, rp.COL_BONE, 1)
    cv.text(x + 10, y + 41, s2, rp.COL_ASH, 1)
    cv.d.rounded_rectangle([x + 10, y + h - 22, x + w - 10, y + h - 7], radius=2, fill=rp.COL_VOID, outline=acc)
    cv.text_center(x + w // 2, y + h - 18, badge, rp.COL_GOLD_BRIGHT, 1)

def render_freq_menu():
    cv = rp.Canvas(320, 240)
    draw_top_chrome(cv, "MERET // MUSIC SCALES", rp.COL_VIOLET, act_tab=2)
    draw_tile(cv, 10,  30, 146, 86, rp.COL_VIOLET, "1. CAMELOT + PIANO", "Harmonic wheel, piano", "scale keys & BPM EQ", "KEY: Am (8A) 128", True)
    draw_tile(cv, 164, 30, 146, 86, rp.COL_GOLD,   "2. TRACKID & MESH",  "Tagged track log &", "Beat-Commander sync", "SETLIST: 04 TAGS")
    draw_tile(cv, 10, 122, 146, 86, rp.COL_CYAN,   "3. TAP TEMPO NOW",   "Tap repeatedly here", "to set live BPM clock", "SRC: MIC DSP")
    draw_tile(cv, 164, 122, 146, 86, rp.COL_CRIMSON_GLOW, "4. AUDIO SETUP GUIDE", "How to sync T-Deck,", "StickS3, Mic or PC", "OPEN POP-UP GUIDE")
    return cv.img

def render_help_popup():
    im = render_new_home()
    cv = rp.Canvas(320, 240)
    cv.img.paste(im, (0, 0))
    mx, my, mw, mh = 16, 28, 288, 184
    cv.d.rounded_rectangle([mx - 2, my - 2, mx + mw + 2, my + mh + 2], radius=6, fill=rp.COL_VOID)
    cv.glass_card(mx, my, mw, mh, rp.COL_GOLD_BRIGHT, True)
    cv.grad_h(mx + 2, my + 2, mw - 4, 24, rp.COL_CARD_HI, rp.COL_VOID)
    cv.d.line([mx + 2, my + 26, mx + mw - 2, my + 26], fill=rp.COL_GOLD_BRIGHT)
    cv.text_center(160, my + 10, "GUIDE // SCALES OF ANUBIS", rp.COL_GOLD_BRIGHT, 1)
    lines = [
        "LEFT PAN  (MA'AT): Blue Team RF",
        "  radar, 2.4/5G spec & CSI guard.",
        "CENTER    (MERET): Musical Scales,",
        "  Camelot key, piano & BPM sync.",
        "RIGHT PAN (DUAT) : Red Team recon,",
        "  probe OSINT & authorized lab.",
    ]
    for i, ln in enumerate(lines):
        cv.text(mx + 12, my + 36 + i * 16, ln, rp.COL_BONE if i % 2 == 0 else rp.COL_CYAN_GLOW, 1)
    cv.d.rounded_rectangle([mx + 54, my + 142, mx + 234, my + 170], radius=4, fill=rp.COL_CARD_HI, outline=rp.COL_GOLD_BRIGHT)
    cv.text_center(160, my + 152, "GOT IT  (TAP TO CLOSE)", rp.COL_GOLD_BRIGHT, 1)
    return cv.img

def render_lab_popup():
    im = rp.render_deck_duat()
    cv = rp.Canvas(320, 240)
    cv.img.paste(im, (0, 0))
    mx, my, mw, mh = 16, 28, 288, 184
    cv.d.rounded_rectangle([mx - 2, my - 2, mx + mw + 2, my + mh + 2], radius=6, fill=rp.COL_VOID)
    cv.glass_card(mx, my, mw, mh, rp.COL_CRIMSON_GLOW, True)
    cv.grad_h(mx + 2, my + 2, mw - 4, 24, rp.COL_CARD_HI, rp.COL_VOID)
    cv.d.line([mx + 2, my + 26, mx + mw - 2, my + 26], fill=rp.COL_CRIMSON_GLOW)
    cv.text_center(160, my + 10, "DUAT // AUTHORIZED LAB CHECK", rp.COL_CRIMSON_GLOW, 1)
    cv.text(mx + 14, my + 38, "IDS Beacon Lab transmits benign", rp.COL_BONE, 1)
    cv.text(mx + 14, my + 52, "test SSIDs (SCALEWATCH-IDS-LAB)", rp.COL_BONE, 1)
    cv.text(mx + 14, my + 66, "to verify your Blue Team sensors.", rp.COL_BONE, 1)
    cv.text(mx + 14, my + 90, "Use ONLY on networks & gear you", rp.COL_GOLD_BRIGHT, 1)
    cv.text(mx + 14, my + 104, "own or have permission to test.", rp.COL_GOLD_BRIGHT, 1)
    cv.d.rounded_rectangle([mx + 16, my + 136, mx + 134, my + 168], radius=4, fill=rp.COL_CARD, outline=rp.COL_ASH)
    cv.text_center(mx + 75, my + 148, "CANCEL", rp.COL_BONE, 1)
    cv.d.rounded_rectangle([mx + 154, my + 136, mx + 272, my + 168], radius=4, fill=rp.COL_CRIMSON_DIM, outline=rp.COL_CRIMSON_GLOW)
    cv.text_center(mx + 213, my + 148, "ARM & TOGGLE", rp.COL_WHITE, 1)
    return cv.img

def main():
    p1 = rp.frame_screen(render_new_home(),  2, "1. INTERACTIVE SCALES LAUNCHER", rp.COL_GOLD)
    p2 = rp.frame_screen(render_freq_menu(), 2, "2. PILLAR 2x2 SUB-MENU (MERET)", rp.COL_VIOLET)
    p3 = rp.frame_screen(render_help_popup(),2, "3. CONTEXT [?] GUIDE POP-UP", rp.COL_GOLD_BRIGHT)
    p4 = rp.frame_screen(render_lab_popup(), 2, "4. DUAT AUTHORIZED LAB POP-UP", rp.COL_CRIMSON_GLOW)
    W = p1.width * 2 + 48
    H = p1.height * 2 + 88
    sheet = Image.new("RGB", (W, H), rp.COL_VOID)
    hdr = rp.Canvas(W, 44)
    hdr.grad_h(0, 0, W, 44, rp.COL_CARD_HI, rp.COL_VOID)
    hdr.text_center(W // 2, 12, "ANUBIS // SCALEWATCH — INTERACTIVE SCALES MENU & POP-UP GUIDES", rp.COL_GOLD_BRIGHT, 2)
    sheet.paste(hdr.img, (0, 0))
    sheet.paste(p1, (16, 56))
    sheet.paste(p2, (32 + p1.width, 56))
    sheet.paste(p3, (16, 72 + p1.height))
    sheet.paste(p4, (32 + p1.width, 72 + p1.height))
    out = os.path.join(DOCS, "preview-menu-ux.png")
    sheet.save(out)
    print("Saved", out)

if __name__ == "__main__":
    main()
