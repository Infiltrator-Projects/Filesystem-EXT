// SPDX-License-Identifier: GPL-3.0-or-later
// Tiny i386 OMAGIC /etc/init for the disposable Linux 0.99.12 disk.
static inline int call(int nr,int a,int b,int c) {
    int r;
    __asm__ volatile("int $0x80":"=a"(r):"a"(nr),"b"(a),"c"(b),"d"(c):"memory","cc");
    return r;
}
#define sys(n,a,b,c) call(n,(int)(a),(int)(b),(int)(c))
static void say(const char *s) {
    while (*s) {
        __asm__ volatile("outb %0,$0xe9"::"a"(*s));
        ++s;
    }
}
__attribute__((noreturn)) static void end(int code) {
    __asm__ volatile("outb %0,$0xf4"::"a"((unsigned char)code));
    for (;;) {}
}
#define STR1(x) #x
#define STR(x) STR1(x)
#define CHECK(x) do { if (!(x)) { say("FAIL guest line " STR(__LINE__) " " #x "\n"); end(2); } } while (0)
static void expect(const char *name,int pos,const char *value) {
    say("read "); say(name); say("\n");
    int fd=sys(5,name,0,0);
    CHECK(fd>=0);
    CHECK(sys(19,fd,pos,0)==pos);
    char data[6];
    CHECK(sys(3,fd,data,6)==6);
    for (int i=0;i<6;++i) CHECK(data[i]==value[i]);
    CHECK(sys(6,fd,0,0)==0);
}
static void put(const char *path,int pos,const char *data) {
    say("write "); say(path); say("\n");
    int fd=sys(5,path,0101,0644);
    CHECK(fd>=0);
    CHECK(sys(19,fd,pos,0)==pos);
    CHECK(sys(4,fd,data,6)==6);
    CHECK(sys(6,fd,0,0)==0);
}
__attribute__((section(".start"),noreturn)) void _start(void) {
    if (sys(20,0,0,0)!=1 || sys(101,0xe9,1,1) || sys(101,0xf4,1,1)) for (;;) {}
    say("EXT native root entered /etc/init\n");
    unsigned int fs[32];
    CHECK(sys(99,"/",fs,0)==0);
    CHECK(fs[0]==0x137d && fs[1]==1024 && fs[2]==16384 && fs[3]==fs[4]);
    CHECK(fs[5]>0 && fs[6]<fs[5]);
    expect("/proof",0,"native");
    expect("/short",9*1024,"single");
    expect("/alias",265*1024,"double");
    expect("/proof",65801*1024,"triple");
    char path[257];
    path[0]='/';
    for (int i=1;i<=255;++i) path[i]='x';
    path[256]=0;
    expect(path,0x7fffffff-6,"endmax");
    say("PASS guest statfs, 255 byte name, final six bytes of maximum file\n");
    say("checking return state\n");
    int again=sys(33,"/answer",0,0)==0;
    int restored=sys(33,"/linux/last",0,0)==0;
    if (restored) {
        expect("/answer",0,"accept");
        expect("/linux/second",0,"second");
        CHECK(sys(39,"/scratch",0755,0)==0);
        put("/scratch/test",0,"abcdef");
        put("/scratch/test",265*1024,"remove");
        CHECK(sys(92,"/scratch/test",6,0)==0);
        expect("/scratch/test",0,"abcdef");
        CHECK(sys(10,"/scratch/test",0,0)==0);
        CHECK(sys(40,"/scratch",0,0)==0);
        CHECK(sys(14,"/linux/fifo",0010600,0)==0);
        CHECK(sys(14,"/dev/check",0020600,0x0402)==0);
        put("/linux/last",65801*1024,"native");
        CHECK(sys(15,"/linux/last",0640,0)==0);
    } else if (!again) {
        say("creating directory\n");
        CHECK(sys(39,"/linux",0755,0)==0);
        put("/linux/temp",0,"kernel");
        put("/linux/temp",9*1024,"shared");
        put("/linux/temp",265*1024,"window");
        say("renaming guest file\n");
        CHECK(sys(38,"/linux/temp","/linux/guest",0)==0);
        say("creating links\n");
        CHECK(sys(83,"guest","/linux/pointer",0)==0);
        CHECK(sys(9,"/linux/guest","/native-link",0)==0);
        expect("/linux/pointer",0,"kernel");
    } else {
        expect("/linux/second",0,"second");
        expect("/answer",0,"return");
        put("/answer",0,"accept");
        put("/linux/last",0,"kernel");
    }
    say("sync\n");
    // In Linux 0.99.12 sync_dev queues writes. fsync_dev also waits
    // for completion. Use the latter on the disposable primary IDE disk.
    CHECK(sys(36,0,0,0)==0);
    int disk=sys(5,"/dev/hda",0,0);
    CHECK(disk>=0);
    CHECK(sys(118,disk,0,0)==0);
    CHECK(sys(6,disk,0,0)==0);
    say(restored?"PASS native EXT restored\n":again?"PASS native EXT return\n":"PASS native EXT exchange\n");
    end(0);
}
