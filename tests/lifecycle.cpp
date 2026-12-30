// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.hpp"
#include <ext_native.h>

static U32 word(const Bytes &a,U32 at) {
    return U32(a[at])|(U32(a[at+1])<<8)|(U32(a[at+2])<<16)|(U32(a[at+3])<<24);
}
static void set(Bytes &a,U32 at,U32 n) {
    for (int i=0;i<4;++i) a[at+i]=n>>(8*i);
}
static void clean(Image &m) {
    U64 errors=19;
    OK(m.p.vol->check(m.v,0,&errors)); CHECK(!errors);
    OK(m.p.vol->scrub(m.v,0,&errors)); CHECK(!errors);
}
static void allocation(Image &m) {
    IfsFsAllocationRangeV2 page[3];
    U64 pos=0,free=0,unknown=0;
    U32 n=0;
    for (;;) {
        int rc=m.p.allocation->map(m.v,pos,page,3,&n);
        U64 end=0;
        CHECK(ifs_fs_allocation_page_v2_valid(m.data.size(),pos,rc,page,3,n,&end,&unknown));
        if (rc==IFS_FS_END) break;
        for (U32 i=0;i<n;++i) if (page[i].state==IFS_FS_SPACE_FREE) free+=page[i].length;
        pos=end;
    }
    OK(m.p.vol->query(m.v,&m.info));
    CHECK(!unknown && free==m.info.free_bytes);
}
static void lifecycle(Provider &p,U32 sector) {
    Image m(p,Bytes(4*MB,0x5a),sector);
    auto c=p.core;
    auto meta=p.meta;
    auto files=p.handles;
    IfsFsFormatProfileV2 profile{};
    profile.structure_bytes=sizeof profile;
    OK(p.profile->get_default(&profile));
    CHECK(ifs_fs_format_profile_v2_valid(&profile) && profile.exact_block_bytes==KB);
    CHECK(p.vol->format(&m.h,2,nullptr,0)==IFS_FS_UNSUPPORTED);
    CHECK(p.vol->format(&m.h,1,"name",0)==IFS_FS_UNSUPPORTED);
    CHECK(std::all_of(m.data.begin(),m.data.end(),[](int x){return x==0x5a;}));
    m.format();
    CHECK(std::all_of(m.data.begin(),m.data.begin()+KB,[](int x){return x==0x5a;}));
    CHECK((word(m.data,1080)&65535)==0x137d && word(m.data,1048)==66);
    U64 original=m.info.free_bytes;
    auto v=m.v;
    clean(m); allocation(m);
    m.create("/one",2); m.create("/two",2);
    m.create("/one/sub",2); m.create("/one/sub/f");
    CHECK(c->rename(v,"/one","/one/sub/o")==IFS_FS_INVALID);
    CHECK(c->remove(v,"/one")==IFS_FS_BUSY);
    CHECK(c->remove(v,"/one/..")==IFS_FS_INVALID);
    CHECK(meta->hardlink(v,"/one","/dir")==IFS_FS_ACCESS);
    OK(c->rename(v,"/one/sub","/two/sub"));
    m.put("/two/sub/../sub/f",0,"abc");
    OK(meta->hardlink(v,"/two/sub/f","/one/alias"));
    OK(meta->symlink(v,"/one/relative","../two/sub/f"));
    OK(meta->symlink(v,"/absolute","/two/sub"));
    m.expect("/absolute/f",0,"abc");
    m.expect("/one/relative",0,"abc");
    char text[256]{};
    U32 n=0;
    OK(meta->readlink(v,"/one/relative",text,sizeof text,&n));
    CHECK(n==12 && !std::strcmp(text,"../two/sub/f"));
    IfsFsMetadataV2 attrs{};
    attrs.structure_bytes=sizeof attrs;
    attrs.mask=IFS_FS_METADATA_MODE|IFS_FS_METADATA_OWNER|IFS_FS_METADATA_GROUP|IFS_FS_METADATA_MODIFIED;
    attrs.owner=60000; attrs.group=50000; attrs.mode=04750; attrs.modified_ns=123000000000ll;
    OK(meta->set(v,"/two/sub/f",&attrs));
    OK(meta->get(v,"/one/alias",&attrs));
    CHECK(attrs.owner==60000 && attrs.group==50000 && attrs.mode==0104750 && attrs.modified_ns==123000000000ll);
    attrs.mask=IFS_FS_METADATA_CREATED;
    CHECK(meta->set(v,"/one/alias",&attrs)==IFS_FS_UNSUPPORTED);
    attrs.mask=IFS_FS_METADATA_OWNER; attrs.owner=65536;
    CHECK(meta->set(v,"/one/alias",&attrs)==IFS_FS_INVALID);
    CHECK(meta->set_xattr(v,"/one/alias","user.key",text,3,0)==IFS_FS_UNSUPPORTED);
    for (U32 i=4;i<=7;++i) {
        m.create("/node",i);
        CHECK(c->read(v,"/node",0,text,1)==IFS_FS_INVALID);
        if (i<=5) {
            IfsFsDeviceNumberV2 dev{8,129}, got{};
            OK(meta->set_xattr(v,"/node",IFS_FS_DEVICE_PROPERTY,&dev,sizeof dev,0));
            OK(meta->get_xattr(v,"/node",IFS_FS_DEVICE_PROPERTY,&got,sizeof got,&n));
            CHECK(n==sizeof dev && got.major_number==8 && got.minor_number==129);
        }
        OK(c->remove(v,"/node"));
    }
    void *a=nullptr,*b=nullptr,*cursor=nullptr;
    CHECK(files->open(v,"/one/relative",IFS_FS_OPEN_READ|IFS_FS_OPEN_NOFOLLOW,&a)==IFS_FS_ACCESS);
    CHECK(files->open(v,"/absolute/f",IFS_FS_OPEN_READ|IFS_FS_OPEN_NOFOLLOW,&a)==IFS_FS_ACCESS);
    CHECK(files->open(v,"/two/sub/f",2|4|8,&a)==IFS_FS_EXISTS);
    CHECK(files->open(v,"/one/alias",0,&a)==IFS_FS_INVALID);
    OK(files->open(v,"/one/alias",IFS_FS_OPEN_READ,&a));
    OK(files->open(v,"/one/relative",IFS_FS_OPEN_READ|IFS_FS_OPEN_WRITE,&b));
    CHECK(files->pwrite(v,a,0,"x",1,&n)==IFS_FS_ACCESS && !n);
    OK(files->open_dir(v,"/two/sub",&cursor));
    IfsFsEntryV2 e{sizeof e,0,0,0,0,text,1};
    CHECK(files->next_dir(v,cursor,&e)==IFS_FS_NO_SPACE);
    e.name_capacity=sizeof text;
    OK(files->next_dir(v,cursor,&e));
    CHECK(!std::strcmp(text,"f"));
    CHECK(files->next_dir(v,cursor,&e)==IFS_FS_END);
    OK(files->close_dir(v,cursor));
    CHECK(files->next_dir(v,cursor,&e)==IFS_FS_INVALID);
    OK(c->remove(v,"/one/alias")); OK(c->remove(v,"/two/sub/f"));
    CHECK(c->unmount(v)==IFS_FS_BUSY);
    OK(files->pwrite(v,b,3,"123",3,&n)); CHECK(n==3);
    OK(files->pread(v,a,1,text,100,&n)); CHECK(n==5 && !std::memcmp(text,"bc123",5));
    OK(files->pread(v,a,9,text,100,&n)); CHECK(!n);
    OK(files->resize(v,b,2)); OK(files->sync(v,b,IFS_FS_SYNC_DATA_ONLY));
    clean(m);
    OK(files->close(v,b)); OK(files->close(v,a));
    CHECK(files->pread(v,a,0,text,sizeof text,&n)==IFS_FS_INVALID);
    OK(files->open(v,"/new",IFS_FS_OPEN_CREATE|IFS_FS_OPEN_WRITE|IFS_FS_OPEN_EXCLUSIVE,&b));
    OK(files->close(v,b));
    m.put("/new",0,"old");
    OK(files->open(v,"/new",IFS_FS_OPEN_WRITE|IFS_FS_OPEN_TRUNCATE,&b)); OK(files->close(v,b));
    OK(c->stat(v,"/new",&e)); CHECK(!e.size_bytes);
    OK(c->remove(v,"/new"));
    OK(c->remove(v,"/absolute")); OK(c->remove(v,"/one/relative"));
    m.create("/one/old",2);
    OK(c->rename(v,"/one/old","/two/sub"));
    OK(c->remove(v,"/two/sub")); OK(c->remove(v,"/one")); OK(c->remove(v,"/two"));
    clean(m); allocation(m);
    CHECK(m.info.free_bytes==original);
    m.close(); m.mount(); clean(m); m.close();
    std::printf("PASS %u-byte sectors, namespace, special files, metadata, handles and allocation\n",sector);
}
static void address(Provider &p) {
    Image m(p,Bytes(8*MB));
    m.format();
    auto c=p.core;
    U64 initial=m.info.free_bytes;
    m.create("/large");
    const U32 points[]={0,8,9,264,265,520,521,65800,65801,66057,131337,2097151};
    for (U32 x:points) {
        U64 off=U64(x)*KB;
        OK(c->write(m.v,"/large",off,&x,4));
    }
    m.put("/large",0x7ffffffe,"!");
    CHECK(c->write(m.v,"/large",0x7fffffff,"?",1)==IFS_FS_NO_SPACE);
    CHECK(c->truncate(m.v,"/large",UINT64_MAX)==IFS_FS_NO_SPACE);
    m.close(); m.mount();
    for (U32 x:points) {
        U32 y=99;
        OK(c->read(m.v,"/large",U64(x)*KB,&y,4)); CHECK(x==y);
    }
    m.expect("/large",0x7ffffffe,"!");
    clean(m);
    OK(c->truncate(m.v,"/large",65801*KB+2));
    OK(c->truncate(m.v,"/large",65802*KB));
    unsigned char buf[10];
    OK(c->read(m.v,"/large",65801*KB+2,buf,10));
    for (auto c:buf) CHECK(c==0);
    IfsFsExtentV2 entries[5];
    U64 covered=0;
    U32 written=0,skip=0;
    do {
        int r=p.map->map(m.v,"/large",skip,entries,5,&written);
        if (r==IFS_FS_END) break;
        CHECK(!r && written && written<=5);
        skip+=written;
        for (U32 j=0;j<written;++j) {
            auto &x=entries[j];
            CHECK(covered==x.logical_offset && x.length);
            if (x.flags&IFS_FS_EXTENT_HOLE) CHECK(!x.physical_offset);
            else CHECK(x.physical_offset>=KB && x.physical_offset+x.length<=m.data.size());
            covered+=x.length;
        }
    } while (true);
    CHECK(covered==65802*KB);
    OK(c->truncate(m.v,"/large",0)); allocation(m); CHECK(m.info.free_bytes==initial);
    Bytes seq(700*KB+33);
    for (U32 i=0;i<seq.size();++i) seq[i]=i*19+i/789;
    OK(c->write(m.v,"/large",13,seq.data(),seq.size()));
    m.close(); m.mount();
    Bytes result(seq.size());
    OK(c->read(m.v,"/large",13,result.data(),result.size())); CHECK(result==seq);
    OK(c->remove(m.v,"/large"));
    allocation(m); CHECK(m.info.free_bytes==initial);
    clean(m); m.close();
    std::puts("PASS direct through triple indirect, max file, sparse holes, truncation and free-list rollover");
}

