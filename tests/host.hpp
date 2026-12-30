// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <infiltratr/filesystem_module_v2.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <vector>
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#expr); std::exit(1); } } while(false)
#define OK(expr) do { int result_=(expr); if (result_) { std::fprintf(stderr,"%s:%d: %s returned %d\n",__FILE__,__LINE__,#expr,result_); std::exit(1); } } while(false)
using U32=uint32_t;
using U64=uint64_t;
using Bytes=std::vector<unsigned char>;
constexpr U32 KB=1024, MB=1024*KB;
inline Bytes readAll(const char *path) {
    auto f=std::fopen(path,"rb");
    CHECK(f && std::fseek(f,0,SEEK_END)==0);
    long size=std::ftell(f);
    CHECK(size>0 && size<=256*long(MB));
    Bytes disk(size);
    std::rewind(f);
    CHECK(std::fread(disk.data(),1,size,f)==size_t(size) && !std::fclose(f));
    return disk;
}
struct Provider {
    void *lib;
    const IfsFsModuleApiV2 *api;
    const IfsFsCoreOpsV2 *core;
    const IfsFsVolumeOpsV2 *vol;
    const IfsFsMetadataOpsV2 *meta;
    const IfsFsHandlesV2 *handles;
    const IfsFsAllocationOpsV2 *allocation;
    const IfsFsDefragOpsV2 *map;
    const IfsFsFormatProfileOpsV2 *profile;
    explicit Provider(const char *path) {
        lib=dlopen(path,RTLD_NOW|RTLD_LOCAL);
        CHECK(lib);
        auto get=reinterpret_cast<IfsFsModuleApiEntryV2>(dlsym(lib,IFS_FS_COMMON_EXPORT_V2));
        CHECK(get);
        api=get();
        CHECK(ifs_fs_api_v2_valid(api,"ext"));
        core=reinterpret_cast<decltype(core)>(ifs_fs_group_v2(api,IFS_FS_GROUP_CORE));
        vol=reinterpret_cast<decltype(vol)>(ifs_fs_group_v2(api,IFS_FS_GROUP_VOLUME));
        meta=reinterpret_cast<decltype(meta)>(ifs_fs_group_v2(api,IFS_FS_GROUP_METADATA));
        handles=reinterpret_cast<decltype(handles)>(ifs_fs_group_v2(api,IFS_FS_GROUP_HANDLES));
        allocation=reinterpret_cast<decltype(allocation)>(ifs_fs_group_v2(api,IFS_FS_GROUP_ALLOCATION));
        map=reinterpret_cast<decltype(map)>(ifs_fs_group_v2(api,IFS_FS_GROUP_DEFRAG));
        profile=reinterpret_cast<decltype(profile)>(ifs_fs_group_v2(api,IFS_FS_GROUP_FORMAT_PROFILE));
        CHECK(core && vol && meta && profile);
    }
    ~Provider(){CHECK(!dlclose(lib));}
};
struct Image {
    Provider &p;
    Bytes data;
    IfsFsHostRuntimeV2 h{};
    IfsFsVolumeInfoV2 info{};
    void *v=nullptr;
    U64 unreadable=UINT64_MAX;
    int allocations=0, failWrite=-1, failAlloc=-1, failRead=-1, barriers=0;
    bool failFlush=false;
    static bool fault(int &n) { return n>=0 && n--==0; }
    explicit Image(Provider &api,Bytes input,U32 sector=512):p(api),data(std::move(input)) {
        h.abi_version=2; h.structure_bytes=sizeof h;
        h.capabilities=IFS_FS_HOST_EXCLUSIVE|IFS_FS_HOST_DURABLE|IFS_FS_HOST_CLOCK;
        h.volume_bytes=data.size();
        h.logical_sector_bytes=h.physical_sector_bytes=h.maximum_transfer_bytes=sector;
        h.context=this;
        h.read_at=[](void *ctx,U64 at,void *out,U32 bytes){
            auto &m=*static_cast<Image *>(ctx);
            m.bounds(at,bytes);
            if (at==m.unreadable || fault(m.failRead)) return -1;
            std::memcpy(out,m.data.data()+at,bytes); return 0;
        };
        h.write_at=[](void *ctx,U64 at,const void *input,U32 bytes){
            auto &m=*static_cast<Image *>(ctx);
            m.bounds(at,bytes);
            bool fail=fault(m.failWrite);
            std::memcpy(m.data.data()+at,input,fail?bytes/2:bytes);
            return fail ? -1 : 0;
        };
        h.allocate=[](void *ctx,size_t n)->void *{
            auto &m=*static_cast<Image *>(ctx);
            if (fault(m.failAlloc)) return nullptr;
            auto addr=std::malloc(n);
            CHECK(addr);
            ++m.allocations;
            return addr;
        };
        h.release=[](void *ctx,void *ptr){
            auto &m=*static_cast<Image *>(ctx);
            CHECK(m.allocations>0 && ptr);
            --m.allocations; std::free(ptr);
        };
        h.flush=[](void *ctx){
            auto &m=*static_cast<Image *>(ctx);
            ++m.barriers;
            if (m.failFlush) { m.failFlush=false; return -1; }
            return 0;
        };
        h.realtime_ns=h.monotonic_ns=[](void *)->U64{return 777777777000000000ull;};
        info.structure_bytes=sizeof info;
    }
    void bounds(U64 at,U32 bytes) {
        CHECK(bytes==h.logical_sector_bytes && !(at%bytes) && at<=data.size()-bytes);
    }
    void mount() { CHECK(!v); OK(p.core->mount(&h,&v,&info)); CHECK(v); }
    void close() { OK(p.core->unmount(v)); v=nullptr; CHECK(!allocations); }
    void format() { OK(p.vol->format(&h,1,nullptr,0)); CHECK(!allocations); mount(); }
    void create(const char *path,U32 type=IFS_FS_ENTRY_FILE) {
        OK(p.core->create(v,path,type));
    }
    void put(const char *path,U64 pos,const char *s) {OK(p.core->write(v,path,pos,s,std::strlen(s)));}
    void expect(const char *path,U64 pos,const char *s) {
        std::string buffer(std::strlen(s),' ');
        OK(p.core->read(v,path,pos,buffer.data(),buffer.size())); CHECK(buffer==s);
    }
    void save(const char *path) {
        CHECK(!v);
        auto f=std::fopen(path,"wb");
        CHECK(f && std::fwrite(data.data(),1,data.size(),f)==data.size() && !std::fclose(f));
    }
    ~Image(){CHECK(!v && !allocations);}
};
