// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace ext {
inline Handle *findHandle(Disk &d,void *key,bool dir=false) {
    for (auto h=d.handles;h;h=h->next) if (h->key==key && h->dir==dir) return h;
    return nullptr;
}
inline int lookupOpen(Disk &d,const char *path,U32 flags,bool dir,Inode &n) {
    bool noLinks=flags&IFS_FS_OPEN_NOFOLLOW;
    bool creating=flags&IFS_FS_OPEN_CREATE;
    if ((flags&IFS_FS_OPEN_WRITE) && !d.writable()) return IFS_FS_ACCESS;
    Name scratch;
    if (creating && (flags&IFS_FS_OPEN_EXCLUSIVE)) {
        Place place;
        EXT_CHECK(place.find(d,path,noLinks));
        if (place.exists) return IFS_FS_EXISTS;
    }
    bool absent=false;
    int rc=resolve(d,path,true,scratch,n,noLinks,creating?&absent:nullptr);
    if (rc==missing && absent) {
        Place place{};
        place.dir=n;
        place.leaf=scratch;
        EXT_CHECK(mutate(d,[&](Edit &tx){return add(tx,place,file);}));
        n=place.object;
        return ok;
    }
    if (rc) return rc;
    if (n.type!=(dir?directory:file)) return invalid;
    if (flags&IFS_FS_OPEN_TRUNCATE) return mutate(d,[&](Edit &tx){return tx.resize(n,0);});
    return ok;
}
inline int openObject(void *id,const char *path,U32 flags,void **out,bool dir) {
    if (!out) return invalid;
    *out=nullptr;
    if (!ifs_fs_open_flags_valid(flags)) return invalid;
    return onDisk(id,[&](Disk &d){
        void *key;
        {
            Guard guard;
            if (serial==UINTPTR_MAX) return IFS_FS_BUSY;
            key=reinterpret_cast<void *>(++serial);
        }
        auto h=static_cast<Handle *>(d.host.allocate(d.host.context,sizeof(Handle)));
        if (!h) return oom;
        Inode n;
        int rc=lookupOpen(d,path,flags,dir,n);
        if (rc) { d.host.release(d.host.context,h); return rc; }
        *h={d.handles,key,n.ino,flags,0,dir};
        d.handles=h; *out=key;
        return ok;
    });
}
int openFile(void *id,const char *path,U32 flags,void **out) {
    return openObject(id,path,flags,out,false);
}
int openDir(void *id,const char *path,void **out) {
    return openObject(id,path,IFS_FS_OPEN_READ,out,true);
}
inline int closeObject(void *id,void *key,bool dir) {
    return onDisk(id,[&](Disk &d){
        auto h=findHandle(d,key,dir);
        if (!h) return invalid;
        bool other=false;
        for (auto i=d.handles;i;i=i->next) if (i!=h && i->ino==h->ino) other=true;
        if (!dir && !other && d.writable() && !d.poisoned) {
            Inode n;
            EXT_CHECK(d.node(h->ino,n));
            if (!n.links) EXT_CHECK(mutate(d,[&](Edit &tx){return destroy(tx,n);}));
        }
        Handle **at=&d.handles;
        while (*at!=h) at=&(*at)->next;
        *at=h->next;
        d.host.release(d.host.context,h);
        return ok;
    },false,true);
}
int closeFile(void *id,void *key) { return closeObject(id,key,false); }
int closeDir(void *id,void *key) { return closeObject(id,key,true); }
int readFile(void *id,void *key,U64 at,void *out,U32 len,U32 *used) {
    if (!used || (!out && len)) return invalid;
    *used=0;
    return onDisk(id,[&](Disk &d){
        auto h=findHandle(d,key);
        if (!h) return invalid;
        if (!(h->flags&IFS_FS_OPEN_READ)) return IFS_FS_ACCESS;
        Inode n;
        EXT_CHECK(d.node(h->ino,n));
        if (at>=n.size) return ok;
        if (len>n.size-at) len=n.size-at;
        EXT_CHECK(d.read(n,at,out,len));
        *used=len;
        return ok;
    });
}
template<class Op> int modifyFile(void *id,void *key,Op action) {
    return onDisk(id,[&](Disk &d){
        auto h=findHandle(d,key);
        if (!h) return invalid;
        if (!(h->flags&IFS_FS_OPEN_WRITE)) return IFS_FS_ACCESS;
        Inode n;
        EXT_CHECK(d.node(h->ino,n));
        return mutate(d,[&](Edit &tx){return action(tx,n);});
    });
}
int writeFile(void *id,void *key,U64 at,const void *src,U32 len,U32 *used) {
    if (!used) return invalid;
    *used=0;
    int rc=modifyFile(id,key,[&](Edit &tx,Inode &n){return tx.write(n,at,src,len);});
    if (!rc) *used=len;
    return rc;
}
int resizeFile(void *id,void *key,U64 size) {
    return modifyFile(id,key,[&](Edit &tx,Inode &n){return tx.resize(n,size);});
}
int syncFile(void *id,void *key,U32 flags) {
    if (flags&~IFS_FS_SYNC_ALL) return invalid;
    return onDisk(id,[&](Disk &d){
        if (!findHandle(d,key) && !findHandle(d,key,true)) return invalid;
        return d.sync();
    });
}
int nextDir(void *id,void *key,IfsFsEntryV2 *out) {
    return onDisk(id,[&](Disk &d){
        auto h=findHandle(d,key,true);
        if (!h) return invalid;
        U64 pos=h->cursor;
        Name name;
        Inode n,child;
        EXT_CHECK(d.node(h->ino,n));
        EXT_CHECK(scan(d,n,nullptr,0,0,name,child,nullptr,&pos));
        EXT_CHECK(name.emit(child,out));
        h->cursor=pos;
        return ok;
    });
}
constexpr IfsFsHandlesV2 handles{
    {2,sizeof(IfsFsHandlesV2),IFS_FS_GROUP_HANDLES,0,IFS_FS_HANDLE_ALL},
    openFile,closeFile,readFile,writeFile,resizeFile,syncFile,openDir,nextDir,closeDir
};
} // namespace ext
