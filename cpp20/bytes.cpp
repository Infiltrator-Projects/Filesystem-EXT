// SPDX-License-Identifier: GPL-3.0-or-later
// GCC may lower aggregate operations to these four symbols even in a
// freestanding translation unit. Keep them private and outside LTO.
#include <stddef.h>
#include <stdint.h>
using Byte = unsigned char;
extern "C" {
void *memcpy(void *dest, const void *src, size_t n) {
    Byte *to=static_cast<Byte *>(dest);
    const Byte *from=static_cast<const Byte *>(src);
    for (size_t i=0;i<n;++i) to[i]=from[i];
    return dest;
}
void *memset(void *dest, int value, size_t n) {
    Byte *to=static_cast<Byte *>(dest);
    for (size_t i=0;i<n;++i) to[i]=static_cast<Byte>(value);
    return dest;
}
void *memmove(void *dest, const void *src, size_t n) {
    Byte *to=static_cast<Byte *>(dest);
    const Byte *from=static_cast<const Byte *>(src);
    if (reinterpret_cast<uintptr_t>(to)<reinterpret_cast<uintptr_t>(from)) {
        for (size_t i=0;i<n;++i) to[i]=from[i];
    } else {
        while (n) { --n; to[n]=from[n]; }
    }
    return dest;
}
int memcmp(const void *left,const void *right,size_t n) {
    const Byte *a=static_cast<const Byte *>(left);
    const Byte *b=static_cast<const Byte *>(right);
    for (size_t i=0;i<n;++i) if (a[i]!=b[i]) return int(a[i])-int(b[i]);
    return 0;
}
}
