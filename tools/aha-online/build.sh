#!/bin/bash
# Build aha_online and tlstest for the PCM 3.1 (QNX 6.3, SH-4, little-endian) with the
# Linux sh4-linux-gnu toolchain and stub libraries: the stubs only name the functions and
# carry the SONAMEs, and the unit's ldqnx.so.2 binds them to its real libc.so.2 and
# libsocket.so.2 at load time (tools/sh4-toolchain's method and its crt_libc.S start-up).
#
# HTTPS: BearSSL from source ($BEARSSL, default ~/src/BearSSL:
# git clone https://www.bearssl.org/git/BearSSL), built here into a static library with
# its system RNG and clock off (net.c gives both). libgcc is linked statically for the
# helpers BearSSL's 64-bit code may call (they are plain computation, nothing of glibc's);
# it comes after the stubs, so the unit's own __set_fpscr is used, not libgcc's.
# _FORTIFY_SOURCE is off: Ubuntu's compiler would call glibc's __memcpy_chk & co.
#
#   bash tools/aha-online/build.sh          (Linux or WSL: apt install gcc-sh4-linux-gnu)
#
# Output: tools/aha-online/build/aha_online and build/tlstest (build/ is not tracked);
# modules/online-services/bin/aha_online is a copy of the first.
# Host test: tools/aha-online/test.sh
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
FORGE="$HERE/../sh4-toolchain"
BEARSSL="${BEARSSL:-$HOME/src/BearSSL}"
CC="${CC:-sh4-linux-gnu-gcc}"
LD="${LD:-sh4-linux-gnu-ld}"
AR="${AR:-sh4-linux-gnu-ar}"
OUT="$HERE/build/obj"
mkdir -p "$OUT/stub" "$OUT/bearssl"
CFLAGS="-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -O2 -Wall -Wextra -Wno-unused-parameter -fno-stack-protector -ffreestanding -fno-builtin -ffunction-sections -fdata-sections"
BRFLAGS="-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -O2 -fno-stack-protector -ffreestanding -ffunction-sections -fdata-sections \
 -DBR_USE_URANDOM=0 -DBR_USE_GETENTROPY=0 -DBR_USE_UNIX_TIME=0 -DBR_USE_WIN32_RAND=0 \
 -DBR_USE_WIN32_TIME=0 -DBR_RDRAND=0 -DBR_POWER8=0 -DBR_AES_X86NI=0 -DBR_SSE2=0 \
 -DBR_64=0 -DBR_INT128=0 -DBR_UMUL128=0 -DBR_LOMUL=1"

# BearSSL, once (delete $OUT/bearssl to rebuild)
LIBBR="$OUT/bearssl/libbearssl.a"
if [ ! -f "$LIBBR" ]; then
    [ -f "$BEARSSL/inc/bearssl.h" ] || { echo "build: no BearSSL at $BEARSSL" >&2; exit 1; }
    objs=()
    for f in "$BEARSSL"/src/*/*.c "$BEARSSL"/src/*.c; do
        o="$OUT/bearssl/$(basename "$(dirname "$f")")_$(basename "${f%.c}").o"
        "$CC" -c $BRFLAGS -I"$BEARSSL/inc" -I"$BEARSSL/src" "$f" -o "$o" &
        objs+=("$o")
        while [ "$(jobs -rp | wc -l)" -ge 8 ]; do sleep 0.05; done
    done
    wait
    "$AR" rcs "$LIBBR" "${objs[@]}"
    echo "built $LIBBR (${#objs[@]} files)"
fi
LIBGCC="$("$CC" -print-libgcc-file-name)"

"$CC" -shared -nostdlib -fPIC -Wl,-soname,libc.so.2 "$HERE/stub_libc.c" -o "$OUT/stub/libc.so.2"
"$CC" -shared -nostdlib -fPIC -Wl,-soname,libsocket.so.2 "$HERE/stub_libsocket.c" -o "$OUT/stub/libsocket.so.2"
for f in aha_core aha_online icons net tlstest; do
    "$CC" -c $CFLAGS -I"$BEARSSL/inc" "$HERE/$f.c" -o "$OUT/$f.o"
done
"$CC" -c "$FORGE/crt_libc.S" -o "$OUT/crt_libc.o"

link() {                                    # link OUTPUT objects...
    local exe="$1"; shift
    # 4 KiB segment alignment, the unit's page size: ld's 64 KiB default pads the file
    # with up to 60 KiB of zeros between text and data
    "$LD" -o "$exe" -e _start --dynamic-linker=/usr/lib/ldqnx.so.2 --gc-sections \
        -z max-page-size=0x1000 -z common-page-size=0x1000 \
        "$OUT/crt_libc.o" "$@" "$LIBBR" "$OUT/stub/libc.so.2" "$OUT/stub/libsocket.so.2" "$LIBGCC"
    # every name it needs must be one the stubs carry: anything else would not resolve on
    # the unit
    local needed given missing
    needed=$(sh4-linux-gnu-nm -u "$exe" | awk '{print $2}' | sort -u)
    given=$(sh4-linux-gnu-nm -D --defined-only "$OUT/stub/libc.so.2" "$OUT/stub/libsocket.so.2" | awk 'NF == 3 {print $3}' | sort -u)
    missing=$(comm -23 <(echo "$needed") <(echo "$given"))
    if [ -n "$missing" ]; then
        echo "build: $(basename "$exe") needs names the unit's libraries do not give: $missing" >&2; exit 1
    fi
    echo "built $exe ($(stat -c %s "$exe") bytes)"
}
link "$HERE/build/aha_online" "$OUT/aha_core.o" "$OUT/aha_online.o" "$OUT/icons.o" "$OUT/net.o"
link "$HERE/build/tlstest" "$OUT/tlstest.o" "$OUT/net.o"
