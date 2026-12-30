#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Compile the printed listings verbatim and compare with the public API.
set -euo pipefail
cd "$(dirname "$0")/.."
export LC_ALL=C
out=build/handbook
mkdir -p "$out"
if [[ $# == 0 ]]; then
    make all
    set -- build/EXT.so
fi
awk '/^```cpp$/ {listing=1; ++n; next}
     /^```$/    {listing=0; next}
     listing   {print}
     END       {if (n!=3 || listing) exit 1}' reference/EXT.md > "$out/specimen.cpp"
flags=(-std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror)
g++ "${flags[@]}" "$out/specimen.cpp" -o "$out/specimen"
"$out/specimen" > "$out/specimen.img"
test "$(wc -c < "$out/specimen.img")" -eq 16384
digest=$(awk '/^## 40 / {on=1} /^## 41 / {on=0} on && /^[0-9a-f]+$/ && length==64 {print}' reference/EXT.md)
test "${#digest}" -eq 64
printf '%s  %s\n' "$digest" "$out/specimen.img" | sha256sum --strict -c -
g++ "${flags[@]}" -Iinclude tests/handbook.cpp -ldl -o "$out/compare"
for module in "$@"; do
    "$out/compare" "$module" "$out/specimen.img"
done
