# Linux EXT disk and implementation reference

This reference covers the linked-list format in the Linux i386 definitions and the 0a12 utilities dated 1 January 1993. The evidence is in [SOURCES](SOURCES). The filesystem name accepted by Linux is `ext`. In this document a block is 1,024 bytes. Disk integers are unsigned and little-endian. Block numbers start at zero. Inode numbers start at one. Count bytes in names, including non-ASCII names.

## 1. Recognition and geometry

Block 0 belongs to the boot area. Leave its bytes intact when formatting. Block 1 starts at absolute byte 1,024. Read the following fields relative to its start.

| Offset | Bytes | Field | Interpretation |
| ---: | ---: | --- | --- |
| 0 | 4 | s_ninodes | Total inode slots, including root and any reserved inode |
| 4 | 4 | s_nzones | Total blocks, including metadata |
| 8 | 4 | s_firstfreeblock | Current free-block header, or zero |
| 12 | 4 | s_freeblockscount | Free block count, including all free headers |
| 16 | 4 | s_firstfreeinode | Current free-inode header, or zero |
| 20 | 4 | s_freeinodescount | Free inode count, including all free headers |
| 24 | 4 | s_firstdatazone | First legal data block |
| 28 | 4 | s_log_zone_size | Zero for the Linux 1 KB implementation |
| 32 | 4 | s_max_size | The 0a12 formatter writes 2,147,483,647 |
| 36 | 20 | s_reserved1 to s_reserved5 | Five reserved words, initialised to zero |
| 56 | 2 | s_magic | 0x137D, bytes 7D 13 at absolute offset 1,080 |

Check that the declared volume fits the host lease, that the inode table ends before the first data block, and that all list identifiers are in range. Use 64-bit arithmetic for products and additions, even on a 32-bit target. A normal probe is a geometry and signature test. A writable mount also verifies the namespace and data ownership. The read-only path validates the lists and root immediately, then checks individual objects on access. A complete check is available on either mount.

The format ceiling is 4,294,967,295 blocks or 4,398,046,510,080 bytes. The last legal block number at that geometry is 4,294,967,294. Early Linux device and offset limits can be lower. The [streaming validator](../tests/geometry.cpp) exercises the formatter at the field limit without storing a physical volume of that size.

## 2. Inode table

The inode table starts at block 2. For inode N the byte offset is `2048 + (N - 1) * 64`. Each block holds sixteen inodes. The free-inode list determines whether a slot is free. Stale inode bytes may remain in free slots.

| Offset | Bytes | Field | Interpretation |
| ---: | ---: | --- | --- |
| 0 | 2 | i_mode | File type plus permission and special mode bits |
| 2 | 2 | i_uid | Owner ID |
| 4 | 4 | i_size | Length in bytes |
| 8 | 4 | i_time | Whole seconds since the Unix epoch |
| 12 | 2 | i_gid | Group ID |
| 14 | 2 | i_nlinks | Directory reference count |
| 16 | 48 | i_zone | Twelve 32-bit words |

The high mode bits in octal select FIFO (0010000), character device (0020000), directory (0040000), block device (0060000), regular file (0100000), symbolic link (0120000) or socket (0140000). Preserve the lower 12 bits on metadata round trips. The historical device number occupies the low 16 bits of zone 0. The major number is the high byte and the minor number the low byte. Common V2 exposes that value through `system.device`. Special entries have no regular payload.

Linux reads the one stored time into its in-memory times and writes the modification time back. Only that time can persist independently. The provider accepts whole seconds through the modification-time field. The host supplies owner and group policy. Creation under a set-group-ID directory inherits its group, and child directories inherit the bit.

Inode 1 is root. The 0a12 formatter reserves inode 2 with zero mode and zero links, even with an empty bad list. Its length is the number of bad blocks times 1,024. A populated bad inode uses ordinary block addressing. Its leaf numbers designate unusable blocks. Read the pointer blocks and skip the leaves. Earlier media can use inode 2 as an ordinary file. A live file in that slot takes precedence, and adding bad blocks requires a reserved inode.

## 3. Block mapping

Divide a byte offset by 1,024 to obtain its logical block L. The remainder is the offset within the block. Each indirect block holds 256 little-endian block numbers.

| L starts at | Inode word | Pointer indices |
| ---: | --- | --- |
| 0 | 0 to 8 | Direct word L while L is less than 9 |
| 9 | 9 | L minus 9 |
| 265 | 10 | For X = L minus 265, use X shifted right by 8, then X masked with 255 |
| 65,801 | 11 | For X = L minus 65,801, use its three bytes from high to low |

A zero pointer anywhere along the path represents a hole in a regular file. A read yields zeros. A write allocates only the missing path and initialises new blocks to zero. Truncation releases unused subtrees and clears the tail of the retained block so a later extension cannot expose old data. Directories and link targets require real storage.

The tree has 16,843,017 leaf positions. The 0a12 README describes approximately 16 GB of tree capacity. The original i386 inode has a 32-bit length, and the actual `mkefs.c` sets the signed file limit to 2,147,483,647 bytes. This implementation enforces that limit for writes and truncation. The last accessible byte of a maximum file is at 2,147,483,646. The Linux test reads the final six bytes of that file. No extension stores high length bits in reserved fields.

## 4. Linked allocation stacks

