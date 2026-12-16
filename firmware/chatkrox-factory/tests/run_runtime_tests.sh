#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
test_dir="$(mktemp -d "${TMPDIR:-/tmp}/chatkrox-runtime.XXXXXX")"
trap 'rm -rf "$test_dir"' EXIT
"${CXX:-clang++}" -std=c++17 -Wall -Wextra -Werror \
    tests/button_test.cpp -o "$test_dir/button"
"$test_dir/button"
"${CXX:-clang++}" -std=c++17 -Wall -Wextra -Werror \
    -fsanitize=address,undefined tests/reminder_policy_test.cpp -o "$test_dir/reminder"
"$test_dir/reminder"
"${CXX:-clang++}" -std=c++17 -Wall -Wextra -Werror \
    -fsanitize=address,undefined -Icomponents/XiaozhiApp \
    tests/voice_playback_gain_test.cpp -o "$test_dir/gain"
"$test_dir/gain"
"${CC:-clang}" -std=c11 -Wall -Wextra -Werror \
    -Itests/identity_stubs -Icomponents/esp_xiaozhi_safe/esp_xiaozhi/include \
    tests/identity_test.c \
    components/esp_xiaozhi_safe/esp_xiaozhi/src/chatkrox_identity.c \
    -o "$test_dir/identity"
"$test_dir/identity"
