#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Run the same Linux tests on the two packaged modules, then load each
# with the actual BOOT ELF reader and read a file modified by Linux.
set -euo pipefail
cd "$(dirname "$0")/../.."
(cd dist && sha256sum --strict -c SHA256SUMS.txt)
out=$(mktemp -d)
trap 'rm -rf -- "$out"' EXIT
make build/exchange
cc -std=c11 -O2 -fno-tree-loop-distribute-patterns -Iinclude \
    .boot/tests/common_v2_media_test.c .boot/src/core/common_v2_{elf,module,memory}.c -o "$out/boot-reader"
# An empty working directory exercises the pinned network download path.
run=$(realpath dist/*.run)
(cd "$out" && bash "$run" --profile aggressive --system-package-mode --build-only --output "$out/cpu")
printf 'accept' > "$out/expected"
for profile in portable aggressive; do
    if [[ $profile == portable ]]; then deb=(dist/*.deb); else deb=("$out"/cpu/*.deb); fi
    test "${#deb[@]}" = 1
    bash standalone/check-package.sh "${deb[0]}" --profile "$profile"
    dpkg-deb -x "${deb[0]}" "$out/$profile"
    so="$out/$profile/System/Libraries/Filesystems/EXT.so"
    install -m 0644 "$so" build/EXT.so
    bash tests/linux/boot.sh
    cmp build/EXT.so "$so"
    for sector in 512 4096; do
        "$out/boot-reader" "$so" ext build/root.img "$out/expected" /answer "$sector"
    done
    echo "PASS Linux and BOOT exchange for $profile"
done
