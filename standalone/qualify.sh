#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Exercise both installer paths and the exact contents of each DEB.
set -euo pipefail
cd "$(dirname "$0")/.."
version=$(tr -d '\r\n' < VERSION)
revision=$(git rev-parse HEAD)
test "$revision" = "${GITHUB_SHA:-$revision}"
bash standalone/release.sh release
run="dist/filesystem-ext-$version-native-installer.run"
portable="dist/infiltrator-filesystem-ext_${version}_amd64.deb"
test -s "$run" && test "$(wc -c < "$run")" -lt 8192
grep -Fq "$revision" "$run"
test -s "$portable"
python3 standalone/check-documentation-upgrade.py "$portable"
out=$(mktemp -d)
trap 'rm -rf -- "$out"' EXIT
bash "$run" --source "$PWD" --profile aggressive --system-package-mode --build-only --output "$out"
native="$out/infiltrator-filesystem-ext_${version}+native1_amd64.deb"
bash standalone/check-package.sh "$native" --profile aggressive
for kind in portable native; do
    dpkg-deb -x "${!kind}" "$out/$kind"
    so="$out/$kind/System/Libraries/Filesystems/EXT.so"
    cmp docs/EXT.pdf "$out/$kind/System/Resources/Manuals/Filesystems/EXT.pdf"
    if [[ $kind == portable ]]; then cmp build/EXT.so "$so"; fi
    build/reader "$so" build/{0.96c,1.2.13,2.0}.img
    build/lifecycle "$so"
    echo "PASS packaged $kind module"
done
bash tests/handbook.sh "$out/portable/System/Libraries/Filesystems/EXT.so" "$out/native/System/Libraries/Filesystems/EXT.so"
# Verify the portable build from only the provider manifest.
mkdir "$out/minimal"
cut -c67- docs/PROVIDER.sha256 | while IFS= read -r path; do
    install -Dm0644 "$path" "$out/minimal/$path"
done
bash "$out/minimal/standalone/build.sh" --profile portable --output "$out/minimal/EXT.so"
cmp "$out/minimal/EXT.so" "$out/portable/System/Libraries/Filesystems/EXT.so"
(cd dist && sha256sum -- *.deb *.run > SHA256SUMS.txt && sha256sum -c SHA256SUMS.txt)
echo "PASS isolated build and release checksums for $revision"
