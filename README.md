# Filesystem-EXT

**Complete for the original Linux EXT disk format · C++20 · Common V2 · [v1.0.1](https://github.com/Infiltrator-Projects/Filesystem-EXT/releases/tag/v1.0.1)**

[![Linux EXT conformance](https://github.com/Infiltrator-Projects/Filesystem-EXT/actions/workflows/ext.yml/badge.svg?branch=main)](https://github.com/Infiltrator-Projects/Filesystem-EXT/actions/workflows/ext.yml)

`EXT.so` implements the original Linux `ext` disk format for InfiltratorOS. The format identifier is `ext`, the superblock magic is `0x137D` and allocation uses linked free lists. The provider recognises the little-endian i386 format with 1,024-byte blocks. EXT2, EXT3 and EXT4 have separate formats.

The [disk reference](reference/EXT.md) describes the byte layout, operations, historical limits and recovery rules. The [source register](reference/SOURCES) identifies the original Linux definitions and Rémy Card’s 1993 utilities. The [test guide](tests/README.md) explains what runs on an emulated historical kernel and what runs in a hosted test.

## Build

```sh
make
make check-module
```

The production build is offline. It uses GNU Make, a GCC C++20 compiler and its normal assembler and linker. The resulting module is `build/EXT.so`. The module uses the compiler’s freestanding headers and the [Common V2 contract](include/infiltratr/filesystem_module_v2.h) included here. There is no external library, package download, generated code, system C library or C++ runtime requirement.

The linkage check uses GNU binutils and rejects any ELF shared-library dependency, unresolved symbol or additional export. The sole entry point is `infiltrator_filesystem_api_v2`. Common V2 defines the interface. EXT owns formatting, allocation, traversal, mutation, checking and recovery. The host supplies bounded storage access, memory and flush callbacks. It owns device leases, credentials, permission enforcement and optional clock and cancellation services.

## Supported operations

| Area | Behaviour |
| --- | --- |
| Volume | Probe, format, read-only and exclusive read-write mounts, query, sync, unmount and Linux statfs counts |
| Storage | Linked inode and block stacks, sparse data, nine direct pointers and single, double and triple indirection, allocation and physical mapping |
| Namespace | Case-sensitive byte names up to 255 bytes, directory cursors, create, remove, rename, replacement, hard links and symbolic links |
| File I/O | Positional I/O, truncate, open flags, concurrent handles, unlink while open, final-close reclamation and durable sync |
| Metadata | Inode identity, link counts, owner, group, mode, native time, character and block devices, FIFOs and socket entries |
| Maintenance | Bad-block inode, block lists and scan, integrity check, data scrub, count correction and explicit free-list reconstruction |

The [EXT controls](include/ext_native.h) add native inode, statfs, block lookup and bad-block operations after the standard metadata group. The [format and recovery options](include/ext_format.h) use the existing Common V2 options buffer. The shared header is unchanged.

## Installation and release

The [portable AMD64 package](https://github.com/Infiltrator-Projects/Filesystem-EXT/releases/download/v1.0.1/infiltrator-filesystem-ext_1.0.1_amd64.deb) installs two files. The module goes to `/System/Filesystems/EXT.so` and its [offline reference](docs/EXT.pdf) goes to `/System/Resources/Documentation/Filesystem-EXT.pdf`. The beta APT package name is `infiltrator-filesystem-ext`.

The [native installer](https://github.com/Infiltrator-Projects/Filesystem-EXT/releases/download/v1.0.1/filesystem-ext-1.0.1-native-installer.run) verifies a pinned checkout and builds `1.0.1+native1` using CPU-native optimisation and LTO. Pass `--source DIRECTORY` to use the corresponding offline source tree, or `--build-only --output DIRECTORY` to produce the package without installing it. Packaging uses Bash, GNU tools and dpkg-deb. The checked-in PDF needs no document tools during the build.

```sh
sha256sum --strict -c docs/PROVIDER.sha256
sha256sum --strict -c docs/RELEASE.sha256
bash standalone/release.sh release
```

The provider manifest covers the inputs needed to reproduce the module. The release manifest covers the provider manifest, installer, PDF, source documentation, original reference files, tests and workflow. Run `bash standalone/checksums.sh` after staging changes to those inputs.

## Verification

```sh
make -j2 test
bash tests/sanitize.sh
```

The first command runs the dependency audit, verifies reference checksums, compares independent images built from Linux 0.96c, 1.2.13 and 2.0 headers, and exercises the provider. The second command instruments a separate test build with address, leak and undefined-behaviour checks.

The [Linux exchange](https://github.com/Infiltrator-Projects/Filesystem-EXT/actions/runs/52753704302) passed with four 16 MB images, twelve guest boots and twenty unchanged-image checks with the original `efsck`. The guest ran a modern-compiler port of Linux 0.99.12 under QEMU. It read the end of a 2,147,483,647-byte sparse file through a 255-byte name. Both formatters supplied media. Both writers modified files, and the provider reconstructed two deliberately destroyed free lists on each image. The historical checker repaired deliberately damaged counts on all four disks and restored the exact original bytes. Linux then booted each recovered disk and wrote to it again. The historical programs, compiler support packages and emulator are test tools only.

Both packaged modules undergo the Linux exchange. BOOT’s own ELF loader then mounts the Linux-written image and reads a known file using 512-byte and 4,096-byte sector interfaces. This checks the firmware loader in a hosted harness. Physical firmware and hardware qualification are separate.

## Limits and licence

The target is the Linux EXT filesystem as exposed through Common V2. A host supplies OS services such as access checks and special-device I/O. The original format has a single on-disk time value, no journal, no volume label and no general extended attributes. The provider adds no private on-disk data. It refuses ambiguous repairs. Interrupted power can still leave the volume inconsistent.

The implementation is GPL-3.0-or-later. See [LICENSE](LICENSE) and the [separate terms for the historical test inputs](reference/SOURCES).
