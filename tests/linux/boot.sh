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

test -s zImage
python3 - <<'PY'
from pathlib import Path
k = bytearray(Path("zImage").read_bytes())
assert k[510:512] == b"\x55\xaa"
k[498:500] = b"\0\0"  # mount read-write on old boot protocols
k[508:510] = b"\0\3"  # first IDE drive, whole disk
Path("floppy").write_bytes(k.ljust(1440*1024,b"\0"))
PY
boot() {
    local status=0
    timeout 24s qemu-system-i386 -machine pc,accel=tcg -cpu qemu32 -m 8 -no-reboot \
        -nic none -display none -serial none -monitor none -parallel none \
        -debugcon "file:$1.log" -device isa-debug-exit,iobase=0xf4,iosize=4 \
        -drive file=root.img,format=raw,if=ide,index=0 \
        -boot a -drive file=floppy,if=floppy,format=raw -d cpu_reset,guest_errors -D boot.trace || status=$?
    tail -50 "$1.log"
    if [[ $status != 1 ]]; then echo "guest exit $status"
        addr=$(sed -n 's/^EIP: .*:\([0-9A-Fa-f]*\)$/\1/p' "$1.log" | head -1)
        if [[ $addr =~ ^[[:xdigit:]]+$ ]]; then
            addr2line -C -f -e oracle.elf "0x$addr"
        fi
        exit 1; fi
    grep -Fq 'VFS: Mounted root (ext filesystem)' "$1.log"
    grep -Fq "PASS native EXT $1" "$1.log"
}
native_check() {
    cp root.img verify.img
    ./efsck -av verify.img
    cmp root.img verify.img
    echo "PASS efsck left disk unchanged"
}
native_repair() {
    # Keep the pre-damage image as a byte-exact reference. In efsprogs
    # 0a12 a repair returns 1, and an unchanged check returns 0.
    cp root.img healthy.img
    python3 - <<'PY'
with open("root.img", "r+b") as f:
    for offset in (1036, 1044):
        f.seek(offset)
        f.write(bytes(4))
PY
    local status=0
    ./efsck -av root.img || status=$?
    test "$status" = 1
    cmp root.img healthy.img
    echo "PASS native efsck repaired both totals and restored the exact disk"
}
for origin in provider mkefs provider-bad mkefs-bad; do
    echo "ORIGIN $origin"
    if [[ $origin == provider* ]]; then
        ./exchange ./EXT.so "$origin" root.img init
    else
        cp "$origin.img" root.img
        ./exchange ./EXT.so seed root.img init
    fi
    native_check
    boot exchange
    ./exchange ./EXT.so update root.img || {
        python3 ../tests/linux/diagnose.py root.img
        ./efsck -vsl root.img
        exit 1
    }
    native_check
    boot return
    ./exchange ./EXT.so verify root.img
    native_check
    # On a copy, deliberately lose both list heads. Rebuild them without
    # writing file payloads, and compare the result with both readers.
    ./exchange ./EXT.so recover root.img
    ./exchange ./EXT.so verify root.img
    native_check
    native_repair
    boot restored
    ./exchange ./EXT.so restored root.img
    native_check
done
