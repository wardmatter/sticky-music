#!/usr/bin/env bash
set -euo pipefail
# Compile outside the release tree. Never use real keys or publish this image.
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
python - "$scratch" <<'PY'
from pathlib import Path
import base64, secrets, sys
scratch = Path(sys.argv[1])
base = Path("sticky-music.yaml")
version = next(line.split('"')[1] for line in base.read_text().splitlines() if line.startswith("    version:"))
ref = "github://wardmatter/sticky-music/sticky-music.yaml@v" + version
template = Path("device-builder.yaml").read_text()
assert ref in template and f"device-builder.yaml@v{version}" in base.read_text()
(scratch/"sticky-music.yaml").write_text(template.replace(ref, f"!include {base.resolve()}"))
key = base64.b64encode(secrets.token_bytes(32)).decode()
(scratch/"secrets.yaml").write_text(f"sticky_api_key: {key}\n")
PY
esphome compile "$scratch/sticky-music.yaml"
cmp .esphome/build/sticky-music/partitions.csv "$scratch/.esphome/build/sticky-music/partitions.csv"
grep -q '^#define USE_OTA_ENCRYPTION_REQUIRED' "$scratch/.esphome/build/sticky-music/src/esphome/core/defines.h"
