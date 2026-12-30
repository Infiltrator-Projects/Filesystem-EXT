# Linux EXT implementation handbook

An offline engineering reference for the first Linux Extended File System, also known as EXT1. The target is little-endian i386 EXT with linked free lists, the 0a12 utility layout and the Infiltrator Projects C++20 provider.

[Illustrated edition with attached source](../docs/EXT.pdf) · [Source register](SOURCES) · [Historical checksums](SOURCES.sha256) · [Test laboratory](../tests/README.md)

| Part | Chapters |
| --- | --- |
| Origins and disk structures | [01 How to use this book](#01-how-to-use-this-book) · [02 A short history of EXT](#02-a-short-history-of-ext) · [03 Which EXT is on the disk?](#03-which-ext-is-on-the-disk) · [04 Arithmetic and bounded access](#04-arithmetic-and-bounded-access) · [05 Sector I/O and the boot area](#05-sector-io-and-the-boot-area) · [06 Superblock field atlas](#06-superblock-field-atlas) · [07 Recognition, admission and limits](#07-recognition-admission-and-limits) · [08 Inode location and field atlas](#08-inode-location-and-field-atlas) |
| Objects, mapping and I/O | [09 Types, device numbers and slot 2](#09-types-device-numbers-and-slot-2) · [10 Credentials, modes and the single clock](#10-credentials-modes-and-the-single-clock) · [11 The block address tree](#11-the-block-address-tree) · [12 Mapping by hand and counting cost](#12-mapping-by-hand-and-counting-cost) · [13 Reading data and representing holes](#13-reading-data-and-representing-holes) · [14 Writing and extending a file](#14-writing-and-extending-a-file) · [15 Truncate, release and regrowth](#15-truncate-release-and-regrowth) · [16 Two stacks inside free space](#16-two-stacks-inside-free-space) |
| Allocation and directories | [17 Taking, returning and rebuilding objects](#17-taking-returning-and-rebuilding-objects) · [18 Bad blocks and the older named file](#18-bad-blocks-and-the-older-named-file) · [19 Choosing formatter geometry](#19-choosing-formatter-geometry) · [20 Constructing a fresh volume](#20-constructing-a-fresh-volume) · [21 A 16 MB format, twice](#21-a-16-mb-format-twice) · [22 Directory records and byte names](#22-directory-records-and-byte-names) · [23 Lookup, iteration and cursor recovery](#23-lookup-iteration-and-cursor-recovery) · [24 Insertion, splitting and coalescing](#24-insertion-splitting-and-coalescing) |
| Namespace and operating system | [25 Walking a pathname](#25-walking-a-pathname) · [26 Symbolic links and path substitution](#26-symbolic-links-and-path-substitution) · [27 Creating files, directories and special nodes](#27-creating-files-directories-and-special-nodes) · [28 Hard links, unlink and final release](#28-hard-links-unlink-and-final-release) · [29 Rename and replacement](#29-rename-and-replacement) · [30 File handles and open flags](#30-file-handles-and-open-flags) · [31 The historical Linux driver](#31-the-historical-linux-driver) · [32 The Common V2 boundary](#32-the-common-v2-boundary) |
| Durability and the specimen | [33 Mount, repair state and unmount](#33-mount-repair-state-and-unmount) · [34 Concurrency, cache identity and memory](#34-concurrency-cache-identity-and-memory) · [35 Staging, publication and rollback](#35-staging-publication-and-rollback) · [36 Synchronisation and interrupted writes](#36-synchronisation-and-interrupted-writes) · [37 A complete 16 KB disk](#37-a-complete-16-kb-disk) · [38 Specimen writer A, byte primitives](#38-specimen-writer-a-byte-primitives) · [39 Specimen writer B, the metadata](#39-specimen-writer-b-the-metadata) · [40 Specimen writer C, the payload](#40-specimen-writer-c-the-payload) |
| Diagnosis and recovery | [41 Decode the specimen without running it](#41-decode-the-specimen-without-running-it) · [42 A replacement, byte for byte](#42-a-replacement-byte-for-byte) · [43 Faults with exact expected outcomes](#43-faults-with-exact-expected-outcomes) · [44 A second image across four kernels](#44-a-second-image-across-four-kernels) · [45 Checking ownership independently](#45-checking-ownership-independently) · [46 Proving reachability and link totals](#46-proving-reachability-and-link-totals) · [47 Recovering both lost stacks](#47-recovering-both-lost-stacks) · [48 Retiring additional bad blocks](#48-retiring-additional-bad-blocks) |
| Integration and reference | [49 Reporting space, extents and metadata](#49-reporting-space-extents-and-metadata) · [50 Status codes and caller decisions](#50-status-codes-and-caller-decisions) · [51 A build sequence from first principles](#51-a-build-sequence-from-first-principles) · [52 Offline build and test laboratory](#52-offline-build-and-test-laboratory) · [53 Historical tools and the guest exchange](#53-historical-tools-and-the-guest-exchange) · [54 Source register and reading paths](#54-source-register-and-reading-paths) · [55 Glossary and notation](#55-glossary-and-notation) · [56 Subject index](#56-subject-index) |

## 01 How to use this book

Start with a question. Given a raw image, can you find a file named `/d/also`, read its last byte and prove that no other file owns its blocks? Given a blank device, can you write an image that an independent reader will accept? Chapters 37 to 41 answer both questions on a 16 KB disk. The rest of this book generalises the procedure to arbitrary valid image sizes, sparse files, directories, links, special files, maintenance and failures.

### Three kinds of evidence

| Mark in the text | Authority and scope |
| --- | --- |
| Disk | Bytes required to exchange a volume. An unqualified block is 1,024 bytes. All addresses are relative to the start of EXT. |
| Linux | Behaviour of the original kernel driver. Use Linux 1.2.13 unless a version is named. Generic VFS code supplies part of the behaviour seen by a process. |
| Provider | Policy and results of the C++20 implementation supplied here. Its host contract is Common V2. The contract supplies no EXT algorithms. |

### Work from a disconnected machine

The printed chapters specify the structures and operations. The electronic edition additionally carries `EXT-offline.zip` in the PDF attachments panel. Save it locally or use the commands below with Poppler and unzip. The repository already contains the same implementation, headers and test inputs. Use either copy. Paths in this book start at the extracted project root.

```sh
pdfdetach -savefile EXT-offline.zip -o EXT-offline.zip EXT.pdf
unzip EXT-offline.zip -d ext-work
cd ext-work
sha256sum --strict -c OFFLINE.sha256
make -j2 test
bash tests/handbook.sh
```

The archive is source material. Supply a local Linux x86-64 toolchain as described in chapter 52. No package server, kernel checkout or network connection is needed for those commands. The optional historical guest experiment has additional prerequisites. For an independent implementation, work through the examples before comparing your design with `cpp20/`. Never run a repair experiment on the only copy of an image.

## 02 A short history of EXT

Early Linux shared the Minix disk format. A 16-bit zone number with 1 KB zones bounded the addressable space at about 64 MB. A 14-byte name limit made even ordinary source trees awkward to move between systems. The virtual filesystem layer, or VFS, allowed a pathname operation to select a filesystem through a table of functions. A different on-disk structure could now serve the same application calls.

Rémy Card's Extended File System was implemented in April 1992 and entered Linux 0.96c. Its lineage is unusually easy to follow. Read the notices at the start of `0.96c/fs/ext/namei.c` and `freelists.c` under `reference/`. They credit the preceding Minix work by Linus Torvalds. Card's utility README also credits Wayne Davison's work on the tools. The device-specific code and the choice between a bitmap and free lists show a filesystem still being developed.

### What changed in practice

A name acquired an explicit length. A directory could pack many short names into a block and still accept a 255-byte name. Four-byte zone numbers and a third level of indirection gave the address tree room to grow. Storing the allocator inside free objects avoided dedicated persistent bitmaps. This bought capacity at a cost. The next allocation depends on the history of frees, and reconstructing membership requires visiting list headers.

A January 1993 snapshot of the utilities, release 0a12, records these trade-offs while EXT was still in use. The authors of the successor describe fragmentation and the single stored time among the limitations. EXT2 introduced a different layout with locality groups and allocation bitmaps. The two drivers coexisted. The original driver remains visible in Linux 2.0 and was removed in 2.1.21.

The Linux mount type is `ext`. EXT1 is a convenient retrospective name. An EXT2 formatter, checker or driver does not become an EXT implementation by changing a magic number. Chapter 54 identifies the archived primary sources, the designers' retrospective and the Linux manual that dates removal.

## 03 Which EXT is on the disk?

Use the linked-list configuration in the supplied i386 headers. It places the magic at byte 56 of the superblock and stores two free-list heads and two counts. This combination distinguishes the working profile. The original C types describe a compiler environment in which an unsigned long is four bytes. A modern LP64 build silently changes offsets if it writes those structures as native memory.

| Witness | What it establishes |
| --- | --- |
| Linux 0.96c | The header defines EXTFS_FREELIST. EXTFS_BITMAP is commented out. Both implementations are present behind preprocessor guards. The early directory code already aligns records to eight bytes. |
| efsprogs 0a12 | A concrete formatter and checker. Inode 2 is reserved for bad zones. The default density is 4,096 bytes per inode. |
| 0.99.12 port | The complete EXT driver used in the emulated Linux exchange, archived before its test-only compiler adjustment. |
| Linux 1.2.13 | A reference for allocation, inode lifetime, buffered I/O, pathname operations, link handling and synchronisation. |
| Linux 2.0 | The linked-list fields survive. Read its own directory and file callback signatures when targeting that VFS. |

### A tempting wrong turn

In the alternative 0.96c bitmap declaration, the four words at offsets 8 through 23 are replaced by two map-length words. Later fields move eight bytes earlier. That changes the magic offset to 48 and shifts the inode table behind the maps. The constants for eight map slots do not allocate space on a normal linked-list volume. Never infer that two bitmaps follow the superblock from those constants.

None of the four selected headers identifies a recorded kernel release or a general feature negotiation field. The same ordinary image can be understood by several generations. Report the detected layout and the observed conventions, including use of slot 2. Avoid assigning an exact date or creator to an image from its magic alone.

## 04 Arithmetic and bounded access

Write the byte decoder first. Let `B` be 1,024, `Z` the number of blocks, `N` the number of inode slots and `F` the first data block. Use nonnegative 64-bit intermediates for addresses, capacities, interval ends and allocation sizes. Narrow only after a range check. In formulas below division of nonnegative integers rounds down. KB, MB, GB and TB use powers of 1,024.

```text
u16(p) = unsigned_byte(p) + 256 * unsigned_byte(p+1)
u32(p) = u16(p) + 65536 * u16(p+2)
store(p,x,n):
    for j in 0 .. n-1:
        byte[p+j] = (x >> (8*j)) & 255
ceil_div(x,d) = x/d + (x%d != 0)      with d > 0
fits(p,n,limit) = p <= limit and n <= limit-p
```

These functions describe bytes, including when the CPU requires alignment. Convert to unsigned before a left shift. Do not read past the buffer to load a convenient machine word. To encode signed-looking values such as a high mode bit, keep the original unsigned width. The four bytes `ff ff ff 7f` give 2,147,483,647. The pair `a4 81` gives octal 0100644.

### Keep the address spaces distinct

A partition starts at host offset P. A filesystem block b starts at relative byte `b*B`. A host providing a volume slice has already subtracted P. Only the code owning the whole device adds P. A file byte x first selects logical block `x/B`. Map it through the inode before using `x%B` in the returned physical block.

For a whole-device example, put P at 1,048,576. The signature is at 1,049,656. Inode 17 is at 1,051,648. Neither location depends on the host reporting sectors of 512 or 4,096 bytes. In a sliced callback the same requests start at 1,080 and 3,072. Reject a failed read before interpreting its destination. A failed read cannot establish a sparse hole.

## 05 Sector I/O and the boot area

The first 1,024 bytes are outside the allocator. Preserve them even when there is no known boot program. Block 1 holds the superblock. Everything from block 2 up to F is reserved for the inode table and any gap. File content, directory data, pointer blocks, bad leaves and free-block headers share the remaining pool.

### Adapting byte requests to sectors

Let L be the logical sector size and T the maximum transfer. Require a power-of-two L from 512 through 65,536 and T at least L for the current interface. The physical sector size is a power-of-two multiple of L, at most 65,536. Use L for address alignment. A physical size is relevant to performance and possible write failure granularity.

```text
while bytes remain:
    base = offset - offset % L
    skip = offset - base
    take = min(remaining, L - skip)
    require fits(base, L, lease_length)
    if reading or skip != 0 or take != L:
        read exactly L bytes at base into temporary
    copy take bytes between caller and temporary[skip .. skip+take)
    if writing: write exactly L bytes at base
    advance caller, offset and completed by take
```

Coalesce whole aligned sectors up to the largest multiple of L within T. On a failed transfer the caller must treat the result as incomplete. A partial-sector write needs an exclusive read, modify and write sequence across all users of the sector.

### Example with 4,096-byte sectors

The boot area, superblock, first inode page and block 3 are all in sector zero. To change the first free-block head, read the sector, replace bytes 1,032 through 1,035 and write it back. If another change in the same operation edits the root inode, its bytes must survive the later superblock update. Use a shared sector overlay or read the latest sector before each partial update. A successful flush must cover every affected sector. Four separate 1 KB edits on this host do not create four independent units of durability.

## 06 Superblock field atlas

Read at least 58 bytes beginning at relative byte 1,024. All offsets below are decimal relative to that address. The first fourteen words are unsigned 32-bit values. The signature is an unsigned 16-bit value. The provider writes zero into the remaining space on a fresh format.

| Offset | Bytes | Linux field | Value or interpretation |
| --- | --- | --- | --- |
| 0 | 4 | s_ninodes | N, all inode slots including root |
| 4 | 4 | s_nzones | Z, all blocks including fixed areas |
| 8 | 4 | s_firstfreeblock | Block number of first header, zero if empty |
| 12 | 4 | s_freeblockscount | Free blocks including their headers |
| 16 | 4 | s_firstfreeinode | Inode number of first header, zero if empty |
| 20 | 4 | s_freeinodescount | Free slots including their headers |
| 24 | 4 | s_firstdatazone | F, lower bound for all pool blocks |
| 28 | 4 | s_log_zone_size | Zero. One zone per 1 KB block |
| 32 | 4 | s_max_size | Formatter value 0x7fffffff |
| 36 | 4 | s_reserved1 | Initialise to zero |
| 40 | 4 | s_reserved2 | Initialise to zero |
| 44 | 4 | s_reserved3 | Initialise to zero |
| 48 | 4 | s_reserved4 | Initialise to zero |
| 52 | 4 | s_reserved5 | Initialise to zero |
| 56 | 2 | s_magic | 0x137D, bytes 7D 13 |
| 58 | 966 | Unassigned | Includes any C alignment padding |

### Updating an existing superblock

Preserve the original block and replace the four allocator words at offsets 8, 12, 16 and 20. Both Linux `ext_write_super` and the provider operate on these values. A larger in-memory superblock can contain locks, device pointers and cached buffers. None of them is serialised here. There is no mandatory second superblock, journal sequence, UUID, label, checksum, mount counter or clean flag to update.

## 07 Recognition, admission and limits

A probe answers a narrower question than a mount. Verify the host and slice, read block 1, then compare bytes at 1,080. A different magic is a negative match. A recognised magic with unsupported zone shift calls for an unsupported result. A recognised layout with impossible arithmetic is damaged. Keep transport errors separate from all three cases.

```text
require 1 <= N < 4294967295                 provider range
require 2 + ceil_div(N,16) <= F < Z
require Z*1024 <= lease_length
require block_head == 0 or F <= block_head < Z
require inode_head == 0 or 2 <= inode_head <= N
strict: free_blocks <= Z-F and free_inodes < N
strict: each head is zero exactly when its total is zero
```

The strict tests match probe and ordinary read-only admission. The writable checker can derive totals from well-formed lists. Explicit reconstruction can also bypass damaged heads. Neither route relaxes the fixed geometry. Chapter 33 gives the full decision procedure. A larger host slice is allowed. Reserve its tail beyond the last declared block.

### Four independent limits

| Constraint | Consequence |
| --- | --- |
| Unsigned count Z | At most 4,294,967,295 blocks, or 4,398,046,510,080 bytes. Highest block ID 4,294,967,294. |
| Tree shape | 16,843,017 data positions, or 17,247,249,408 bytes before considering size fields. |
| Unsigned inode length | Four bytes describe at most 4,294,967,295 bytes. No high word exists. |
| 0a12 writer profile | 2,147,483,647 bytes. The final file byte has index 2,147,483,646. |

The 1993 README quotes rounded structural capacities. Actual kernel offsets, driver caches, device interfaces and signed arithmetic can impose much lower limits. A streaming formatter exercises the arithmetic. Historical device support requires a separate test. Record the advertised `s_max_size` when reading. This provider uses a fixed signed ceiling on writes and truncate even if that word differs.

## 08 Inode location and field atlas

Inodes are one-based. Subtract one only after checking the range 1 through N. Sixteen slots fit exactly in a block. An inode number identifies a slot for its present lifetime. This format has no persistent generation counter to distinguish a later reuse of the same number.

```text
k = inode_number - 1
block = 2 + k/16
slot = k%16
relative_byte = block*1024 + slot*64 = 2048 + 64*k
```

| Offset | Bytes | Field | Meaning |
| --- | --- | --- | --- |
| 0 | 2 | i_mode | Type, special mode and permission bits |
| 2 | 2 | i_uid | User ID, 0 through 65,535 |
| 4 | 4 | i_size | Length in bytes, including holes |
| 8 | 4 | i_time | Single persisted seconds field |
| 12 | 2 | i_gid | Group ID, 0 through 65,535 |
| 14 | 2 | i_nlinks | Number of directory references |
| 16 | 36 | i_zone[0..8] | Direct words for data-bearing inodes |
| 52 | 4 | i_zone[9] | Single-indirect root |
| 56 | 4 | i_zone[10] | Double-indirect root |
| 60 | 4 | i_zone[11] | Triple-indirect root |

Inode 1 occupies 2,048 through 2,111. Inode 2 begins at 2,112. Inode 16 begins at 3,008 and its final word at 3,068. Slot 17 starts exactly at block 3 if it exists. In a one-page table with only 16 slots, that same address may already be directory data. Never use physical readability to infer a valid inode number.

Determine free membership before decoding a slot. A free header overlays the entire slot with a different record. An ordinary free member can contain a stale mode or old addresses. Interpret device words, the special zero-mode bad inode and ordinary file pointers by type as described in the next chapters. Preserve neighbouring slots when writing a single inode.

## 09 Types, device numbers and slot 2

Mask `i_mode` with octal 0170000. The low twelve bits survive mode changes unless the caller sets them explicitly. A complete mode is shown in the middle column. These are provider creation defaults. Linux creation also depends on credentials, requested mode and the process mask.

| Type mask | Default | Interpretation |
| --- | --- | --- |
| 0010000 | 0010644 | FIFO. Pipe buffers are transient. |
| 0020000 | 0020600 | Character device. Decode zone word 0 as a device. |
| 0040000 | 0040755 | Directory. Parse records through its length. |
| 0060000 | 0060600 | Block device. Device number has the same encoding. |
| 0100000 | 0100644 | Regular file. Missing pointers designate holes. |
| 0120000 | 0120777 | Symbolic link. One block contains the target. |
| 0140000 | 0140755 | Socket node. No persistent stream or endpoint state. |

For devices encode `(major << 8) + minor` with each component from 0 to 255. Major 8, minor 17 gives 0x0811. Write `11 08 00 00` at byte 16 of the inode. Never follow 2,065 as a block address. The host supplies device operations and any live IPC objects. A directory entry alone cannot re-create an open socket connection.

### The two meanings of inode 2

First consult the inode free list. A listed slot is free. Otherwise read its mode and link count. In the 0a12 convention both are zero for a reserved bad-block inode. Even an empty one is allocated and has no parent or name. A typed inode in slot 2 can instead be a normal object. The 32 KB laboratory image uses that case. Apply ordinary reachability and reference rules and disable bad-block maintenance on that volume.

A zero type elsewhere cannot identify a live ordinary inode. Reject unsupported type codes. The provider refuses a directory reference to a reserved bad inode, even if the slot looks empty. Never convert a typed slot 2 into a bad list during mount.

## 10 Credentials, modes and the single clock

For discretionary access, the three permission triplets represent owner, group and others. Read is 4, write is 2 and execute or directory search is 1. The remaining bits are set-user-ID 04000, set-group-ID 02000 and sticky 01000. A file with mode 0100640 grants the owner read and write, the group read, and others no access.

### Linux 1.2.13 policy

Look up the caller's filesystem user ID first. If it matches, select `(mode >> 6) & 7`. Otherwise use `(mode >> 3) & 7` for a matching group, including supplementary groups, and `mode & 7` for the rest. Require every requested bit. The generic `permission` path includes filesystem overrides, immutable checks and a privileged exception. Apply search permission while descending. Require write and search on the parent for entry changes. Check both parents for rename.

In a sticky directory, deletion also requires privilege, ownership of the directory or ownership of the victim. Replacement can require two such checks. New ordinary permissions are limited by the creation mask. A request for 0666 under 0027 leaves 0640. Linux initialises owner from fsuid, group from fsgid unless the parent has set-group-ID. A child directory then inherits that bit as well as the group.

### What can be stored

The provider delegates identity and enforcement to its host. New owner and group default to zero, with group inheritance as above. A host implementing creation policy must arrange the requested metadata and prevent competing access until it is set. Representable IDs end at 65,535.

Linux loads `i_time` into access, change and modification times and persists the modification time on writeback. A metadata-only change need not alter the stored value. The provider accepts a nonnegative multiple of one billion nanoseconds with a quotient through 0xffffffff. A supplied clock is rounded down to seconds and saturated. With no clock new times are zero and ordinary updates preserve the old time. Always retain raw seconds when importing a historical signed time. The disk has no timezone, subsecond field or independent birth time.

## 11 The block address tree

There are twelve zone words. Words 0 through 8 each identify one data block. Words 9, 10 and 11 begin trees one, two and three pointers deep. Each pointer block is a raw array of 256 little-endian four-byte numbers, with no header, count, level tag or checksum. The path used to reach the block tells you how to interpret it.

| Logical blocks inclusive | Root | First byte | Indices in traversal order |
| --- | --- | --- | --- |
| 0 to 8 | L | 0 | None |
| 9 to 264 | 9 | 9,216 | L minus 9 |
| 265 to 65,800 | 10 | 271,360 | High then low byte of L minus 265 |
| 65,801 to 16,843,016 | 11 | 67,380,224 | Three bytes of L minus 65,801, high first |

```text
path(L):
    require L < 16843017
    if L < 9: return (L, [])
    if L < 265: return (9, [L-9])
    if L < 65801:
        x = L-265
        return (10, [x/256, x%256])
    x = L-65801
    return (11, [x/65536, (x/256)%256, x%256])
```

The first double-indirect block follows nine direct data blocks and 256 single-indirect data blocks. The single pointer block itself consumes physical capacity but contributes no logical bytes. The same reasoning adds 65,536 positions before triple indirection.

To map a data byte, select its logical block, fetch the selected root word and process each index. If the current value is zero, stop with a hole. Otherwise require an allocated, readable, in-range pointer block. Fetch the next four bytes at `block*1024 + index*4`. Validate the final nonzero leaf before forwarding it to storage. Reading a bad-block list changes the final validation only, as explained in chapter 18.

## 12 Mapping by hand and counting cost

Index arithmetic is easiest to test at boundaries and at positions that use different numbers in each byte. All indices below are decimal, zero-based. A missing entry at any intermediate level covers all descendants of that entry.

| L | Zone | Index sequence | Use in a test |
| --- | --- | --- | --- |
| 8 | 8 | none | Last direct word |
| 9 | 9 | 0 | First pointer page |
| 264 | 9 | 255 | Last word at byte 1,020 |
| 265 | 10 | 0, 0 | First two-level read |
| 523 | 10 | 1, 2 | Detect swapped index bytes |
| 65,800 | 10 | 255, 255 | Last double leaf |
| 65,801 | 11 | 0, 0, 0 | First triple leaf |
| 131,852 | 11 | 1, 2, 3 | Every level selects a different word |
| 2,097,151 | 11 | 30, 254, 246 | Last block in the signed writer profile |

For L = 131,852 subtract 65,801 to get 66,051. Divide by 65,536 to get 1 with remainder 515, then by 256 to get 2 with remainder 3. Read the pointer at offset 4 of the top block, offset 8 of the middle block and offset 12 of the bottom block. The order of these selectors is independent of the little-endian encoding of each selected number.

### Physical cost

For a dense file of D data blocks, consume up to nine direct positions. Call the next up to 256 positions S, the following up to 65,536 Q, and the remainder R. Charge one page when S is positive. For Q positive charge `1 + ceil_div(Q,256)`. For R positive charge `1 + ceil_div(R,65536) + ceil_div(R,256)`. Add the data blocks themselves.

A dense 266-block file costs 269 blocks. A file containing only its logical block 265 costs three. The sizes can be identical. Count actual nonzero branches for sparse files.

### The last writable byte

On the fresh ordinary 16 MB disk of chapter 21, create an empty file and write Z at position 2,147,483,646. The first allocation is the triple root, block 259. Its word 30 points to 260. Word 254 of 260 points to 261. Word 246 of 261 points to 262. Byte 1,022 of block 262 holds Z. Free blocks fall to 16,121. Truncation to zero returns all four.

## 13 Reading data and representing holes

Work with half-open intervals. A request for n bytes at p covers `[p,p+n)`. If the operation promises exact transfer, require `p <= size` and `n <= size-p` before the first copy. A partial-read interface instead returns zero bytes at or beyond the end and clamps n to the available suffix. Neither case authorises reading residual bytes after the file.

```text
read_chunked(inode, p, n, out):
    while n != 0:
        within = p % 1024
        take = min(n,1024-within)
        b = map(inode,p/1024)
        if b == HOLE:
            require inode is a regular file
            zero out[0 .. take)
        else:
            copy exactly take bytes from b*1024+within
        advance out and p by take
        n -= take
```

Treat a failed pointer-block read, an invalid physical ID and an unallocated path as three different results. Propagate I/O errors. Reject a live reference into the free list. Only a valid zero path represents a hole. Directories, symbolic links and bad lists must supply the storage their contents require.

### A read crossing two boundaries

Suppose logical block 8 ends with `AB`, the single-indirect root is zero, and the caller asks for six bytes at 9,214. Return `41 42 00 00 00 00` if the file is long enough. Fetch no block for the four zeros. With file size 9,217 a handle returns three bytes. The exact path API rejects a six-byte request at that offset. A request entirely within a partial last block still ends at the inode size.

A cache can keep the current pointer pages and skip large zero subtrees. A missing double root represents 65,536 logical blocks. Clip a reported hole against the file end. Do not issue physical I/O at block zero. Chapter 49 uses the same distinction to produce extent maps without confusing a file hole with a free region of the device.

## 14 Writing and extending a file

Validate the file type, access mode, source and end position before allocation. The provider rejects a position greater than 0x7fffffff or a length greater than that ceiling minus the position. A zero-length request inside these bounds succeeds without changing length or time. The operation below uses a staged edit, described in chapter 35.

```text
writable_leaf(inode,L):
    (root,indices) = path(L)
    field = address of inode.zone[root] in editable state
    for each index in indices:
        if load(field) == 0: store(field,take_zeroed_block())
        page = editable_block(checked_allocated_id(load(field)))
        field = address of page[4*index]
    if load(field) == 0: store(field,take_zeroed_block())
    return editable_block(checked_allocated_id(load(field)))
```

Use stable references into the edit buffer or reacquire a locator after each allocation. A vector reallocation must never leave a pointer into freed storage. Every new pointer page is zero before publishing child IDs. Every new data block is zero before a partial write. Preserve all untouched bytes of an existing block.

When p exceeds the old length, clear the unused suffix of the old partial last block if it exists. Complete missing blocks in the gap remain holes. Split the write at each block boundary, copy each slice, then record the larger of the old size and the completed end. Set modification time, store all twelve zone words and commit. A failure to allocate the third pointer or the leaf must return earlier reservations to their original state.

### Two write contracts

Linux 1.2.13 `ext_file_write` starts an append at the inode size and advances the file position. It can return the number already copied if a later allocation fails. The provider offers positional writes and commits the requested range as one edit. A host implementing atomic append must serialise choosing the end with writing the bytes. A stat followed by a later write is insufficient when two callers append concurrently.

## 15 Truncate, release and regrowth

For new byte length s, keep `K = ceil_div(s,1024)` logical positions. Dropping a complete indirect tree also frees the pointer pages. Removing the last child of a partly retained tree can make a pointer page unnecessary even if part of its index range is still below K.

```text
prune(id,depth,start,K):
    if id == 0: return 0
    validate unique ownership of id
    if start + 256^depth <= K: return id
    if depth > 0:
        step = 256^(depth-1)
        page = editable_block(id)
        for j in 0 .. 255 where page.word[j] != 0:
            page.word[j] = prune(page.word[j],depth-1,start+j*step,K)
        if any child remains: return id
    give_block(id)
    return 0
```

Here ^ means exponentiation. Start with the nine direct words at depth 0 and their respective indices. Then call with (depth, start) pairs (1, 9), (2, 265), (3, 65801). Replace each parent word with the return value. Do not allocate a page to represent a zero result. Descent is bounded by three levels of indirection. Free descendants before an empty parent because writing a free header over a parent destroys the child addresses.

### Three useful cases

Reduce the chapter 37 file from 9,217 bytes to 1,025. Block 4 stays. Logical block 1 is still a hole. Release leaf 6, then pointer 5. The free count rises from seven to nine. Grow back to 9,217 and the old Z must read as zero. Reducing to one byte keeps its A. Reducing to zero also releases 4.

For a retained partial block, clear from `s%1024` to its end when shrinking. On growth, clear the suffix beginning at the previous length before exposing more bytes. Skip a nonexistent block. Growth alone never requires allocating data for the gap. A final unlink uses the same release procedure with K zero before giving back the inode slot.

## 16 Two stacks inside free space

An EXT free list is a chain of small stacks. A header is itself the last free object in its group. Each active array entry is a separate free object. Following a header's next word visits another group. This arrangement lets the administrator use the final free object without reserving a permanent list block.

| Property | Block list | Inode list |
| --- | --- | --- |
| Object address | id times 1,024 | 2,048 plus 64 times (id minus 1) |
| Count | 32 bits at 0 | 32 bits at 0 |
| Active word j, from zero | 4 plus 4j | 4 plus 4j |
| Array capacity | 254 | 14 |
| Last possible entry | Offset 1,016 | Offset 56 |
| Next header | Offset 1,020 | Offset 60 |
| Maximum free objects per group | 255 | 15 |

Only entries below count are meaningful. The next word is at a fixed offset, even if count is zero. A group with a zero count and a zero successor represents exactly one free object. A zero superblock head represents none. A full header with a successor is common. A partly filled header with a successor is equally valid.

### Validate without trusting a total

Allocate a zeroed membership set for the entire range. For every nonzero head, check its range and mark it exactly once before reading the record. Reject a count above capacity. Validate and mark each active member. Reject root as either an inode header or a member. Read the fixed next word and repeat. Use one set for headers and members of each kind so an entry that also appears as a later header is caught. A remaining-object budget gives an independent termination bound.

Sum one plus count for each visited header. Compare with the recorded total after traversal. A discrepancy alone may be repairable. A repeated ID, malformed count, unreadable record or out-of-range next value prevents treating the traversal as a reliable inventory. Unreferenced bytes in free members are neither a second list nor proof of ownership.

## 17 Taking, returning and rebuilding objects

Use the same two routines with the appropriate address function, capacity C, membership set, head H and total T. Execute them under one allocator lock or in an exclusive volume edit. A free bit of one means the object belongs to the stack. A zero bit alone does not entitle a caller to release an arbitrary object. It must own that object.

```text
take():
    if H == 0: require T == 0, then report no space
    require T > 0 and H is marked free
    r = editable_record(H)
    require r.count <= C
    if r.count > 0:
        r.count -= 1
        id = r.ids[r.count]
        r.ids[r.count] = 0
    else:
        id = H
        H = r.next
    require id in range, marked free, not root if an inode
    unmark id, decrement T, clear its record, return id

give(id):
    require owned id in range, unmarked, no longer referenced
    if H == 0 or record(H).count == C:
        clear record(id), set its next to H, set H to id
    else:
        append id at the old count, then increment count
        if an inode: clear record(id)
    mark id, increment T
```

For a head at inode 16 with 13 active entries numbered 15 down to 3, successive calls return 3 through 15. The fourteenth returns 16 and installs the successor. Conversely, returning a block to a full header makes that returned block the new head with zero entries. Its next allocation comes straight back out as the header.

For a canonical rebuild, start with H zero. Visit the proven free IDs in descending order and apply the group rule from give. Each new group begins with its highest ID and points to the previous group. Flush a completed record only when every active entry is known. If an inode record shares a page with live inodes, change only the selected slot. Chapter 47 discusses deriving the input set without any trustworthy list.

## 18 Bad blocks and the older named file

A 0a12 bad inode is a dense vector of unusable block numbers disguised as a file tree. Its length divided by 1,024 is the number of leaves. For k leaves require a length of exactly 1,024k, zero mode and links, and no directory entries. Read and validate the intermediate pages, which occupy good blocks. At leaf depth record the number and stop. Reading the payload to verify it would defeat the purpose.

### Building the vector

Mark all exclusions before selecting any good blocks. Deduplicate IDs, order them ascending for a fresh format and place the first nine in direct words. For each remaining level allocate a zeroed good pointer page only if entries remain. Fill child slots left to right, descending a level for each non-leaf slot. Write each completed child before its parent. Use the cost calculation in chapter 12. An empty reserved inode needs no pointer blocks and has no data. A vector of ten needs one good pointer block in addition to ten excluded leaves.

Reject repeated leaves, zero positions within the vector, overlap with the free list, a bad pointer page or a second owner. Keep one ownership set across ordinary and bad trees. The current writer limits the vector to 2,097,151 leaves by file length.

### The transitional convention

The `read_bad_zones` function in 0a12 `efsck.c` contains a special case. It sees an allocated regular inode 2 with exactly one link, reads the first root block and inspects the entry at byte 32. It requires inode 2, name length 10 and the bytes `.badblocks`. Its conversion path clears mode and link count and can clear that directory reference. Ordinary typed slot 2 without this pattern is a different case.

A typed file is handled as an ordinary object by this provider. It does not silently perform that historical conversion. When examining pre-0a12 media, flag the exact old pattern before attempting payload reads. Preserve the original and establish its provenance before choosing a conversion. A file name by itself is insufficient evidence to retire every block it contains.

## 19 Choosing formatter geometry

Set variant 1 or use provider default 0. Require no label, flags zero, a whole number of filesystem blocks and host logical sectors, and at least ten blocks. Reject a device containing more than 0xffffffff blocks. Do all planning before invalidating any existing signature.

The 0a12 density parameter is bytes per inode, not a request for an exact count. Its default is 4,096. The provider rejects ratios below 1,024 after applying the default. Match the two historical adjustments in order. The second uses the already adjusted count.

```text
r = requested_ratio if requested_ratio != 0 else 4096
require r >= 1024
c = volume_bytes / r
if c % 8192 > 8188: c -= 5
if c >= 20 and c % 8192 < 10: c -= 20
require 0 < c <= 4294967280
N = 16 * ceil_div(c,16)
F = 2 + N/16
require F < Z
```

The guard on the second subtraction avoids wrapping a very small count. The original utility was written for a specific 32-bit environment. Use widened products for large devices. A multiple of 16 fits an integral number of inode pages. A medium accepted by a reader may contain padding before F. The formatter here emits no such padding.

| Volume | Ratio | Initial c | Final N | F |
| --- | --- | --- | --- | --- |
| 10 KB | 4,096 | 2 | 16 | 3 |
| 8 MB | 4,096 | 2,048 | 2,048 | 130 |
| 16 MB | 4,096 | 4,096 | 4,096 | 258 |
| 16 MB | 2,048 | 8,192 | 8,176 | 513 |
| 64 MB | 4,096 | 16,384 | 16,368 | 1,025 |

The 8,192 case first loses twenty slots and then rounds 8,172 up to 8,176. Counting 512 inode pages instead of 511 would shift the interpreted root and every free-space estimate by one.

## 20 Constructing a fresh volume

Treat formatting as a sequence of explicit states. Given Z, N, F, a timestamp and a set of excluded blocks, the following procedure fixes the placement of every required structure. Initialise each new metadata page to zero. Free payload bytes need not be erased.

### Plan and reserve

Expand exclusions to logical-sector boundaries as in chapter 48. Excluding a fixed metadata block is fatal. Count the distinct bad leaves k and the number P of good pointer pages required by their tree. Check `Z-F >= 1+k+P`. Let next_good return the lowest still unused good block starting at F. Assign its first result to root, then use it for pointer pages in depth-first order. All other eligible pool blocks will be free.

### Write the objects

Invalidate block 1 with zeros and flush. Write the two 16-byte directory entries for root, both naming inode 1. Inode 1 has mode 0040755, uid and gid zero, size 32, two links, the chosen time and that root block in word 0. All other zone words start at zero. Set slot 2 according to chapter 18 using the same time. Build the inode stack from N through 3. The provider writes inode pages from the end towards block 2 so the next header is already known.

Build the block stack from Z minus one down to F, skipping the root, pointer pages and all excluded leaves. Only header blocks need writing. Count all members, including the headers. Expect `N-2` free inodes and `Z-F-1-k-P` free blocks. A zero count requires a zero head.

### Make the volume discoverable

Flush all structures. Fill a fresh superblock using chapter 06 with the computed heads and counts, zero zone shift, 0x7fffffff maximum and the signature. Write block 1 and flush again. Reopen from storage and perform a full check. This is the provider's publication order. The original utility's `write_tables` writes its superblock and inode buffer in sequence after constructing the lists. Neither sequence provides a general undo facility for reformatting the device.

## 21 A 16 MB format, twice

Use a 16,777,216-byte slice with 512-byte logical sectors. Z is 16,384. For the standard density N is 4,096 and F is 258. The root takes 258. The free interval 259 through 16,383 contains 16,125 blocks. Divide by 255. There are 63 full groups and a first group of 60 objects.

The first block header is 318. Its count is 59 and its active entries are 317 through 259 descending. Its successor is 573. Subsequent headers increase by 255 until 16,383, whose next field is zero. The first inode header is 16 with 13 members, next 31. There are 4,094 free slots. A create followed by a one-byte write therefore claims inode 3 and block 259 if the parent has room.

### Repeat with bad blocks

Use density 2,048 and mark 9,000 through 9,299 inclusive. N becomes 8,176, F becomes 513. Begin with root at 513. The bad inode stores length 307,200 and nine direct values 9,000 through 9,008.

| Structure | Block | Values |
| --- | --- | --- |
| Single root | 514 | Entries 0 through 255 hold 9,009 through 9,264 |
| Double root | 515 | Entry 0 is 516. Remaining words zero |
| Lower page | 516 | First 35 words hold 9,265 through 9,299 |
| First free group | 528 | Count 11. Members 527 down to 517 |
| Free inode head | Slot 16 | Count 13. Members 15 down to 3 |

Subtract 513 fixed blocks, one root, three pointer pages and 300 exclusions from 16,384. The result is 15,567 free blocks and there are 8,174 free inodes. The first free group contains twelve objects because 15,567 modulo 255 is 12. Above the excluded interval compute groups by counting eligible IDs, never by blindly subtracting 255. These values are exercised in `tests/handbook.cpp`.

## 22 Directory records and byte names

A directory is a dense file whose bytes are partitioned into variable-length records. It can span many physical blocks through the same tree as a regular file. Its length is a byte count ending after the last record. Never assume that the final block contains 1,024 bytes of directory entries.

| Offset | Width | Decoding rule |
| --- | --- | --- |
| 0 | 4 | Inode number. Zero means an unused record. |
| 4 | 2 | rec_len, the stride to the next record |
| 6 | 2 | name_len, number of significant bytes |
| 8 | name_len | Case-sensitive name. Slash and embedded zero are invalid. |
| 8 + name_len | Remaining | Padding or spare space inside this record |

For a live name of n bytes require 1 through 255 and at least `8*ceil_div(8+n,8)` bytes of stride. Lengths 1 and 8 use 16, length 9 needs 24, and length 255 needs 264. An eight-byte empty record can fill the end of a block. Extra slack belongs to its enclosing record. The next record begins at the declared stride, even if the current name could fit into less.

The C declaration contains a 255-byte array for convenient access. Taking the size of that declaration as a fixed stride loses the second record on almost every real directory. A name that fills the available room has no terminator. Compare exactly the counted bytes after testing the length. Preserve high-bit bytes without case folding, locale conversion, normalisation or codepage translation.

### The first pair

At position 0 write self, stride 16, length 1 and byte 2e. At 16 write parent, stride 16, length 2 and bytes 2e 2e. Zero the remaining bytes for historical readers that use string operations on these two names. Root names itself twice. New directories have size 32. The current validator requires the first stride to be 16 and accepts a longer valid second record. Start scanning subsequent records at 16 plus the actual second stride.

## 23 Lookup, iteration and cursor recovery

Use the same parser for name lookup, listings, insertion planning and validation. For every logical directory block determine `limit = min(1024, size-base)`. Fetch its bytes through the data mapper. Start at zero within the block, including when resuming from a saved cursor.

```text
while at < limit:
    require limit-at >= 8
    id, span, n = u32(at), u16(at+4), u16(at+6)
    require 8 <= span <= limit-at and span%8 == 0
    start = base + at
    at += span
    if id == 0: continue
    require allocated id, not a reserved bad inode
    require 1 <= n <= 255 and n <= span-8
    validate bytes at start+8 through start+7+n
    consider (start,base+at,id,name)
require at == limit
```

For lookup compare length and bytes, including the special dot names. Return the inode and the exact record start if a mutation might follow. The first match can serve a read. A complete writable audit must also exclude a second match later in the same directory. Treat an invalid span as corruption. Guessing the next alignment can make data bytes look like a genuine entry.

### Two enumeration interfaces

Linux 1.2.13 `ext_readdir` advances a byte position and can return dot entries. Provider listing suppresses both. Its indexed call counts visible live entries from zero. Its handle form remembers the byte just after the last returned record. On a retry, reparse from the containing block's beginning and skip records whose start is before the saved position. A removal may have merged the old boundary into a larger span.

An entry buffer needs room for the bytes and a trailing zero. A short buffer leaves the handle's cursor unchanged. Copy the entry first, then commit the new cursor. At exhaustion return END. A cursor is not a snapshot. Concurrent insertion into a previously consumed gap can be invisible until the directory is reopened. Hold higher-level exclusion if enumeration must reflect a single version.

## 24 Insertion, splitting and coalescing

Resolve the parent and confirm that the requested name is absent before changing the directory. Set need to the smallest aligned length. Visit unused records in file order and choose the first whose stride is at least need. The provider leaves unused room in a live record alone. Clearing an entire newly written record avoids leaking stale name bytes.

| Available | Need | Result |
| --- | --- | --- |
| 16 | 16 | Use the complete record |
| 24 | 16 | Use all 24. Eight spare bytes remain inside it |
| 40 | 16 | Write 16 live and 24 unused |
| 16 | 24 | Continue searching |
| Tail of 8 | 16 | Write 8 unused then 16 in a new block |

Linux uses a minimum split threshold of 12. Both strides in the subtraction are multiples of eight, so the first usable remainder is 16. For a split, write the second record with inode and name length zero, stride equal to the remainder. The first record retains only need. When a record is reused the directory length is unchanged.

### Append and remove

If no gap fits, start at the old length. Compute `room = 1024 - (size % 1024)`. When need exceeds room, append one empty record of exactly room bytes and append the new record at the next block. Otherwise append directly. Increase the inode length by the exact number of bytes added. Use ordinary file allocation, including indirect blocks. Update the parent modification time.

For removal, find the previous record by walking from the block start. Save the next boundary before clearing anything. Add the stride of an immediately following unused record if present, then include the preceding unused record if present. Write a single unused span beginning at the earliest included position. Keep merges within the current block and its valid length. Do not shrink a directory merely because trailing slots became free.

For example, removing a 24-byte record between unused spans of 16 and 32 leaves one span of 72. Inserting a nine-byte name into it consumes 24 and leaves 48 reusable bytes. Neither operation changes the inode size or the file's block map.

## 25 Walking a pathname

Begin with a current directory, a bounded unconsumed byte string and a count of links followed. Linux uses a process root and a working directory. The provider starts at inode 1 for either spelling of an initial path. Reject an empty input and a working string longer than 4,095 bytes. Preserve trailing separators until the operation's directory requirements have been checked.

```text
current = root
while remaining is nonempty:
    require current is a directory
    discard leading slashes
    if nothing remains: break
    split one component from the front, leaving any slash in suffix
    require length in 1 .. 255
    next = lookup(current,component)
    if next is a symlink and (suffix nonempty or follow_final):
        apply the expansion in chapter 26
    else:
        current = next
        remaining = suffix
return current
```

Resolve dot and dot-dot through checked entries. Do not cancel `x/..` by string rewriting. If x is a symbolic link the parent of its target may differ. An ordinary file followed by a slash cannot be traversed as a directory. In Linux the VFS also handles mount crossings and process-root confinement. The provider sees a single filesystem.

### Locating a place for an edit

For remove, rename or creation, retain whether the input ended in a slash. Strip trailing separators, isolate the final name and reject an empty leaf, dot or dot-dot. Resolve the prefix as a directory, following any permitted links, then look up the literal leaf. Keep parent number, name, record offset, existing target and existence status together. A missing leaf is useful to creation. A missing intermediate directory is an error.

Linux 1.2.13 has conditional truncation of overlong names in `ext_find_entry` and `ext_add_entry`. Its source leaves NO_TRUNCATE undefined. The provider rejects an oversized component. Truncation would allow two distinct requested names to address the same 255-byte prefix. Do not silently apply it when constructing new media.

## 26 Symbolic links and path substitution

Create a link with mode 0120777, one directory reference and one newly allocated zeroed block. Store the target in the first bytes of that block and a trailing zero. The size excludes the terminator. Accept 1 through 1,023 target bytes for the provider. Reject embedded zeros when decoding the counted target and require byte `block[size]` to be zero on a full check. There is no inline target in the zone-word array.

### Following a link

Keep the directory containing the directory entry, even if the link inode has another name elsewhere. Read the target before overwriting any input. Add the length of the still unconsumed suffix, including its leading slash. Reject a total of 4,096 or more. For an in-place substitution, move an overlapping suffix backwards when shifting it right and forwards when shifting it left. Copy the target to the front, restore the terminator, and restart scanning.

An absolute target restarts at root. A relative target restarts in the containing directory. For `/a/l/c` with l containing `../b`, resume in a with `../b/c`. If the same link has a hard link in `/x/y`, its relative interpretation starts there when reached through that entry. A dangling link can still be inspected, renamed and deleted.

| Operation | Final symbolic link in the provider |
| --- | --- |
| stat, metadata, readlink, native inode | Return or operate on the link itself |
| File data, list, ordinary open | Follow it and require the target type |
| Unlink, rename, source of hard link | Use the named object without dereferencing it |
| Handle open with NOFOLLOW | Deny traversal through a link in any component |

Linux 1.2.13 tests whether its nested link counter already exceeds five before descending and decrements on return. The provider counts up to six substitutions across the whole lookup. Link seven fails. The Linux creation loop copies at most 1,023 bytes. Provider creation rejects excess length. A provider readlink buffer of exactly the target length receives the bytes without a terminator. A larger buffer also gets the zero.

## 27 Creating files, directories and special nodes

There are two allocations to plan even for an empty file. One inode slot is mandatory. Its name may also require another directory data block and pointer pages. A failure to append the name must release all reservations. Use one transaction for the following steps.

### Shared creation path

Resolve a place, check permissions, reject an existing entry and validate the type. A trailing slash requires a directory for ordinary creation. Select the creation mode and inherited group. Take a cleared inode slot, set one link, owner, group and time, and initialise every zone to zero. Record the identity before writing any dot entry. A regular file remains size zero with no data. A link needs the target block from chapter 26.

For a directory, ensure the parent count can increase without overflowing. Increment it and set the child count to two. Write dot naming the child and dot-dot naming the parent using chapter 22. Its own dot and the parent's new name account for two incoming references. Its dot-dot adds a reference to the parent. Write the child and insert its name in the parent. Store the parent's updated length, pointers, time and count together.

### Special entries

A FIFO, socket, character or block node starts without data. Assign a device number through the two-byte convention in chapter 09 for a device. The provider exposes this separately as `system.device`. If an application must never see an uninitialised device number, keep the containing namespace private until the property has been set. Pipe operations, device dispatch and socket connection state live in the host.

### A useful creation invariant

The common case of creating an empty file drops the free inode total by one and leaves the free block total unchanged. Creating a directory in the same parent drops each by one. If the parent is already exactly 9,216 bytes and has no suitable gap, appending the next record crosses into single indirection. Budget two extra parent blocks, one pointer and one leaf. Underestimating this case causes partial creations on nearly full media.

## 28 Hard links, unlink and final release

A hard link is a second directory record containing an existing inode number. Resolve the source without following a final symbolic link. Forbid directories, reject another volume, check for an absent valid destination and verify the link limit before inserting. Increment the existing inode's link count exactly once. Do not copy, recount or allocate its data pages. Creating a new directory record can still grow the destination directory.

Linux 1.2.13 and the provider test the existing count against 32,000 with a strict greater-than comparison. A count of 32,000 can become 32,001. The next attempt fails. Linux can return EMLINK. The provider reports NO_SPACE. The on-disk field can store 65,535. That field width is a separate constraint from the admission rule.

### Removing a non-directory name

Find the literal last component and validate the recorded number. Stage removal of the directory reference. Decrement a nonzero link count. If references remain, store the new count. If none remain but there are open handles, store zero and keep the inode allocated. If there are no open handles, release all data and pointer blocks for regular files and links, then give the inode back. Never run the block-tree release algorithm on a device number.

A process can open `a`, create hard link `b` and remove both names. Reading the open handle must still read the original file. Creating a new `a` must receive another slot while the old handle remains. The final close releases the old slot. A crash during that interval can leave a zero-link allocated inode. There is no persistent orphan list.

### Removing a directory

Reject root, dot, dot-dot and a directory with any live ordinary entry. The provider refuses a held directory. For an empty one verify its count is two and the parent's count exceeds two. Decrease the parent by one, clear both child references, destroy the child's data and slot and remove the name. Merge directory gaps as described in chapter 24. Only dot and dot-dot are hidden from this emptiness test.

## 29 Rename and replacement

Resolve both locations while their parents are stable. A missing source fails. Two names already identifying the same object give success without deleting either name. Reject incompatible directory and non-directory kinds. The original driver in Linux 1.2.13 `do_ext_rename` refuses replacement of a directory and refuses an existing target when the source is a directory. The provider permits replacement of an empty, unheld directory.

### Moving a directory safely

When the parents differ, start at the destination parent and walk dot-dot to root. Reject the moved directory anywhere on this path. Refuse a broken chain or a walk exceeding N steps. Verify the moved directory's old parent and the ability to adjust both counts. Change the inode number at byte 16 of the moved directory's logical block zero. Its own incoming count stays the same because its old name is exchanged for a new name.

| Provider case | Old parent change | New parent change |
| --- | --- | --- |
| File or link | Zero | Zero |
| Directory to absent name across parents | Minus one | Plus one |
| Directory over empty directory across parents | Minus one | Net zero |
| Directory over empty sibling | One shared parent loses one | Already counted |
| Directory to absent sibling | One shared parent unchanged | Already counted |

For an existing target, detach the victim as in chapter 28, preserving an open victim when required. Overwrite the destination record's first four bytes with the source number. Keep its name and stride. For a new destination, insert a fresh record. Then clear the old name and coalesce gaps. When both parents are the same, use the latest page and inode values after insertion. An old cached parent can overwrite the new length or lose a pointer page.

Before publication verify that the source record still identifies the intended object. Never remove the only name merely to make room for the destination. If staging cannot finish, return an error with the original tree intact. Chapter 42 gives every byte change for a replacement across parents.

## 30 File handles and open flags

The portable handle API uses six flag bits. Validate the complete set before touching a directory. Unknown bits fail. Require READ, WRITE or both. A directory cursor is created separately with read access.

| Bit value | Name | Required behaviour |
| --- | --- | --- |
| 1 | READ | Permit positional reads |
| 2 | WRITE | Require writable mount. Permit positional writes and resize |
| 4 | CREATE | Requires WRITE. Create an absent regular file at the resolved leaf |
| 8 | EXCLUSIVE | Requires CREATE. An existing named leaf, even a dangling link, fails |
| 16 | TRUNCATE | Requires WRITE. Resize an existing regular file to zero |
| 32 | NOFOLLOW | Refuse to traverse symbolic links, including intermediate ones |

With CREATE and no EXCLUSIVE, a dangling relative link can create its missing target in the link's containing directory. A missing intermediate component still fails. An existing regular file keeps its contents unless TRUNCATE is set. An open directory or special node cannot be treated as a regular data handle.

Reserve the handle storage before performing a creating or truncating operation. Bind it to the mount token, the inode number and its granted access. Re-read the inode on I/O so another handle's length changes are visible. A positional call receives an explicit offset. A read at end succeeds with zero bytes. The provider sets the reported write count only on successful commit. Sync accepts zero or the data-only bit 1. A full flush also satisfies that weaker request.

### Closing and retrying

Find the handle in the specified volume and verify its kind. If this is the last file handle for a zero-link inode, reclaim its tree and slot before unlinking the handle from memory. A failed reclamation leaves a handle that can be closed again. Permit cleanup on a poisoned mount without attempting new ordinary mutations. Closing twice, crossing volumes or passing an expired token must fail. A mount with open handles cannot be removed by unmount.

## 31 The historical Linux driver

Follow an open from the system call down to the byte transfer. In the 1.2.13 archive, `fs/open.c` manages the process-facing open. Generic `fs/namei.c` copies and walks the path, checks permissions and dispatches through inode operations. In `fs/ext/namei.c` the driver locates a directory record and obtains its inode. The VFS inode cache joins repeated references to the same filesystem and number.

### Dispatch tables

| Archived file under fs/ext | Responsibility |
| --- | --- |
| inode.c | Read and publish the superblock, statfs, inode I/O, mapping, creation of mapped buffers, final inode release |
| freelists.c | Hold the current group, lock updates, allocate and return blocks and slots |
| dir.c and namei.c | Enumerate, look up, insert, remove, link, create and rename |
| symlink.c | Return bytes or recurse through open_namei |
| file.c | Buffered read, read-ahead, partial writes, file position and time |
| truncate.c | Release direct and indirect blocks, retry busy cases |
| fsync.c | Submit dirty data and pointer buffers, wait, then sync the inode |

Linux keeps a pointer to the current free-block buffer and a pointer to the inode-table page containing the current free-inode header. Releasing one head can require loading another disk page. The on-disk next pointer remains a number. Releasing a buffer reference and returning a filesystem block to the allocator are different operations.

In `ext_read_inode` the type selects operations. A device uses its encoded device number. A FIFO needs the generic FIFO implementation. Check the archived driver if reproducing a particular VFS generation. The 0.96c tree also has dedicated `blkdev.c`, `chrdev.c` and `fifo.c` files.

For a new driver, model the same responsibilities using storage, cache, credential, lock and handle services supplied by the target operating system. Preserve the media invariants independently of callback names. A provider loaded as a shared object does not register a kernel filesystem.

## 32 The Common V2 boundary

The exported C entry point `infiltrator_filesystem_api_v2` returns a constant module descriptor. Validate ABI 2, descriptor size, format ID `ext`, profile and required groups. Query each group for a range containing version 2. Verify the returned header, group ID, structure size, advertised capabilities and callbacks before use. The actual calling declarations travel with this book in `include/infiltratr/filesystem_module_v2.h`.

| Group | Operations provided here |
| --- | --- |
| Core | probe, mount, unmount, stat, list, read, write, create, remove, rename, truncate |
| Volume | query, sync, format, check, scrub, repair |
| Format profile | Variant and size defaults, block size and recommended geometry |
| Handles | open, close, pread, pwrite, resize, sync, open directory, next, close directory |
| Metadata | Get and set fields, symlink, readlink, hard link, get and set device property |
| Allocation | Enumerate volume ranges by state |
| Defrag | Map logical file extents including holes |

The metadata group is the first member of `IfsExtNativeV2`. Use `ifs_ext_native_v2(api)` to check size, tag 0x137d0001, version 1 and all four callbacks. The additional calls read filesystem counts, inspect native inode fields, translate a logical block and retire bad blocks. A client using only the common prefix needs no knowledge of this tail.

### Supplying a host

Zero the runtime structure and populate ABI, byte size, context, volume length, sector sizes, maximum transfer, read, allocate and release. For read-only use the read-only capability with no write callback. For writes require a real exclusive lease, exclusive and durable flags, write and flush. Match optional capabilities to their callbacks. CLOCK requires both monotonic and realtime sources. A failed callback reports a failed operation. The provider copies the supported host prefix but the caller maintains the context and callback lifetime through unmount. A loaded module does not obtain the device lease itself.

## 33 Mount, repair state and unmount

First set output tokens to null. Validate the runtime, result buffer and options. Reject a nonzero legacy codepage or settings for a different format. Allocate a mount object, read geometry and choose the validation path. A completed probe alone does not create any mount state.

| Mode | List handling | Admission after geometry |
| --- | --- | --- |
| Probe | Check head ranges and strict count plausibility only | Matching format sets variant 1 |
| Read-only | Walk both lists. Require exact totals | Load bad map, root and dot pair. Other objects checked on access or by explicit check |
| Writable | Walk both lists and derive totals | Full structural audit. Determinable count discrepancies block mutation pending repair |
| Explicit rebuild | Ignore recorded heads and derive candidate sets | Require a complete ownership proof. Keep ordinary mutation disabled |

Load the bad vector before following the root tree so a known bad block cannot serve as ordinary storage. Root must be a directory with at least 32 bytes. Require both dot entries to identify inode 1. On ordinary mounts an allocated zero-link object is invalid except for the reserved inode and a still-held unlinked file. Reconstruction admits candidates for further proof.

On any failure release every temporary map, handle allocation and mount slot. Publish a token only after successful checks. Report capacity `Z*1024`, free bytes `free_blocks*1024`, block size 1,024, maximum component 255 and variant 1. A successful writable mount with discrepancies permits a diagnosis. It does not authorise ordinary writes until repair succeeds.

### Closing the lease

Close all file handles and directory cursors. Flush a healthy writable mount, refusing to discard its state after a failed flush. Release maps and registry state, invalidate its token and only then release the storage lease. Read-only unmount needs no write barrier. A poisoned mount permits cleanup without pretending that the medium is consistent. On an error keep the device isolated until a fresh check explains its state.

## 34 Concurrency, cache identity and memory

A filesystem has several lifetimes. The module remains loaded while any mount exists. A mount owns its runtime copy and allocation maps. A handle belongs to one mount and references an inode even when it has no name. The file's directory entry can disappear before either the inode or the handle does.

### Serialising operations

The supplied implementation uses a small global registry protected by acquire and release atomic operations. Generate nonzero tokens from one increasing serial. Refuse wraparound. Under the guard, find a live slot, reject an already busy slot and mark it busy. Release the guard before any host I/O, allocation, cancellation or clock call. On exit reacquire it and clear busy or detach a successfully closed slot. Free detached storage after leaving the guard.

This permits work on independent mounts and makes re-entry on the same mount return BUSY. The caller must still exclude a second writer to the underlying storage. If building a finer-grained implementation, obtain a stable topology for both parents during rename, order locks consistently, pin referenced pages when sleeping, and revalidate addresses after a wait. Linux `truncate.c` checks whether an observed block pointer or buffer reference count has changed before it frees a block.

### Budget the temporary memory

An inode free set needs `ceil_div(N,8)` bytes. A free block set needs `ceil_div(Z-F,8)`. A bad set, when present, and an independent ownership set each use `ceil_div(Z,8)`. The audit also holds N plus one visit records and scratch space for the current directory. It is possible to exhaust memory long before reaching the disk field limits.

For 16 MB and 4,096 slots the first two maps need 512 and 2,016 bytes. Keeping both old and new versions of 500 dirty blocks consumes 1,024,000 bytes before bookkeeping. Bounds-check every multiplication, cap working memory and return NO_MEMORY without publishing partially prepared changes. A streaming formatter can have a much lower peak than a writable mount.

## 35 Staging, publication and rollback

The provider stages one change at a time in memory. Record the initial geometry and an undo list for map changes. Give each changed physical block one entry holding its ID, original 1,024 bytes and an editable copy. Reads during the operation must consult that copy first. Two inodes sharing a table block must therefore see each other's staged changes.

```text
edit_block(b):
    if b is cached: return its editable bytes
    require 0 < b < Z
    save a complete read as before[b]
    after[b] = copy(before[b])
    add b to the change order
    return after[b]

commit():
    if nothing changed: return success
    check writable, health and cancellation
    stage block 1 and store heads and totals
    send changed non-super blocks in reverse first-touch order
    send block 1
    require host flush succeeds
    keep new geometry and map bits, discard undo state
```

If staging fails, restore saved geometry and undo each map toggle in reverse order. No disk write has yet been required. If a write or final flush fails, attempt to send every staged original block back, including the image of a block whose transfer failed halfway. Flush the restoration. Undo in-memory state even if the attempted restoration fails. A failed rollback or rollback flush poisons the mount. Subsequent ordinary requests report an I/O error.

### Why the order matters

Consider a new indirect page, a new data block and a changed inode in a previously cached table page. Reverse first-touch order is a property of this particular edit implementation. It is not an ordering proof for every dependency. A flush at the end does not guarantee the relative durability of earlier writes during power loss. A journal would need persistent records and recovery semantics absent from EXT.

A host callback that writes part of a logical sector before signalling failure is a useful test. Repeat for each transfer and compare the entire underlying image, including free-list pages, after rollback. Equality of file content alone misses a changed allocator.

## 36 Synchronisation and interrupted writes

In Linux 1.2.13 `ext_sync_file` handles regular files, directories and links. It traverses the direct buffers and the three indirect subtrees, first to submit and then to wait, followed by inode synchronisation. The superblock has its own write routine. A file request and completion of outstanding device traffic are different events. The historical guest harness uses a block-device fsync before signalling completion.

### Reason from surviving bytes

| Observation after interruption | Possible explanation | Next decision |
| --- | --- | --- |
| New directory name points into the inode free list | Directory reached storage before allocation metadata | Stop allocation. Prove the target's contents and all other claims. |
| Allocated file has no name | Last unlink or an interrupted create | Preserve its tree. Establish whether any names or handles remain. |
| Two parents name one directory | Interrupted move | Compare both entries, dot-dot and all descendant paths. Refuse ambiguous automated repair. |
| Reachable tree and stack both claim a block | Pointer and allocator reached disk in different orders | Never allocate it again while ownership is disputed. |
| Only totals differ | Counters lag correct lists | Verify all objects and references before rewriting counts. |
| Signature absent after format | New structures may be incomplete | Do not publish a guessed superblock. Preserve the original slice. |

An implementation concerned with crash exposure can reserve space durably before publishing a new pointer, initialise children before their parents, and remove references durably before returning storage. This tends to leave leaks rather than duplicate owners. Cross-directory replacement still spans several blocks, and there is no disk transaction identifier that selects a unique winner.

A successful scrub can show that the current storage returned all requested allocated payloads. Without a trusted earlier copy or external digest it cannot identify a readable but altered payload. A clean structural check says nothing about a write acknowledged by a failing device and subsequently lost. Treat structural consistency, readability and content identity as separate results.

## 37 A complete 16 KB disk

This specimen has no hidden input. Begin with 16,384 zero bytes, 512-byte sectors, zero time, default density, no exclusions and no label. Construct the image by the following operations or use the independent listings in chapters 38 through 40. The same final bytes are required with 4,096-byte logical sectors.

| Step | Inode or block effect | Free slots | Free blocks |
| --- | --- | --- | --- |
| Format | Root 1 at block 3, reserved slot 2 | 14 | 12 |
| Create /hi | Slot 3 and no data yet | 13 | 12 |
| Write A at 0 | Direct block 4 | 13 | 11 |
| Write Z at 9,216 | Pointer block 5 and leaf 6 | 13 | 9 |
| Symlink /s to hi | Slot 4, block 7, target length 2 | 12 | 8 |
| Make /d | Slot 5, block 8, root links become 3 | 11 | 7 |
| Link /hi as /d/also | Another reference to slot 3 | 11 | 7 |

All numbers in the table are decimal. Byte 0 of the file is 0x41, bytes 1 through 9,215 are zero, and byte 9,216 is 0x5a. The file is 9,217 bytes long. The first 1,023 zeros are in the allocated direct block. The remaining 8,192 zeros come from holes.

### Account for every block

Blocks 0 to 2 are fixed. Block 3 contains five directory records. Blocks 4 to 6 belong to inode 3, including its pointer page. Block 7 holds the two target bytes and a zero. Block 8 holds three directory records. Blocks 9 through 15 are free. Only 15 stores active list metadata. Thus 3 fixed plus 6 allocated plus 7 free gives 16. Five allocated slots plus eleven free gives 16. Following the symbolic link adds no link to inode 3.

## 38 Specimen writer A, byte primitives

Concatenate the three C++ listings in order as one source file. They deliberately include no filesystem header, imported structure or provider call. All absolute addresses are part of the specification of this particular disk. Chapter 52 describes a command that extracts these listings directly from the Markdown edition.

```cpp
// A. A complete image from bytes. Compile all three listings together.
#include <array>
#include <cstdio>
#include <cstring>
using U = unsigned;
std::array<unsigned char,16384> disk{};
void put(U p, U value, U width=4) {
    for (U k=0; k<width; ++k) disk.at(p+k) = value >> (k*8);
}
void inode(U id, U mode, U size, U links, U first) {
    U p=2048+64*(id-1);
    put(p,mode,2); put(p+4,size);
    put(p+14,links,2); put(p+16,first);
}
void name(U p, U id, const char *s) {
    U n=std::strlen(s); // All specimen names fit an eight-byte field.
    put(p,id); put(p+4,16,2); put(p+6,n,2);
    std::memcpy(&disk.at(p+8),s,n);
}
```

Every store emits the low byte first. Assignment to an unsigned byte discards higher bits. The array is zero-initialised, so leaving a field unwritten is equivalent to writing zeros. This also fixes the unused payload, which a normal formatter need not erase. The name helper is intentionally specialised for these records. A general writer must calculate each stride as in chapter 22.

### Check the root before proceeding

The mode 0040755 has low byte ed and high byte 41. Size 80 is 0x50. At absolute position 2,062 the two-byte link count is 03 00. The first data word begins at 2,064 with 03 00 00 00. The next 44 bytes are zero. Position 2,112 begins the reserved slot. Its first word, size, time, links and all twelve pointers are zero for this particular input. Its absence from the free stack is essential.

## 39 Specimen writer B, the metadata

The two free stacks each fit in a single header. The header at inode 16 contains ten active numbers. The one at block 15 contains six. Both next words are zero because the initial array is zero and no earlier group exists.

```cpp
// B. Populate fixed structures and both active stack prefixes.
void header(U at, U head, U low) {
    put(at,head-low);
    for (U i=1; i<=head-low; ++i) put(at+4*i,head-i);
}
void metadata() {
    const U words[]={16,16,15,7,16,11,3,0,0x7fffffff};
    for (U i=0; i<9; ++i) put(1024+4*i,words[i]);
    put(1080,0x137d,2);
    inode(1,0040755,80,3,3);
    // Inode 2 is reserved. The initial zero fill is its entire value.
    inode(3,0100644,9217,2,4);
    put(2176+16+9*4,5);
    inode(4,0120777,2,1,7);
    inode(5,0040755,48,2,8);
    header(3008,16,6); header(15360,15,9);
}
```

### Expected superblock bytes

The left column is an absolute hexadecimal byte offset. All later bytes up to the start of the inode table are zero. The ninth word is the signed writer limit. Its position is independent of the maximum length of this specimen's actual files.

```text
0400  10 00 00 00 10 00 00 00 0f 00 00 00 07 00 00 00
0410  10 00 00 00 0b 00 00 00 03 00 00 00 00 00 00 00
0420  ff ff ff 7f 00 00 00 00 00 00 00 00 00 00 00 00
0430  00 00 00 00 00 00 00 00 7d 13 00 00 00 00 00 00
```

For the free inode header, write 10 at 3,008, then 15 at 3,012 through 6 at 3,048 in steps of four. The next pointer is at 3,068. For the free block header, write 6 at 15,360, then 14 through 9 from 15,364 to 15,384. A pop must return slot 6 or block 9. Neither of those first allocations consumes a header.

## 40 Specimen writer C, the payload

After metadata initialisation the first five name calls emit the root records. The next three fill the child directory. All pointers and data are now explicit. On a Linux host, redirect the program's standard output into a new ordinary file. The program accepts no device argument.

```cpp
// C. Finish the directory and file contents and emit the whole image.
int main() {
    metadata();
    name(3072,1,"."); name(3088,1,"..");
    name(3104,3,"hi"); name(3120,4,"s"); name(3136,5,"d");
    name(8192,5,"."); name(8208,1,".."); name(8224,3,"also");
    disk[4096]='A'; put(5120,6); disk[6144]='Z';
    disk[7168]='h'; disk[7169]='i';
    if (std::fwrite(disk.data(),1,disk.size(),stdout)!=disk.size())
        return 1;
    return std::fflush(stdout)!=0;
}
```

### Reproduce the result

```sh
g++ -std=c++20 -Wall -Wextra -Werror specimen.cpp -o specimen
./specimen > specimen.img
wc -c specimen.img
sha256sum specimen.img
od -Ax -tx1 -v -j3072 -N80 specimen.img
```

The length is 16,384. The expected SHA-256 of the entire file follows. A one-byte difference, even in unused space, changes the comparison. This digest describes the deterministic laboratory sequence, not a rule requiring every valid volume to look identical.

```text
372972039995d455d1a6d5b43d36a1e2076d0c9b040a6fca217869fa0de6747e
```

The first non-dot record should read as follows. The first four bytes give inode 3, then a stride of sixteen and a length of two. The remaining six bytes after the name are padding. The record at 0x0c30 instead names inode 4 and holds the single byte 73.

```text
0c20  03 00 00 00 10 00 02 00 68 69 00 00 00 00 00 00
```

## 41 Decode the specimen without running it

Work from the image alone. Read 58 bytes at 1,024. Decode N = 16, Z = 16 and F = 3. The table ends at 3,072 and there is no gap. Visit free slot 16 and its ten entries, then block 15 and its six entries. Now 1 through 5 are the only allocated inodes. Blocks 3 through 8 are the entire non-free data region.

Root's first zone is 3. At relative directory byte 64, absolute 3,136, the live record names d and points to inode 5. Its slot is `2048 + 4*64 = 2304`. Check its length of 48 and first zone of 8. At 8,224 the entry after dot-dot names also. Its number is 3. Fetch 64 bytes at 2,176.

```text
0880  a4 81 00 00 01 24 00 00 00 00 00 00 00 00 02 00
0890  04 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
08a0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
08b0  00 00 00 00 05 00 00 00 00 00 00 00 00 00 00 00
```

The first row gives a regular file, permissions 0644, length 0x2401 and two links. Last byte index 0x2400 is logical block 9 at offset zero. Zone 9 begins at 2,228, or 0x08b4. It selects 5. The first word at 5,120 selects 6. At 6,144 read 0x5a.

Root's hi entry points to this same inode, explaining the second link. The s entry instead names slot 4. Its block 7 spells hi. Following that target from root reaches slot 3 again. Count its tree once. Counting a tree per pathname would falsely report a duplicate owner for blocks 4, 5 and 6.

## 42 A replacement, byte for byte

Begin again with the unaltered specimen and keep the clock disabled. Create regular file `/d/x` and write the single byte V. No handles remain open. Slot 6 and block 9 are popped. Their old active array cells are cleared. The child directory grows to 64 bytes. Now rename `/hi` over `/d/x`.

| Absolute byte | Before rename | After rename |
| --- | --- | --- |
| 1,036 and 1,044 | Free totals 6 and 10 | Free totals 7 and 11 |
| 2,368 through 2,431 | Slot 6, size 1, links 1, first zone 9 | Cleared free member |
| 3,008 and 3,048 | Slot stack count 9, inactive word 0 | Count 10, last member 6 |
| 3,104 through 3,119 | Root record for hi, inode 3 | All zero except byte 3,108 holding 16 |
| 8,240 | Inode number 6 | Inode number 3. Stride, length and name x stay |
| 9,216 | Byte 0x56 in victim block | Still 0x56 but free and unreachable |
| 15,360 and 15,384 | Block stack count 5, inactive word 0 | Count 6, last member 9 |

Each count or member in the table is a little-endian 32-bit word. The root still has length 80. The d inode's size field at 2,308 remains 64. The moved file retains two links and its entire address tree. The symlink s is now dangling because its stored target is the string hi. The name also still returns Z at position 9,216. The identically numbered physical byte 9,216 belongs to the freed victim. File positions and device addresses are separate spaces.

Compare the final disk against the original chapter 37 image. Only the root gap, the child size, its new 16-byte record and the residual V differ. This comparison checks allocator restoration as well as namespace semantics. If a victim handle had stayed open, slot 6 and block 9 would remain allocated until its final close.

## 43 Faults with exact expected outcomes

Start each experiment from a fresh copy of the canonical 16 KB image. Use a writable host, a cleared result structure with size set, and no live handles. In the table, replace one four-byte little-endian word. Some offsets deliberately cover adjacent fields. Each change independently causes writable admission to return CORRUPT without publishing a token or modifying a byte.

| Offset | Value | Invariant violated |
| --- | --- | --- |
| 15,360 | 255 | Free-block header exceeds capacity |
| 15,384 | 10 | Active member 10 appears twice |
| 16,380 | 15 | The free-block header points to itself |
| 5,120 | 4 | Direct block 4 is claimed again through single indirection |
| 3,108 | 0 | The hi record has a zero stride |
| 3,104 | 2 | The hi name refers to the reserved bad inode |
| 8,208 | 5 | Child directory's parent points back to itself |
| 7,170 | 1 | Nonzero byte immediately after the symlink target |
| 8,232 | 0 | A live four-byte name consists of zero bytes |
| 3,072 | 3 | Root's dot names the wrong inode |

### A repairable contrast

On another clean copy, change the word at 1,036 from 7 to 6, the word at 1,044 from 11 to 9 and the two-byte link count at 2,190 from 2 to 1. Both lists and all ownership remain correct. Writable mount succeeds in restricted state. A complete check returns three discrepancies. An ordinary write is refused. Repair reports three fixes and the entire disk again matches the chapter 40 digest.

On one more copy, replace both head words at 1,032 and 1,040 with 0xffffffff. Ordinary mount fails. The explicit reconstruction path of chapter 47 derives both lists and reports two rebuilt structures. A byte comparison succeeds here because the original stacks already had canonical ordering. Arbitrary real disks may have an equally valid different ordering.

## 44 A second image across four kernels

The independent C fixture `tests/media.c` is laid out using each original i386 header. A freestanding compilation produces a data section, which objcopy extracts without executing a 32-bit program. Each image has 32 blocks and 32 inode slots. F is 4. The four headers yield the same 32,768 bytes.

| Block | Contents |
| --- | --- |
| 0 through 3 | Boot area, superblock, two inode pages |
| 4 | Root size 80, dot, dot-dot, proof and alias to 2, link to 3 |
| 5 | Logical block 0, starts with direct |
| 6 and 7 | Single pointer 6 names leaf 7, which starts with single |
| 8 through 10 | Double root 8 selects 9 then 10, which starts with double |
| 11 through 14 | Triple root 11 selects 12, then 13, then 14, which starts with triple |
| 15 | Target proof and a zero |
| 16 through 31 | Free. Header 16 lists 17 through 24 and points to 25. Header 25 lists 26 through 31 |

Inode 2 is a regular file owned by user 42 with two links, raw time 700,000,000 and length 67,380,230. Its zone words 0, 9, 10 and 11 are 5, 6, 8 and 11. Each pointer page uses index zero. Inode 3 is the symbolic link. There is no reserved bad inode. Free header 4 lists slots 5 through 18 and names header 19, which lists 20 through 32. The free totals are 16 blocks and 29 slots.

These arrays ascend. The next allocations would be block 24 and inode 18. This is a deliberate check against assuming formatter order. The four source versions are 0.96c, the 0.99.12 port, 1.2.13 and 2.0. Expected image SHA-256 follows.

```text
deff9bc3d21ef99ebddd6b2d8b7512b283c1b4298bc227f490f51f0773a68144
```

## 45 Checking ownership independently

Run the checker against a stable image. Preserve the original and separate discovery from modification. A list tells you what the allocator claims to be free. An inode tree independently tells you what must be occupied. An allocation map produced from the list alone cannot prove that the two agree.

### Pass one, inventory

Reread the geometry and both complete free lists. Record each header and active member in its proper domain. Compare membership, heads, bad leaves and derived counts with any cached state. An unexpected change while leased invalidates the working assumptions. For a reconstruction use the candidate procedure of chapter 47 instead. Establish which interpretation of slot 2 applies. Initialise an empty set of owned pool blocks and a visit record for each inode.

### Pass two, walk allocated inodes once

For regular files, directories, links and the bad inode compute D as the ceiling of size divided by 1,024. Traverse all twelve words with the start positions and depths from chapter 15. The following visitor counts each physical block once, including pointer pages.

```text
own(b,depth,start):
    if b == 0: return
    require start < D and F <= b < Z
    require b absent from free and owned
    mark b owned and record (inode,depth,start)
    if bad inode and depth == 0:
        require b in bad set
        return
    require b outside bad set
    if depth > 0:
        page = read_exact_block(b)
        for j in 0 .. 255:
            own(page.word[j],depth-1,start+j*256^(depth-1))
    else if scrubbing: read_exact_block(b)
```

Validate dense coverage separately by mapping the required positions of directories, bad lists and symlinks. A zero child outside the file extent is normal. A nonzero branch starting beyond the end is inconsistent. Validate the symlink terminator and contents. Never charge device numbers as blocks. Require owned count plus derived free count to equal Z minus F, with disjoint sets. A deficit identifies unclassified storage. A duplicate identifies a conflict. Neither is a simple counter error.

## 46 Proving reachability and link totals

### Pass three, read every directory

Parse every allocated directory through its exact size. Require at least 32 bytes and a multiple of eight. Check each target against the allocated inode set and reject the reserved bad inode. Increment a wide reference counter for every live record, including both dots. Stop above 65,535. At zero require the exact self entry. At 16 remember dot-dot. Reject later occurrences of either special name and ordinary entries naming root.

Track exact names per directory. The provider hashes by starting at zero and multiplying by 31 before adding each unsigned byte, with 32-bit wraparound. It uses a temporary open-address table. Equal hashes require a byte comparison. For example, Aa and BB both produce 2,112. They are distinct valid names. A set keyed solely by that hash would reject a good directory.

### Pass four, establish parents

For each ordinary entry record its containing directory as a parent candidate for the referenced inode. Many names are legal for non-directories. A non-root directory requires exactly one ordinary incoming name. Root's parent is itself. For each directory compare the recorded dot-dot with the established parent. Walk parent chains to root using a visited set or a bound of N steps. Mark completed chains so later checks can stop at a proven ancestor. Reject cycles even when each local pair of entries looks correct.

Require an ordinary name for every allocated non-root object other than the reserved bad inode or a verified live, open, unlinked file. The latter exception needs trustworthy runtime state. An offline checker cannot infer that state from zero links.

### Pass five, reconcile

Compare stored links against observed references and both stored free totals against proven membership. Count discrepancies separately. A repairable link count has one unambiguous value. Do not proceed past an inconsistent parent graph, missing object or ambiguous tree. Only after all passes succeed should an editor stage corrected links at slot offset 14 and totals at superblock offsets 12 and 20. Reopen after repair and repeat all passes on actual stored bytes.

## 47 Recovering both lost stacks

A destroyed list removes information. Unused inode slots can retain bytes from a former file. Work on a copy with fixed geometry intact. An invalid signature, unknown table boundary, or lost directory tree cannot be resolved by the following procedure. The aim is to prove a candidate inventory before writing any replacement lists.

### Derive membership

Ignore both heads. Start with no free bits set. Scan slots 1 through N. Keep every typed slot for full validation. Root must be typed. Keep slot 2 with zero mode and links as the reserved candidate. For each other untyped slot read its first four bytes. A count from 0 through 14 is consistent with a free inode header or a cleared slot. Mark it provisionally free. Refuse larger untyped values. A stale typed entry can make this conservative reconstruction fail.

Walk every retained inode, classify bad leaves and prove the directory graph and physical ownership using chapters 45 and 46. Reject unreferenced typed objects and conflicting claims. The complement of owned blocks within `[F,Z)` is the candidate free set. This assumes all live ownership can be recovered from the surviving metadata. Unreferenced payload on its own cannot establish a file name, order or length.

### Rebuild the chapter 43 copy

The table retains root, reserved 2, and typed slots 3 through 5. Slots 6 through 16 pass the free candidate test. Ownership consumes blocks 3 through 8. Visit free slots 16 down to 6, emitting header 16 with count ten. Visit blocks 15 down to 9, emitting header 15 with count six. Both successors are zero. Publish heads 15 and 16, totals 7 and 11.

Set the native-order recovery pair `{8,1}` using `IfsExtRecoveryOptions` and format ID ext for mount. This stages an interpretation without a disk change. Use a writable lease with no handles for the separate volume repair call. It stages both lists and proven count fixes, commits, then clears recovery state. Unmount, clear options, remount normally and scrub. If any ownership proof failed, preserve the candidate report without publishing a guessed list.

## 48 Retiring additional bad blocks

The formatter accepts a native-order sequence of four 32-bit fields followed by zero or more block numbers. Set the host format ID to ext. The fixed fields are structure size 16, flags, bytes per inode and number of appended IDs. Require total byte length `16 + 4*count`. With the Common V2 limit of 65,536 bytes the largest explicit list in this buffer contains 16,380 IDs. A scan uses flag 1 and no list. Omit the buffer for defaults.

### Sector expansion

Let `g = max(1, logical_sector_bytes/1024)`. A bad ID b covers all g blocks beginning at `b - b%g`. Deduplicate before counting. With 4,096-byte logical sectors, bad ID 1,001 covers 1,000 through 1,003. With 512-byte sectors, a failure of either sector in block 1,001 excludes only that block. A group touching fixed metadata cannot be retired. Never infer from an error on a grouped transfer that a neighbour remains safely writable.

### A mounted volume

Use the native reserve callback with an explicit ID array and flags zero, or a null list, zero count and TEST_BLOCKS. Require an exclusive healthy writable mount, a reserved bad inode and no handles. Reread the lists and prove current ownership. Start with a copy of the known bad set. Ignore already retired IDs. Refuse a newly named allocated block or a failed read of fixed or live storage. An unreadable list header can prevent this preliminary validation.

Reserve every new free candidate in memory before choosing any new pointer pages. Regenerate the block stack from remaining good free IDs. Append new bad leaves in increasing ID order to the existing dense vector. Allocate only good internal pages and never issue payload I/O to a known bad leaf. Increase the size by 1,024 per new leaf, update time and commit. Install the replacement bad map and report the added count only after successful publication. Repeating the same request adds zero. There is no automatic relocation of live file data.

## 49 Reporting space, extents and metadata

Linux statfs returns type 0x137D, block size 1,024, name maximum 255, block count Z for the zero-shift layout, identical free and available block counts, N slots and the free-slot count. This accounting includes fixed structures in total blocks. The allocation map and the file extent map answer different questions.

### Allocation map

Start at a byte position within the host slice. Emit contiguous ranges with starting byte, length and state. Reserve the prefix through `F*1024` exclusive, bad leaves and any tail beginning at `Z*1024`. In the pool classify stack members and headers as free and remaining good blocks as allocated. Stop at output capacity and resume using the previous end byte. Exact end returns END. Withhold the map during unresolved repair.

For the specimen the ranges are [0,3072) reserved, [3072,9216) allocated and [9216,16384) free. The allocator's header at 15,360 is physically meaningful but is a free object. Pointer page 5 is allocated even though its bytes never appear in a read of hi.

### File map

Follow the path to a regular file. Iterate through its logical blocks, clipping the last length. Merge adjacent holes. Merge neighbouring data ranges only when their physical bytes are consecutive. Resume by skipping complete extents. For hi the output is as follows.

| Logical start | Length | Physical start | Flag |
| --- | --- | --- | --- |
| 0 | 1,024 | 4,096 | Data |
| 1,024 | 8,192 | 0 | Hole |
| 9,216 | 1 | 6,144 | Data |

### Metadata controls

Advertise the mode, owner, group and modified masks. Preserve type on chmod and reject a conflicting supplied type. Check IDs before narrowing. The property callbacks only support `system.device` with `IfsFsDeviceNumberV2`. Get reports required size, set accepts flags zero. There is no general attribute dictionary, ACL store or independent timestamp table. The map interface provides observation. It does not implement physical relocation.

## 50 Status codes and caller decisions

These are the public Common V2 values. They are distinct from negative Linux errno values. Preserve the context of an error in a diagnostic, including operation, inode or path if known, byte offset and whether publication was attempted.

| Value | Symbol | Examples and caller response |
| --- | --- | --- |
| 0 | OK | Call completed. Also inspect error counts, lengths and returned tokens. |
| 1 | END | Directory exhausted, extent page empty or bmap beyond the file. |
| 2 | NOT_FOUND | Absent name, different probe signature or missing device property. |
| -1 | INVALID | Inconsistent flags, expired token, wrong kind, size or exact-read range. Correct the request. |
| -2 | IO_ERROR | Read, write or flush failure. Preserve the failing offset. A poisoned mount allows cleanup only. |
| -3 | CORRUPT | Broken structure or mutation blocked by unresolved repair. Diagnose on a copy. |
| -4 | NO_SPACE | Empty stack, size or link ceiling, or insufficient result buffer. Distinguish by operation. |
| -5 | EXISTS | Duplicate create or exclusive open of an existing named leaf. |
| -6 | ACCESS | Read-only mutation, insufficient handle rights, forbidden traversal or directory hard link. |
| -7 | NO_MEMORY | Host allocation failed. Discard unpublished state. |
| -8 | UNSUPPORTED | Unknown feature, metadata field, codepage, label, variant or missing bad inode. |
| -9 | BUSY | Re-entry, held directory, nonempty removal, cancellation, live handles or attempted retirement of live storage. |

Volume check and scrub accept zero flags and a result counter. A detected structural problem can produce OK with a nonzero count. A failure to carry out the check can instead return an error. Require both successful status and zero discrepancies for a clean result. A structural stop can represent many downstream symptoms. The count is not an exhaustive tally.

Repair takes zero flags and its own count. It needs a healthy execution context, a writable lease and no open handles. Report the number only after commit. For the provider, reconstruction contributes two fixes independent of the number of rewritten header records. Keep the original image until the ordinary remount and second check succeed.

## 51 A build sequence from first principles

An implementer can use the following milestones without opening the supplied provider. Each checkpoint needs a different observable result. Keep on-disk structures separate from the in-memory objects that hold buffers, cursors, credentials and undo state.

| Stage | Implement | Exit test |
| --- | --- | --- |
| 1 | Checked arithmetic, sector slicing, exact reads and little-endian fields | Identify chapter 37 and reject a shortened slice without reading outside it |
| 2 | Header walks, membership, inode decoding and tree paths | Reproduce both fixture inventories. Read direct through triple leaves and a hole |
| 3 | Directory parser, dot handling and path substitution | Reach Z through all three paths to the example file. Enumerate visible names in order |
| 4 | Independent ownership and topology passes | Explain every injected fault in chapter 43 before adding write access |
| 5 | Geometry, exclusions, formatter and publication | Reopen a fresh disk with no cached state. Reproduce both chapter 21 inventories |
| 6 | Edit log, take, give, sparse writes and truncate | Exhaust both stacks separately. Restore all resources after a failed or reversed extension |
| 7 | Namespace, metadata, device words and handles | Reproduce the chapter 40 digest and chapter 42 rename. Unlink an open file and reclaim it on last close |
| 8 | Maps, check, scrub, repair and retirement | Recover the two-head example. Preserve ambiguous images unchanged |
| 9 | Host adapter, concurrency and durability | Repeat through independent sector callbacks and inject partial writes, failed flushes and memory exhaustion |

### Keep the tests independent

A formatter and reader can share the same off-by-one error. Compare with the printed byte positions, then the independently compiled header fixture, then another implementation. Record whether the result is equivalence of bytes, equality of reachable files or successful compatibility with a guest. All three are useful and none implies the other two.

The archive includes complete working C++20 source for comparison after each stage. Replace one layer at a time if diagnosing a discrepancy. A passing reader alone cannot establish that the allocator returns the correct object after consuming a header.

## 52 Offline build and test laboratory

Use a Linux x86-64 machine with GNU Make, GCC and G++ supporting C++20, their assembler and linker, Bash, GNU binutils, coreutils, awk, grep, sed, cmp, and the ordinary system development headers and dynamic loader for hosted tests. The fixture compiler must emit i386 objects with `-m32`. It needs no 32-bit runtime for those fixtures. The optional sanitizers need their local runtimes. None of the commands below fetches a package.

```sh
sha256sum --strict -c reference/SOURCES.sha256
sha256sum --strict -c docs/PROVIDER.sha256
make -j2 test
bash tests/handbook.sh
make PROFILE=aggressive check-module
bash tests/handbook.sh build/native/EXT.so
```

The portable result is `build/EXT.so`. The aggressive build uses local CPU selection and link-time optimisation. For a target with no user-space runtime, compile freestanding, use only the compiler's intrinsic headers and supplied interface, make memory primitives available internally and link with no standard libraries. The exact compile and link flags are in the Makefile. Require no dynamic NEEDED entries, zero undefined dynamic symbols and only the Common V2 entry point exported.

### What to inspect

The reader runs on images assembled from historical C declarations. The lifecycle program exercises storage and namespace transitions and fault injection. The geometry sink consumes formatter writes across the full 32-bit block-count range without allocating a multi-terabyte image. The handbook script extracts the three cpp listings, compiles them and compares all bytes with an independent sequence through the module. Its generated file is `build/handbook/specimen.img`.

For a separate instrumented build run `bash tests/sanitize.sh`. For a clean build in the extracted source remove only its generated output with `make clean` before starting. Producing the PDF is independent of building EXT. The PDF attachment includes the checked provider and reference manifests. It omits the PDF itself and its enclosing release manifest to avoid a circular digest. The complete Git checkout contains the packaging tools and release manifest.

## 53 Historical tools and the guest exchange

The unmodified archive `reference/efsprogs-0a12.tar.gz` contains the README, Makefile, two C sources and two manual pages. Extract it locally to inspect the formatter and checker. With a locally installed GCC multilib environment the second command also builds and runs them on disposable images.

```sh
mkdir -p build/history
tar -xzf reference/efsprogs-0a12.tar.gz -C build/history --strip-components=3
bash tests/linux/tools.sh
```

The utility build uses i386, GNU89, the archived EXT header and a minimal fs.h supplying the block constant. The formatter accepts a block count, `-i` for density and either `-l` for a decimal bad-block list or `-c` to scan a block device. The historical scan is disabled for regular files. Its checker offers listing, superblock display, verbose and debug options, interactive or automatic repair, testing and salvage. The `-S` option can rewrite both lists. Exercise all editing paths only on separate unmounted copies.

In 0a12 the checker initialises maps, verifies root, reads bad zones, walks directories, reconciles counts and checks sizes. Its changed flag is the normal return value. For the deliberate count damage require status 1 and a byte comparison against the saved healthy image. A nonzero exit on its own is insufficient evidence of successful repair.

### Optional system test

The separate guest experiment needs the full pinned kernel port, bin86, GCC multilib, Python, Git and QEMU. The default kernel script fetches that tree. The PDF archive supplies the EXT driver and headers. A boot also requires the rest of Linux. These extra tools are unnecessary for the filesystem build and the preceding offline laboratory.

For each formatter test a 16 MB ordinary image and the 300-bad-block variant. Exchange names, sparse data, links and device entries with Linux. Boot once to write, again after host edits and a third time after recovery. Require guest markers, termination status and five unchanged historical checks per image. Four images make twelve boots per complete exchange. Other kernel headers prove layout agreement only.

## 54 Source register and reading paths

All paths in the first table are local. `reference/SOURCES` gives complete upstream commit identifiers and original paths. Verify historical material with `reference/SOURCES.sha256`. Retain all author notices and the separate licences when copying the archive. These works are reading and interoperability materials. The production provider compiles independently.

| Question | First files to read under reference |
| --- | --- |
| What did the first driver implement? | 0.96c/include/linux/ext_fs.h and 0.96c/fs/ext, including the conditional bitmap code |
| Which version runs in the guest? | 0.99.12-port/fs/ext and its include/linux headers. See the compiler adjustment in tests/linux/kernel.sh at project root |
| How are VFS and EXT divided? | 1.2.13/fs/namei.c, inode.c, open.c, stat.c and buffer.c, then 1.2.13/fs/ext. Selected generic headers are under 1.2.13/vfs/include/linux |
| How did Linux 2.0 expose it? | 2.0/fs/ext/dir.c for filldir, file.c for I/O and include/linux/ext_fs.h for the unchanged layout |
| How was media created and repaired? | In the utility archive, mkefs.c functions setup_tables and make_free_blocks_list, then efsck.c functions read_bad_zones, check and salvage_inode_freelist |

### Published historical accounts

Rémy Card, Theodore Ts'o and Stephen Tweedie, [Design and Implementation of the Second Extended Filesystem](https://e2fsprogs.sourceforge.net/ext2intro.html), especially the history and discussion of the first EXT design. The paper appeared in the Proceedings of the First Dutch International Symposium on Linux, ISBN 90-367-0385-9. The Linux man-pages project, [filesystems(5)](https://man7.org/linux/man-pages/man5/filesystems.5.html), entry for ext, identifies the removal release. These are provenance citations. All implementation details needed for the exercises are local.

### Current code

Under `cpp20/` use disk and format for admission and creation, edit for allocation and data changes, path and namespace for names, handles and metadata for object services, audit and maintenance for checking and maps, native for EXT controls, and provider.cpp for dispatch. The header suffix is .hpp unless specified. Byte primitives are also provided in bytes.cpp.

## 55 Glossary and notation

| Term | Meaning in this handbook |
| --- | --- |
| ABI | Binary agreement about data layout and calls between module and host |
| Allocation | Assigning an object removed from a free stack to a live use |
| Bad leaf | Unusable pool block recorded as a terminal number in the reserved inode |
| Block | A 1,024-byte EXT address unit. B is its size |
| Buffer | A temporary in-memory copy of storage, possibly dirty |
| Directory entry | A counted name, inode number and stride in a directory's data |
| Extent | A reported logical run of contiguous data or holes, derived from the tree |
| F | Lowest pool block. All lower blocks are fixed or reserved |
| Flush | Host request to make earlier completed writes durable |
| Free header | A free object carrying an array of other free IDs and a successor |
| Hard link | A live name for an existing inode |
| Hole | A zero path inside a regular file's length. Reads return zeros |
| Inode | A 64-byte slot carrying object metadata and twelve zone words |
| Lease | Host guarantee controlling competing access to a volume |
| Leaf | A terminal physical number, as distinct from a pointer page |
| Logical block | Zero-based position within an inode's contents |
| N | Number of inode slots. Legal IDs start at one |
| Physical block | Volume-relative block number. Zero is reserved for boot bytes |
| Pointer page | A good block containing 256 unsigned little-endian addresses |
| Scrub | Consistency check that also attempts allocated payload reads |
| Sector | Host transfer unit. L in chapter 05, distinct from a file block index |
| Stride | Total bytes occupied by one record including padding |
| VFS | Generic operating-system layer dispatching filesystem operations |
| Z | Total volume blocks, including the boot area and metadata |
| Zone | Historical allocation unit. In the selected format it is one block |

## 56 Subject index

Numbers refer to chapters in both editions. Use the opening contents to jump to a chapter. File offsets, block numbers and host sectors use different units. Look up the operation as well as the field when tracing a disk access.

| Subject | Chapters | Subject | Chapters |
| --- | --- | --- | --- |
| Admission and probe | 06, 07, 33 | Link counts | 27, 28, 46 |
| Allocation stacks | 16, 17, 47 | Linux dispatch | 02, 31, 54 |
| Bad blocks | 18, 21, 48 | Lost heads | 43, 47 |
| Bitmap alternative | 03 | Magic and superblock | 06, 07 |
| Block number limits | 07, 12 | Metadata controls | 09, 10, 49 |
| Boot bytes | 05, 20 | Modes and masks | 09, 10 |
| Build and toolchain | 01, 52, 53 | Mount and unmount | 33, 34 |
| Byte order | 04, 38 | Names and padding | 22, 23, 24 |
| Cache and locking | 31, 34 | Open and final close | 28, 30 |
| Checker and scrub | 43, 45, 46 | Path walking | 25, 26 |
| Clock | 08, 10 | Permissions | 10, 27 |
| Common V2 | 30, 32, 50 | Physical mapping | 11, 12, 49 |
| Corruption examples | 36, 43 | Pointer cost | 12, 18 |
| Cursor | 23, 30 | Read and write | 13, 14 |
| Devices and FIFO | 09, 27 | Recovery decisions | 36, 43, 47 |
| Directory growth | 22, 24, 27 | Rename and replacement | 29, 42 |
| Dot and dot-dot | 22, 29, 46 | Rollback | 35, 36 |
| Errors and refusal | 43, 50 | Sector alignment | 05, 48 |
| Extents | 13, 49 | Source archive | 01, 54 |
| File size | 07, 11, 12 | Sparse data | 13, 15, 44 |
| Formatter and density | 19, 20, 21 | Specimen, 16 KB | 37 to 43 |
| Historical utilities | 18, 53, 54 | Specimen, 32 KB | 44 |
| Inode 2 | 09, 18, 44 | Symbolic links | 26, 30 |
| Inode offsets | 08, 38, 41 | Test strategy | 51, 52, 53 |
| Journal absence | 35, 36 | Triple indirection | 11, 12, 44 |
| Kernel release history | 02, 03 | Truncate and unlink | 15, 28 |
