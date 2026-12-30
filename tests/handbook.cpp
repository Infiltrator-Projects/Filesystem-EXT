// SPDX-License-Identifier: GPL-3.0-or-later
// The handbook writes a disk without provider headers. Compare the whole
// image, not just names, then test the mutation and repair ledgers.
#include "host.hpp"
#include <ext_native.h>
static void noClock(Image &m) {
    m.h.capabilities &= ~IFS_FS_HOST_CLOCK;
    m.h.realtime_ns=m.h.monotonic_ns=nullptr;
}
static U32 get(const Bytes &b,U32 at) {
    U32 v=0;
    for (int j=3;j>=0;--j) v=v*256+b.at(at+j);
    return v;
}
static void word(Bytes &b,U32 pos,U32 n) {
    for (int j=0;j<4;++j) b.at(pos+j)=n>>(8*j);
}
static void healthy(Image &m) {
    U64 issues=0;
    OK(m.p.vol->check(m.v,0,&issues)); CHECK(!issues);
    OK(m.p.vol->scrub(m.v,0,&issues)); CHECK(!issues);
}
static void specimen(Provider &p,const Bytes &canonical,U32 sector) {
    Image m(p,Bytes(16384),sector);
    noClock(m); m.format();
    CHECK(get(m.data,1036)==12 && get(m.data,1044)==14);
    m.create("/hi"); m.put("/hi",0,"A"); m.put("/hi",9216,"Z");
    OK(p.meta->symlink(m.v,"/s","hi"));
    m.create("/d",IFS_FS_ENTRY_DIRECTORY);
    OK(p.meta->hardlink(m.v,"/hi","/d/also"));
    healthy(m); m.close();
    CHECK(m.data==canonical);
    m.mount();
    m.expect("/s",9216,"Z"); m.expect("/d/also",0,"A");
    Bytes hole(8192,255);
    OK(p.core->read(m.v,"/hi",1024,hole.data(),hole.size()));
    CHECK(hole==Bytes(8192));
    m.create("/d/x"); m.put("/d/x",0,"V");
    CHECK(get(m.data,1036)==6 && get(m.data,1044)==10);
    CHECK(get(m.data,8240)==6 && get(m.data,2384)==9);
    OK(p.core->rename(m.v,"/hi","/d/x"));
    Bytes after=canonical;
    std::fill(after.begin()+3104,after.begin()+3120,0);
    after[3108]=16;
    word(after,2308,64); word(after,8240,3);
    after[8244]=16; after[8246]=1; after[8248]='x'; after[9216]='V';
    CHECK(m.data==after);
    char byte=0;
    CHECK(p.core->read(m.v,"/s",0,&byte,1)==IFS_FS_NOT_FOUND);
    m.expect("/d/x",0,"A"); m.expect("/d/also",9216,"Z");
    healthy(m); m.close();
    m.data=canonical;
    word(m.data,1036,6); word(m.data,1044,9); m.data[2190]=1;
    m.mount();
    U64 issues=0;
    OK(p.vol->check(m.v,0,&issues)); CHECK(issues==3);
    CHECK(p.core->write(m.v,"/hi",0,"X",1)==IFS_FS_CORRUPT);
    OK(p.vol->repair(m.v,0,&issues)); CHECK(issues==3);
    m.close(); CHECK(m.data==canonical);
    word(m.data,1032,UINT32_MAX); word(m.data,1040,UINT32_MAX);
    CHECK(p.core->mount(&m.h,&m.v,&m.info)==IFS_FS_CORRUPT && !m.v);
    IfsExtRecoveryOptions opts{sizeof opts,IFS_EXT_REBUILD_FREE_LISTS};
    m.h.options_format_id="ext"; m.h.options_data=&opts; m.h.options_bytes=sizeof opts;
    Bytes damaged=m.data;
    m.mount(); CHECK(m.data==damaged);
    OK(p.vol->repair(m.v,0,&issues)); CHECK(issues==2);
    m.close(); CHECK(m.data==canonical);
    m.h.options_format_id=nullptr; m.h.options_data=nullptr; m.h.options_bytes=0;
    m.mount(); healthy(m); m.close();
    for (auto [pos,val]:std::vector<std::pair<U32,U32>>{
        {15360,255},{15384,10},{16380,15},{5120,4},{3108,0},
        {3104,2},{8208,5},{7170,1},{8232,0},{3072,3}}) {
        m.data=canonical; word(m.data,pos,val);
        Bytes prior=m.data;
        CHECK(p.core->mount(&m.h,&m.v,&m.info)==IFS_FS_CORRUPT && !m.v);
        CHECK(prior==m.data && m.allocations==0);
    }
}
static void big(Provider &p) {
    Image m(p,Bytes(16*MB));
    noClock(m); m.format();
    CHECK(get(m.data,1024)==4096 && get(m.data,1048)==258);
    CHECK(get(m.data,1032)==318 && get(m.data,1036)==16125);
    CHECK(get(m.data,1040)==16 && get(m.data,1044)==4094);
    m.create("/limit"); m.put("/limit",2147483646,"Z");
    CHECK(get(m.data,2236)==259 && get(m.data,259*KB+30*4)==260);
    CHECK(get(m.data,260*KB+254*4)==261 && get(m.data,261*KB+246*4)==262);
    CHECK(m.data[262*KB+1022]=='Z' && get(m.data,1036)==16121);
    OK(p.core->truncate(m.v,"/limit",0));
    CHECK(get(m.data,1036)==16125);
    healthy(m); m.close();
    std::vector<U32> options={16,0,2048,300};
    for (U32 b=9000;b<=9299;++b) options.push_back(b);
    m.h.options_format_id="ext"; m.h.options_data=options.data();
    m.h.options_bytes=options.size()*4;
    m.format();
    CHECK(get(m.data,1024)==8176 && get(m.data,1048)==513);
    CHECK(get(m.data,1032)==528 && get(m.data,1036)==15567);
    CHECK(get(m.data,1040)==16 && get(m.data,1044)==8174);
    CHECK(get(m.data,2116)==307200 && get(m.data,2164)==514);
    CHECK(get(m.data,2168)==515 && get(m.data,515*KB)==516);
    CHECK(get(m.data,514*KB+255*4)==9264 && get(m.data,516*KB+34*4)==9299);
    healthy(m); m.close();
}
int main(int argc,char **argv) {
    CHECK(argc==3);
    Provider p(argv[1]);
    auto original=readAll(argv[2]);
    for (U32 size:{512u,4096u}) specimen(p,original,size);
    big(p);
    std::puts("PASS handbook byte comparison, rename, counts, reconstruction, 20 refusals, last byte and 300 bad blocks");
}
