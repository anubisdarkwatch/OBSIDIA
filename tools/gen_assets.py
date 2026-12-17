#!/usr/bin/env python3
"""
Generate IPS-bright, high-contrast RGB565 Anubis Darkwatch brand sprites for all
3 ANUBIS // SCALES OS layout tiers:
  - Micro   (160x80):  34x44 HUD crest, 48x60 boot crest, 144x44 boot banner
  - Compact (240x135): 48x60 HUD crest, 66x84 boot crest, 210x64 boot banner
  - Deck    (320x240): 66x84 HUD crest, 82x104 boot crest, 250x76 boot banner
Stored cleanly in main/anubis_sprites.h with #if BOARD_TIER guards so each board
only links the exact sprites sized for its screen!
"""
from pathlib import Path
from PIL import Image, ImageEnhance, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
ASSETS_DIR = ROOT / "assets"
MAIN_DIR = ROOT / "main"
ASSETS_DIR.mkdir(parents=True, exist_ok=True)
MAIN_DIR.mkdir(parents=True, exist_ok=True)

SRC_ICON = Path(r"C:\Users\dwaind\.gemini\antigravity\scratch\anubis-darkdeck\assets\anubis-icon.png")
SRC_BANNER = Path(r"C:\Users\dwaind\.gemini\antigravity\scratch\wepwawet\assets\anubis-banner.png")
SRC_PILLAR = ASSETS_DIR / "scales_pillar_src.jpg"
SRC_PAN_MAAT = ASSETS_DIR / "scales_pan_maat_src.jpg"
SRC_PAN_DUAT = ASSETS_DIR / "scales_pan_duat_src.jpg"

BG_RGB = (7, 1, 3)  # #070103 obsidian void


def rgb888_to_rgb565(r: int, g: int, b: int) -> int:
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def prep_gemini_sprite(img: Image.Image, target_w: int, target_h: int) -> Image.Image:
    """Auto-crop black margin, enhance contrast/glow for IPS TFT, and key black to pure 0x0000."""
    rgb = img.convert("RGB")
    w0, h0 = rgb.size
    px0 = rgb.load()
    min_x, min_y, max_x, max_y = w0, h0, 0, 0
    for y in range(h0):
        for x in range(w0):
            r, g, b = px0[x, y]
            if max(r, g, b) > 18:
                if x < min_x: min_x = x
                if y < min_y: min_y = y
                if x > max_x: max_x = x
                if y > max_y: max_y = y
    if max_x > min_x and max_y > min_y:
        pad = 6
        rgb = rgb.crop((max(0, min_x - pad), max(0, min_y - pad),
                        min(w0, max_x + pad + 1), min(h0, max_y + pad + 1)))

    sw, sh = rgb.size
    scale = min(target_w / sw, target_h / sh)
    nw = max(1, int(round(sw * scale)))
    nh = max(1, int(round(sh * scale)))
    res = rgb.resize((nw, nh), Image.Resampling.LANCZOS)
    res = ImageEnhance.Color(res).enhance(1.18)
    res = ImageEnhance.Contrast(res).enhance(1.14)
    res = ImageEnhance.Brightness(res).enhance(1.08)
    res = ImageEnhance.Sharpness(res).enhance(1.35)

    canvas = Image.new("RGB", (target_w, target_h), (0, 0, 0))
    ox = (target_w - nw) // 2
    oy = (target_h - nh) // 2
    canvas.paste(res, (ox, oy))

    px = canvas.load()
    for y in range(target_h):
        for x in range(target_w):
            r, g, b = px[x, y]
            if max(r, g, b) < 16:
                px[x, y] = (0, 0, 0)
            elif rgb888_to_rgb565(r, g, b) == 0:
                px[x, y] = (8, 8, 8)
    return canvas


def enhance_brand_sprite(img: Image.Image, target_w: int, target_h: int) -> Image.Image:
    rgba = img.convert("RGBA")
    bbox = rgba.getbbox()
    if bbox:
        rgba = rgba.crop(bbox)

    src_w, src_h = rgba.size
    scale = min(target_w / src_w, target_h / src_h)
    new_w = max(1, int(round(src_w * scale)))
    new_h = max(1, int(round(src_h * scale)))
    resized = rgba.resize((new_w, new_h), Image.Resampling.LANCZOS)

    alpha = resized.split()[3]
    glow_mask = alpha.filter(ImageFilter.GaussianBlur(radius=max(1.4, target_w / 48.0)))

    px = resized.load()
    for y in range(new_h):
        for x in range(new_w):
            r, g, b, a = px[x, y]
            if a < 16:
                px[x, y] = (0, 0, 0, 0)
                continue
            redness = r - max(g, b)
            lum = (r * 299 + g * 587 + b * 114) // 1000
            if lum > 175:
                nr = min(255, int(r * 1.12))
                ng = min(255, int(g * 1.08))
                nb = min(255, int(b * 1.08))
            elif redness > 24:
                nr = min(255, int(r * 1.65 + 48))
                ng = min(255, int(g * 1.25 + 14))
                nb = min(255, int(b * 1.25 + 22))
            else:
                if a > 160:
                    # High-contrast gunmetal-crimson interior so jackal & ANUBIS pop on IPS
                    nr = min(255, int(r * 1.45 + 64))
                    ng = min(255, int(g * 1.35 + 34))
                    nb = min(255, int(b * 1.35 + 40))
                else:
                    nr = min(255, int(r * 1.55 + 75))
                    ng = min(255, int(g * 1.0 + 8))
                    nb = min(255, int(b * 1.0 + 18))
            px[x, y] = (nr, ng, nb, min(255, int(a * 1.25)))

    canvas = Image.new("RGBA", (target_w, target_h), (*BG_RGB, 255))
    ox = (target_w - new_w) // 2
    oy = (target_h - new_h) // 2
    glow_layer = Image.new("RGBA", (new_w, new_h), (255, 22, 56, 0))
    glow_layer.putalpha(glow_mask.point(lambda v: int(v * 0.58)))
    canvas.alpha_composite(glow_layer, (ox, oy))
    canvas.alpha_composite(resized, (ox, oy))

    rgb = canvas.convert("RGB")
    rgb = ImageEnhance.Sharpness(rgb).enhance(1.30)
    rgb = ImageEnhance.Brightness(rgb).enhance(1.12)
    return rgb


