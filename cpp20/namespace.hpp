// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "edit.hpp"

namespace ext {
constexpr U32 file=IFS_FS_ENTRY_FILE, directory=IFS_FS_ENTRY_DIRECTORY,
              link=IFS_FS_ENTRY_LINK, character=IFS_FS_ENTRY_CHAR_DEVICE,
              device=IFS_FS_ENTRY_BLOCK_DEVICE;
inline U32 modeFor(U32 type) {
    switch(type) {
        case file: return 0100644;
        case directory: return 0040755;
        case link: return 0120777;
        case character: return 0020600;
        case device: return 0060600;
        case IFS_FS_ENTRY_FIFO: return 0010644;
        case IFS_FS_ENTRY_SOCKET: return 0140755;
        default: return 0;
    }
}
inline void entry(Byte *p,U32 id,U32 stride,const char *name,U32 bytes) {
    clear(p,stride);
    put32(p,id); put16(p+4,stride); put16(p+6,bytes);
    copy(p+8,reinterpret_cast<const Byte *>(name),bytes);
}
inline void dots(Byte *p,U32 self,U32 parent) {
    entry(p,self,16,".",1);
    entry(p+16,parent,16,"..",2);
}
struct Place {
    Inode dir,object;
    Name leaf;
    U64 offset;
    bool exists,slash;
    int find(const Disk &d,const char *path,bool noLinks=false) {
        if (!path || !*path) return invalid;
        U32 len=0;
        while (path[len]) if (++len>=4096) return invalid;
        slash=path[len-1]=='/';
        while (len && path[len-1]=='/') --len;
        U32 pos=len;
        while (pos && path[pos-1]!='/') --pos;
        if (pos==len || len-pos>255) return invalid;
        leaf.assign(path+pos,len-pos);
        if (leaf.equals(".",1) || leaf.equals("..",2)) return invalid;
        char prefix[4096];
        for (U32 i=0;i<pos;++i) prefix[i]=path[i];
        prefix[pos]=0;
        Name scratch;
        EXT_CHECK(resolve(d,pos?prefix:"/",true,scratch,dir,noLinks));
        if (dir.type!=directory) return invalid;
        int rc=scan(d,dir,leaf.data,leaf.size,0,scratch,object,&offset);
        exists=rc==ok;
        if (exists && slash && object.type!=directory) return invalid;
        return rc==missing ? ok : rc;
    }
    int replace(Edit &tx,U32 id) {
        U32 physical;
        EXT_CHECK(tx.d.map(dir,offset/blockSize,physical));
        if (!physical) return corrupt;
        Byte *block;
        EXT_CHECK(tx.block(physical,block));
        Byte *p=block+offset%blockSize;
        if (le32(p)!=object.ino) return corrupt;
        if (id) put32(p,id);
        else {
            U32 span=le16(p+4);
            auto end=block+blockSize;
            if (dir.size/blockSize==offset/blockSize) end=block+dir.size%blockSize;
            Byte *prior=nullptr;
            for (auto r=block;r<p;) {
                U32 step=le16(r+4);
                if (step<8 || step%8 || step>U32(p-r)) return corrupt;
                prior=r; r+=step;
            }
            if (span<8 || span>U32(end-p)) return corrupt;
            if (end-p>span && !le32(p+span)) {
                U32 next=le16(p+span+4);
                if (next<8 || next%8 || next>U32(end-p)-span) return corrupt;
                span+=next;
            }
            if (prior && !le32(prior)) { span+=le16(prior+4); p=prior; }
            entry(p,0,span,"",0);
        }
        dir.mtime=now(tx.d.host,dir.mtime);
        return tx.store(dir);
    }
    int insert(Edit &tx,U32 id) {
        if (exists) return IFS_FS_EXISTS;
        U32 need=(8+leaf.size+7)&~7u;
        // Reuse deleted records. Directory records never cross 1 KB boundaries.
        U32 at=0, room=0;
        Byte buf[blockSize];
        while (at<dir.size) {
            U32 length=dir.size-at;
            if (length>blockSize) length=blockSize;
            EXT_CHECK(tx.d.read(dir,at,buf,length));
            U32 pos=0;
            while (pos<length) {
                if (length-pos<8) return corrupt;
                U32 span=le16(buf+pos+4);
                if (span<8 || span%8 || span>length-pos) return corrupt;
                if (!le32(buf+pos) && span>=need) { room=span; break; }
                pos+=span;
            }
            at+=pos;
            if (room) break;
        }
        if (!room && blockSize-at%blockSize<need) {
            U32 pad=blockSize-at%blockSize;
            entry(buf,0,pad,"",0);
            EXT_CHECK(tx.write(dir,at,buf,pad));
            at+=pad;
        }
        if (!room) room=need;
        if (room-need>=16) {
            entry(buf+need,0,room-need,"",0);
            entry(buf,id,need,leaf.data,leaf.size);
        } else entry(buf,id,room,leaf.data,leaf.size);
        return tx.write(dir,at,buf,room);
    }
};
inline int add(Edit &tx,Place &place,U32 type,const char *target=nullptr) {
    if (place.exists) return IFS_FS_EXISTS;
    U32 mode=modeFor(type);
    if (!mode || (place.slash && type!=directory) || (type==link && !target)) return invalid;
    Inode n{};
    n.type=type; n.mode=mode; n.links=1;
    n.mtime=now(tx.d.host);
    if (place.dir.mode&02000) {
        n.gid=place.dir.gid;
        if (type==directory) n.mode|=02000;
    }
    EXT_CHECK(tx.take(true,n.ino));
    if (type==directory) {
        if (place.dir.links>=65535) return full;
        ++place.dir.links; ++n.links;
        Byte start[32];
        dots(start,n.ino,place.dir.ino);
        EXT_CHECK(tx.write(n,0,start,sizeof start));
    } else if (type==link) {
        U32 length=0;
        while (target[length]) if (++length>=blockSize) return invalid;
        if (!length) return invalid;
        EXT_CHECK(tx.write(n,0,target,length));
    } else EXT_CHECK(tx.store(n));
    EXT_CHECK(place.insert(tx,n.ino));
    place.object=n;
    return ok;
}
inline int createNode(Edit &tx,const char *path,U32 type,const char *target=nullptr) {
    Place place;
    EXT_CHECK(place.find(tx.d,path));
    return add(tx,place,type,target);
}
inline int hardlink(Edit &tx,const char *oldPath,const char *newPath) {
    Inode n;
    Name scratch;
    EXT_CHECK(resolve(tx.d,oldPath,false,scratch,n));
    if (n.type==directory) return IFS_FS_ACCESS;
    if (n.links>32000) return full;
    Place place;
    EXT_CHECK(place.find(tx.d,newPath));
    if (place.slash) return invalid;
    EXT_CHECK(place.insert(tx,n.ino));
    ++n.links;
    return tx.store(n);
}
inline int destroy(Edit &tx,Inode &n) {
    if (n.ino==root) return invalid;
    if (n.type==file || n.type==directory || n.type==link) EXT_CHECK(tx.resize(n,0));
    return tx.give(true,n.ino);
}
inline int detach(Edit &tx,Place &place) {
    auto &n=place.object;
    if (n.ino==root || !n.links) return corrupt;
    if (n.type==directory) {
        if (tx.d.held(n.ino)) return IFS_FS_BUSY;
        Name scratch;
        Inode child;
        int rc=scan(tx.d,n,nullptr,0,0,scratch,child);
        if (rc!=IFS_FS_END) return rc==ok ? IFS_FS_BUSY : rc;
        if (n.links!=2 || place.dir.links<=2) return corrupt;
        --place.dir.links;
        n.links=0;
    } else --n.links;
    if (n.links || tx.d.held(n.ino)) return tx.store(n);
    return destroy(tx,n);
}
inline int removeNode(Edit &tx,const char *path) {
    Place p;
    EXT_CHECK(p.find(tx.d,path));
    if (!p.exists) return missing;
    EXT_CHECK(detach(tx,p));
    return p.replace(tx,0);
}
inline int renameNode(Edit &tx,const char *oldPath,const char *newPath) {
    Place a,b;
    EXT_CHECK(a.find(tx.d,oldPath));
    if (!a.exists) return missing;
    EXT_CHECK(b.find(tx.d,newPath));
    if (b.exists && a.object.ino==b.object.ino) return ok;
    bool folder=a.object.type==directory;
    if ((b.slash && !folder) || (b.exists && (b.object.type==directory)!=folder)) return invalid;
    bool moved=a.dir.ino!=b.dir.ino;
    if (folder && moved) {
        Inode ancestor=b.dir;
        Name scratch;
        for (U32 step=0;ancestor.ino!=root;++step) {
            if (step>=tx.d.g.nodes) return corrupt;
            if (ancestor.ino==a.object.ino) return invalid;
            Inode parent;
            EXT_CHECK(scan(tx.d,ancestor,"..",2,0,scratch,parent));
            ancestor=parent;
        }
        if (a.dir.links<=2) return corrupt;
        --a.dir.links;
        if (b.dir.links==65535 && !b.exists) return full;
        ++b.dir.links;
        Byte parent[4];
        put32(parent,b.dir.ino);
        EXT_CHECK(tx.write(a.object,16,parent,4));
    }
    if (b.exists) {
        EXT_CHECK(detach(tx,b));
        EXT_CHECK(b.replace(tx,a.object.ino));
    } else EXT_CHECK(b.insert(tx,a.object.ino));
    if (!moved) a.dir=b.dir;
    return a.replace(tx,0);
}
} // namespace ext
