// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <infiltratr/filesystem_module_v2.h>

namespace ext {
using Host = IfsFsHostRuntimeV2;
using Byte = uint8_t;
using U32 = uint32_t;
using U64 = uint64_t;
constexpr U32 blockSize=1024, inodeSize=64, root=1;
constexpr int ok=IFS_FS_OK, invalid=IFS_FS_INVALID, corrupt=IFS_FS_CORRUPT;
#define EXT_CHECK(expr) do { int rc_=(expr); if (rc_!=ok) return rc_; } while (false)

inline U32 le16(const Byte *p) { return U32(p[0]) | U32(p[1])<<8; }
inline U32 le32(const Byte *p) { return le16(p) | le16(p+2)<<16; }
inline U64 inodeOffset(U32 ino) { return 2*blockSize+U64(ino-1)*inodeSize; }

struct Inode {
    U32 mode, size, type, zone[12];
};

struct Geometry {
    U32 nodes, blocks, firstBlock, blockHead, freeBlocks, nodeHead, freeNodes;
    int load(const Host &h) {
        if (!ifs_fs_host_v2_valid(&h) || h.volume_bytes<2*blockSize) return invalid;
        if (ifs_fs_host_legacy_codepage_v2(&h) ||
            (h.structure_bytes>=IFS_FS_HOST_V2_OPTIONS_BYTES && h.options_bytes))
            return IFS_FS_UNSUPPORTED;
        Byte s[58];
        EXT_CHECK(ifs_fs_host_read_bytes_v2(&h,blockSize,s,sizeof s));
        if (le16(s+56)!=0x137d) return IFS_FS_NOT_FOUND;
        if (le32(s+28)!=0) return IFS_FS_UNSUPPORTED;
        nodes=le32(s); blocks=le32(s+4);
        blockHead=le32(s+8); freeBlocks=le32(s+12);
        nodeHead=le32(s+16); freeNodes=le32(s+20);
        firstBlock=le32(s+24);
        if (!nodes || U64(blocks)*blockSize>h.volume_bytes || firstBlock>=blocks ||
            inodeOffset(nodes)+inodeSize>U64(firstBlock)*blockSize ||
            freeNodes>=nodes || freeBlocks>blocks-firstBlock ||
            (blockHead && (blockHead<firstBlock || blockHead>=blocks)) ||
            (nodeHead && (nodeHead<=root || nodeHead>nodes)) ||
            bool(freeNodes)!=bool(nodeHead) || bool(freeBlocks)!=bool(blockHead))
            return corrupt;
        return ok;
    }
};

// Every free-list record is itself free. Use one bit per allocatable ID
// to detect duplicates and cycles, then reject reads of freed objects.
struct FreeMap {
    Byte *bits;
    U32 first, limit;
    bool available(U32 id) const {
        if (id<first || id>limit) return false;
        U32 n=id-first;
        return !(bits[n/8] & (1u<<(n%8)));
    }
    int mark(U32 id,U32 &remaining) {
        if (!remaining || !available(id)) return corrupt;
        U32 n=id-first;
        bits[n/8]|=Byte(1u<<(n%8));
        --remaining;
        return ok;
    }
    int load(const Host &h,U32 low,U32 high,U32 head,U32 count,bool inode) {
        first=low; limit=high;
        size_t bytes=(U64(high)-low+8)/8;
        bits=static_cast<Byte *>(h.allocate(h.context,bytes));
        if (!bits) return IFS_FS_NO_MEMORY;
        for (size_t i=0;i<bytes;++i) bits[i]=0;
        const U32 length=inode?inodeSize:blockSize;
        while (head) {
            if (inode && head==root) return corrupt;
            EXT_CHECK(mark(head,count));
            Byte raw[blockSize];
            U64 at=inode?inodeOffset(head):U64(head)*blockSize;
            EXT_CHECK(ifs_fs_host_read_bytes_v2(&h,at,raw,length));
            U32 entries=le32(raw);
            if (entries>length/4-2) return corrupt;
            for (U32 i=1;i<=entries;++i) {
                U32 id=le32(raw+4*i);
                if (inode && id==root) return corrupt;
                EXT_CHECK(mark(id,count));
            }
            head=le32(raw+length-4);
        }
        return count ? corrupt : ok;
    }
};

struct Disk {
    Host host;
    Geometry g;
    FreeMap nodeMap, blockMap;

