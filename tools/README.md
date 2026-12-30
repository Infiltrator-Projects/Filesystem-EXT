# Maintaining the Linux EXT handbook

The [Markdown handbook](../reference/EXT.md) is the editorial source. The [PDF](../docs/EXT.pdf) has one page per chapter, a cover, two contents pages, bookmarks, internal links and an embedded ZIP. Only document generation uses Python 3 and ReportLab. The filesystem build does not import them.

## Update and verify

Run these commands from the repository root on the local test toolchain with ReportLab, Poppler and unzip available. Stage the intended project changes first so the manifest generator sees new tracked paths.

```sh
bash standalone/checksums.sh
python3 tools/render_reference.py
bash tools/verify_reference.sh
bash standalone/checksums.sh
sha256sum --quiet --strict -c docs/RELEASE.sha256
```

The first manifest pass updates the provider inputs when necessary. The renderer refuses a stale provider or historical manifest. The final pass records the finished PDF. Run the verifier after editing any file included in the attachment. For a visual check render the PDF with `pdftoppm -scale-to 1200 -png docs/EXT.pdf build/page`. Check the text, annotated maps, navigation and printed code.

Keep the eight-chapter groups and the linked contents in sync with the headings. Update the table column widths and figure data in [the renderer](render_reference.py) when changing a numbered chapter. Its fixed page boundaries reject overflow. The [handbook test](../tests/handbook.sh) extracts exactly three C++ listings and one specimen digest. Both package profiles run the comparison in [qualification](../standalone/qualify.sh).

## What the attachment contains

The ZIP is built in a fixed order from the provider and historical manifests plus an explicit list of documentation, licences and laboratory inputs. It contains neither build outputs nor a copy of the enclosing PDF. Its `OFFLINE.sha256` covers every other attachment member. The verifier compares the extracted source bytes back to the working tree before exercising the documented build. The full historical kernel, external compilers and guest emulator are separate from the filesystem source.

Preserve historical files byte for byte, including their original whitespace. For an intentional archive update, verify each file against its pinned upstream Git blob, update [the register](../reference/SOURCES) and the SHA-256 list, then rebuild the manual. The partial 1.2.13 VFS header selection is stored outside the historical utility include path.
