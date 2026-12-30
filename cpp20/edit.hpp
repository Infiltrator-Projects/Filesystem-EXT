// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "path.hpp"

namespace ext {
// A change set lives only for one operation. No private data is left on
// the volume. Keep the old block until the final storage barrier succeeds.
class Edit {
    struct Toggle { Toggle *next; Byte *p; Byte mask; };
    Change *last=nullptr;
    Toggle *undo=nullptr;
    Geometry saved;
    bool done=false;
    int toggle(FreeMap &map,U32 id) {
        auto item=static_cast<Toggle *>(d.host.allocate(d.host.context,sizeof(Toggle)));
        if (!item) return oom;
        U32 bit=id-map.first;
        *item={undo,map.bits+bit/8,Byte(1u<<(bit%8))};
        undo=item;
        *item->p^=item->mask;
        return ok;
    }
    int send(Change *c,const Byte *data) {
        return ifs_fs_host_write_bytes_v2(&d.host,U64(c->id)*blockSize,data,blockSize);
    }
    int publish() {
        // Data before the volume counters. Roll back every attempted block,
        // including a transfer which the host may have completed partially.
        for (auto c=last;c;c=c->previous)
            if (c->id!=1) EXT_CHECK(send(c,c->after));
        if (auto s=d.cached(1)) EXT_CHECK(send(s,s->after));
        return d.sync();
    }
public:
    Disk &d;
    explicit Edit(Disk &disk):saved(disk.g),d(disk) {}
    Edit(const Edit &)=delete;
    ~Edit() {
        for (auto &chain:d.overlay) chain=nullptr;
        if (!done) d.g=saved;
        while (undo) {
            auto p=undo; undo=p->next;
            if (!done) *p->p^=p->mask;
            d.host.release(d.host.context,p);
        }
        while (last) {
            auto p=last; last=p->previous;
            d.host.release(d.host.context,p);
        }
    }
    int block(U32 id,Byte *&data) {
        if (!id || id>=d.g.blocks) return corrupt;
        Change *c=d.cached(id);
        if (!c) {
            c=static_cast<Change *>(d.host.allocate(d.host.context,sizeof(Change)));
            if (!c) return oom;
            int rc=d.fetch(U64(id)*blockSize,c->before,blockSize);
            if (rc) { d.host.release(d.host.context,c); return rc; }
            copy(c->after,c->before,blockSize);
            c->id=id; c->chain=d.overlay[id%buckets]; c->previous=last;
            last=d.overlay[id%buckets]=c;
        }
        data=c->after;
        return ok;
    }
    int record(U32 id,bool inode,Byte *&p) {
        if (!inode) return block(id,p);
        if (!id || id>d.g.nodes) return corrupt;
        U64 offset=inodeOffset(id);
        EXT_CHECK(block(offset/blockSize,p));
        p+=offset%blockSize;
        return ok;
    }
    int store(const Inode &n) {
        Byte *p;
        EXT_CHECK(record(n.ino,true,p));
        put16(p,n.mode); put16(p+2,n.uid); put32(p+4,n.size);
        put32(p+8,n.mtime); put16(p+12,n.gid); put16(p+14,n.links);
        for (U32 i=0;i<12;++i) put32(p+16+i*4,n.zone[i]);
        return ok;
    }
    int commit() {
        if (!d.writable()) return IFS_FS_ACCESS;
        if (d.poisoned) return IFS_FS_IO_ERROR;
        if (!last) { done=true; return ok; }
        if (d.host.cancelled && d.host.cancelled(d.host.context)) return IFS_FS_BUSY;
        Byte *s;
        EXT_CHECK(block(1,s));
        put32(s+8,d.g.blockHead); put32(s+12,d.g.freeBlocks);
        put32(s+16,d.g.nodeHead); put32(s+20,d.g.freeNodes);
        int rc=publish();
        if (!rc) { done=true; return ok; }
        for (auto c=last;c;c=c->previous) if (send(c,c->before)) d.poisoned=true;
        if (d.sync()) d.poisoned=true;
        return d.poisoned ? IFS_FS_IO_ERROR : rc;
    }
    // Both lists are stacks. An empty header is the last available object
    // of its group. A full group makes the next returned object a new head.
    int relist(bool inode) {
        auto &map=inode?d.nodeMap:d.blockMap;
        auto &head=inode?d.g.nodeHead:d.g.blockHead;
        U32 total=inode?d.g.freeNodes:d.g.freeBlocks;
        U32 length=inode?inodeSize:blockSize;
        U32 capacity=length/4-2, entries=capacity;
        head=0;
        Byte *p=nullptr;
        for (U32 id=map.limit;id>=map.first;--id) {
            if (map.available(id)) continue;
            if (!total) return corrupt;
            --total;
            if (entries==capacity) {
                EXT_CHECK(record(id,inode,p));
                clear(p,length);
                put32(p+length-4,head);
                head=id;
                entries=0;
            } else {
                put32(p+4*(++entries),id);
                put32(p,entries);
            }
        }
        return total?corrupt:ok;
    }
    int take(bool inode,U32 &id) {
        auto &head=inode?d.g.nodeHead:d.g.blockHead;
        auto &total=inode?d.g.freeNodes:d.g.freeBlocks;
        auto &map=inode?d.nodeMap:d.blockMap;
        U32 length=inode?inodeSize:blockSize;
        if (!head) return full;
        if (!total || head<map.first || head>map.limit || map.available(head)) return corrupt;
        Byte *p;
        EXT_CHECK(record(head,inode,p));
        U32 count=le32(p);
        if (count>length/4-2) return corrupt;
        if (count) {
            id=le32(p+count*4);
            put32(p,count-1); put32(p+count*4,0);
        } else {
            id=head;
            head=le32(p+length-4);
        }
        if (id<map.first || id>map.limit || (inode && id==root) || map.available(id)) return corrupt;
        EXT_CHECK(toggle(map,id));
        --total;
        EXT_CHECK(record(id,inode,p));
        clear(p,length);
        return ok;
    }
    int reserve(U32 id) {
        auto &map=d.blockMap;
        if (id<map.first || id>map.limit || map.available(id) || !d.g.freeBlocks) return corrupt;
        EXT_CHECK(toggle(map,id));
        --d.g.freeBlocks;
        return ok;
    }
    int give(bool inode,U32 id) {
        auto &head=inode?d.g.nodeHead:d.g.blockHead;
        auto &total=inode?d.g.freeNodes:d.g.freeBlocks;
        auto &map=inode?d.nodeMap:d.blockMap;
        if ((inode && id==root) || !map.available(id)) return corrupt;
        U32 length=inode?inodeSize:blockSize, capacity=length/4-2;
        Byte *p=nullptr;
        if (head) EXT_CHECK(record(head,inode,p));
        U32 count=p?le32(p):capacity;
        if (count>capacity) return corrupt;
        if (count==capacity) {
            EXT_CHECK(record(id,inode,p));
            clear(p,length);
            put32(p+length-4,head);
            head=id;
        } else {
            put32(p,count+1); put32(p+4*(count+1),id);
            if (inode) { EXT_CHECK(record(id,true,p)); clear(p,inodeSize); }
        }
        ++total;
        return toggle(map,id);
    }

