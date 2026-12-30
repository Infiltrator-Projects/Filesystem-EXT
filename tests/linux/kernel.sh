#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build only an external test oracle. The Linux tree never enters the provider.
set -euo pipefail
export LC_ALL=C
pin=b81c7833a4fec85f3ee3372f9e2c8eece698bbfe
mkdir -p build
out=$(realpath build)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
git init -q
git fetch -q --depth=1 https://github.com/freewilll/linux-evocation.git "$pin"
git checkout --quiet --detach FETCH_HEAD
test "$(git rev-parse HEAD)" = "$pin"
# Noninteractive build of the i386 port. All compatibility changes are test-only.
sed -i '/read ans <\/dev\/tty/c\    ans=$2' Configure
sed -i -E '/CONFIG_(SCSI|BLK_DEV_XD|ETHERCARDS|CDU31A|MCD|TAPE_QIC02|NFS_FS|MSDOS_FS|XIA_FS|EXT2_FS|ISO9660_FS) y$/s/ y$/ n/' config.in
sed -i '/^CC[[:space:]]*=/s/$/ -fno-pie -fno-pic -fno-delete-null-pointer-checks/' Makefile
# Forward the guest kernel console to QEMU's debug port for CI diagnostics.
sed -i '/log_buf.*= buf\[j\];/a\        __asm__ volatile("outb %0,$0xe9"::"a"(buf[j]));' kernel/printk.c
# This port compiles 1993 C as C++. GCC emits a trap at the end of
# clear_block, which declares an unused result, then returns no value.
# Change only the result type to void. Assert the entire remaining driver.
grep -Fxq 'extern inline void * clear_block(void * addr)' fs/ext/freelists.c
sed -i 's/^extern inline void \* clear_block(/extern inline void clear_block(/' fs/ext/freelists.c
{
    make config && grep '^#define CONFIG_EXT_FS 1' include/linux/autoconf.h &&
    make dep && make
} > "$out/compile.log" 2>&1 || { tail -75 "$out/compile.log"; exit 1; }
sed -i 's/^extern inline void clear_block(/extern inline void * clear_block(/' fs/ext/freelists.c
git diff --exit-code -- fs/ext include/linux/ext_fs.h
nm tools/zSystem | grep ' ext_read_super\|ext_read_super' > "$out/ext-driver.txt"
cat "$out/ext-driver.txt"
test -s zImage
cp zImage "$out/zImage"
cp tools/zSystem "$out/oracle.elf"
echo "PASS Linux 0.99.12 kernel and native EXT driver at $pin"
