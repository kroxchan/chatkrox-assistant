#!/usr/bin/env bash
set -euo pipefail
project="$(cd "$(dirname "$0")/.." && pwd)"
out=/tmp/chatkrox-factory-host-tests
mkdir -p "$out"
exec > >(tee "$out/test.log") 2>&1
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I"$project/components/factory_config/include" \
    "$project/tests/migration_test.cpp" \
    "$project/components/factory_config/migration.cpp" \
    -o "$out/migration_test"
"$out/migration_test"