Each free-list header occupies one free object. A block header contains a 32-bit count at 0, up to 254 free block numbers starting at 4 and a next-header number at 1,020. A free inode uses the same scheme with 14 entries and a next-header number at 60. Zero terminates the chain. Unused array words are irrelevant. Every header and active array entry contributes exactly one to its free count.

To allocate, pop the last active array entry. When the array is empty, allocate the header itself and advance the head. Clear the returned object. To free, push the identifier into the current array. If there is no space or no head, initialise the returned object as a new empty header pointing at the previous head. Update both the head and total in the superblock. A duplicate identifier, out-of-range entry or cycle makes the list unsafe to use.

In-memory bit sets record membership during a mount. The persistent format contains only the original linked structures. Ownership checking also counts pointer blocks and the bad inode. Two hard links to one inode share one tree. Two distinct inodes claiming the same block are an error.

## 5. Directories and links

Each directory record starts with a 32-bit inode number, 16-bit record length and 16-bit name length. The following bytes hold the name. Round `8 + name_bytes` up to a multiple of eight. A record can have extra space and cannot cross a block boundary. An inode of zero means unused. Use the record length to step to the next record. The last block ends at the directory length.

A new directory is 32 bytes long. At byte 0 the 16-byte dot entry names the directory itself. At byte 16 the 16-byte dot-dot entry names its parent. Both identify inode 1 in root. A new directory starts with two references. The parent's count also increases by one. Moving a directory between parents updates dot-dot and both counts. Replacement requires an empty directory of the appropriate type. A directory cannot move beneath itself.

For insertion, reuse an unused slot large enough for the aligned entry, splitting it when the remainder can hold another entry. If append would straddle a block, fill its tail with an unused record and append in the next block. Merge adjacent unused records on removal. Names are compared byte for byte. Embedded zero and slash cannot be name bytes. The maximum component length is 255 bytes. The provider bounds the complete working path at 4,095 bytes.

A symbolic link stores a target of 1 through 1,023 bytes and a trailing zero. Its size excludes the terminator. Relative targets start in the containing directory. Absolute targets restart at root. This provider permits six traversals per lookup. Hard links add references to the same non-directory inode. The historical link operation refuses an additional reference when the previous count exceeds 32,000. An open regular file survives the removal of its last name until its final handle closes.

## 6. Formatting a volume

Use variant 1 or the default 0. The volume must consist of whole blocks and whole host sectors. The minimum is ten blocks. The default density is one inode per 4,096 bytes. For the 0a12 layout, divide the volume length by the requested bytes per inode. If the remainder of that count modulo 8,192 exceeds 8,188, subtract five. If the resulting remainder is below ten, subtract twenty when this would leave a positive count. Round up to a multiple of sixteen. The provider avoids the historical unsigned underflow on tiny media.

The first data block is `2 + inode_count / 16`. Select the first usable block for root, then good blocks for any bad-inode pointers. Exclude the boot area, superblock, inode table, allocated blocks and all unusable blocks before building the free lists. Walk the remaining IDs from high to low. Start each group with a header and place the following IDs in its array. The last, lowest group becomes the first head.

For example, a 16 MB image with default density and no bad blocks has 16,384 blocks, 4,096 inodes, 256 inode-table blocks and its root at block 258. Initially 16,125 data blocks and 4,094 inode slots are free. Block 318 heads the block list and inode 16 heads the inode list. The first ordinary allocation returns block 259 or inode 3 respectively.

The optional [format buffer](../include/ext_format.h) contains a native-order header followed by the specified number of 32-bit bad block IDs. Use `options_format_id="ext"`. A read scan is selected with `IFS_EXT_TEST_BLOCKS` in place of an explicit list. A sector failure excludes every block sharing that logical sector. Damage to fixed metadata aborts formatting. The formatter validates settings, invalidates the signature and flushes, writes and flushes the structures, then publishes and flushes the superblock. Formatting replaces the filesystem and does not erase free payload space.

## 7. Integrity and recovery

The caller must hold an exclusive storage lease for a writable mount. Each change stages old and new block images in host memory. The provider sends the superblock last and waits for the host flush. On an I/O failure it attempts to restore the old images, including a partially written block. A failed rollback prevents further ordinary access through that mount. A sudden power loss is outside this guarantee. The disk has no journal.

A check re-reads the lists and validates data ownership, directory references, dot entries, parent paths, duplicate names, symbolic links and counts. A scrub also reads allocated payloads. Both skip known bad leaves. Repair corrects determinable link counts and superblock totals only after ownership is established. To reconstruct damaged lists, pass `IfsExtRecoveryOptions` with `IFS_EXT_REBUILD_FREE_LISTS` to mount. This builds candidate membership from the inode table and the reachable trees without changing media. Normal writes remain blocked. A separate call to `volume.repair` writes new lists. Close the volume and clear the options for an ordinary remount.

The provider refuses ambiguous ownership, disconnected typed inodes, invalid directory topology and unreadable live data during operations that require those bytes. It never chooses which copy of a conflicting file to keep. A stale typed inode in a free slot can prevent reconstruction when the list itself is lost. This conservative boundary also applies to bad-block retirement. Only free blocks can be newly retired. The existing bad-inode tree and all live data remain allocated.

The [native extension](../include/ext_native.h) exposes inode fields, physical block mapping, statfs counts and bad-block maintenance through `ifs_ext_native_v2(api)`. Its first member is the standard metadata group. Existing hosts can continue using the Common V2 prefix. The allocation map classifies metadata and bad leaves as reserved. The extent map reports file data and holes. Neither changes the native linked-list layout.
