#!/usr/bin/env bash
# Build and run the host unit tests for the pure CEC modules in src/cec.
# Needs g++ (or set CXX/CC). Fetches Unity into test/.unity on first run,
# or set UNITY_DIR to an existing Unity checkout.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
UNITY_DIR="${UNITY_DIR:-$ROOT/test/.unity}"
CXX="${CXX:-g++}"
CC="${CC:-gcc}"

if [ ! -f "$UNITY_DIR/src/unity.c" ]; then
    git clone --quiet --depth 1 --branch v2.6.1 https://github.com/ThrowTheSwitch/Unity.git "$UNITY_DIR"
fi

OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

# Every pure module. CecBus.cpp and SerialCli.cpp need the ESP32 / Arduino
# core and are built only by Arduino IDE.
LIB=()
for f in "$ROOT"/src/*/*.cpp; do
    case "$(basename "$f")" in
        CecBus.cpp | SerialCli.cpp) continue ;;
    esac
    LIB+=("$f")
done

"$CC" -c "$UNITY_DIR/src/unity.c" -I "$UNITY_DIR/src" -o "$OUT/unity.o"

status=0
for dir in "$ROOT"/test/test_*/; do
    name="$(basename "$dir")"
    "$CXX" -std=c++17 -Wall -Wextra -Werror \
        -I "$ROOT/src/cec" -I "$ROOT/src/app" -I "$ROOT/src/cli" -I "$UNITY_DIR/src" \
        "$dir"*.cpp "${LIB[@]}" "$OUT/unity.o" -o "$OUT/$name"
    echo "== $name"
    "$OUT/$name" || status=1
done
exit $status
