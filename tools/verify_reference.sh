#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Verify a project-generated handbook in a fresh, disposable source tree.
set -euo pipefail
cd "$(dirname "$0")/.."
src=$PWD
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
export LC_ALL=C
test "$(pdfinfo docs/EXT.pdf | awk '/^Pages:/ {print $2}')" = 59
cd "$temp"
pdfdetach -savefile EXT-offline.zip -o EXT-offline.zip "$src/docs/EXT.pdf"
unzip -q EXT-offline.zip -d ext-work
cd ext-work
sha256sum --strict --quiet -c OFFLINE.sha256
test "$(find . -type f | wc -l)" = "$((1+$(wc -l < OFFLINE.sha256)))"
while read -r digest name; do
    cmp "$src/$name" "$name"
done < OFFLINE.sha256
make -j2 test
bash tests/handbook.sh
make PROFILE=aggressive check-module
bash tests/handbook.sh build/native/EXT.so
echo 'PASS handbook attachment, offline source builds and specimen comparisons'
