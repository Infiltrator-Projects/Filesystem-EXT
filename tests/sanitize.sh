#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Test-only instrumented module. Production linkage is checked separately.
set -euo pipefail
out=build/sanitized
mkdir -p "$out"
bash tests/media.sh "$out"
flags=(-std=c++20 -Iinclude -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror)
g++ "${flags[@]}" -fPIC -fno-exceptions -fno-rtti -shared -fvisibility=hidden cpp20/provider.cpp -o "$out/EXT.so"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
for t in reader lifecycle; do
    g++ "${flags[@]}" -no-pie "tests/$t.cpp" -ldl -o "$out/$t"
    args=()
    if [[ $t == reader ]]; then args=("$out"/{0.96c,1.2.13,2.0}.img); fi
    "$out/$t" "$out/EXT.so" "${args[@]}"
done
