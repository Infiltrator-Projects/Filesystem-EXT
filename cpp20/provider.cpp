// SPDX-License-Identifier: GPL-3.0-or-later
#include "audit.hpp"

__attribute__((used,retain,section(".ifsmeta"))) static const char tag[]="IFS-MODULE:ext:common2";

namespace ext {
// Tokens are serial numbers, never caller-provided addresses. Only a short
// registry operation is locked. Host callbacks can re-enter without deadlock.
struct Slot {
    Disk disk;
    void *token;
    bool busy;
    Slot *next;
};
static Slot *slots;
static uintptr_t serial;
static unsigned char locked;
struct Guard {
    Guard() { while (__atomic_test_and_set(&locked,__ATOMIC_ACQUIRE)) {} }
    ~Guard() { __atomic_clear(&locked,__ATOMIC_RELEASE); }
};

int probe(const Host *h,U32 *variant) {
    if (!variant) return invalid;
    *variant=0;
    if (!h) return invalid;
    Geometry g;
    EXT_CHECK(g.load(*h));
    *variant=1;
    return ok;
}

int mount(const Host *h,void **out,IfsFsVolumeInfoV2 *info) {
    if (!out) return invalid;
    *out=nullptr;
    if (!ifs_fs_host_v2_valid(h) || !info || info->structure_bytes<sizeof *info) return invalid;
    auto s=static_cast<Slot *>(h->allocate(h->context,sizeof(Slot)));
    if (!s) return oom;
    clear(reinterpret_cast<Byte *>(s),sizeof(Slot));
    int status=s->disk.open(*h);
    if (!status) status=validate(s->disk);
    if (status==ok) {
        Guard guard;
        if (serial==UINTPTR_MAX) status=IFS_FS_BUSY;
        else {
            const Geometry &g=s->disk.g;
            *info={sizeof(*info),1,255,blockSize,U64(g.blocks)*blockSize,U64(g.freeBlocks)*blockSize};
            *out=s->token=reinterpret_cast<void *>(++serial);
            s->next=slots;
            slots=s;
        }
    }
    if (status!=ok) {
        s->disk.release();
        h->release(h->context,s);
    }
    return status;
}

template<class Callback>
int onDisk(void *token,Callback fn,bool closing=false,bool allowPoisoned=false) {
    if (!token) return invalid;
    Slot *s=nullptr;
    {
        Guard guard;
        for (s=slots;s && s->token!=token;s=s->next) {}
        if (!s) return invalid;
        if (s->busy) return IFS_FS_BUSY;
        s->busy=true;
    }
    int result=(!closing && !allowPoisoned && s->disk.poisoned) ? IFS_FS_IO_ERROR : fn(s->disk);
    bool remove=closing && result==ok;
    {
        Guard guard;
        if (remove) {
            Slot **at=&slots;
            while (*at!=s) at=&(*at)->next;
            *at=s->next;
        } else s->busy=false;
    }
    if (remove) s->disk.host.release(s->disk.host.context,s);
    return result;
}

int unmount(void *id) {
    return onDisk(id,[](Disk &d){
        if (d.handles) return IFS_FS_BUSY;
        if (!d.poisoned) EXT_CHECK(d.sync());
        d.release();
        return ok;
    },true);
}
int stat(void *id,const char *path,IfsFsEntryV2 *entry) {
    return onDisk(id,[&](const Disk &d){
        Name name;
        Inode node;
        EXT_CHECK(resolve(d,path,false,name,node));
        return name.emit(node,entry);
    });
}
int list(void *id,const char *path,U32 index,IfsFsEntryV2 *entry) {
    return onDisk(id,[&](const Disk &d){
        Name name;
        Inode dir,child;
        EXT_CHECK(resolve(d,path,true,name,dir));
        EXT_CHECK(scan(d,dir,nullptr,0,index,name,child));
        return name.emit(child,entry);
    });
}
int read(void *id,const char *path,U64 offset,void *buf,U32 bytes) {
    return onDisk(id,[&](const Disk &d){
        Name name;
        Inode file;
        EXT_CHECK(resolve(d,path,true,name,file));
        if (file.type!=IFS_FS_ENTRY_FILE) return invalid;
        return d.read(file,offset,buf,bytes);
    });
}
template<class Fn> int change(void *id,Fn fn) {
    return onDisk(id,[&](Disk &d){return mutate(d,fn);});
}
int write(void *id,const char *path,U64 pos,const void *src,U32 len) {
    return change(id,[&](Edit &tx){
        Name name;
        Inode n;
        EXT_CHECK(resolve(tx.d,path,true,name,n));
        if (n.type!=file) return invalid;
        return tx.write(n,pos,src,len);
    });
}
int create(void *id,const char *path,U32 type) {
    return change(id,[&](Edit &tx){return createNode(tx,path,type);});
}
int remove(void *id,const char *path) {
    return change(id,[&](Edit &tx){return removeNode(tx,path);});
}
int rename(void *id,const char *a,const char *b) {
    return change(id,[&](Edit &tx){return renameNode(tx,a,b);});
}
int truncate(void *id,const char *path,U64 size) {
    return change(id,[&](Edit &tx){
        Name name;
        Inode n;
        EXT_CHECK(resolve(tx.d,path,true,name,n));
        if (n.type!=file) return invalid;
        return tx.resize(n,size);
    });
}
int queryInfo(void *id,IfsFsVolumeInfoV2 *info) {
    return onDisk(id,[&](Disk &d){return infoFor(d,info);});
}
int sync(void *id) { return onDisk(id,[](Disk &d){return d.sync();}); }
} // namespace ext
#include <ext_native.h>
#include "metadata.hpp"
#include "handles.hpp"
#include "maintenance.hpp"
#include "native.hpp"

