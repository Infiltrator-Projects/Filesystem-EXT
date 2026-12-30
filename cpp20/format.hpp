// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "namespace.hpp"
#include <ext_format.h>

namespace ext {
constexpr U64 smallest=10*blockSize, largest=U64(maxBlocks)*blockSize;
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

// mkefs writes free lists from the end of the disk backwards. A head
// stores the IDs below it in descending order, then the previous head.
class Formatter {
    const Host &h;
    U32 blocks, nodes=0, first=0, badCount=0, nextGood=0, nextBad=0, stamp;
    Byte *bad=nullptr;
    bool excluded(U32 id) const {
        return bad && (bad[id/8]&(1u<<(id%8)));
    }
    int exclude(U32 id) {
        if (id<first || id>=blocks) return invalid;
        if (!bad) {
            size_t bytes=(U64(blocks)+7)/8;
            bad=static_cast<Byte *>(h.allocate(h.context,bytes));
            if (!bad) return oom;
            clear(bad,bytes);
        }
        if (!excluded(id)) {
            if (badCount>=maxFile/blockSize) return full;
            bad[id/8]|=Byte(1u<<(id%8)); ++badCount;
        }
        return ok;
    }
    int excludeSector(U32 id) {
        if (id>=blocks) return invalid;
        U32 group=h.logical_sector_bytes/blockSize;
        if (!group) group=1;
        U32 base=id-id%group;
        for (U32 off=0;off<group;++off) EXT_CHECK(exclude(base+off));
        return ok;
    }
    int write(U32 id,const Byte *block) {
        if (h.cancelled && h.cancelled(h.context)) return IFS_FS_BUSY;
        return ifs_fs_host_write_bytes_v2(&h,U64(id)*blockSize,block,blockSize);
    }
    int next(U32 &number) {
        while (nextGood<blocks && excluded(nextGood)) ++nextGood;
        if (nextGood>=blocks) return full;
        number=nextGood++;
        return ok;
    }
    // A reserved bad inode uses the ordinary 9/1/1/1 tree. Only pointer
    // blocks are written. No reads or writes target a known bad leaf.
    int badTree(Byte *field,U32 depth,U32 &left) {
        if (!left) return ok;
        if (!depth) {
            while (nextBad<blocks && !excluded(nextBad)) ++nextBad;
            if (nextBad>=blocks) return corrupt;
            put32(field,nextBad++); --left;
            return ok;
        }
        U32 id;
        EXT_CHECK(next(id));
        put32(field,id);
        Byte block[blockSize]{};
        for (U32 j=0;j<256 && left;++j) EXT_CHECK(badTree(block+j*4,depth-1,left));
        return write(id,block);
    }
    int prepare() {
        IfsExtFormatOptions options{sizeof(IfsExtFormatOptions),0,0,0};
        const Byte *data=nullptr;
        if (h.structure_bytes>=IFS_FS_HOST_V2_OPTIONS_BYTES && h.options_bytes) {
            if (!ifs_fs_format_id_equal(h.options_format_id,"ext")) return IFS_FS_UNSUPPORTED;
            if (h.options_bytes<sizeof options) return invalid;
            data=static_cast<const Byte *>(h.options_data);
            copy(reinterpret_cast<Byte *>(&options),data,sizeof options);
            if (options.structure_bytes!=sizeof options ||
                sizeof options+U64(options.bad_block_count)*4!=h.options_bytes ||
                (options.flags&~IFS_EXT_TEST_BLOCKS) || (options.flags && options.bad_block_count))
                return invalid;
        }
        U32 ratio=options.bytes_per_inode ? options.bytes_per_inode : 4096;
        if (ratio<blockSize) return invalid;
        U64 count=h.volume_bytes/ratio;
        if ((count%8192)>8188) count-=5;
        if (count>=20 && count%8192<10) count-=20;
        if (!count || count>UINT32_MAX-15u) return invalid;
        nodes=U32((count+15)/16)*16;
        first=nextBad=nextGood=2+nodes/16;
        if (first>=blocks) return full;
        for (U32 i=0;i<options.bad_block_count;++i) {
            U32 id;
            copy(reinterpret_cast<Byte *>(&id),data+sizeof options+i*4,4);
            EXT_CHECK(excludeSector(id));
        }
        if (options.flags&IFS_EXT_TEST_BLOCKS) {
            Byte buf[blockSize];
            for (U32 id=0;id<blocks;++id) {
                if (h.cancelled && h.cancelled(h.context)) return IFS_FS_BUSY;
                int rc=ifs_fs_host_read_bytes_v2(&h,U64(id)*blockSize,buf,blockSize);
                if (rc==IFS_FS_IO_ERROR) {
                    int status=excludeSector(id);
                    if (status) return status==invalid ? rc : status;
                } else if (rc) return rc;
            }
        }
        U32 indirect=0,remaining=badCount>9 ? badCount-9 : 0;
        for (U32 depth=0,capacity=256;remaining;capacity*=256,++depth) {
            U32 slots=remaining>capacity?capacity:remaining;
            remaining-=slots;
            for (U32 j=0;j<=depth;++j) { slots=(slots+255)/256; indirect+=slots; }
        }
        if (blocks-first<=badCount+indirect) return full;
        return ok;
    }
public:
    explicit Formatter(const Host &host):h(host),blocks(h.volume_bytes/blockSize),stamp(now(h)) {}
    ~Formatter(){ if (bad) h.release(h.context,bad); }
    int run() {
        EXT_CHECK(prepare());
        Byte page[blockSize]{};
        U32 rootBlock;
        EXT_CHECK(next(rootBlock));
        // Formatting is explicitly destructive. Invalidate the old signature
        // before changing any lists. Publish the new signature last.
        EXT_CHECK(write(1,page));
        if (h.flush(h.context)) return IFS_FS_IO_ERROR;
        dots(page,root,root);
        EXT_CHECK(write(rootBlock,page));
        U32 inodeHead=0;
        for (U32 id=first-1;id>=2;--id) {
            clear(page,blockSize);
            for (U32 k=16;k;--k) {
                U32 ino=(id-2)*16+k;
                Byte *raw=page+(k-1)*inodeSize;
                if (ino==root) {
                    put16(raw,modeFor(directory)); put32(raw+4,32);
                    put32(raw+8,stamp); put16(raw+14,2); put32(raw+16,rootBlock);
                } else if (ino==2) {
                    put32(raw+4,badCount*blockSize); put32(raw+8,stamp);
                    U32 left=badCount;
                    for (U32 j=0;j<12 && left;++j)
                        EXT_CHECK(badTree(raw+16+j*4,j<9?0:j-8,left));
                    if (left) return full;
                } else if ((nodes-ino)%15==0) {
                    U32 count=ino-3;
                    if (count>14) count=14;
                    put32(raw,count);
                    for (U32 i=1;i<=count;++i) put32(raw+4*i,ino-i);
                    put32(raw+60,inodeHead);
                    inodeHead=ino;
                }
            }
            EXT_CHECK(write(id,page));
        }
        U32 head=0, count=0, free=0, prev=0;
        for (U32 next=blocks;next>nextGood;) {
            U32 b=--next;
            if (excluded(b)) continue;
            ++free;
            if (!head) {
                head=b; count=0;
                clear(page,blockSize);
                put32(page+blockSize-4,prev);
            } else put32(page+4*(++count),b);
            if (count==254) {
                put32(page,count);
                EXT_CHECK(write(head,page)); prev=head; head=0;
            }
        }
        if (head) {
            put32(page,count);
            EXT_CHECK(write(head,page)); prev=head;
        }
        if (h.flush(h.context)) return IFS_FS_IO_ERROR;
        clear(page,blockSize);
        put32(page,nodes); put32(page+4,blocks);
        put32(page+8,prev); put32(page+12,free);
        put32(page+16,inodeHead); put32(page+20,nodes-2);
        put32(page+24,first); put32(page+32,maxFile); put16(page+56,0x137d);
        EXT_CHECK(write(1,page));
        return h.flush(h.context)?IFS_FS_IO_ERROR:ok;
    }
};
inline int format(const Host *h,U32 variant,const char *label,U32 flags) {
    if (!ifs_fs_host_v2_valid(h)) return invalid;
    if (h->capabilities&IFS_FS_HOST_READ_ONLY) return IFS_FS_ACCESS;
    if ((variant && variant!=1) || flags || (label && *label) ||
        ifs_fs_host_legacy_codepage_v2(h)) return IFS_FS_UNSUPPORTED;
    if (h->volume_bytes<smallest || h->volume_bytes>largest ||
        h->volume_bytes%blockSize || h->volume_bytes%h->logical_sector_bytes) return invalid;
    return Formatter(*h).run();
}
} // namespace ext