    void release() {
        if (nodeMap.bits) host.release(host.context,nodeMap.bits);
        if (blockMap.bits) host.release(host.context,blockMap.bits);
        nodeMap.bits=blockMap.bits=nullptr;
    }
    int open(const Host &h) {
        EXT_CHECK(g.load(h));
        if (!(h.capabilities & IFS_FS_HOST_READ_ONLY)) return IFS_FS_ACCESS;
        // Copy the supported prefix, allowing a host with a shorter ABI.
        auto dst=reinterpret_cast<Byte *>(&host);
        auto src=reinterpret_cast<const Byte *>(&h);
        for (size_t i=0;i<sizeof host;++i) dst[i]=i<h.structure_bytes ? src[i] : 0;
        if (host.structure_bytes>sizeof host) host.structure_bytes=sizeof host;
        EXT_CHECK(nodeMap.load(host,root,g.nodes,g.nodeHead,g.freeNodes,true));
        EXT_CHECK(blockMap.load(host,g.firstBlock,g.blocks-1,g.blockHead,g.freeBlocks,false));
        Inode n;
        EXT_CHECK(node(root,n));
        if (n.type!=IFS_FS_ENTRY_DIRECTORY || n.size<32) return corrupt;
        Byte dots[32];
        EXT_CHECK(read(n,0,dots,sizeof dots));
        if (le32(dots)!=root || le16(dots+4)!=16 || le16(dots+6)!=1 || dots[8]!='.' ||
            le32(dots+16)!=root || le16(dots+20)<16 || le16(dots+20)%8 ||
            le16(dots+20)>blockSize-16 || le16(dots+20)>n.size-16 ||
            le16(dots+22)!=2 || dots[24]!='.' || dots[25]!='.') return corrupt;
        return ok;
    }

    int node(U32 ino,Inode &n) const {
        if (!nodeMap.available(ino)) return corrupt;
        Byte raw[inodeSize];
        EXT_CHECK(ifs_fs_host_read_bytes_v2(&host,inodeOffset(ino),raw,inodeSize));
        n.mode=le16(raw);
        n.size=le32(raw+4);
        if (!le16(raw+14)) return corrupt;
        switch (n.mode & 0170000) {
            case 0100000: n.type=IFS_FS_ENTRY_FILE; break;
            case 0040000: n.type=IFS_FS_ENTRY_DIRECTORY; break;
            case 0120000: n.type=IFS_FS_ENTRY_LINK; break;
            case 0020000: n.type=IFS_FS_ENTRY_CHAR_DEVICE; break;
            case 0060000: n.type=IFS_FS_ENTRY_BLOCK_DEVICE; break;
            case 0010000: n.type=IFS_FS_ENTRY_FIFO; break;
            case 0140000: n.type=IFS_FS_ENTRY_SOCKET; break;
            default: return corrupt;
        }
        for (U32 j=0;j<12;++j) n.zone[j]=le32(raw+16+4*j);
        return ok;
    }

    int map(const Inode &n,U32 logical,U32 &physical) const {
        // Each indirect block carries 256 little-endian block numbers.
        U32 depth=0, index=0;
        if (logical<9) physical=n.zone[logical];
        else {
            index=logical-9;
            depth=1;
            if (index>=256) { index-=256; depth=2; }
            if (depth==2 && index>=65536) { index-=65536; depth=3; }
            physical=n.zone[8+depth];
        }
        while (physical && depth) {
            if (!blockMap.available(physical)) return corrupt;
            U32 slot=(index>>(8*--depth))&255;
            Byte pointer[4];
            EXT_CHECK(ifs_fs_host_read_bytes_v2(&host,U64(physical)*blockSize+slot*4,pointer,4));
            physical=le32(pointer);
        }
        return (!physical || blockMap.available(physical)) ? ok : corrupt;
    }

    int read(const Inode &n,U64 offset,void *dest,U32 len) const {
        if ((!dest && len) || offset>n.size || len>n.size-offset) return invalid;
        auto bytes=static_cast<Byte *>(dest);
        while (len) {
            U32 physical;
            EXT_CHECK(map(n,offset/blockSize,physical));
            U32 within=offset%blockSize;
            U32 take=len<blockSize-within ? len : blockSize-within;
            if (physical) {
                EXT_CHECK(ifs_fs_host_read_bytes_v2(&host,U64(physical)*blockSize+within,bytes,take));
            } else {
                if (n.type!=IFS_FS_ENTRY_FILE) return corrupt;
                for (U32 i=0;i<take;++i) bytes[i]=0;
            }
            len-=take; bytes+=take; offset+=take;
        }
        return ok;
    }
};
} // namespace ext
