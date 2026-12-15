#!/usr/bin/env bash
# Compile only. No serial, flash, erase, monitor, or arbitrary idf.py actions.
set -euo pipefail
project="$(cd "$(dirname "$0")" && pwd)"
if [[ $# -ne 0 ]]; then
    printf 'Usage: bash build.sh (compile only)\n' >&2
    exit 2
fi
: "${IDF_PATH:?Activate the ESP-IDF v5.5.5 environment first}"
out="${CHATKROX_BUILD_DIR:-$project/build}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
exec > >(tee "$out/build.log") 2>&1
python "$IDF_PATH/tools/idf.py" -C "$project" -B "$out" \
    -DIDF_TARGET=esp32s3 -DSDKCONFIG="$out/sdkconfig" \
    -DSDKCONFIG_DEFAULTS="$project/sdkconfig.defaults" reconfigure build