static void loadDirectory(Provider &p) {
    Image m(p,Bytes(2*MB));
    m.format();
    auto c=p.core;
    std::string longest="/"+std::string(255,'x');
    m.create(longest.c_str());
    CHECK(c->create(m.v,(longest+"z").c_str(),1)==IFS_FS_INVALID);
    std::vector<std::string> names;
    for (int i=0;i<290;++i) {
        names.push_back("/"+std::to_string(i)+std::string(i%83,'a'));
        m.create(names.back().c_str());
    }
    U32 seats=word(m.data,1044);
    for (auto &name:names) OK(c->remove(m.v,name.c_str()));
    for (auto &name:names) m.create(name.c_str());
    CHECK(word(m.data,1044)==seats);
    m.close(); m.mount();
    char buf[256];
    IfsFsEntryV2 e{sizeof e,0,0,0,0,buf,sizeof buf};
    OK(c->stat(m.v,longest.c_str(),&e)); CHECK(e.name_bytes==255);
    for (auto &name:names) OK(c->stat(m.v,name.c_str(),&e));
    m.put(names[0].c_str(),0,"replaced");
    OK(c->rename(m.v,names[0].c_str(),names[1].c_str()));
    m.expect(names[1].c_str(),0,"replaced");
    CHECK(c->stat(m.v,names[0].c_str(),&e)==IFS_FS_NOT_FOUND);
    clean(m); m.close();
    std::puts("PASS 255-byte names, directory growth beyond nine blocks, deleted slot reuse, inode turnover");
}
static void failure(Provider &p,U32 sector) {
    Image m(p,Bytes(256*KB),sector);
    m.format(); m.create("/f"); m.put("/f",0,"before");
    auto original=m.data;
    auto c=p.core;
    int count=0;
    for (int i=0;i<60;++i) {
        m.failWrite=i;
        int rc=c->write(m.v,"/f",65801*KB,"after",5);
        m.failWrite=-1;
        if (rc==0) break;
        CHECK(rc==IFS_FS_IO_ERROR && m.data==original);
        ++count; clean(m);
    }
    CHECK(count>=5 && count<60);
    m.expect("/f",65801*KB,"after");
    original=m.data;
    m.failFlush=true;
    CHECK(c->remove(m.v,"/f")==IFS_FS_IO_ERROR && m.data==original);
    for (int i=0;i<80;++i) {
        m.failAlloc=i;
        int r=c->create(m.v,"/child",2);
        m.failAlloc=-1;
        if (!r) break;
        CHECK(r==IFS_FS_NO_MEMORY && original==m.data);
    }
    clean(m);
    OK(c->remove(m.v,"/child"));
    m.close(); m.mount(); m.expect("/f",0,"before"); clean(m); m.close();
    std::printf("PASS %u-byte sectors, %d partial-write rollbacks, barrier and memory failures\n",sector,count);
}
static void limits(Provider &p) {
    Image m(p,Bytes(16*KB));
    m.format();
    for (int i=0;i<14;++i) m.create(("/n"+std::to_string(i)).c_str());
    auto original=m.data;
    CHECK(p.core->create(m.v,"/extra",1)==IFS_FS_NO_SPACE && m.data==original);
    OK(p.core->remove(m.v,"/n0")); m.create("/reuse");
    Bytes data(11*KB,7);
    OK(p.core->write(m.v,"/reuse",0,data.data(),data.size()));
    OK(p.vol->query(m.v,&m.info)); CHECK(!m.info.free_bytes);
    original=m.data;
    CHECK(p.core->write(m.v,"/reuse",11*KB,"x",1)==IFS_FS_NO_SPACE && original==m.data);
    m.close(); m.mount(); clean(m);
    OK(p.core->remove(m.v,"/reuse")); clean(m); m.close();
    std::puts("PASS exhausted inode and block lists, recovery from full media");
}
static void maintenance(Provider &p) {
    Image m(p,Bytes(MB));
    m.format(); m.create("/a"); m.put("/a",0,"survive");
    m.create("/b"); m.put("/b",0,"contents"); m.close();
    U32 rootBlock=word(m.data,2*KB+16);
    U32 na=word(m.data,rootBlock*KB+32), nb=word(m.data,rootBlock*KB+48);
    U32 a=2*KB+(na-1)*64,b=2*KB+(nb-1)*64;
    auto original=m.data;
    set(m.data,1036,0); set(m.data,1044,0); m.data[a+14]=8;
    m.mount();
    U64 count=0;
    OK(p.vol->check(m.v,0,&count)); CHECK(count==3);
    CHECK(p.core->remove(m.v,"/a")==IFS_FS_CORRUPT);
    OK(p.vol->repair(m.v,0,&count)); CHECK(count==3);
    CHECK(m.data==original); clean(m); m.close();
    set(m.data,b+16,word(m.data,a+16));
    CHECK(p.core->mount(&m.h,&m.v,&m.info)==IFS_FS_CORRUPT && !m.v && !m.allocations);
    m.data=original;
    m.data[rootBlock*KB+48+8]='a';
    CHECK(p.core->mount(&m.h,&m.v,&m.info)==IFS_FS_CORRUPT && !m.v && !m.allocations);
    m.data=original;
    m.mount(); m.expect("/a",0,"survive"); m.close();
    std::puts("PASS explicit repair of two free totals and inode link count, duplicate ownership and name rejection");
}
static void reserved(Provider &p) {
    Image m(p,Bytes(3*MB,0x5b));
    struct Settings { IfsExtFormatOptions opts; U32 blocks[300]; } s{{sizeof(s.opts),0,2048,300},{}};
    for (U32 i=0;i<300;++i) s.blocks[i]=1500+i;
    m.h.options_format_id="ext";
    m.h.options_data=&s; m.h.options_bytes=sizeof s;
    auto all=m.data;
    s.blocks[6]=1;
    CHECK(p.vol->format(&m.h,1,nullptr,0)==IFS_FS_INVALID && all==m.data);
    s.blocks[6]=1506;
    OK(p.vol->format(&m.h,1,nullptr,0));
    U32 variant=0;
    OK(p.core->probe(&m.h,&variant)); CHECK(variant==1);
    CHECK(word(m.data,1024)==1536 && word(m.data,2048+64+4)==300*KB);
    auto untouched=[&](){CHECK(!std::memcmp(m.data.data()+1500*KB,all.data()+1500*KB,300*KB));};
    untouched();
    m.mount(); clean(m); allocation(m);
    IfsFsAllocationRangeV2 range{};
    U32 n=0;
    OK(p.allocation->map(m.v,1500*KB,&range,1,&n));
    CHECK(n==1 && range.state==IFS_FS_SPACE_RESERVED && range.length==300*KB);
    m.create("/around");
    Bytes data(1777*KB,123);
    OK(p.core->write(m.v,"/around",0,data.data(),data.size()));
    clean(m); m.close(); m.mount(); clean(m); m.close();
    untouched();
    std::puts("PASS inode 2 reservation, 300 unusable blocks, double indirection and non-default inode density");
}
static void reconstruction(Provider &p) {
    Image m(p,Bytes(2*MB));
    m.format();
    m.create("/d",IFS_FS_ENTRY_DIRECTORY);
    m.create("/d/f"); m.put("/d/f",65801*KB,"intact");
    OK(p.meta->hardlink(m.v,"/d/f","/other"));
    OK(p.vol->query(m.v,&m.info));
    U64 free=m.info.free_bytes;
    m.close();
    U32 rootBlock=word(m.data,2*KB+16);
    U32 fileId=word(m.data,rootBlock*KB+48);
    U32 record=2*KB+(fileId-1)*64;
    set(m.data,1032,0xffffffff); set(m.data,1040,1);
    m.data[record+14]=0;
    auto broken=m.data;
    CHECK(p.core->mount(&m.h,&m.v,&m.info)==IFS_FS_CORRUPT && !m.v && !m.allocations);
    IfsExtRecoveryOptions recover{sizeof recover,IFS_EXT_REBUILD_FREE_LISTS};
    m.h.options_format_id="ext"; m.h.options_data=&recover; m.h.options_bytes=sizeof recover;
    m.mount();
    m.expect("/other",65801*KB,"intact");
    U64 count=0;
    OK(p.vol->check(m.v,0,&count)); CHECK(count==3);
    CHECK(p.core->create(m.v,"/new",1)==IFS_FS_CORRUPT && m.data==broken);
    m.failWrite=3;
    CHECK(p.vol->repair(m.v,0,&count)==IFS_FS_IO_ERROR && !count && m.data==broken);
    OK(p.vol->repair(m.v,0,&count)); CHECK(count==3);
    CHECK(m.data[record+14]==2 && m.info.free_bytes==free);
    clean(m); allocation(m); m.close();
    m.h.options_format_id=nullptr; m.h.options_data=nullptr; m.h.options_bytes=0;
    m.mount(); m.expect("/d/f",65801*KB,"intact");
    m.create("/new"); m.put("/new",0,"fresh"); clean(m); m.close();
    m.data=broken;
    set(m.data,record+16,rootBlock);
    m.h.options_format_id="ext"; m.h.options_data=&recover; m.h.options_bytes=sizeof recover;
    auto ambiguous=m.data;
    CHECK(p.core->mount(&m.h,&m.v,&m.info)==IFS_FS_CORRUPT && !m.v && !m.allocations);
    CHECK(m.data==ambiguous);
    std::puts("PASS free list reconstruction, zero link count, repair rollback and ownership conflict refusal");
}
static void badScan(Provider &p) {
    Image m(p,Bytes(MB,0x53),4096);
    IfsExtFormatOptions opts{sizeof opts,IFS_EXT_TEST_BLOCKS,0,0};
    m.h.options_format_id="ext"; m.h.options_data=&opts; m.h.options_bytes=sizeof opts;
    auto original=m.data;
    m.failRead=2;
    CHECK(p.vol->format(&m.h,1,nullptr,0)==IFS_FS_IO_ERROR && m.data==original);
    m.failRead=202;
    m.format(); clean(m);
    CHECK(word(m.data,2048+64+4)==4096);
    for (U32 i=0;i<4;i++) CHECK(word(m.data,2048+64+16+i*4)==200+i);
    CHECK(!std::memcmp(m.data.data()+200*KB,original.data()+200*KB,4096));
    m.close();
    std::puts("PASS read scan aborts on bad metadata and reserves the entire faulty 4096-byte sector");
}
static void linkOpen(Provider &p) {
    Image m(p,Bytes(64*KB));
    m.format(); m.create("/d",IFS_FS_ENTRY_DIRECTORY);
    OK(p.meta->symlink(m.v,"/d/target","../real"));
    OK(p.meta->symlink(m.v,"/absolute","/d/target"));
    U32 flags=IFS_FS_OPEN_CREATE|IFS_FS_OPEN_WRITE;
    void *h=nullptr;
    CHECK(p.handles->open(m.v,"/absolute",flags|IFS_FS_OPEN_EXCLUSIVE,&h)==IFS_FS_EXISTS && !h);
    CHECK(p.handles->open(m.v,"/absolute",flags|IFS_FS_OPEN_NOFOLLOW,&h)==IFS_FS_ACCESS && !h);
    CHECK(p.handles->open(m.v,"/absent/f",flags,&h)==IFS_FS_NOT_FOUND && !h);
    OK(p.handles->open(m.v,"/absolute",flags,&h));
    U32 bytes=0;
    OK(p.handles->pwrite(m.v,h,0,"new",3,&bytes)); CHECK(bytes==3);
    OK(p.handles->close(m.v,h));
    m.expect("/absolute",0,"new"); m.expect("/real",0,"new");
    for (int i=0;i<7;++i) {
        auto path="/s"+std::to_string(i);
        auto target=i?"/s"+std::to_string(i-1):"/real";
        OK(p.meta->symlink(m.v,path.c_str(),target.c_str()));
    }
    m.expect("/s5",0,"new");
    CHECK(p.handles->open(m.v,"/s6",IFS_FS_OPEN_READ,&h)==IFS_FS_INVALID && !h);
    clean(m); m.close();
    m.h.capabilities=IFS_FS_HOST_READ_ONLY|IFS_FS_HOST_CLOCK;
    m.h.write_at=nullptr; m.h.flush=nullptr;
    void *keys[48]{};
    for (auto &key:keys) OK(p.core->mount(&m.h,&key,&m.info));
    for (auto key:keys) {
        char data[3];
        OK(p.core->read(key,"/real",0,data,3)); CHECK(!std::memcmp(data,"new",3));
        OK(p.core->unmount(key));
        CHECK(p.core->unmount(key)==IFS_FS_INVALID);
    }
    std::puts("PASS create through dangling links, six traversals and 48 simultaneous read-only mounts");
}
static void nativeFeatures(Provider &p) {
    auto x=ifs_ext_native_v2(p.api);
    CHECK(x && !ifs_ext_native_v2(nullptr));
    Image m(p,Bytes(2*MB));
    m.format();
    IfsExtStatfs st{};
    OK(x->statfs(m.v,&st));
    CHECK(st.type==0x137d && st.block_bytes==1024 && st.name_max==255);
    CHECK(st.blocks==2048 && st.free_blocks==st.available_blocks && st.free_blocks*KB==m.info.free_bytes);
    CHECK(st.inodes==512 && st.free_inodes==510);
    m.create("/payload"); m.put("/payload",0,"stay"); m.put("/payload",65801*KB,"read");
    OK(p.meta->hardlink(m.v,"/payload","/alias"));
    IfsExtInode a{},b{};
    OK(x->inode(m.v,"/payload",&a)); OK(x->inode(m.v,"/alias",&b));
    CHECK(a.number==b.number && a.link_count==2 && b.mode==0100644 && b.time_seconds==777777777);
    U32 id=0,added=0;
    OK(x->bmap(m.v,"/alias",0,&id)); CHECK(id && id==a.zone[0]);
    CHECK(x->reserve_bad_blocks(m.v,&id,1,0,&added)==IFS_FS_BUSY && !added);
    OK(x->bmap(m.v,"/alias",1,&id)); CHECK(!id);
    OK(x->bmap(m.v,"/alias",65801,&id)); CHECK(id && !std::memcmp(&m.data[id*KB],"read",4));
    CHECK(x->bmap(m.v,"/alias",65802,&id)==IFS_FS_END);
    U32 bad[300];
    for (U32 i=0;i<300;++i) bad[i]=800+i;
    auto original=m.data;
    m.failWrite=2;
    CHECK(x->reserve_bad_blocks(m.v,bad,300,0,&added)==IFS_FS_IO_ERROR && !added && m.data==original);
    OK(x->reserve_bad_blocks(m.v,bad,300,0,&added)); CHECK(added==300);
    OK(x->reserve_bad_blocks(m.v,bad,300,0,&added)); CHECK(!added);
    m.unreadable=1401*KB;
    OK(x->reserve_bad_blocks(m.v,nullptr,0,IFS_EXT_TEST_BLOCKS,&added)); CHECK(added==1);
    CHECK(word(m.data,2*KB+64+4)==301*KB);
    m.close(); m.mount(); clean(m); allocation(m);
    m.expect("/alias",0,"stay");
    m.expect("/payload",65801*KB,"read");
    OK(x->statfs(m.v,&st)); CHECK(st.free_inodes==509);
    m.close();
    std::puts("PASS native statfs, inode identity, physical bmap and retirement of failed free blocks");
}
int main(int argc,char **argv) {
    CHECK(argc==2);
    Provider p(argv[1]);
    CHECK(p.handles && p.map && p.allocation && p.vol->check && p.vol->repair && p.vol->scrub);
    for (auto s:{512u,4096u}) { lifecycle(p,s); failure(p,s); }
    address(p); nativeFeatures(p); reconstruction(p); badScan(p); linkOpen(p); reserved(p); loadDirectory(p); limits(p); maintenance(p);
}
