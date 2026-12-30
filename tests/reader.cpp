// SPDX-License-Identifier: GPL-3.0-or-later
// This hosted harness consumes the public ABI and an independently built i386 image.
#include <infiltratr/filesystem_module_v2.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <initializer_list>

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr,"line %d failed: %s\n",__LINE__,#test); std::exit(1); } } while(false)
using U32=uint32_t;
using U64=uint64_t;
static const IfsFsCoreOpsV2 *core;
struct Media {
    unsigned char image[32768]{};
    U32 sector=512;
    int outstanding=0;
    int failAlloc=-1;
    bool failIO=false;
    void *reenter=nullptr;
    static int read(void *ctx,U64 at,void *dest,U32 len) {
        auto &m=*static_cast<Media *>(ctx);
        CHECK(len==m.sector && at%m.sector==0 && at<=sizeof(m.image)-len);
        if (m.reenter) {
            CHECK(core->unmount(m.reenter)==IFS_FS_BUSY);
            m.reenter=nullptr;
        }
        if (m.failIO) return -1;
        std::memcpy(dest,m.image+at,len);
        return 0;
    }
    static void *allocate(void *ctx,size_t size) {
        auto &m=*static_cast<Media *>(ctx);
        if (m.failAlloc==0) return nullptr;
        if (m.failAlloc>0) --m.failAlloc;
        void *mem=std::malloc(size);
        CHECK(mem);
        ++m.outstanding;
        return mem;
    }
    static void release(void *ctx,void *mem) {
        auto &m=*static_cast<Media *>(ctx);
        CHECK(mem && m.outstanding>0);
        --m.outstanding;
        std::free(mem);
    }
    IfsFsHostRuntimeV2 host() {
        IfsFsHostRuntimeV2 h{};
        h.abi_version=IFS_FS_HOST_ABI_V2;
        h.structure_bytes=sizeof(h);
        h.capabilities=IFS_FS_HOST_READ_ONLY;
        h.context=this;
        h.volume_bytes=sizeof(image);
        h.logical_sector_bytes=h.physical_sector_bytes=h.maximum_transfer_bytes=sector;
        h.read_at=read; h.allocate=allocate; h.release=release;
        return h;
    }
    void patch(U32 offset,U32 value) {
        for (U32 i=0;i<4;++i) image[offset+i]=value>>(i*8);
    }
};

static void checkMedia(Media &m) {
    auto h=m.host();
    if (m.sector==512) h.structure_bytes=IFS_FS_HOST_V2_BASE_BYTES;
    U32 variant=0;
    CHECK(core->probe(&h,&variant)==0 && variant==1);
    IfsFsVolumeInfoV2 info{};
    info.structure_bytes=sizeof info;
    void *volume=nullptr;
    CHECK(core->mount(&h,&volume,&info)==0 && volume);
    CHECK(info.block_bytes==1024 && info.variant==1 && info.max_name_bytes==255);
    CHECK(info.total_bytes==32768 && info.free_bytes==16384);
    char name[256],buf[32];
    IfsFsEntryV2 e{sizeof(e),0,0,0,0,name,sizeof name};
    CHECK(core->stat(volume,"/",&e)==0 && e.type==IFS_FS_ENTRY_DIRECTORY);
    const char *names[]{"proof","alias","link"};
    for (U32 i=0;i<3;++i) {
        CHECK(core->directory_entry(volume,"/",i,&e)==0);
        CHECK(!std::strcmp(e.name,names[i]) && e.name_bytes==std::strlen(names[i]));
        CHECK(e.type==(i==2 ? IFS_FS_ENTRY_LINK : IFS_FS_ENTRY_FILE));
    }
    CHECK(core->directory_entry(volume,"/",3,&e)==IFS_FS_END);
    CHECK(core->stat(volume,"//./../proof",&e)==0 && e.attributes==0100644);
    constexpr U64 size=65801*1024+6;
    CHECK(e.size_bytes==size);
    CHECK(core->stat(volume,"/link",&e)==0 && e.type==IFS_FS_ENTRY_LINK && e.size_bytes==5);
    CHECK(core->stat(volume,"/absent",&e)==IFS_FS_NOT_FOUND);
    e.name_capacity=5;
    CHECK(core->stat(volume,"/proof",&e)==IFS_FS_NO_SPACE);
    e.name_capacity=sizeof name;
    m.reenter=volume;
    struct Sample { U32 block; const char *data; };
    Sample points[]={{0,"direct"},{9,"single"},{265,"double"},{65801,"triple"}};
    for (const char *path:{"/proof","/alias","/link"}) {
        for (auto p:points) {
            U32 pad=p.block ? 5 : 0;
            std::memset(buf,0x55,sizeof buf);
            CHECK(core->read(volume,path,p.block*1024-pad,buf,6+pad)==0);
            CHECK(!std::memcmp(buf+pad,p.data,6) && buf[6+pad]==0x55);
            for (U32 j=0;j<pad;++j) CHECK(buf[j]==0);
        }
    }
    CHECK(!m.reenter);
    CHECK(core->read(volume,"/alias",size,nullptr,0)==0);
    CHECK(core->read(volume,"/proof",size,buf,1)==IFS_FS_INVALID);
    CHECK(core->read(volume,"/proof",UINT64_MAX,buf,1)==IFS_FS_INVALID);
    CHECK(core->read(volume,"/",0,buf,1)==IFS_FS_INVALID);
    CHECK(core->read(volume,"/proof",0,nullptr,1)==IFS_FS_INVALID);
    CHECK(core->unmount(volume)==0 && !m.outstanding);
    CHECK(core->unmount(volume)==IFS_FS_INVALID);
    CHECK(core->stat(volume,"/",&e)==IFS_FS_INVALID);
}