    int writableBlock(Inode &n,U32 number,Byte *&data,U32 badLeaf=0) {
        U32 level=0, pos=0;
        if (number>=9) {
            level=1; pos=number-9;
            if (pos>=256) { ++level; pos-=256; }
            if (level==2 && pos>=65536) { ++level; pos-=65536; }
        }
        U32 &start=n.zone[level?8+level:number];
        if (badLeaf && !level) {
            if (start) return corrupt;
            start=badLeaf;
            return ok;
        }
        if (!start) EXT_CHECK(take(false,start));
        U32 id=start;
        for (;;) {
            if (!d.blockMap.available(id)) return corrupt;
            EXT_CHECK(block(id,data));
            if (!level) return ok;
            U32 slot=(pos>>(8*--level))&255;
            auto location=data+4*slot;
            id=le32(location);
            if (badLeaf && !level) {
                if (id) return corrupt;
                put32(location,badLeaf);
                return ok;
            }
            if (!id) {
                EXT_CHECK(take(false,id));
                put32(location,id);
            }
        }
    }
    // Depth is limited by the three levels of the on-disk tree. Unallocated
    // subtrees, including holes before a triple-indirect write, cost no I/O.
    int prune(U32 &id,U32 depth,U32 start,U32 keep) {
        if (!id) return ok;
        if (!d.blockMap.available(id)) return corrupt;
        if (depth) {
            U32 step=1u<<(8*(depth-1));
            if (start+256*step<=keep) return ok;
            Byte *p;
            EXT_CHECK(block(id,p));
            bool used=false;
            for (U32 i=0;i<256;++i) {
                U32 child=le32(p+i*4);
                if (!child) continue;
                EXT_CHECK(prune(child,depth-1,start+i*step,keep));
                put32(p+i*4,child);
                used|=child!=0;
            }
            if (used) return ok;
        } else if (start<keep) return ok;
        EXT_CHECK(give(false,id)); id=0;
        return ok;
    }
    int tail(const Inode &n,U32 size) {
        if (size%blockSize) {
            U32 id;
            EXT_CHECK(d.map(n,size/blockSize,id));
            if (id) {
                Byte *p;
                EXT_CHECK(block(id,p));
                clear(p+size%blockSize,blockSize-size%blockSize);
            }
        }
        return ok;
    }
    int resize(Inode &n,U64 size) {
        if (size>maxFile) return full;
        if (size<n.size || !size) {
            U32 keep=(size+blockSize-1)/blockSize;
            for (U32 i=0;i<9;++i) EXT_CHECK(prune(n.zone[i],0,i,keep));
            EXT_CHECK(prune(n.zone[9],1,9,keep));
            EXT_CHECK(prune(n.zone[10],2,265,keep));
            EXT_CHECK(prune(n.zone[11],3,65801,keep));
            EXT_CHECK(tail(n,size));
        } else if (size>n.size) EXT_CHECK(tail(n,n.size));
        n.size=size;
        n.mtime=now(d.host,n.mtime);
        return store(n);
    }
    int write(Inode &n,U64 pos,const void *source,U32 len) {
        if (!source && len) return invalid;
        if (pos>maxFile || len>maxFile-pos) return full;
        if (!len) return ok;
        if (pos>n.size) EXT_CHECK(tail(n,n.size));
        auto src=static_cast<const Byte *>(source);
        while (len) {
            Byte *p;
            EXT_CHECK(writableBlock(n,pos/blockSize,p));
            U32 within=pos%blockSize;
            U32 chunk=blockSize-within;
            if (chunk>len) chunk=len;
            copy(p+within,src,chunk);
            len-=chunk; pos+=chunk; src+=chunk;
        }
        if (pos>n.size) n.size=pos;
        n.mtime=now(d.host,n.mtime);
        return store(n);
    }
};

template<typename F> int mutate(Disk &d,F action) {
    if (!d.writable()) return IFS_FS_ACCESS;
    if (d.poisoned) return IFS_FS_IO_ERROR;
    if (d.needsRepair) return corrupt;
    Edit tx(d);
    EXT_CHECK(action(tx));
    return tx.commit();
}
} // namespace ext
