#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Build, simulate, test, and flash TD-3-AM custom firmware for M-VAVE FM-1.
# Accepts both friendly subcommands (fw, host, web, emu, test, flash, release)
# and direct fm1-base tools/build.py flags (--release, --rfm1, --host, --web, --no-ble).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
APP="$ROOT/app"
BASE="$ROOT/fm1-base"
EMU="$ROOT/fm1-emu"
BUILD="$BASE/tools/build.py"

usage() {
  cat <<EOF
TD-3-AM Custom Firmware for M-VAVE FM-1

Usage: ./build.sh [command | build.py flags]
  fw        Build real flashable hardware firmware: app/build/td3am.fwsc (default)
  release   Build versioned release .fwsc + .rfm1 (e.g. ./build.sh release 1.0.0)
  host      Build native host simulator (app/build/host/td3am_host)
  web       Build Acid Yellow WebAssembly browser emulator (app/build/emu/)
  serve     Build and serve browser emulator at http://127.0.0.1:8080/emu/
  emu       Launch fm1-live interactive desktop emulator with real CoreAudio & MIDI
  test      Run full automated verification (DSP + host simulator + FM1_STRICT pi32v2)
  flash     Flash app/build/td3am.fwsc onto a USB-connected M-VAVE FM-1
  --*       Pass flags straight through to fm1-base/tools/build.py app (used by CI)
EOF
}

cmd="${1:-fw}"
case "$cmd" in
  --*)
    python3 "$BUILD" "$APP" "$@"
    ;;
  fw)
    python3 "$BUILD" "$APP"
    ;;
  release)
    ver="${2:-1.0.0}"
    python3 "$BUILD" "$APP" --release "$ver"
    python3 "$BUILD" "$APP" --rfm1 --release "$ver"
    ;;
  host)
    python3 "$BUILD" "$APP" --host
    ;;
  web)
    python3 "$BUILD" "$APP" --web
    ;;
  serve)
    python3 "$BUILD" "$APP" --web
    echo "Serving TD-3-AM WebAssembly simulator at http://127.0.0.1:8080/emu/"
    python3 -m http.server 8080 --directory "$APP/build"
    ;;
  emu)
    [ -f "$APP/build/td3am.fwsc" ] || python3 "$BUILD" "$APP"
    "$EMU/target/release/fm1-live" --fwsc "$APP/build/td3am.fwsc"
    ;;
  test)
    sh "$ROOT/tests/run_tests.sh"
    echo "=== 3. Real pi32v2 Hardware Firmware Build ==="
    python3 "$BUILD" "$APP"
    if [ -x "$EMU/target/release/fm1-live" ]; then
      echo "=== 4. Cycle-Accurate FM1_STRICT=1 Emulation (P25Q80 & UC25HQ80 Flash) ==="
      (cd "$EMU" && FM1_STRICT=1 FM1_STRICT_LOG=1 \
        FM1_BENCH_KEYS='800:PLAY,1100:e3:+6,1400:ENV,1700:FX,2000:SEQ,2300:GLO' \
        ./target/release/fm1-live --fwsc "$APP/build/td3am.fwsc" --flash-chip uc25hq80 --bench 2600)
      (cd "$EMU" && FM1_BENCH_KEYS='800:PLAY,1400:ENV,2000:EDIT' \
        ./target/release/fm1-live --fwsc "$APP/build/td3am.fwsc" --flash-chip p25q80 --bench 2600)
    fi
    echo "=== ALL TD-3-AM VERIFICATION SUITES PASSED ==="
    ;;
  flash)
    pkg="${2:-$APP/build/td3am.fwsc}"
    if [ "$pkg" = "$APP/build/td3am.fwsc" ] && [ ! -f "$pkg" ]; then
      python3 "$BUILD" "$APP"
    fi
    python3 "$BASE/tools/fm1_install.py" "$pkg"
    ;;
  -h|--help|help)
    usage
    ;;
  *)
    echo "Unknown command: $cmd" >&2
    usage
    exit 1
    ;;
esac