static void checkErrors(const Media &original) {
    Media m=original;
    auto h=m.host();
    void *v=nullptr;
    IfsFsVolumeInfoV2 info{};
    info.structure_bytes=sizeof info;
    auto reject=[&](int result) {
        CHECK(core->mount(&h,&v,&info)==result && !v && !m.outstanding);
        m=original;
    };
    m.patch(1080,0xef53);
    U32 variant=22;
    CHECK(core->probe(&h,&variant)==IFS_FS_NOT_FOUND && !variant);
    reject(IFS_FS_NOT_FOUND);
    h.volume_bytes=sizeof m.image-4096;
    reject(IFS_FS_CORRUPT);
    h=m.host();
    h.capabilities=IFS_FS_HOST_DURABLE|IFS_FS_HOST_EXCLUSIVE;
    h.write_at=[](void *,U64,const void *,U32)->int{ std::abort(); };
    h.flush=[](void *)->int{ std::abort(); };
    reject(IFS_FS_ACCESS);
    h=m.host();
    m.failIO=true;
    reject(IFS_FS_IO_ERROR);
    for (int i=0;i<3;++i) {
        m.failAlloc=i;
        reject(IFS_FS_NO_MEMORY);
    }
    m.patch(1024+28,1);
    reject(IFS_FS_UNSUPPORTED);
    m.patch(16*1024+4,16); // free block listed twice
    reject(IFS_FS_CORRUPT);
    m.patch(16*1024+1020,16); // cyclic chain
    reject(IFS_FS_CORRUPT);
    m.patch(2048+3*64+4,1); // root marked free
    reject(IFS_FS_CORRUPT);
    m.patch(2048+3*64,15); // more entries than fit
    reject(IFS_FS_CORRUPT);
    m.patch(1024+12,15); // wrong number of free blocks
    reject(IFS_FS_CORRUPT);
    m.patch(2048+16,16); // directory in a free block
    reject(IFS_FS_CORRUPT);
    auto readError=[&](const char *path,U64 at,int result) {
        CHECK(core->mount(&h,&v,&info)==0);
        char data[6];
        CHECK(core->read(v,path,at,data,sizeof data)==result);
        CHECK(core->unmount(v)==0 && !m.outstanding);
        m=original;
    };
    m.patch(4096+32+4,0);
    readError("/proof",0,IFS_FS_CORRUPT);
    m.patch(4096+32,4);
    readError("/proof",0,IFS_FS_CORRUPT);
    m.patch(13*1024,32);
    readError("/proof",65801*1024,IFS_FS_CORRUPT);
    m.patch(6*1024,18);
    readError("/proof",9*1024,IFS_FS_CORRUPT);
    std::memcpy(m.image+15*1024,"/link",5);
    readError("/link",0,IFS_FS_INVALID);
}

int main(int argc,char **argv) {
    CHECK(argc==5);
    void *lib=dlopen(argv[1],RTLD_LOCAL|RTLD_NOW);
    CHECK(lib);
    auto entry=reinterpret_cast<IfsFsModuleApiEntryV2>(dlsym(lib,IFS_FS_COMMON_EXPORT_V2));
    CHECK(entry);
    auto api=entry();
    CHECK(ifs_fs_api_v2_valid(api,"ext"));
    CHECK(!api->query_group(IFS_FS_GROUP_CORE,3,4));
    core=reinterpret_cast<const IfsFsCoreOpsV2 *>(ifs_fs_group_v2(api,IFS_FS_GROUP_CORE));
    CHECK(core && !core->write && !core->create && !core->remove && !core->rename && !core->truncate);
    for (int i=2;i<argc;++i) {
        Media m;
        FILE *f=std::fopen(argv[i],"rb");
        CHECK(f && std::fread(m.image,1,sizeof m.image,f)==sizeof m.image);
        CHECK(std::fgetc(f)==EOF && !std::fclose(f));
        for (U32 sector:{512u,4096u}) {
            m.sector=sector;
            checkMedia(m);
            checkErrors(m);
            std::printf("PASS %s, %u byte sectors, Common V2 reads and error handling\n",argv[i],sector);
        }
    }
    CHECK(!dlclose(lib));
}
