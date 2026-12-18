#!/bin/bash
# Export pinned Git objects, ignoring any build products or working tree edits.
set -euo pipefail
source_repo=${1:?supply a Multipass clone with its libavr32 submodule}
mount=${2:?supply an existing VM shared directory}
mp=6616e9d1fe5c523958625b69e1f32a3f6c46466c
lib=591194c40232d16407e149a19cf38ef0db7ccb76
test "$(git -C "$source_repo" rev-parse "$mp:monome_euro/libavr32")" = "$lib"
tree=$(mktemp -d "$mount/stage2.XXXXXXXX")
board="$tree/multipass/monome_euro"
mkdir -p "$board/libavr32"
git -C "$source_repo" archive "$mp" | tar -x -C "$tree/multipass"
git -C "$source_repo/monome_euro/libavr32" archive "$lib" | tar -x -C "$board/libavr32"
cp patches/teletype.patch "$tree/teletype.patch"
patch -s -d "$board" -p1 < "$tree/teletype.patch"
cp -R src "$tree/src"
printf '%s\n' "$tree"
