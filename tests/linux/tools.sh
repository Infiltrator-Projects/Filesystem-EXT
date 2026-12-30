#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Historical programs for disposable test files only.
set -euo pipefail
sha256sum --strict -c reference/SOURCES.sha256
mkdir -p build/oracle/linux
tar -xzf reference/efsprogs-0a12.tar.gz -C build/oracle --strip-components=3 ./sbin/efsprogs
# Only the filesystem block constant from the old linux/fs.h is required.
echo '#define BLOCK_SIZE 1024' > build/oracle/linux/fs.h
for tool in mkefs efsck; do
    gcc -m32 -std=gnu89 -O0 -fwrapv -fno-strict-aliasing -fno-pie -no-pie \
        -Ibuild/oracle -Ireference/1.2.13/include "build/oracle/$tool.c" -o "build/$tool"
done
cd build
truncate -s 16M origin.img
./mkefs origin.img 16384
./efsck -av origin.img
echo 'PASS original mkefs and efsck built as i386 tools'
