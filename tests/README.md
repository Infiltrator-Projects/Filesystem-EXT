# EXT conformance tests

The test programs call the production module through the public Common V2 entry point. The generator in [media.c](media.c) uses the original C layouts independently. The Linux guest uses system calls. It never loads the provider. All writes target disposable files or memory in the test harness.

## Local checks

Run from the project root on Linux x86-64.

```sh
make -j2 test
bash tests/sanitize.sh
```

The hosted tests require a C and C++ toolchain, GNU binutils, Make, Bash, coreutils, cmp and a dynamic loader. The structure generator uses i386 code generation with no 32-bit runtime. Only the separately instrumented test build uses the sanitizer runtimes.

| Evidence | What is checked |
| --- | --- |
| [Module audit](../Makefile) | No NEEDED entries, zero undefined dynamic symbols and one Common V2 export |
| [Source checksums](../reference/SOURCES.sha256) | Exact historical inputs and unchanged interface |
| [Structure generator](media.sh) | Compile for i386 against 0.96c, the 0.99.12 port, 1.2.13 and 2.0 headers, assert field positions and compare every byte of four 32 KB images |
| [Reader](reader.cpp) | Three representative byte-identical images with 512-byte and 4,096-byte sectors, ordinary inode 2, bad records, read-only access, I/O errors, re-entry and expired tokens |
| [Lifecycle](lifecycle.cpp) | Formatting and remounts, directory growth, replacement, links, special entries, metadata, file and directory handles, allocation and sparse addressing |
| [Lifecycle failure cases](lifecycle.cpp) | Exhausted lists, 24 partial writes across two sector sizes, memory and barrier failures, identical rollback, reference counts, damaged heads, duplicate blocks and duplicate names |
| [Native controls](lifecycle.cpp) | statfs and physical mappings, block retirement on a mounted volume, reserved sectors, bad-inode indirection, recovery and a failed repair |
| [Maximum geometry](geometry.cpp) | Stream all free-list groups of a 4,294,967,295-block format and verify every free block identifier, the block-list links, the superblock, the signature and the flush order. Reject one additional block before writing |
| [Sanitizers](sanitize.sh) | Hosted reader and lifecycle tests under AddressSanitizer, LeakSanitizer and UndefinedBehaviorSanitizer |

The largest geometry uses a deliberately low inode density and a write sink. It checks formatter arithmetic and the complete block-number sequence. It does not mount a physical 4 TB drive. Allocation maps and ownership validation on actual large media need memory proportional to the number of blocks and inodes.

## Executable handbook

Run `bash tests/handbook.sh` from the root. The script compiles the three printed C++ listings in [chapters 38 to 40](../reference/EXT.md#38-specimen-writer-a-byte-primitives), checks the image size and printed digest, and passes it to [handbook.cpp](handbook.cpp). That test independently drives the public interface to the same disk bytes. Both 512-byte and 4,096-byte sector hosts must reproduce the entire 16 KB specimen, the rename in chapter 42, both repairs and all ten rejection cases in chapter 43. The test also verifies the last legal byte of a sparse file and the two 16 MB formatter layouts. The package qualification runs it on both extracted modules.

The historical fixture in chapter 44 has its own emitter. Its four compiled images must be byte-identical. The 0.99.12 port needs its own original types header for the off_t prototype. The other three versions retain the existing reader coverage.

## Emulated Linux exchange

The [workflow](../.github/workflows/ext.yml) runs the exchange on Ubuntu 24.04. In addition to the local tools, this job uses Git, Python 3, tar, gzip, GCC multilib, bin86 and QEMU system emulation for i386. [kernel.sh](linux/kernel.sh) fetches the pinned Linux 0.99.12 compiler port recorded in [SOURCES](../reference/SOURCES). No other step requires kernel source. The production target does not execute any of these scripts.

```sh
bash tests/linux/kernel.sh
bash tests/linux/tools.sh
make -j2 exchange
```

The test builds the original 0a12 `mkefs` and `efsck` as i386 programs in a private build directory. The utility sources are archived unchanged. The compile environment provides the historical block size and the matching Linux EXT header. The operating-system test uses a QEMU PC with an i386 guest, 8 MB RAM, TCG software emulation, no network interface, a boot floppy and one 16 MB raw IDE root disk. The guest is the Linux 0.99.12 port. Modern GCC requires a one-line correction to the unused return type of `clear_block`. The script verifies that the rest of the filesystem source and header are untouched.

| Disk origin | Bytes per inode | Initial bad blocks |
| --- | ---: | ---: |
| C++20 EXT provider | 4,096 | 0 |
| Original mkefs | 4,096 | 0 |
| C++20 EXT provider | 2,048 | 300 |
| Original mkefs | 2,048 | 300 |

For each image the [host](linux/exchange.cpp), [guest init](linux/init.c) and [boot harness](linux/boot.sh) exercise the following sequence.

1. Seed the device nodes, executable init and a maximum-length sparse file through Common V2. Add a 255-byte hard-link name, another alias and a symbolic link. Check the image with the historical checker.
2. Require the kernel console to identify EXT as the root filesystem. Read statfs and direct, single-, double- and triple-indirect data. Read the last six bytes of the 2,147,483,647-byte file through the longest name. Linux creates a directory, writes a sparse file, renames it and adds both types of link.
3. Remount in the provider. Verify the guest's bytes, modify the inode, move a hard link, write a reply and retire twelve more free blocks. Check the result independently.
4. Boot Linux again. Require it to observe the changed file through the moved link. Linux updates the reply and adds a file. Remount in the provider and check the guest's changes.
5. Destroy both free-list head numbers in the in-memory test copy. Use explicit provider recovery, remount normally and check the data. Require the historical checker to accept the reconstructed disk.
6. Save a healthy copy and corrupt both free totals. Run the original checker in repair mode. Require its changed-filesystem exit status and an exact byte match with the saved image.
7. Boot Linux a third time. Exercise truncate, unlink, directory removal, FIFO and device creation, mode changes and triple-indirect writes. Read and validate the result in the provider and check the image one final time.

The guest uses device fsync to complete outstanding disk transfers before it exits. A boot needs the expected success marker and the expected QEMU exit status. A clean check must return zero and leave all bytes unchanged. The deliberate repair has its own assertion. A passing four-image run therefore includes twelve EXT root boots, twenty unchanged comparisons and four deliberate native repairs, in addition to the checks of the two freshly formatted mkefs images.

## Scope of the evidence

Only Linux 0.99.12 is booted. The other kernel versions supply i386 layout definitions. This is a native-format compatibility test in emulation. There is no claim of physical-device qualification, survival of arbitrary power loss or recovery of data from unreadable sectors. The verified build and operating-system results are recorded separately in [Actions](https://github.com/Infiltrator-Projects/Filesystem-EXT/actions).
