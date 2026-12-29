#!/usr/bin/env python3
"""Render README screenshots from the real deck UI code (main/obsidia_ui.c).

Compiles the firmware's drawing code on the host with stub hardware headers,
feeds it the demo data in main.c, and writes 2x PNGs to docs/screens/.

    python3 tools/screenshots/render.py        # needs gcc and Pillow
"""
import os, pathlib, subprocess, tempfile
from PIL import Image

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
MAIN = ROOT / "main"
OUT = ROOT / "docs" / "screens"


def between(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def host_gfx():
    """gfx_engine.c without the SPI/LCD driver, rendering into a full-frame buffer."""
    src = (MAIN / "gfx_engine.c").read_text()
    head = src[:src.index("static void lcd_cmd")]
    skip = ("driver/", "esp_heap", "\"nvs.h\"", "freertos/task", "spi_device_handle_t",
            "spi_transaction_t", "s_px_inflight", "s_dma_buf", "s_spi_mtx")
    head = "\n".join(l for l in head.splitlines() if not any(k in l for k in skip))
    tail = src[src.index("uint16_t gfx_blend"):]
    host = """
static uint16_t s_full[SCREEN_W * SCREEN_H];
uint16_t *gfx_host_fb(void) { return s_full; }
void gfx_set_backlight(uint8_t p) { (void)p; }
void gfx_apply_config(void) {}
uint8_t gfx_color_fix(void) { return 0; }
void gfx_cycle_color_fix(void) {}
esp_err_t gfx_init(void) { s_band_fb = malloc(SCREEN_W * BAND_H * 2); return 0; }
bool gfx_band_visible(int y, int h) { return (y + h > s_band_y0) && (y < s_band_y1); }
void gfx_render_frame(gfx_draw_fn_t draw_cb, void *ctx)
{
    if (!s_band_fb) gfx_init();
    for (int b = 0; b < NUM_BANDS; b++) {
        s_band_y0 = b * BAND_H;
        s_band_y1 = s_band_y0 + BAND_H;
        if (s_band_y1 > SCREEN_H) s_band_y1 = SCREEN_H;
        draw_cb(ctx);
        memcpy(&s_full[s_band_y0 * SCREEN_W], s_band_fb, (size_t)SCREEN_W * (s_band_y1 - s_band_y0) * 2);
    }
}
"""
    return head + host + tail


def freq_helpers():
    """The pure Camelot / key-name helpers from freq_engine.c (no audio hardware)."""
    src = (MAIN / "freq_engine.c").read_text()
    body = between(src, "/* Camelot Wheel Mapping", "/* Beat Commander intentionally removed")
    body = "\n".join(l for l in body.splitlines() if "SemaphoreHandle_t" not in l)
    return '#include <stdint.h>\n#include <string.h>\n#include "freq_engine.h"\n' + body


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        (tmp / "gfx_host.c").write_text(host_gfx())
        (tmp / "freq_helpers.c").write_text(freq_helpers())
        exe = tmp / "shot"
        subprocess.run(["gcc", "-O1", "-w", "-DOBSIDIA_SHOT_ALL_TOOLS", "-I", str(HERE / "stub"), "-I", str(MAIN),
                        str(HERE / "main.c"), str(HERE / "stubs.c"), str(tmp / "freq_helpers.c"),
                        str(tmp / "gfx_host.c"), str(MAIN / "obsidia_ui.c"),
                        str(MAIN / "oui_makers.c"), str(MAIN / "rf_decode.c"), "-lm", "-o", str(exe)],
                       check=True)
        subprocess.run([str(exe)], check=True, env={**os.environ, "OUT": str(tmp)})
        for ppm in sorted(tmp.glob("*.ppm")):
            im = Image.open(ppm)
            im = im.resize((im.width * 2, im.height * 2), Image.NEAREST)
            im.save(OUT / (ppm.stem + ".png"), optimize=True)
            print("wrote", (OUT / (ppm.stem + ".png")).relative_to(ROOT))


if __name__ == "__main__":
    main()
