#!/bin/bash
# macOS. Build only. Sources from key2/libdjlink 58e42ea9614d3f7ec5de7352e11d25d795bd2236.
set -eu
lib=${1:?supply pinned libdjlink source path}
mkdir -p build/key
# Pin all library sockets to the chosen Mac port, including dbserver TCP.
# Upstream SO_BINDTODEVICE is Linux-only.
python3 - "$lib/src/osal.c" <<'PY'
import sys, pathlib
s = pathlib.Path(sys.argv[1]).read_text()
needle="if (fd < 0) return DJL_ERR_IO;"
s = s.replace(needle, needle+"""
    extern unsigned bench_interface;
    if (setsockopt(fd, IPPROTO_IP, IP_BOUND_IF, &bench_interface, sizeof bench_interface)) {
        close(fd);
        return DJL_ERR_IO;
    }""")
assert s.count('IP_BOUND_IF') == 3
pathlib.Path('build/key/osal-bound.c').write_text(s)
PY
for name in key-probe key-bridge; do
cc -std=gnu11 -O2 -Isrc -I"$lib/include" -I"$lib/src" "tools/$name.c" src/key.c build/key/osal-bound.c \
    "$lib"/src/{wire,templates,context,dbserver,position,signature,metadata,pdb/pdb,anlz/anlz,nfs/nfs_stub,onelibrary/onelibrary_stub}.c \
    -o "build/key/$name"
done
