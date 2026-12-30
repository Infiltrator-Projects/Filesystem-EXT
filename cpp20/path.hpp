// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "disk.hpp"

namespace ext {
struct Name {
    char data[256];
    U32 size;
    void assign(const char *src,U32 length) {
        size=length;
        for (U32 i=0;i<size;++i) data[i]=src[i];
        data[size]=0;
    }
    bool equals(const char *s,U32 length) const {
        if (length!=size) return false;
        for (U32 i=0;i<size;++i) if (s[i]!=data[i]) return false;
        return true;
    }
    int emit(const Inode &n,IfsFsEntryV2 *entry) const {
        if (!entry || entry->structure_bytes<sizeof(*entry) || !entry->name) return invalid;
        if (entry->name_capacity<=size) return IFS_FS_NO_SPACE;
        for (U32 i=0;i<=size;++i) entry->name[i]=data[i];
        entry->name_bytes=size;
        entry->attributes=n.mode;
        entry->type=n.type;
        entry->size_bytes=n.size;
        return ok;
    }
};

// Lookup includes "." and "..". Enumeration hides them and skips deleted slots.
inline int scan(const Disk &d,const Inode &dir,const char *key,U32 length,U32 ordinal,
                Name &name,Inode &child,U64 *position=nullptr,U64 *cursor=nullptr) {
    if (dir.type!=IFS_FS_ENTRY_DIRECTORY) return invalid;
    Byte block[blockSize];
    U64 first=cursor ? *cursor : 0;
    for (U64 off=first-first%blockSize;off<dir.size;off+=blockSize) {
        U32 count=dir.size-off<blockSize ? dir.size-off : blockSize;
        EXT_CHECK(d.read(dir,off,block,count));
        for (U32 at=0;at<count;) {
            if (count-at<8) return corrupt;
            const Byte *p=block+at;
            U32 id=le32(p), step=le16(p+4), size=le16(p+6);
            if (step<8 || step%8 || step>count-at) return corrupt;
            at+=step;
            if (!id || off+at-step<first) continue;
            if ((id==2 && d.hasBadInode) || !size || size>255 || size>step-8 || !d.nodeMap.available(id)) return corrupt;
            for (U32 i=0;i<size;++i) if (!p[8+i] || p[8+i]=='/') return corrupt;
            name.assign(reinterpret_cast<const char *>(p+8),size);
            if (key) {
                if (!name.equals(key,length)) continue;
            } else {
                if (name.equals(".",1) || name.equals("..",2)) continue;
                if (ordinal) { --ordinal; continue; }
            }
            if (position) *position=off+at-step;
            if (cursor) *cursor=off+at;
            return d.node(id,child);
        }
    }
    return key ? IFS_FS_NOT_FOUND : IFS_FS_END;
}

// Resolve relative symlinks from the containing directory. Rewriting the
// remaining path in-place bounds both memory use and symlink traversal.
inline int resolve(const Disk &d,const char *path,bool follow,Name &name,Inode &node,
                   bool noLinks=false,bool *absent=nullptr) {
    if (absent) *absent=false;
    if (!path || !*path) return invalid;
    char rest[4096];
    U32 end=0, pos=0, links=0;
    while (path[end]) {
        if (end==sizeof rest-1) return invalid;
        rest[end]=path[end]; ++end;
    }
    rest[end]=0;
    EXT_CHECK(d.node(root,node));
    name.assign("/",1);
    while (pos<end) {
        if (node.type!=IFS_FS_ENTRY_DIRECTORY) return invalid;
        while (pos<end && rest[pos]=='/') ++pos;
        if (pos==end) break;
        U32 start=pos;
        while (pos<end && rest[pos]!='/') ++pos;
        if (pos-start>255) return invalid;
        Inode next;
        int rc=scan(d,node,rest+start,pos-start,0,name,next);
        // On a missing final component, keep the resolved parent, including
        // the containing directory of a relative, dangling symbolic link.
        if (rc==missing && absent && pos==end) {
            name.assign(rest+start,pos-start);
            if (name.equals(".",1) || name.equals("..",2)) return corrupt;
            *absent=true;
        }
        if (rc) return rc;
        if (next.type!=IFS_FS_ENTRY_LINK || (!follow && pos==end)) {
            node=next;
            continue;
        }
        if (noLinks) return IFS_FS_ACCESS;
        if (++links>6) return invalid;
        if (!next.size || next.size>=blockSize) return corrupt;
        U32 tail=end-pos;
        if (tail+next.size>=sizeof rest) return invalid;
        if (next.size>pos) {
            for (U32 i=tail;i>0;--i) rest[next.size+i-1]=rest[pos+i-1];
        } else {
            for (U32 i=0;i<tail;++i) rest[next.size+i]=rest[pos+i];
        }
        EXT_CHECK(d.read(next,0,rest,next.size));
        for (U32 i=0;i<next.size;++i) if (!rest[i]) return corrupt;
        if (rest[0]=='/') {
            EXT_CHECK(d.node(root,node));
            name.assign("/",1);
        }
        end=tail+next.size;
        rest[end]=0;
        pos=0;
    }
    return ok;
}
} // namespace ext
