#!/usr/bin/env bash
# Builds and merges OBSIDIA firmware for every supported board (Linux / macOS / CI).
#   source $IDF_PATH/export.sh      # ESP-IDF v6.1
#   ./build_all.sh                  # all boards
#   ./build_all.sh tdeck cyd-32     # selected boards
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

declare -A CHIP=(
  [tdongle-c5]=esp32c5 [sticks3]=esp32s3 [cyd]=esp32
  [cyd-32]=esp32 [tdeck]=esp32s3 [nm-cyd-c5]=esp32c5
)
BOARDS=("$@")
[ ${#BOARDS[@]} -eq 0 ] && BOARDS=(tdongle-c5 sticks3 cyd cyd-32 tdeck nm-cyd-c5)

command -v idf.py >/dev/null || { echo "idf.py not found: source \$IDF_PATH/export.sh first" >&2; exit 1; }
mkdir -p docs/firmware
VERSION="$(tr -d ' \r\n' < version.txt)"   # bump this for every release that should reach devices over the air

for slug in "${BOARDS[@]}"; do
  chip="${CHIP[$slug]:-}"
  [ -n "$chip" ] || { echo "Unknown board: $slug" >&2; exit 1; }
  bdir="build/$slug"
  echo "=== OBSIDIA -> $slug ($chip) ==="
  idf.py -B "$bdir" -DIDF_TARGET="$chip" -DSDKCONFIG="$bdir/sdkconfig" \
         -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.board.$slug" build
  (cd "$bdir" && python -m esptool --chip "$chip" merge-bin \
       -o "$ROOT/docs/firmware/scalewatch-$slug-merged.bin" @flash_args)
  # app-only image + version file for over-the-air updates (see main/ota_update.c)
  cp "$bdir/anubis_scales_os.bin" "docs/firmware/scalewatch-$slug-app.bin"
  printf '{"version":"%s","board":"%s","size":%s}\n' "$VERSION" "$slug" \
    "$(wc -c < "docs/firmware/scalewatch-$slug-app.bin" | tr -d ' ')" > "docs/firmware/scalewatch-$slug-app.json"
  echo "-> docs/firmware/scalewatch-$slug-merged.bin (+ app.bin / app.json, version $VERSION)"
done
