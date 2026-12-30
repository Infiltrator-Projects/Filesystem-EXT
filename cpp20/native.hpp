// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace ext {
int nativeStatfs(void *id,IfsExtStatfs *out) {
    if (!out) return invalid;
    return onDisk(id,[&](Disk &d){
        const auto &g=d.g;
        *out={0x137d,blockSize,255,g.blocks,g.freeBlocks,g.freeBlocks,g.nodes,g.freeNodes};
        return ok;
    });
}
int nativeInode(void *id,const char *path,IfsExtInode *out) {
    if (!out) return invalid;
    return onDisk(id,[&](Disk &d){
        Inode n;
        Name name;
        EXT_CHECK(resolve(d,path,false,name,n));
        *out={n.ino,n.mode,n.uid,n.gid,n.links,n.size,n.mtime,{}};
        for (U32 i=0;i<12;++i) out->zone[i]=n.zone[i];
        return ok;
    });
}
int nativeMap(void *id,const char *path,U32 number,U32 *out) {
    if (!out) return invalid;
    *out=0;
    return onDisk(id,[&](Disk &d){
        Inode n;
        Name name;
        EXT_CHECK(resolve(d,path,false,name,n));
        if (n.type!=file && n.type!=directory && n.type!=link) return invalid;
        if (U64(number)*blockSize>=n.size) return IFS_FS_END;
        return d.map(n,number,*out);
    });
}

// Collect all newly unusable blocks before allocating pointer blocks.
// Append leaf numbers without reading or writing their contents.
int reserveBad(void *id,const U32 *list,U32 count,U32 flags,U32 *added) {
    if (!added) return invalid;
    *added=0;
    if ((flags&~IFS_EXT_TEST_BLOCKS) || (flags && (count || list)) || (count && !list)) return invalid;
    return onDisk(id,[&](Disk &d){
        if (!d.writable()) return IFS_FS_ACCESS;
        if (d.handles) return IFS_FS_BUSY;
        if (!d.hasBadInode) return IFS_FS_UNSUPPORTED;
        if (d.needsRepair) return corrupt;
        EXT_CHECK(confirmMaps(d));
        U64 errors;
        EXT_CHECK(Inspector(d,false).run(errors));
        if (errors) return corrupt;
        Inode n;
        EXT_CHECK(d.node(2,n));
        Scratch<Byte> next(d.host);
        size_t bytes=(U64(d.g.blocks)+7)/8;
        EXT_CHECK(next.allocate(bytes));
        if (d.badBlocks) copy(next.p,d.badBlocks,bytes);
        U32 fresh=0;
        Edit tx(d);
        auto exclude=[&](U32 block) {
            if (block>=d.g.blocks) return invalid;
            U32 group=d.host.logical_sector_bytes/blockSize;
            if (!group) group=1;
            U32 base=block-block%group;
            for (U32 k=0;k<group;++k) {
                U32 b=base+k;
                if (b<d.g.firstBlock || b>=d.g.blocks) return invalid;
                Byte mask=Byte(1u<<(b%8));
                if (next[b/8]&mask) continue;
                if (d.blockMap.available(b)) return IFS_FS_BUSY;
                if (fresh>=maxFile/blockSize-n.size/blockSize) return full;
                EXT_CHECK(tx.reserve(b));
                next[b/8]|=mask;
                ++fresh;
            }
            return ok;
        };
        for (U32 i=0;i<count;++i) EXT_CHECK(exclude(list[i]));
        if (flags&IFS_EXT_TEST_BLOCKS) {
            Byte buf[blockSize];
            for (U32 i=0;i<d.g.blocks;++i) {
                if (d.host.cancelled && d.host.cancelled(d.host.context)) return IFS_FS_BUSY;
                if (next[i/8]&(1u<<(i%8))) continue;
                int rc=d.fetch(U64(i)*blockSize,buf,blockSize);
                if (rc==IFS_FS_IO_ERROR) {
                    if (i<d.g.firstBlock || d.blockMap.available(i)) return rc;
                    EXT_CHECK(exclude(i));
                } else if (rc) return rc;
            }
        }
        if (!fresh) return ok;
        EXT_CHECK(tx.relist(false));
        for (U32 i=d.g.firstBlock;i<d.g.blocks;++i) {
            if (!(next[i/8]&(1u<<(i%8))) || d.bad(i)) continue;
            Byte *unused=nullptr;
            EXT_CHECK(tx.writableBlock(n,n.size/blockSize,unused,i));
            n.size+=blockSize;
        }
        n.mtime=now(d.host,n.mtime);
        EXT_CHECK(tx.store(n));
        EXT_CHECK(tx.commit());
        if (d.badBlocks) d.host.release(d.host.context,d.badBlocks);
        d.badBlocks=next.p;
        next.p=nullptr;
        *added=fresh;
        return ok;
    });
}
constexpr IfsExtNativeV2 native{metadata,IFS_EXT_NATIVE_TAG,1,
                                nativeStatfs,nativeInode,nativeMap,reserveBad};
} // namespace ext
