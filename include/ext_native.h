/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef IFS_EXT_NATIVE_H
#define IFS_EXT_NATIVE_H
#include <infiltratr/filesystem_module_v2.h>
#include <ext_format.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Counts in 1024-byte blocks, as in the Linux EXT statfs operation. */
typedef struct {
    uint32_t type, block_bytes, name_max;
    uint32_t blocks, free_blocks, available_blocks, inodes, free_inodes;
} IfsExtStatfs;

/* Decoded fields in host byte order, including the twelve zone words. */
typedef struct {
    uint32_t number, mode, uid, gid, link_count, size, time_seconds, zone[12];
} IfsExtInode;

#define IFS_EXT_NATIVE_TAG UINT32_C(0x137d0001)
typedef struct {
    IfsFsMetadataOpsV2 common;
    uint32_t tag, version;
    int (*statfs)(void *volume, IfsExtStatfs *out);
    /* Inspect symbolic links themselves. Block zero denotes a sparse hole. */
    int (*inode)(void *volume, const char *path, IfsExtInode *out);
    int (*bmap)(void *volume, const char *path, uint32_t logical, uint32_t *physical);
    /* Pass free block numbers with flags=0 or NULL and count=0 with
     * IFS_EXT_TEST_BLOCKS to scan the mounted medium. */
    int (*reserve_bad_blocks)(void *volume, const uint32_t *blocks, uint32_t count,
                              uint32_t flags, uint32_t *added);
} IfsExtNativeV2;

static inline const IfsExtNativeV2 *ifs_ext_native_v2(const IfsFsModuleApiV2 *api)
{
    const IfsFsGroupHeaderV2 *g;
    const IfsExtNativeV2 *native;
    if (!api || api->abi_version!=IFS_FS_COMMON_ABI_V2 ||
        api->structure_bytes<sizeof(*api) || !ifs_fs_format_id_equal(api->format_id,"ext"))
        return NULL;
    g=ifs_fs_group_v2(api,IFS_FS_GROUP_METADATA);
    if (!g || g->structure_bytes<sizeof(IfsExtNativeV2) ||
        !ifs_fs_group_v2_callbacks_valid(g)) return NULL;
    native=(const IfsExtNativeV2 *)(const void *)g;
    if (native->tag!=IFS_EXT_NATIVE_TAG || native->version!=1 ||
        !native->statfs || !native->inode || !native->bmap || !native->reserve_bad_blocks)
        return NULL;
    return native;
}
#ifdef __cplusplus
}
#endif
#endif
