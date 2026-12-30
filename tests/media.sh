#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
out=$1
mkdir -p "$out"
sha256sum --quiet --strict -c reference/SOURCES.sha256
for v in 0.96c 0.99.12-port 1.2.13 2.0; do
    extra=()
    if [[ $v == 0.99.12-port ]]; then extra=(-include linux/types.h); fi
    gcc "${extra[@]}" -m32 -std=c11 -ffreestanding -nostdinc -I"reference/$v/include" \
        -isystem "$(gcc -print-file-name=include)" -Wall -Wextra -Werror \
        -c tests/media.c -o "$out/$v.o"
    objcopy -O binary -j .disk "$out/$v.o" "$out/$v.img"
    test "$(stat -c %s "$out/$v.img")" -eq 32768
    cmp "$out/0.96c.img" "$out/$v.img"
    printf 'PASS Linux %s i386 structure fixture\n' "$v"
done
