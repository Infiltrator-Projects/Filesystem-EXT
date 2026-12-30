#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
profile=portable
output="$root/build/EXT.so"
while (($#)); do
  case "$1" in
    --profile) profile=${2:?}; shift 2;;
    --output) output=${2:?}; shift 2;;
    *) echo "Unknown EXT option $1" >&2; exit 2;;
  esac
done
case "$profile" in portable|aggressive) ;; *) exit 2;; esac
out=$(realpath -m "$output")
mkdir -p "$(dirname "$out")"
work=$(mktemp -d "${TMPDIR:-/tmp}/ext.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
cd "$root"
unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH
make --no-print-directory PROFILE="$profile" OUT="$work" check-module
install -m 0644 "$work/EXT.so" "$out"
echo "BUILT EXT.so $profile"
