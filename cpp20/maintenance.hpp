// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace ext {
// A mounted device is leased by the caller. Re-read the lists for an
// explicit check so changes to cached free entries cannot go unnoticed.
inline int confirmMaps(Disk &d) {
    Disk test{};
    struct Finally { Disk &x; ~Finally(){x.release();} } cleanup{test};
    EXT_CHECK(test.open(d.host,d.rebuilding));
    if (d.rebuilding) EXT_CHECK(validate(test));
    if (d.hasBadInode!=test.hasBadInode) return corrupt;
    auto &a=d.g;
    auto &b=test.g;
    if (a.nodes!=b.nodes || a.blocks!=b.blocks || a.firstBlock!=b.firstBlock ||
        a.blockHead!=b.blockHead || a.nodeHead!=b.nodeHead ||
        a.freeBlocks!=b.freeBlocks || a.freeNodes!=b.freeNodes) return corrupt;
    for (U32 i=root;i<=a.nodes;++i)
        if (d.nodeMap.available(i)!=test.nodeMap.available(i)) return corrupt;
    for (U32 i=a.firstBlock;i<a.blocks;++i)
        if (d.blockMap.available(i)!=test.blockMap.available(i) || d.bad(i)!=test.bad(i)) return corrupt;
    return ok;
}
inline int inspect(void *id,U32 flags,U64 *errors,bool data) {
    if (flags || !errors) return invalid;
    *errors=0;
    return onDisk(id,[&](Disk &d){
        int rc=confirmMaps(d);
        if (!rc) rc=Inspector(d,data).run(*errors);
        if (rc==corrupt) { ++*errors; d.needsRepair=true; return ok; }
        if (!rc) d.needsRepair=(*errors!=0);
        return rc;
    });
}
int check(void *id,U32 flags,U64 *errors) { return inspect(id,flags,errors,false); }
int scrub(void *id,U32 flags,U64 *errors) { return inspect(id,flags,errors,true); }
int repair(void *id,U32 flags,U64 *repaired) {
    if (flags || !repaired) return invalid;
    *repaired=0;
    return onDisk(id,[&](Disk &d){
        if (!d.writable()) return IFS_FS_ACCESS;
        if (d.handles) return IFS_FS_BUSY;
        EXT_CHECK(confirmMaps(d));
        U64 fixes;
        Edit tx(d);
        EXT_CHECK(Inspector(d,false).run(fixes,&tx));
        EXT_CHECK(tx.commit());
        d.rebuilding=d.needsRepair=false;
        *repaired=fixes;
        return ok;
    });
}
int allocationMap(void *id,U64 pos,IfsFsAllocationRangeV2 *out,U32 cap,U32 *used) {
    if (!used) return invalid;
    *used=0;
    if (!out || !cap) return invalid;
    return onDisk(id,[&](Disk &d){
        U64 end=d.host.volume_bytes;
        if (pos>end) return invalid;
        if (pos==end) return IFS_FS_END;
        U64 first=U64(d.g.firstBlock)*blockSize;
        U64 last=U64(d.g.blocks)*blockSize;
        if (d.needsRepair) return corrupt;
        while (pos<end && *used<cap) {
            U64 next=end;
            U32 type=IFS_FS_SPACE_RESERVED;
            if (pos<first) next=first;
            else if (pos<last) {
                U32 b=pos/blockSize;
                auto state=[&](U32 block)->U32{
                    if (d.bad(block)) return IFS_FS_SPACE_RESERVED;
                    return d.blockMap.available(block)?IFS_FS_SPACE_ALLOCATED:IFS_FS_SPACE_FREE;
                };
                type=state(b);
                do { ++b; } while (b<d.g.blocks && state(b)==type);
                next=U64(b)*blockSize;
            }
            out[(*used)++]={pos,next-pos,type,0};
            pos=next;
        }
        return ok;
    });
}
int extentMap(void *id,const char *path,U64 skip,IfsFsExtentV2 *out,U32 cap,U32 *used) {
    if (!used) return invalid;
    *used=0;
    if (!out || !cap) return invalid;
    return onDisk(id,[&](Disk &d){
        Name name; Inode n;
        EXT_CHECK(resolve(d,path,true,name,n));
        if (n.type!=file) return invalid;
        IfsFsExtentV2 current{};
        U32 count=0;
        for (U64 pos=0;pos<n.size;pos+=blockSize) {
            U32 physical;
            EXT_CHECK(d.map(n,pos/blockSize,physical));
            U64 length=n.size-pos;
            if (length>blockSize) length=blockSize;
            U32 flags=physical ? 0 : IFS_FS_EXTENT_HOLE;
            U64 at=U64(physical)*blockSize;
            if (current.length && current.flags==flags &&
                (!physical || current.physical_offset+current.length==at)) {
                current.length+=length;
                continue;
            }
            if (current.length) {
                if (skip) --skip; else out[count++]=current;
                if (count==cap) break;
            }
            current={pos,at,length,flags,0};
        }
        if (current.length && count<cap && !skip) out[count++]=current;
        *used=count;
        return count ? ok : IFS_FS_END;
    });
}
constexpr IfsFsAllocationOpsV2 allocation{
    {2,sizeof(IfsFsAllocationOpsV2),IFS_FS_GROUP_ALLOCATION,0,IFS_FS_ALLOCATION_MAP},allocationMap
};
constexpr IfsFsDefragOpsV2 extents{
    {2,sizeof(IfsFsDefragOpsV2),IFS_FS_GROUP_DEFRAG,0,IFS_FS_DEFRAG_MAP},
    extentMap,nullptr,nullptr,nullptr,nullptr,nullptr
};
} // namespace ext
