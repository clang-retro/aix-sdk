#!/bin/sh
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
# Copyright (c) 2026 clang-retro contributors
#
# Build the C++ standard library for a sysroot that has picolibc and the
# compiler-rt builtins: libc++, libc++abi and libunwind from
# clang-retro/llvm, with exceptions and RTTI, for C++26 (-std=c++26) and
# all of the earlier standards.
#
#   BIN=... LLVM_SRC=... TARGET=... tools/build-libcxx.sh SYSROOT
#
#   BIN       directory with clang, clang++, llvm-ar and the other LLVM tools
#   LLVM_SRC  clang-retro/llvm checkout (runtimes, libcxx, libcxxabi,
#             libunwind)
#   TARGET    the target triple, the same as for the sysroot
#   FLAGS     the CPU flags of the sysroot's libraries (such as -march=i486)
#   LIBDIR    the directory of the libraries in SYSROOT (default: usr/lib)
#   INCDIR    the directory of the headers in SYSROOT (default: usr/include)
#   CMAKE_ARGS  more cmake arguments, for one target
#   WORK      build directory (default: ./build-libcxx-$TARGET)
#   TZDATA    directory with the IANA time zone data, tzdata.zi and
#             leap-seconds.list (default: /usr/share/zoneinfo, which Linux
#             distributions fill from their tzdata package). The tz data
#             is in the public domain.
#
# SYSROOT gets:
#
#   INCDIR/c++/v1         the libc++ headers
#   LIBDIR/libc++.a       libc++, with libc++abi and libunwind in it, so
#                         that the -lc++ of the clang driver is sufficient
#   LIBDIR/libc++abi.a    libc++abi and libunwind, for drivers that link
#                         -lc++abi too
#   LIBDIR/libunwind.a    libunwind alone
#   LIBDIR/libc++experimental.a  the experimental parts of libc++
#   LIBDIR/libpthread.a   empty, when the C library has the threads
#   usr/share/zoneinfo/tzdata.zi, leap-seconds.list
#                         the time zone database of std::chrono
#
# When the C library has POSIX threads (picolibc's UNIX layer: IRIX,
# Solaris, the BSDs, SCO, AIX and AIX PS/2), the libraries have the thread
# support of C++:
# std::thread, std::jthread, mutexes, condition variables, futures, atomic
# waits and thread_local. The threads are in user mode on one kernel
# thread. Otherwise the libraries are for one thread. std::chrono's
# steady_clock needs clock_gettime. The time zone database (std::chrono::
# tzdb, with -fexperimental-library) reads tzdata.zi from $TZDIR, or else
# from /usr/share/zoneinfo. All else of the library is there: iostreams,
# locales (the "C" and "C.UTF-8" locales),
# <format>, <print>, <ranges>, <filesystem>, coroutines and
# std::random_device.
#
# These systems have no thread pointer for programs (or not on all of
# their releases). The clang driver compiles thread_local variables as
# emulated TLS: picolibc's __emutls_get_address keeps a copy for each
# thread. picolibc also has the atomic operations that the CPU cannot do
# (64-bit values on a 386 or i486, all sizes on SPARC V8).
#
# libunwind finds the unwind tables of a static ELF program through its
# ELF header (__ehdr_start) and the .eh_frame_hdr section, which the
# linker makes with --eh-frame-hdr. The clang driver passes that flag.
# On XCOFF (AIX), libunwind uses the traceback tables of the functions.
set -e
sysroot=${1:?usage: build-libcxx.sh SYSROOT}
: "${BIN:?set BIN}" "${LLVM_SRC:?set LLVM_SRC}" "${TARGET:?set TARGET}"
FLAGS=${FLAGS:-}
LIBDIR=${LIBDIR:-usr/lib}
INCDIR=${INCDIR:-usr/include}
WORK=${WORK:-$PWD/build-libcxx-$TARGET}
mkdir -p "$WORK"
sysroot=$(cd "$sysroot" && pwd) WORK=$(cd "$WORK" && pwd)
[ -f "$sysroot/$LIBDIR/libc.a" ] ||
  { echo "$sysroot/$LIBDIR has no libc.a: build the sysroot first" >&2; exit 1; }

# has FUNCTION: the sysroot's C library has FUNCTION.  XCOFF names the
# code of a function with a leading dot, so remove that dot.
syms=$("$BIN/llvm-nm" "$sysroot/$LIBDIR/libc.a" 2>/dev/null | sed -n 's/.* T \.\{0,1\}//p')
has() { echo "$syms" | grep -qx "$1"; }
# std::chrono::steady_clock needs clock_gettime and CLOCK_MONOTONIC.
monotonic=OFF
has clock_gettime && monotonic=ON
# std::thread and the rest of the thread support need the POSIX threads
# of picolibc's UNIX layer (user-mode threads on one kernel thread).
threads=OFF
has pthread_create && threads=ON
# The destructors of thread_local objects: the C library registers them
# for each thread, or libc++abi keeps them with a thread key.
atexit_impl=OFF
has __cxa_thread_atexit_impl && atexit_impl=ON