def c_array(name: str, img: Image.Image) -> str:
    w, h = img.size
    data = list(img.get_flattened_data()) if hasattr(img, "get_flattened_data") else list(img.getdata())
    vals = [rgb888_to_rgb565(r, g, b) for (r, g, b) in data]
    lines = [
        f"#define {name.upper()}_W {w}",
        f"#define {name.upper()}_H {h}",
        f"static const uint16_t {name}[{w * h}] = {{",
    ]
    for i in range(0, len(vals), 12):
        lines.append("    " + ", ".join(f"0x{v:04X}" for v in vals[i:i + 12]) + ",")
    lines.append("};")
    return "\n".join(lines)


def main() -> None:
    icon = Image.open(SRC_ICON)
    banner = Image.open(SRC_BANNER)
    pillar_src = Image.open(SRC_PILLAR)
    pan_maat_src = Image.open(SRC_PAN_MAAT)
    pan_duat_src = Image.open(SRC_PAN_DUAT)
    icon.save(ASSETS_DIR / "anubis-icon.png")
    banner.save(ASSETS_DIR / "anubis-banner.png")

    specs = {
        "MICRO":   ((34, 44), (48, 60), (144, 44), None,     None),
        "COMPACT": ((46, 58), (64, 80), (208, 62), (32, 54), (32, 28)),
        "DECK":    ((64, 80), (80, 100), (248, 74), (48, 84), (52, 44)),
    }

    blocks = [
        "#pragma once",
        "/* Auto-generated by tools/gen_assets.py — Tier-adaptive Anubis Darkwatch + Gemini Scales RGB565 sprites */",
        "#include <stdint.h>",
        '#include "boards/board_hal.h"',
        "",
    ]

    for idx, (tier, (hud_sz, boot_sz, ban_sz, pil_sz, pan_sz)) in enumerate(specs.items()):
        im_hud = enhance_brand_sprite(icon, *hud_sz)
        im_boot = enhance_brand_sprite(icon, *boot_sz)
        im_ban = enhance_brand_sprite(banner, *ban_sz)
        im_hud.save(ASSETS_DIR / f"hud_{tier.lower()}.png")
        im_boot.save(ASSETS_DIR / f"boot_{tier.lower()}.png")
        im_ban.save(ASSETS_DIR / f"banner_{tier.lower()}.png")

        cond = "#if" if idx == 0 else "#elif"
        blocks.append(f"{cond} BOARD_TIER == TIER_{tier}")
        blocks.append(c_array("anubis_hud_crest", im_hud))
        blocks.append("")
        blocks.append(c_array("anubis_boot_crest", im_boot))
        blocks.append("")
        blocks.append(c_array("anubis_boot_banner", im_ban))
        blocks.append("")
        if pil_sz and pan_sz:
            im_pil = prep_gemini_sprite(pillar_src, *pil_sz)
            im_ml  = prep_gemini_sprite(pan_maat_src, *pan_sz)
            im_dr  = prep_gemini_sprite(pan_duat_src, *pan_sz)
            im_pil.save(ASSETS_DIR / f"scales_pillar_{tier.lower()}.png")
            im_ml.save(ASSETS_DIR / f"scales_pan_maat_{tier.lower()}.png")
            im_dr.save(ASSETS_DIR / f"scales_pan_duat_{tier.lower()}.png")
            blocks.append(c_array("scales_pillar", im_pil))
            blocks.append("")
            blocks.append(c_array("scales_pan_maat", im_ml))
            blocks.append("")
            blocks.append(c_array("scales_pan_duat", im_dr))
            blocks.append("")

    blocks.append("#endif")
    out = MAIN_DIR / "anubis_sprites.h"
    out.write_text("\n".join(blocks) + "\n", encoding="utf-8")
    print(f"Generated {out} ({out.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
