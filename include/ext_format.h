/* SPDX-License-Identifier: GPL-3.0-or-later
 * Optional EXT formatter settings in the Common V2 options byte buffer.
 * All values are native uint32_t. Append bad_block_count block numbers
 * immediately after this structure. Block numbers are zero-based 1 KB units.
 * These settings are never stored as a structure on media.
 */
#ifndef IFS_EXT_FORMAT_H
#define IFS_EXT_FORMAT_H
#include <stdint.h>
#define IFS_EXT_TEST_BLOCKS 1u
typedef struct {
    uint32_t structure_bytes;
    uint32_t flags;
    uint32_t bytes_per_inode; /* 0 selects the historical default of 4096 */
    uint32_t bad_block_count;
} IfsExtFormatOptions;
#endif
