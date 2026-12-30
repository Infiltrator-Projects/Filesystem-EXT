# Filesystem-EXT

**In development · Read-only C++20 provider for the original Linux extended filesystem**

The module identifies the original EXT filesystem by its on-disk signature and geometry. It supports the little-endian i386 layout with 1,024-byte blocks, 64-byte inodes and linked free lists. Common V2 supplies the interface and host callbacks. All filesystem logic lives in this project.

## Building and testing

Run `make` with GNU Make and the GCC C++20 toolchain to produce `build/EXT.so`. The build runs offline using compiler-provided headers and the included Common V2 interface. The module does not link libc, libstdc++ or another filesystem implementation.

Run `make test` on Linux x86-64. The test tools use Bash, GCC with i386 code generation, GNU binutils, coreutils, cmp and the host dynamic loader. The fixtures require no 32-bit runtime or kernel. The test checks for a single exported entry point, no undefined symbols and no shared-library dependencies.

## What works

- Probe, read-only mount, unmount, stat, directory listing and exact-length reads through Common V2.
- Linked block and inode free-list traversal, including duplicate, cycle, range and count checks.
- Direct, single, double and triple indirect addressing, sparse reads, hard links and symbolic link traversal. Stat reports a final symbolic link. File reads follow it.
- Validation of root directory records and rejection of EXT2 media, writable mounts and stale tokens.

The implementation currently allows 16 simultaneous mounts, eight symlink traversals per lookup and paths up to 4,095 bytes. It reads native names as bytes and assumes UTF-8 for display. Mounting allocates a bit per inode and data block to track free objects. Validation is limited to the free lists and the objects read.

## Evidence and remaining work

The test compiles the same independent disk description against the original Linux 0.96c, 1.2.13 and 2.0 i386 headers. All three builds must produce identical bytes. The hosted reader exercises each image with 512-byte and 4,096-byte logical sectors. The suite includes malformed records, errors from the host and reads across holes at each addressing boundary.

The fixtures are synthetic. Historical kernel testing remains open. Write support, formatting, maintenance, extended operations and original-system interchange remain open. There is no released package.

## Source and licence

The provider, hosted reader and build files use GPL-3.0-or-later. The historical test inputs and the separate fixture generator are covered by the terms recorded in [reference/SOURCES](reference/SOURCES). The production build includes no historical Linux headers.
