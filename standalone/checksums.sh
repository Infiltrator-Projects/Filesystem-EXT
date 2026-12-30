#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Regenerate after staging all input files. No manifest covers itself.
set -euo pipefail
cd "$(dirname "$0")/.."
export LC_ALL=C
mkdir -p docs
sha256sum --strict --quiet -c reference/SOURCES.sha256
{
    printf '%s\n' VERSION Makefile standalone/build.sh standalone/audit-elf.sh
    git ls-files -- cpp20 include
} | sort -u | xargs -d '\n' sha256sum > docs/PROVIDER.sha256
{
    git ls-files
    echo docs/PROVIDER.sha256
} | sort -u | grep -vxF 'docs/RELEASE.sha256' | grep -vxFf <(cut -c67- docs/PROVIDER.sha256) |
    xargs -d '\n' sha256sum > docs/RELEASE.sha256
sha256sum --strict --quiet -c docs/PROVIDER.sha256
sha256sum --strict --quiet -c docs/RELEASE.sha256