b=$WORK/runtimes i=$WORK/install
rm -rf "$b" "$i"
# shellcheck disable=SC2086
cmake -G Ninja -S "$LLVM_SRC/runtimes" -B "$b" \
  -DLLVM_ENABLE_RUNTIMES="libunwind;libcxxabi;libcxx" \
  -DCMAKE_SYSTEM_NAME=Generic -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_C_COMPILER="$BIN/clang" -DCMAKE_CXX_COMPILER="$BIN/clang++" \
  -DCMAKE_ASM_COMPILER="$BIN/clang" \
  -DCMAKE_C_COMPILER_TARGET="$TARGET" -DCMAKE_CXX_COMPILER_TARGET="$TARGET" \
  -DCMAKE_ASM_COMPILER_TARGET="$TARGET" \
  -DCMAKE_C_FLAGS="$FLAGS --sysroot=$sysroot -ffunction-sections -fdata-sections" \
  -DCMAKE_CXX_FLAGS="$FLAGS --sysroot=$sysroot -ffunction-sections -fdata-sections -D_GNU_SOURCE" \
  -DCMAKE_ASM_FLAGS="$FLAGS --sysroot=$sysroot" \
  -DCMAKE_AR="$BIN/llvm-ar" -DCMAKE_RANLIB="$BIN/llvm-ranlib" \
  -DCMAKE_NM="$BIN/llvm-nm" \
  -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
  -DCMAKE_INSTALL_PREFIX="$i" \
  -DRUNTIMES_USE_LIBC=picolibc \
  -DLIBUNWIND_ENABLE_SHARED=OFF -DLIBUNWIND_ENABLE_THREADS=$threads \
  -DLIBUNWIND_IS_BAREMETAL=ON -DLIBUNWIND_INCLUDE_TESTS=OFF \
  -DLIBUNWIND_USE_COMPILER_RT=ON \
  -DLIBCXXABI_ENABLE_SHARED=OFF -DLIBCXXABI_ENABLE_THREADS=$threads \
  -DLIBCXXABI_HAS_PTHREAD_API=$threads \
  -DLIBCXXABI_HAS_CXA_THREAD_ATEXIT_IMPL=$atexit_impl \
  -DLIBCXXABI_BAREMETAL=ON -DLIBCXXABI_USE_COMPILER_RT=ON \
  -DLIBCXXABI_USE_LLVM_UNWINDER=ON -DLIBCXXABI_ENABLE_STATIC_UNWINDER=ON \
  -DLIBCXXABI_STATICALLY_LINK_UNWINDER_IN_STATIC_LIBRARY=ON \
  -DLIBCXXABI_INCLUDE_TESTS=OFF \
  -DLIBCXX_ENABLE_SHARED=OFF -DLIBCXX_ENABLE_STATIC_ABI_LIBRARY=ON \
  -DLIBCXX_CXX_ABI=libcxxabi -DLIBCXX_USE_COMPILER_RT=ON \
  -DLIBCXX_ENABLE_THREADS=$threads -DLIBCXX_HAS_PTHREAD_API=$threads \
  -DLIBCXX_ENABLE_MONOTONIC_CLOCK=$monotonic \
  -DLIBCXX_ENABLE_RANDOM_DEVICE=ON -DLIBCXX_ENABLE_TIME_ZONE_DATABASE=ON \
  -DLIBCXX_INCLUDE_BENCHMARKS=OFF -DLIBCXX_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_TESTS=OFF \
  ${CMAKE_ARGS:-} >"$WORK/cmake.log" 2>&1 ||
  { tail -20 "$WORK/cmake.log"; exit 1; }
ninja -C "$b" install-cxx install-cxxabi install-unwind \
  >"$WORK/build.log" 2>&1 ||
  { grep -E '^FAILED|error:' "$WORK/build.log" | head -20; exit 1; }

mkdir -p "$sysroot/$INCDIR/c++" "$sysroot/$LIBDIR"
rm -rf "$sysroot/$INCDIR/c++/v1"
cp -R "$i/include/c++/v1" "$sysroot/$INCDIR/c++/v1"
for f in libc++.a libc++abi.a libunwind.a libc++experimental.a; do
  cp "$i/lib/$f" "$sysroot/$LIBDIR/"
done
# The thread code of the libraries asks the linker for -lpthread. The
# threads are in libc.a: libpthread.a is empty.
if [ $threads = ON ] && [ ! -f "$sysroot/$LIBDIR/libpthread.a" ]; then
  "$BIN/llvm-ar" rc "$sysroot/$LIBDIR/libpthread.a"
fi
# The time zone database: the target's own zoneinfo files are compiled
# (tzfile), and libc++ reads the text form, tzdata.zi.
TZDATA=${TZDATA:-/usr/share/zoneinfo}
if [ -f "$TZDATA/tzdata.zi" ]; then
  mkdir -p "$sysroot/usr/share/zoneinfo"
  for f in tzdata.zi leap-seconds.list; do
    [ ! -f "$TZDATA/$f" ] || cp "$TZDATA/$f" "$sysroot/usr/share/zoneinfo/$f"
  done
else
  echo "build-libcxx.sh: no $TZDATA/tzdata.zi: the sysroot has no time zone data" >&2
fi
echo "C++ library written to $sysroot"
