// SPDX-License-Identifier: GPL-2.0-only
// Compile once for each archived i386 header. No driver headers or code.
struct inode;
struct file;
struct super_block;
struct statfs;
struct buffer_head;
#define BLOCK_SIZE 1024
#include <linux/ext_fs.h>
_Static_assert(sizeof(unsigned long)==4 && EXT_ROOT_INO==1 && EXT_NAME_LEN==255,"i386 ext");
_Static_assert(sizeof(struct ext_inode)==64 && EXT_INODES_PER_BLOCK==16,"inode");
_Static_assert(__builtin_offsetof(struct ext_super_block,s_magic)==56,"magic");
_Static_assert(__builtin_offsetof(struct ext_dir_entry,name)==8,"record header");
_Static_assert(sizeof(struct ext_free_inode)==64 && sizeof(struct ext_free_block)==1024,"free lists");

struct record { unsigned long ino; unsigned short stride, length; char name[8]; };
struct media {
    unsigned char boot[1024];
    union { struct ext_super_block sb; unsigned char pad[1024]; } super;
    struct ext_inode nodes[3];
    struct ext_free_inode i4;
    unsigned char unused1[14*64];
    struct ext_free_inode i19;
    unsigned char unused2[13*64];
    union { struct record entries[5]; unsigned char pad[1024]; } root;
    char direct[1024];
    unsigned long single[256];
    char at9[1024];
    unsigned long doubly[256], level2[256];
    char at265[1024];
    unsigned long triply[256], level3[256], middle[256];
    char at65801[1024];
    char link[1024];
    struct ext_free_block b16;
    unsigned char unused3[8*1024];
    struct ext_free_block b25;
    unsigned char unused4[6*1024];
};
_Static_assert(sizeof(struct media)==32768,"fixture length");
_Static_assert(__builtin_offsetof(struct media,root)==4096,"data start");
__attribute__((section(".disk"),used)) const struct media example = {
    .super.sb={.s_ninodes=32,.s_nzones=32,.s_firstfreeblock=16,.s_freeblockscount=16,
        .s_firstfreeinode=4,.s_freeinodescount=29,.s_firstdatazone=4,.s_log_zone_size=0,
        .s_max_size=0x7fffffff,.s_magic=EXT_SUPER_MAGIC},
    .nodes={
        {.i_mode=040755,.i_size=80,.i_nlinks=2,.i_zone={4}},
        {.i_mode=0100644,.i_uid=42,.i_size=65801*1024+6,.i_time=700000000,.i_nlinks=2,
            .i_zone={[0]=5,[9]=6,[10]=8,[11]=11}},
        {.i_mode=0120777,.i_size=5,.i_nlinks=1,.i_zone={15}}
    },
    .i4={14,{5,6,7,8,9,10,11,12,13,14,15,16,17,18},19},
    .i19={13,{20,21,22,23,24,25,26,27,28,29,30,31,32},0},
    .root.entries={{1,16,1,"."},{1,16,2,".."},{2,16,5,"proof"},{2,16,5,"alias"},{3,16,4,"link"}},
    .direct="direct",.single={7},.at9="single",.doubly={9},.level2={10},.at265="double",
    .triply={12},.level3={13},.middle={14},.at65801="triple",.link="proof",
    .b16={8,{17,18,19,20,21,22,23,24},25},.b25={6,{26,27,28,29,30,31},0}
};
