// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "namespace.hpp"

namespace ext {
constexpr U64 smallest=16*blockSize, largest=U64(maxBlocks)*blockSize;
inline int defaults(IfsFsFormatProfileV2 *p) {
    if (!p || p->structure_bytes<sizeof *p) return invalid;
    *p={sizeof *p,IFS_FS_FORMAT_REQUIRE_CHECK,1,1,blockSize,IFS_FS_LAYOUT_MULTI_EXTENT,
        smallest,16*1024*1024,largest,0};
    return ok;
}
inline int infoFor(const Disk &d,IfsFsVolumeInfoV2 *i) {
    if (!i || i->structure_bytes<sizeof *i) return invalid;
    *i={sizeof *i,1,255,blockSize,U64(d.g.blocks)*blockSize,U64(d.g.freeBlocks)*blockSize};
    return ok;
}
inline int buildList(Edit &tx,bool inode,U32 first,U32 last) {
    U32 bytes=inode?inodeSize:blockSize, max=bytes/4-2;
    while (first<=last) {
        U32 count=last-first;
        if (count>max) count=max;
        Byte *p;
        EXT_CHECK(tx.record(first,inode,p));
        clear(p,bytes);
        put32(p,count);
        for (U32 j=0;j<count;++j) put32(p+4+j*4,first+count-j);
        first+=count+1;
        put32(p+bytes-4,first<=last?first:0);
    }
    return ok;
}
inline int format(const Host *h,U32 variant,const char *label,U32 flags) {
    if (!ifs_fs_host_v2_valid(h)) return invalid;
    if (h->capabilities&IFS_FS_HOST_READ_ONLY) return IFS_FS_ACCESS;
    if ((variant && variant!=1) || flags || (label && *label) ||
        ifs_fs_host_legacy_codepage_v2(h) ||
        (h->structure_bytes>=IFS_FS_HOST_V2_OPTIONS_BYTES && h->options_bytes)) return IFS_FS_UNSUPPORTED;
    if (h->volume_bytes<smallest || h->volume_bytes>largest ||
        h->volume_bytes%blockSize || h->volume_bytes%h->logical_sector_bytes) return invalid;
    Disk d{};
    d.setHost(*h);
    auto &g=d.g;
    g.blocks=h->volume_bytes/blockSize;
    g.nodes=((g.blocks+63)/64)*16;
    g.firstBlock=2+g.nodes/16;
    g.nodeHead=2; g.freeNodes=g.nodes-1;
    g.blockHead=g.firstBlock+1; g.freeBlocks=g.blocks-g.blockHead;
    Edit tx(d);
    Byte *p;
    EXT_CHECK(tx.block(1,p));
    clear(p,blockSize);
    put32(p,g.nodes); put32(p+4,g.blocks);
    put32(p+24,g.firstBlock); put32(p+32,maxFile); put16(p+56,0x137d);
    for (U32 id=2;id<=g.firstBlock;++id) {
        EXT_CHECK(tx.block(id,p));
        clear(p,blockSize);
    }
    dots(p,root,root);
    Inode dir{};
    dir.ino=root; dir.type=directory; dir.mode=modeFor(directory);
    dir.size=32; dir.links=2; dir.zone[0]=g.firstBlock; dir.mtime=now(d.host);
    EXT_CHECK(tx.store(dir));
    EXT_CHECK(buildList(tx,true,2,g.nodes));
    EXT_CHECK(buildList(tx,false,g.blockHead,g.blocks-1));
    return tx.commit();
}
} // namespace ext
