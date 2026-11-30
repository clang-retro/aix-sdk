#!/bin/sh
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
# Copyright (c) 2026 clang-retro contributors
#
# Build the AIX sysroot for static programs on 32-bit PowerPC (AIX 4 and
# later): picolibc with its AIX layer and the compiler-rt builtins, for
# the PowerPC 601, which every system running AIX 4 or 5 can run.
#
#   BIN=... LLVM_SRC=... PICOLIBC_SRC=... ./build-sysroot.sh OUT
#
#   BIN           directory with clang, xcoff-ld, llvm-ar and the other
#                 LLVM tools (clang-retro/llvm, with the PowerPC back end)
#   LLVM_SRC      clang-retro/llvm checkout (compiler-rt)
#   PICOLIBC_SRC  clang-retro/picolibc checkout
#   WORK          build directory (default: ./build-aix)
#   MCPU          CPU the AIX 4 and later libraries are built for
#                 (default: 601)
#
# OUT gets the layout clang's AIX driver links against with xcoff-ld (it
# is the default sysroot when it is ../powerpc-ibm-aix from clang's bin
# directory; otherwise pass it with --sysroot):
#
#   usr/include/  picolibc's headers
#   usr/lib/      crt0.o libc.a libm.a libclang_rt.builtins.a
#   usr/lib/aix4/ (4.1 to 4.3), aix5/ (5.1 to 5.3), aix7/ (6.1 and later):
#                 unix.exp  what the library imports from /unix on them
#                 libaix.a  the calls whose kernel names differ by release
#   usr/lib/aix3/ AIX 3, on the POWER, which lacks some PowerPC
#                 instructions: crt0.o libc.a libm.a libclang_rt.builtins.a
#                 built for -mcpu=rios1, with AIX 4's libaix.a and unix.exp
#                 (3.2 exports the same calls)
#
# Everything in it can be redistributed. Nothing from IBM is used.
set -e
out=${1:?usage: build-sysroot.sh OUT}
: "${BIN:?set BIN}" "${LLVM_SRC:?set LLVM_SRC}" "${PICOLIBC_SRC:?set PICOLIBC_SRC}"
WORK=${WORK:-$PWD/build-aix}
mkdir -p "$out/usr/include" "$out/usr/lib" "$WORK"
out=$(cd "$out" && pwd) WORK=$(cd "$WORK" && pwd)
PATH=$BIN:$PATH
export PATH
# No OS version in the triple: meson would read it as the compiler's
# version. The CPU is given instead.
triple=powerpc-ibm-aix

"$BIN/clang" --target=$triple -print-targets | grep -qw ppc32 ||
  { echo "$BIN/clang has no PowerPC back end" >&2; exit 1; }
[ -x "$BIN/xcoff-ld" ] ||
  { echo "$BIN has no xcoff-ld (lld with XCOFF support)" >&2; exit 1; }

# build CPU LIBDIR: picolibc and the compiler-rt builtins for CPU, into
# LIBDIR (the headers into usr/include).
build() {
  cpu=$1 lib=$2 flags=-mcpu=$1
  w=$WORK/$cpu
  mkdir -p "$lib" "$w"

  # picolibc, with its malloc on top of the AIX layer's sbrk.
  pb=$w/picolibc pi=$w/picolibc-install
  rm -rf "$pb" "$pi"
  meson setup "$pb" "$PICOLIBC_SRC" \
    --cross-file "$PICOLIBC_SRC/scripts/cross-clang-powerpc-ibm-aix.txt" \
    -Dc_args="$flags" \
    -Dos-aix=true -Dmultilib=false -Dpicocrt=false \
    -Dsemihost=false -Dtests=false -Dposix-console=true -Dsingle-thread=true \
    -Dthread-local-storage=false -Dspecsdir=none \
    --prefix="$pi" >"$w/picolibc.log" 2>&1 ||
    { tail -20 "$w/picolibc.log"; exit 1; }
  ninja -C "$pb" install >>"$w/picolibc.log" 2>&1 ||
    { grep -E 'error|FAILED' "$w/picolibc.log" | head -20; exit 1; }
  cp -R "$pi/include/." "$out/usr/include/"
  for f in crt0.o libc.a libm.a; do
    cp "$pi/lib/$f" "$lib/"
  done

  # compiler-rt builtins: 64-bit division and the like. They are built
  # with the sysroot, so the driver finds picolibc's headers, not the
  # host's.
  bb=$w/builtins
  rm -rf "$bb"
  cmake -G Ninja -S "$LLVM_SRC/compiler-rt/lib/builtins" -B "$bb" \
    -DCMAKE_SYSTEM_NAME=Generic -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER="$BIN/clang" -DCMAKE_ASM_COMPILER="$BIN/clang" \
    -DCMAKE_CXX_COMPILER="$BIN/clang++" \
    -DCMAKE_C_COMPILER_TARGET=$triple \
    -DCMAKE_CXX_COMPILER_TARGET=$triple \
    -DCMAKE_ASM_COMPILER_TARGET=$triple \
    -DCMAKE_C_FLAGS="$flags --sysroot=$out" -DCMAKE_ASM_FLAGS="$flags --sysroot=$out" \
    -DCMAKE_AR="$BIN/llvm-ar" -DCMAKE_RANLIB="$BIN/llvm-ranlib" \
    -DCMAKE_NM="$BIN/llvm-nm" \
    -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
    -DCOMPILER_RT_DEFAULT_TARGET_ONLY=ON -DCOMPILER_RT_BAREMETAL_BUILD=ON \
    -DCOMPILER_RT_OS_DIR=aix -DLLVM_CMAKE_DIR="$BIN/../lib/cmake/llvm" \
    >"$w/builtins.log" 2>&1 ||
    { tail -20 "$w/builtins.log"; exit 1; }
  ninja -C "$bb" >>"$w/builtins.log" 2>&1 ||
    { grep -E 'error|FAILED' "$w/builtins.log" | head -20; exit 1; }
  cp "$bb"/lib/aix/libclang_rt.builtins-*.a "$lib/libclang_rt.builtins.a"
}

# AIX 4 and later, on PowerPC.
build "${MCPU:-601}" "$out/usr/lib"
# The kernel calls each group of AIX releases exports (clang picks the
# directory from the target's version).
for r in aix4 aix5 aix7; do
  rm -rf "$out/usr/lib/$r"
  cp -R "$pi/lib/$r" "$out/usr/lib/$r"
done

# AIX 3, on the POWER.
rm -rf "$out/usr/lib/aix3"
build rios1 "$out/usr/lib/aix3"
cp "$pi/lib/aix4/libaix.a" "$pi/lib/aix4/unix.exp" "$out/usr/lib/aix3/"
echo "sysroot written to $out"
