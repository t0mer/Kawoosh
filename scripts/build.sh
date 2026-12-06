#!/usr/bin/env bash
# Build the firmware with arduino-cli and stage it in dist/.
#
#   VERSION=2026.12.0 scripts/build.sh
#
# Produces:
#   dist/kawoosh-<version>.bin          app image, for OTA or 0x10000
#   dist/kawoosh-<version>-factory.bin  bootloader + partitions + app, flash at 0x0
#
# Needs arduino-cli with the esp32 core and the PubSubClient and ArduinoJson
# libraries installed (see .github/workflows/build.yml). If secrets.h is
# missing, secrets.h.example is used, so the image has no credentials.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${VERSION:-dev}"
FQBN="${FQBN:-esp32:esp32:esp32}"
ARDUINO_CLI="${ARDUINO_CLI:-arduino-cli}"

# Only plain version strings: the value ends up inside a C string literal.
if ! [[ "$VERSION" =~ ^[A-Za-z0-9._+-]+$ ]]; then
    echo "invalid VERSION: $VERSION" >&2
    exit 1
fi

# arduino-cli wants the sketch in a folder named after the .ino file.
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
SKETCH="$WORK/Kawoosh"
mkdir -p "$SKETCH"
cp -r "$ROOT/Kawoosh.ino" "$ROOT/config.h" "$ROOT/secrets.h.example" "$ROOT/src" "$SKETCH/"
if [ -f "$ROOT/secrets.h" ]; then
    cp "$ROOT/secrets.h" "$SKETCH/"
else
    cp "$ROOT/secrets.h.example" "$SKETCH/secrets.h"
fi

"$ARDUINO_CLI" compile \
    --fqbn "$FQBN" \
    --warnings all \
    --build-path "$WORK/build" \
    --build-property "compiler.cpp.extra_flags=-DKAWOOSH_VERSION=\"$VERSION\"" \
    "$SKETCH"

mkdir -p "$ROOT/dist"
cp "$WORK/build/Kawoosh.ino.bin" "$ROOT/dist/kawoosh-$VERSION.bin"
cp "$WORK/build/Kawoosh.ino.merged.bin" "$ROOT/dist/kawoosh-$VERSION-factory.bin"
ls -l "$ROOT/dist"
