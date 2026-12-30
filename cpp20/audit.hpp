// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "format.hpp"

namespace ext {
// Validate ownership independently of the free lists. A count can be
// reconstructed. A duplicate owner cannot be resolved by guessing.
template<typename T> struct Scratch {
    const Host &h;
    T *p=nullptr;
    explicit Scratch(const Host &host):h(host) {}
    ~Scratch() { if (p) h.release(h.context,p); }
    int allocate(U64 count) {
        if (count>SIZE_MAX/sizeof(T)) return oom;
        size_t bytes=sizeof(T)*count;
        p=static_cast<T *>(h.allocate(h.context,bytes));
        if (!p) return oom;
        clear(reinterpret_cast<Byte *>(p),bytes);
        return ok;
    }
    T &operator[](U32 index) { return p[index]; }
};
struct Visit {
    U32 refs, parent, dotdot, links;
    bool folder, reached;
};
struct SeenName { U32 hash, offset; };

class Inspector {
    Disk &d;
    Scratch<Byte> used;
    Scratch<Visit> nodes;
    U32 blocks=0;
    bool scrub, checkingBad=false;
    int own(U32 id,U32 depth,U32 start,U32 logical) {
        if (!id) return ok;
        if (start>=logical || !d.blockMap.available(id)) return corrupt;
        Byte mask=Byte(1u<<(id%8));
        if (used[id/8]&mask) return corrupt;
        used[id/8]|=mask;
        ++blocks;
        if (d.bad(id)) return checkingBad && !depth ? ok : corrupt;
        if (checkingBad && !depth) return corrupt;
        if (depth || scrub) {
            Byte raw[blockSize];
            EXT_CHECK(d.fetch(U64(id)*blockSize,raw,blockSize));
            if (depth) {
                U32 step=1u<<(8*(depth-1));
                for (U32 i=0;i<256;++i) {
                    U32 child=le32(raw+4*i);
                    if (child) EXT_CHECK(own(child,depth-1,start+i*step,logical));
                }
            }
        }
        return ok;
    }
    int tree(const Inode &n) {
        checkingBad=n.ino==2 && d.hasBadInode;
        if (!checkingBad && n.type!=file && n.type!=link && n.type!=directory) return ok;
        U32 logical=(U64(n.size)+blockSize-1)/blockSize;
        for (U32 i=0;i<9;++i) EXT_CHECK(own(n.zone[i],0,i,logical));
        EXT_CHECK(own(n.zone[9],1,9,logical));
        EXT_CHECK(own(n.zone[10],2,265,logical));
        EXT_CHECK(own(n.zone[11],3,65801,logical));
        if (n.type==link) {
            if (!n.size || n.size>=blockSize || !n.zone[0]) return corrupt;
            Byte raw[blockSize];
            EXT_CHECK(d.fetch(U64(n.zone[0])*blockSize,raw,n.size+1));
            if (raw[n.size]) return corrupt;
            for (U32 i=0;i<n.size;++i) if (!raw[i]) return corrupt;
        }
        return ok;
    }
    int folder(const Inode &n) {
        if (n.size<32 || n.size%8 || U64(n.size)>U64(d.g.blocks)*blockSize) return corrupt;
        U32 capacity=n.size/8+1;
        Scratch<SeenName> names(d.host);
        EXT_CHECK(names.allocate(capacity));
        Byte buf[blockSize];
        for (U64 offset=0;offset<n.size;offset+=blockSize) {
            U32 size=n.size-offset;
            if (size>blockSize) size=blockSize;
            EXT_CHECK(d.read(n,offset,buf,size));
            for (U32 at=0;at<size;) {
                const Byte *p=buf+at;
                U32 id=le32(p), span=le16(p+4), len=le16(p+6);
                U32 pos=offset+at;
                if (span<8 || span%8 || span>size-at) return corrupt;
                at+=span;
                if (!id) {
                    if (pos<32) return corrupt;
                    continue;
                }
                if ((id==2 && d.hasBadInode) || !d.nodeMap.available(id) || !len || len>255 || span<len+8) return corrupt;
                auto &child=nodes[id];
                if (++child.refs>65535) return corrupt;
                if (!pos) {
                    if (span!=16 || len!=1 || p[8]!='.' || id!=n.ino) return corrupt;
                    continue;
                }
                if (pos==16) {
                    if (len!=2 || p[8]!='.' || p[9]!='.') return corrupt;
                    nodes[n.ino].dotdot=id;
                    continue;
                }
                if (id==root || (p[8]=='.' && (len==1 || (len==2 && p[9]=='.')))) return corrupt;
                U32 hash=0;
                for (U32 j=0;j<len;++j) {
                    if (!p[8+j] || p[8+j]=='/') return corrupt;
                    hash=hash*31+p[8+j];
                }
                U32 index=hash%capacity;
                while (names[index].offset) {
                    if (names[index].hash==hash) {
                        Byte other[263];
                        EXT_CHECK(d.read(n,names[index].offset,other,8));
                        if (le16(other+6)==len) {
                            EXT_CHECK(d.read(n,names[index].offset+8,other,len));
                            U32 j=0;
                            while (j<len && other[j]==p[8+j]) ++j;
                            if (j==len) return corrupt;
                        }
                    }
                    index=(index+1)%capacity;
                }
                names[index]={hash,pos};
                if (child.parent) child.parent=UINT32_MAX;
                else child.parent=n.ino;
            }
        }
        return ok;
    }
public:
    Inspector(Disk &disk,bool readData):d(disk),used(disk.host),nodes(disk.host),scrub(readData) {}
    int run(U64 &errors,Edit *fix=nullptr,bool reconstruct=false) {
        errors=0;
        EXT_CHECK(used.allocate((U64(d.g.blocks)+7)/8));
        EXT_CHECK(nodes.allocate(U64(d.g.nodes)+1));
        nodes[root].parent=root;
        nodes[root].reached=true;
        for (U32 i=1;i<=d.g.nodes;++i) {
            if (!d.nodeMap.available(i)) continue;
            if (d.host.cancelled && d.host.cancelled(d.host.context)) return IFS_FS_BUSY;
            Inode n;
            EXT_CHECK(d.node(i,n));
            nodes[i].links=n.links;
            nodes[i].folder=n.type==directory;
            EXT_CHECK(tree(n));
            if (n.type==directory) EXT_CHECK(folder(n));
        }
        if (reconstruct) {
            U32 remaining=d.g.blocks-d.g.firstBlock;
            for (U32 i=d.g.firstBlock;i<d.g.blocks;++i)
                if (!(used[i/8]&(1u<<(i%8)))) EXT_CHECK(d.blockMap.mark(i,remaining));
            d.g.freeBlocks=d.g.blocks-d.g.firstBlock-remaining;
        }
        if (blocks!=d.g.blocks-d.g.firstBlock-d.g.freeBlocks) return corrupt;
        for (U32 i=1;i<=d.g.nodes;++i) {
            if (!d.nodeMap.available(i)) continue;
            auto &v=nodes[i];
            if (i==2 && d.hasBadInode) continue;
            if (!v.parent && !(d.held(i) && !v.links && !v.refs)) return corrupt;
            if (v.folder) {
                if (v.dotdot!=v.parent || v.parent>d.g.nodes) return corrupt;
                U32 id=i;
                for (U32 steps=0;!nodes[id].reached;++steps) {
                    if (steps>=d.g.nodes || !nodes[id].folder) return corrupt;
                    id=nodes[id].parent;
                    if (!id || id>d.g.nodes) return corrupt;
                }
                for (id=i;!nodes[id].reached;id=nodes[id].parent) nodes[id].reached=true;
            }
            if (v.links!=v.refs) {
                ++errors;
                if (fix) {
                    Byte *raw;
                    EXT_CHECK(fix->record(i,true,raw));
                    put16(raw+14,v.refs);
                }
            }
        }
        Byte s[24];
        EXT_CHECK(d.fetch(blockSize,s,sizeof s));
        if (le32(s+12)!=d.g.freeBlocks) ++errors;
        if (le32(s+20)!=d.g.freeNodes) ++errors;
        if (d.rebuilding) {
            errors+=2;
            if (fix) {
                EXT_CHECK(fix->relist(true));
                EXT_CHECK(fix->relist(false));
            }
        }
        if (fix && errors) {
            Byte *raw;
            EXT_CHECK(fix->block(1,raw));
        }
        return ok;
    }
};

inline int validate(Disk &d) {
    if (!d.writable() && !d.rebuilding) return ok;
    U64 errors;
    EXT_CHECK(Inspector(d,false).run(errors,nullptr,d.rebuilding));
    d.needsRepair=errors!=0;
    return ok;
}
} // namespace ext
