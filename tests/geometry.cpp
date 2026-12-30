// SPDX-License-Identifier: GPL-3.0-or-later
// A one-pass independent decoder for the largest possible EXT format.
// No storage is provisioned. Check the sequence as each block arrives.
#include "host.hpp"
#include <ext_format.h>
struct Stream {
    static constexpr U32 first=66; // two leading blocks and 1024 inodes
    U32 expected=UINT32_MAX-1, prior=0, inodePages=0, barriers=0;
    bool published=false,root=false,cleared=false;
    static U32 load(const unsigned char *p) {
        return U32(p[0])|U32(p[1])<<8|U32(p[2])<<16|U32(p[3])<<24;
    }
    static int consume(void *context,U64 position,const void *source,U32 bytes) {
        auto &s=*static_cast<Stream *>(context);
        auto p=static_cast<const unsigned char *>(source);
        CHECK(bytes==KB && position%KB==0 && position>=KB && position/KB<UINT32_MAX);
        U32 id=position/KB;
        CHECK(!s.published);
        if (id==1) {
            if (!s.cleared) {
                CHECK(!load(p+56) && !s.barriers);
                s.cleared=true;
            } else {
                CHECK(s.expected==first && s.barriers==2 && s.inodePages==64 && s.root);
                CHECK(load(p)==1024 && load(p+4)==UINT32_MAX && load(p+8)==s.prior);
                CHECK(load(p+12)==UINT32_MAX-first-1 && load(p+20)==1022);
                CHECK(load(p+24)==first && load(p+32)==0x7fffffff && load(p+56)==0x137d);
                s.published=true;
            }
        } else if (id<first) {
            CHECK(id==first-1-s.inodePages);
            ++s.inodePages;
        } else if (id==first) {
            CHECK(!s.root && load(p)==1 && load(p+16)==1);
            s.root=true;
        } else {
            U32 n=load(p);
            CHECK(s.cleared && s.barriers==1 && id==s.expected && load(p+1020)==s.prior);
            CHECK(n==std::min(254u,id-first-1));
            for (U32 i=1;i<=n;++i) CHECK(load(p+4*i)==id-i);
            s.expected-=1+n;
            s.prior=id;
        }
        return 0;
    }
};
int main(int argc,char **argv) {
    CHECK(argc==2);
    Provider p(argv[1]);
    Stream stream;
    IfsExtFormatOptions settings{sizeof settings,0,UINT32_MAX,0};
    IfsFsHostRuntimeV2 h{};
    h.abi_version=2; h.structure_bytes=sizeof h;
    h.capabilities=IFS_FS_HOST_EXCLUSIVE|IFS_FS_HOST_DURABLE;
    h.volume_bytes=(U64(UINT32_MAX)+1)*KB;
    h.logical_sector_bytes=h.physical_sector_bytes=h.maximum_transfer_bytes=KB;
    h.options_format_id="ext"; h.options_data=&settings; h.options_bytes=sizeof settings;
    h.context=&stream;
    h.read_at=[](void *,U64,void *,U32){return -1;};
    h.write_at=Stream::consume;
    h.flush=[](void *ctx){ ++static_cast<Stream *>(ctx)->barriers; return 0; };
    h.allocate=[](void *,size_t)->void *{return nullptr;};
    h.release=[](void *,void *){CHECK(false);};
    CHECK(p.vol->format(&h,1,nullptr,0)==IFS_FS_INVALID && !stream.cleared);
    h.volume_bytes-=KB;
    OK(p.vol->format(&h,1,nullptr,0));
    CHECK(stream.barriers==3 && stream.published);
    std::puts("PASS all 4,294,967,295 addressable blocks in a streaming format and rejection one block above");
}
