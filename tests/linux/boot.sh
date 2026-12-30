#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
export LC_ALL=C
gcc -m32 -march=i386 -Os -fno-pie -fno-pic -ffreestanding -nostdlib -fno-stack-protector \
    -fno-asynchronous-unwind-tables -fno-builtin -Wall -Wextra -Werror -c tests/linux/init.c -o build/init.o
echo 'SECTIONS { . = 0; .text : { *(.start) *(.text*) *(.rodata*) *(.data*) } }' > build/guest.ld
ld -m elf_i386 -T build/guest.ld --oformat binary -o build/init.raw build/init.o
python3 - <<'PY'
import struct
from pathlib import Path
code = Path("build/init.raw").read_bytes()
header = struct.pack("<8I", 0o407, len(code), 0, 0, 0, 0, 0, 0)
Path("build/init").write_bytes(header + code)
PY
cd build
./exchange ./EXT.so create root.img init
test -s zImage
python3 - <<'PY'
from pathlib import Path
k = bytearray(Path("zImage").read_bytes())
assert k[510:512] == b"\x55\xaa"
k[498:500] = b"\0\0"  # mount read-write on old boot protocols
k[508:510] = b"\0\3"  # first IDE drive, whole disk
Path("kernel").write_bytes(k)
PY
boot() {
    local status=0
    timeout 60s qemu-system-i386 -machine pc,accel=tcg -cpu 486 -m 12 -no-reboot \
        -nic none -display none -serial none -monitor none -parallel none \
        -debugcon "file:$1.log" -device isa-debug-exit,iobase=0xf4,iosize=4 \
        -drive file=root.img,format=raw,if=ide,index=0 \
        -kernel kernel -append 'root=/dev/hda rw' || status=$?
    tail -50 "$1.log"
    test "$status" = 1
    grep -Fq "PASS native EXT $1" "$1.log"
}
boot exchange
./exchange ./EXT.so update root.img
boot return
./exchange ./EXT.so verify root.img
