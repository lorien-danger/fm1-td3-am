#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Automated DSP & host-simulator test suite (runs both locally and in GitHub Actions CI).
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="$ROOT/app"
BASE="$ROOT/fm1-base"
TMP="${TMPDIR:-/tmp}/td3am-test-$$"
mkdir -p "$TMP"
trap 'rm -rf "$TMP"' EXIT

echo "=== 1. Standalone Analog DSP Unit Tests ==="
cc -O2 -ffp-contract=off -Wall -Wextra -Werror \
  -I"$BASE/include" -I"$APP" -I"$APP/dsp" \
  "$APP/dsp/td3_dsp.c" "$APP/tests/test_dsp.c" -lm -o "$TMP/td3_test_dsp"
"$TMP/td3_test_dsp"

echo "=== 2. Native Host Simulator Scripted Suite ==="
python3 "$BASE/tools/build.py" "$APP" --host
"$APP/build/host/td3am_host" "$APP/tests/test_all.txt" "$TMP"

echo "=== 3. Validate fmhub.json ==="
python3 - "$ROOT" <<'PY'
import json, pathlib, sys
root = pathlib.Path(sys.argv[1])
data = json.loads((root / "fmhub.json").read_text())
allowed = {"what", "author", "kinds", "play", "devices", "editor", "video", "cheat", "image", "sounds", "color", "verify", "smk37"}
extra = set(data) - allowed
assert not extra, f"Unknown fmhub.json keys: {extra}"
assert 20 <= len(data["what"]) <= 300, f"what length {len(data['what'])} out of 20..300"
for ch in "<>{}`":
    assert ch not in data["what"], f"Disallowed char {ch!r} in what"
img = root / data["image"]
assert img.is_file() and img.stat().st_size <= 300 * 1024, f"Missing/large image {img}"
assert img.read_bytes()[:8] == b"\x89PNG\r\n\x1a\n", "Image must be PNG"
print(f"fmhub.json OK (what={len(data['what'])} chars, image={img.stat().st_size} B)")
PY
