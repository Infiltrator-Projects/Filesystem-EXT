// SPDX-License-Identifier: GPL-3.0-or-later
#include "../host.hpp"

int main(int argc,char **argv) {
    CHECK(argc>=4);
    Provider p(argv[1]);
    std::string step=argv[2];
    const char *path=argv[3];
    if (step=="create" || step=="seed") {
        CHECK(argc==5);
        Image m(p,step=="create"?Bytes(16*MB):readAll(path));
        if (step=="create") m.format();
        else m.mount();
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
        OK(p.meta->hardlink(m.v,"/proof","/alias"));
        OK(p.meta->symlink(m.v,"/short","proof"));
        U64 errors=0;
        OK(p.vol->check(m.v,0,&errors)); CHECK(!errors);
        m.close(); m.save(path);
        std::printf("PASS %s disk seeded through Common V2\n",step=="create"?"provider":"mkefs");
    } else {
        Image m(p,readAll(path));
        m.mount();
        m.expect("/proof",0,"native");
        m.expect("/alias",65801*KB,"triple");
        m.expect("/linux/guest",0,step=="update"?"kernel":"second");
        m.expect("/linux/pointer",265*KB,"window");
        m.expect(step=="update"?"/native-link":"/linux/second",9*KB,"shared");
        if (step=="update") {
            m.put("/linux/guest",0,"second");
            OK(p.core->rename(m.v,"/native-link","/linux/second"));
            m.create("/answer");
            m.put("/answer",0,"return");
        } else {
            CHECK(step=="verify");
            m.expect("/linux/second",0,"second");
            m.expect("/answer",0,"accept");
            m.expect("/linux/last",0,"kernel");
        }
        if (p.vol->check) {
            U64 errors=999; OK(p.vol->check(m.v,0,&errors)); CHECK(!errors);
        }
        m.close();
        if (step=="update") m.save(path);
        std::printf("PASS provider %s of Linux-written disk\n",argv[2]);
    }
}
