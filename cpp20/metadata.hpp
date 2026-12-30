// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace ext {
constexpr U32 metaMask=IFS_FS_METADATA_MODE|IFS_FS_METADATA_MODIFIED|
                       IFS_FS_METADATA_OWNER|IFS_FS_METADATA_GROUP;
constexpr int64_t billion=1000000000;
int getMeta(void *id,const char *path,IfsFsMetadataV2 *m) {
    if (!m || m->structure_bytes<sizeof *m) return invalid;
    return onDisk(id,[&](Disk &d){
        Inode n; Name name;
        EXT_CHECK(resolve(d,path,false,name,n));
        *m={sizeof *m,metaMask,0,int64_t(n.mtime)*billion,0,0,n.mode,n.uid,n.gid,0};
        return ok;
    });
}
int setMeta(void *id,const char *path,const IfsFsMetadataV2 *m) {
    if (!m || m->structure_bytes<sizeof *m || m->mask&~IFS_FS_METADATA_ALL) return invalid;
    if (m->mask&~metaMask) return IFS_FS_UNSUPPORTED;
    return change(id,[&](Edit &tx){
        Inode n; Name name;
        EXT_CHECK(resolve(tx.d,path,false,name,n));
        if (m->mask&IFS_FS_METADATA_MODIFIED) {
            if (m->modified_ns<0 || m->modified_ns/billion>UINT32_MAX || m->modified_ns%billion) return invalid;
            n.mtime=m->modified_ns/billion;
        }
        if (m->mask&IFS_FS_METADATA_MODE) {
            if (m->mode>65535 || ((m->mode&0170000) && (m->mode&0170000)!=(n.mode&0170000))) return invalid;
            n.mode=(n.mode&0170000)|(m->mode&07777);
        }
        if (m->mask&IFS_FS_METADATA_OWNER) n.uid=m->owner;
        if (m->mask&IFS_FS_METADATA_GROUP) n.gid=m->group;
        if (n.uid>65535 || n.gid>65535) return invalid;
        return tx.store(n);
    });
}
int symlink(void *id,const char *path,const char *target) {
    return change(id,[&](Edit &tx){return createNode(tx,path,link,target);});
}
int readlink(void *id,const char *path,char *buf,U32 cap,U32 *used) {
    if (!used || (!buf && cap)) return invalid;
    *used=0;
    return onDisk(id,[&](Disk &d){
        Name name; Inode n;
        EXT_CHECK(resolve(d,path,false,name,n));
        if (n.type!=link) return invalid;
        if (!n.size || n.size>=blockSize) return corrupt;
        *used=n.size;
        if (!buf || cap<n.size) return full;
        EXT_CHECK(d.read(n,0,buf,n.size));
        if (cap>n.size) buf[n.size]=0;
        return ok;
    });
}
int makeLink(void *id,const char *oldPath,const char *newPath) {
    return change(id,[&](Edit &tx){return hardlink(tx,oldPath,newPath);});
}
bool deviceKey(const char *key) {
    if (!key) return false;
    const char *expect=IFS_FS_DEVICE_PROPERTY;
    while (*key && *key==*expect) { ++key; ++expect; }
    return !*key && !*expect;
}
int getProperty(void *id,const char *path,const char *key,void *buf,U32 cap,U32 *used) {
    if (!used || (!buf && cap)) return invalid;
    *used=0;
    if (!deviceKey(key)) return IFS_FS_UNSUPPORTED;
    return onDisk(id,[&](Disk &d){
        Name name; Inode n;
        EXT_CHECK(resolve(d,path,false,name,n));
        if (n.type!=device && n.type!=character) return missing;
        IfsFsDeviceNumberV2 value{(n.zone[0]>>8)&255,n.zone[0]&255};
        *used=sizeof value;
        if (cap<sizeof value) return full;
        copy(static_cast<Byte *>(buf),reinterpret_cast<Byte *>(&value),sizeof value);
        return ok;
    });
}
int setProperty(void *id,const char *path,const char *key,const void *buf,U32 bytes,U32 flags) {
    if (!deviceKey(key) || flags) return IFS_FS_UNSUPPORTED;
    IfsFsDeviceNumberV2 value;
    if (!buf || bytes!=sizeof value) return invalid;
    copy(reinterpret_cast<Byte *>(&value),static_cast<const Byte *>(buf),bytes);
    if (value.major_number>255 || value.minor_number>255) return invalid;
    return change(id,[&](Edit &tx){
        Name name; Inode n;
        EXT_CHECK(resolve(tx.d,path,false,name,n));
        if (n.type!=device && n.type!=character) return invalid;
        n.zone[0]=(value.major_number<<8)|value.minor_number;
        return tx.store(n);
    });
}
constexpr IfsFsMetadataOpsV2 metadata{
    {2,sizeof(IfsFsMetadataOpsV2),IFS_FS_GROUP_METADATA,0,
        IFS_FS_META_GET_TIMES|IFS_FS_META_SET_TIMES|IFS_FS_META_GET_MODE|IFS_FS_META_SET_MODE|
        IFS_FS_META_SYMLINK|IFS_FS_META_READLINK|IFS_FS_META_HARDLINK|
        IFS_FS_META_GET_XATTR|IFS_FS_META_SET_XATTR},
    getMeta,setMeta,symlink,readlink,makeLink,getProperty,setProperty,nullptr,nullptr
};
} // namespace ext
