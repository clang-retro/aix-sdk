#!/bin/sh
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
# Copyright (c) 2026 clang-retro contributors
#
# Build the examples for AIX PS/2 on 32-bit x86 and run them in aixps2run
# (tools/aixps2run.c, which runs static AIX PS/2 programs on Linux).
#
#   CC=.../bin/clang SYSROOT=... AIXPS2RUN=... tests/run-tests-ps2.sh [OUT]
#
# CC is clang from clang-retro/llvm (CXX, default $CC++, is clang++;
# CXXTEST=no skips the C++ test) and SYSROOT the sysroot made by
# build-sysroot-ps2.sh. AIXPS2RUN is the aixps2run program (default: built
# from tools/aixps2run.c with the host's cc into OUT). OUT (default
# ./tests-out-ps2) gets the programs and their output.
#
# The tests build for clang's default CPU on AIX PS/2 (the i386), and for
# the i486 too.
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
CC=${CC:-clang}
CXX=${CXX:-${CC}++}
: "${SYSROOT:?set SYSROOT}"
out=${1:-$PWD/tests-out-ps2}
mkdir -p "$out"
out=$(cd "$out" && pwd)
if [ -z "${AIXPS2RUN:-}" ]; then
  AIXPS2RUN=$out/aixps2run
  ${HOSTCC:-cc} -O2 -Wall -o "$AIXPS2RUN" "$here/tools/aixps2run.c"
fi
fail=0

ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=1; }

# name expected-status expected-text program args...
check() {
  name=$1 status=$2 text=$3 prog=$4
  shift 4
  set +e
  (cd "$out" && ABITEST=yes "$AIXPS2RUN" "$prog" "$@") >"$out/$name.log" 2>&1
  got=$?
  set -e
  if [ $got -ne "$status" ]; then
    bad "$name (exit status $got, not $status)"; tail -5 "$out/$name.log"
  elif grep -q FAIL "$out/$name.log"; then
    bad "$name"; grep FAIL "$out/$name.log"
  elif [ -n "$text" ] && ! grep -qF "$text" "$out/$name.log"; then
    bad "$name (no \"$text\")"; tail -5 "$out/$name.log"
  else
    ok "$name"
  fi
}

flags="--target=i386-ibm-aixps2 --sysroot=$SYSROOT -Wall -Werror"
for o in -O0 -O2 -Os; do
  n=ps2$o
  if $CC $flags $o "$here/examples/abitest.c" -o "$out/abitest$n"; then
    ok "build abitest$n"
    check "abitest$n" 0 "abitest: destructor ran" "./abitest$n" one "two words"
  else
    bad "build abitest$n"
  fi
done
if $CC $flags -march=i486 -O2 "$here/examples/abitest.c" -o "$out/abitest-i486"; then
  ok "build abitest-i486"
  check "abitest-i486" 0 "abitest: destructor ran" "./abitest-i486" one "two words"
else
  bad "build abitest-i486"
fi
if $CC $flags -O2 "$here/examples/hello.c" -o "$out/hello"; then
  ok "build hello"
  check "hello" 0 "Hello, world from ./hello! 42 123456789 3.25" "./hello"
else
  bad "build hello"
fi
# C++26 with libc++, exceptions, RTTI, thread_local and <filesystem>
# (examples/cxx26test.cpp), with threads, time zones (tzdata.zi in the
# sysroot, TZDIR) and the UTF-8 locale.
if [ "${CXXTEST:-yes}" != no ]; then
  TZDIR=$(cd "$SYSROOT" && pwd)/usr/share/zoneinfo
  export TZDIR
  for o in -O0 -O2; do
    n=aixps2$o
    if $CXX $flags -std=c++26 -fexperimental-library $o "$here/examples/cxx26test.cpp" -o "$out/cxx26test$n"; then
      ok "build cxx26test$n"
      check "cxx26test$n" 0 "cxx26test: static destructor ran" "./cxx26test$n"
    else
      bad "build cxx26test$n"
    fi
  done
fi
# The exit status gets back to the caller.
printf 'int main(void) { return 3; }\n' >"$out/exit3.c"
if $CC $flags -O2 "$out/exit3.c" -o "$out/exit3"; then
  check "exit3" 3 "" "./exit3"
else
  bad "build exit3"
fi
# What AIX PS/2's kernel loads: an i386 COFF program with AIX PS/2's magic
# (0x175), demand paged (0x10b), with the text, data and bss sections and
# each at its file offset modulo 4K.
if python3 - "$out/hello" <<'PY'
import struct, sys
d = open(sys.argv[1], 'rb').read()
magic, nscns, _, _, _, opt, flags = struct.unpack('<HHIIIHH', d[:20])
assert magic == 0x175 and opt == 28 and flags & 2, (hex(magic), opt, flags)
assert struct.unpack('<H', d[20:22])[0] == 0x10b
names = []
for i in range(nscns):
    s = d[48 + 40 * i:88 + 40 * i]
    name = s[:8].rstrip(b'\0').decode()
    vaddr, size, off = struct.unpack('<III', s[12:24])
    names.append(name)
    if name != '.bss' and size:
        assert vaddr % 4096 == off % 4096, name
assert names == ['.text', '.data', '.bss'], names
PY
then
  ok "hello is an AIX PS/2 COFF program"
else
  bad "hello is not an AIX PS/2 COFF program"
fi
exit $fail