namespace ext {
constexpr IfsFsCoreOpsV2 core{
    {2,sizeof(IfsFsCoreOpsV2),IFS_FS_GROUP_CORE,0,IFS_FS_CORE_ALL},
    probe,mount,unmount,stat,list,read,write,create,remove,rename,truncate
};
constexpr IfsFsVolumeOpsV2 volume{
    {2,sizeof(IfsFsVolumeOpsV2),IFS_FS_GROUP_VOLUME,0,
     IFS_FS_VOLUME_QUERY|IFS_FS_VOLUME_SYNC|IFS_FS_VOLUME_FORMAT|
     IFS_FS_VOLUME_CHECK|IFS_FS_VOLUME_SCRUB|IFS_FS_VOLUME_REPAIR},
    queryInfo,nullptr,nullptr,sync,nullptr,check,repair,scrub,nullptr,format
};
constexpr IfsFsFormatProfileOpsV2 profile{
    {2,sizeof(IfsFsFormatProfileOpsV2),IFS_FS_GROUP_FORMAT_PROFILE,0,IFS_FS_FORMAT_PROFILE_DEFAULT},
    defaults
};
const IfsFsGroupHeaderV2 *query(U32 group,U32 min,U32 max) {
    if (min>2 || max<2) return nullptr;
    switch (group) {
        case IFS_FS_GROUP_ALLOCATION: return &allocation.header;
        case IFS_FS_GROUP_DEFRAG: return &extents.header;
        case IFS_FS_GROUP_HANDLES: return &handles.header;
        case IFS_FS_GROUP_METADATA: return &native.common.header;
        case IFS_FS_GROUP_CORE: return &core.header;
        case IFS_FS_GROUP_VOLUME: return &volume.header;
        case IFS_FS_GROUP_FORMAT_PROFILE: return &profile.header;
        default: return nullptr;
    }
}
constexpr IfsFsModuleApiV2 api{
    IFS_FS_COMMON_ABI_V2,sizeof(IfsFsModuleApiV2),"ext",
    IFS_FS_PROFILE_HOSTED|IFS_FS_PROFILE_FREESTANDING|IFS_FS_PROFILE_FIRMWARE,
    IFS_FS_GROUP_BIT(IFS_FS_GROUP_CORE)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_VOLUME)|
    IFS_FS_GROUP_BIT(IFS_FS_GROUP_ALLOCATION)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_DEFRAG)|
    IFS_FS_GROUP_BIT(IFS_FS_GROUP_HANDLES)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_METADATA)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_FORMAT_PROFILE),query
};
} // namespace ext

extern "C" __attribute__((visibility("default")))
const IfsFsModuleApiV2 *infiltrator_filesystem_api_v2() { return &ext::api; }
