// SPDX-License-Identifier: GPL-3.0-or-later
#include "../host.hpp"
#include <ext_native.h>

int main(int argc,char **argv) {
    CHECK(argc>=4);
    Provider p(argv[1]);
    std::string step=argv[2];
    const char *path=argv[3];
    if (step=="provider" || step=="provider-bad" || step=="seed") {
        CHECK(argc==5);
        Image m(p,step=="seed"?readAll(path):Bytes(16*MB));
        struct Settings { IfsExtFormatOptions opts; U32 blocks[300]; } s{{sizeof(s.opts),0,2048,300},{}};
        if (step=="provider-bad") {
            for (U32 i=0;i<300;++i) s.blocks[i]=9000+i;
            m.h.options_format_id="ext"; m.h.options_data=&s; m.h.options_bytes=sizeof s;
        }
        if (step=="seed") m.mount();
        else m.format();
        m.create("/etc",IFS_FS_ENTRY_DIRECTORY);
        m.create("/dev",IFS_FS_ENTRY_DIRECTORY);
        m.create("/dev/tty1",IFS_FS_ENTRY_CHAR_DEVICE);
        IfsFsDeviceNumberV2 tty{4,1};
        OK(p.meta->set_xattr(m.v,"/dev/tty1",IFS_FS_DEVICE_PROPERTY,&tty,sizeof tty,0));
        m.create("/dev/hda",IFS_FS_ENTRY_BLOCK_DEVICE);
        IfsFsDeviceNumberV2 ide{3,0};
        OK(p.meta->set_xattr(m.v,"/dev/hda",IFS_FS_DEVICE_PROPERTY,&ide,sizeof ide,0));
        m.create("/etc/init");
        Bytes init=readAll(argv[4]);
        OK(p.core->write(m.v,"/etc/init",0,init.data(),init.size()));
        IfsFsMetadataV2 attr{};
        attr.structure_bytes=sizeof attr;
        attr.mask=IFS_FS_METADATA_MODE; attr.mode=0755;
        OK(p.meta->set(m.v,"/etc/init",&attr));
        m.create("/proof");
        m.put("/proof",0,"native");
        m.put("/proof",9*KB,"single");
        m.put("/proof",265*KB,"double");
        m.put("/proof",65801*KB,"triple");
        m.put("/proof",0x7fffffff-6,"endmax");
        std::string maxName="/"+std::string(255,'x');
        OK(p.meta->hardlink(m.v,"/proof",maxName.c_str()));
        OK(p.meta->hardlink(m.v,"/proof","/alias"));
        OK(p.meta->symlink(m.v,"/short","proof"));
        U64 errors=0;
        OK(p.vol->check(m.v,0,&errors)); CHECK(!errors);
        m.close(); m.save(path);
        std::printf("PASS %s disk seeded through Common V2\n",step=="seed"?"mkefs":"provider");
    } else if (step=="recover") {
        Image m(p,readAll(path));
        std::memset(m.data.data()+KB+8,0xff,4);
        std::memset(m.data.data()+KB+16,0xff,4);
        IfsExtRecoveryOptions recover{sizeof recover,IFS_EXT_REBUILD_FREE_LISTS};
        m.h.options_format_id="ext"; m.h.options_data=&recover; m.h.options_bytes=sizeof recover;
        m.mount();
        U64 fixed=0;
        OK(p.vol->repair(m.v,0,&fixed)); CHECK(fixed==2);
        m.close(); m.save(path);
        std::puts("PASS reconstructed both destroyed free lists on a Linux-written image");
    } else {
        Image m(p,readAll(path));
        m.mount();
        m.expect("/proof",0,"native");
        m.expect("/alias",65801*KB,"triple");
        m.expect("/proof",0x7fffffff-6,"endmax");
        auto ext=ifs_ext_native_v2(p.api);
        CHECK(ext);
        IfsExtInode inode{};
        OK(ext->inode(m.v,"/proof",&inode));
        CHECK(inode.link_count==3 && inode.size==0x7fffffff);
        m.expect("/linux/guest",0,step=="update"?"kernel":"second");
        m.expect("/linux/pointer",265*KB,"window");
        m.expect(step=="update"?"/native-link":"/linux/second",9*KB,"shared");
        if (step=="update") {
            m.put("/linux/guest",0,"second");
            OK(p.core->rename(m.v,"/native-link","/linux/second"));
            m.create("/answer");
            m.put("/answer",0,"return");
            U32 added=0,bad[12];
            for (U32 i=0;i<12;++i) bad[i]=9400+i;
            OK(ext->reserve_bad_blocks(m.v,bad,12,0,&added)); CHECK(added==12);
        } else {
            CHECK(step=="verify" || step=="restored");
            if (step=="restored") {
                CHECK(ext->inode(m.v,"/scratch",&inode)==IFS_FS_NOT_FOUND);
                OK(ext->inode(m.v,"/linux/fifo",&inode)); CHECK((inode.mode&0170000)==0010000);
                OK(ext->inode(m.v,"/dev/check",&inode)); CHECK((inode.mode&0170000)==0020000);
                CHECK(inode.zone[0]==0x0402);
                OK(ext->inode(m.v,"/linux/last",&inode)); CHECK(inode.mode==0100640);
                m.expect("/linux/last",65801*KB,"native");
            }
            m.expect("/linux/second",0,"second");
            m.expect("/answer",0,"accept");
            m.expect("/linux/last",0,"kernel");
        }
        U64 errors=999; OK(p.vol->check(m.v,0,&errors)); CHECK(!errors);
        m.close();
        if (step=="update") m.save(path);
        std::printf("PASS provider %s of Linux-written disk\n",argv[2]);
    }
}
