#!/bin/sh
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
# Copyright (c) 2026 clang-retro contributors
#
# Build the examples for 32-bit AIX and run them in aixrun (tools/aixrun.c,
# which runs static 32-bit AIX programs on Linux, macOS and Windows).
#
#   CC=.../bin/clang SYSROOT=... AIXRUN=... tests/run-tests.sh [OUT]
#
# CC is clang from clang-retro/llvm (with xcoff-ld beside it; CXX, default
# $CC++, is clang++; CXXTEST=no skips the C++ test) and SYSROOT the
# sysroot made by build-sysroot.sh. AIXRUN is the aixrun program
# (default: built from tools/aixrun.c with the host's cc into OUT). OUT
# (default ./tests-out) gets the programs and their output.
#
# The tests build for clang's default CPU on AIX 4.3 (the 601), and for
# the 603 and the 604 too, and for AIX 3.2 on the POWER (rios1). (clang gives -mcpu=pwr3, pwr4 and pwr5 AltiVec,
# which those POWER processors do not have, so they are not tested.)
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
CC=${CC:-clang}
CXX=${CXX:-${CC}++}
: "${SYSROOT:?set SYSROOT}"
out=${1:-$PWD/tests-out}
mkdir -p "$out"
out=$(cd "$out" && pwd)
if [ -z "${AIXRUN:-}" ]; then
  AIXRUN=$out/aixrun
  ${HOSTCC:-cc} -O2 -Wall -o "$AIXRUN" "$here/tools/aixrun.c" -lm
fi
fail=0

ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=1; }

# name expected-status expected-text program args...
# RELEASE (3, 4, 5 or 7) makes aixrun bind only what that release exports.
check() {
  name=$1 status=$2 text=$3 prog=$4
  shift 4
  set +e
  (cd "$out" && ABITEST=yes "$AIXRUN" -r "${RELEASE:-4}" "$prog" "$@") >"$out/$name.log" 2>&1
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

# The versioned triple picks the 601 and the clang-retro link (xcoff-ld,
# the SDK's crt0.o, libc, and the AIX 4 libaix and unix.exp).
flags="--target=powerpc-ibm-aix4.3 --sysroot=$SYSROOT -fuse-ld=lld -Wall -Werror"
for o in -O0 -O2 -Os; do
  n=aix$o
  if $CC $flags $o "$here/examples/abitest.c" -o "$out/abitest$n"; then
    ok "build abitest$n"
    check "abitest$n" 0 "abitest: destructor ran" "./abitest$n" one "two words"
  else
    bad "build abitest$n"
  fi
done
for m in 603 604; do
  if $CC $flags -mcpu=$m -O2 "$here/examples/abitest.c" -o "$out/abitest-$m"; then
    ok "build abitest-$m"
    check "abitest-$m" 0 "abitest: destructor ran" "./abitest-$m" one "two words"
  else
    bad "build abitest-$m"
  fi
done
# AIX 3, on the POWER: aixrun -r 3 stops at any PowerPC-only instruction.
for o in -O0 -O2 -Os; do
  n=aix3.2$o
  if $CC --target=powerpc-ibm-aix3.2 --sysroot=$SYSROOT -fuse-ld=lld -Wall -Werror \
      $o "$here/examples/abitest.c" -o "$out/abitest-$n"; then
    ok "build abitest-$n"
    RELEASE=3; check "abitest-$n" 0 "abitest: destructor ran" "./abitest-$n" one "two words"; RELEASE=
  else
    bad "build abitest-$n"
  fi
done
# The other groups of releases, whose kernels name some calls differently
# (clang's default CPU for 7.2 is the POWER7, so the 604 is given).
for r in 5.3:5: 7.2:7:-mcpu=604; do
  t=${r%%:*} rest=${r#*:} rel=${rest%%:*} cpu=${rest#*:}
  if $CC --target=powerpc-ibm-aix$t --sysroot=$SYSROOT -fuse-ld=lld -Wall -Werror \
      $cpu -O2 "$here/examples/abitest.c" -o "$out/abitest-aix$t"; then
    ok "build abitest-aix$t"
    RELEASE=$rel; check "abitest-aix$t" 0 "abitest: destructor ran" "./abitest-aix$t" one "two words"; RELEASE=
  else
    bad "build abitest-aix$t"
  fi
done
if $CC $flags -O2 "$here/examples/hello.c" -o "$out/hello"; then
  ok "build hello"
  check "hello" 0 "Hello, world from ./hello! 42 123456789 3.25" "./hello"
else
  bad "build hello"
fi
# C++26 with libc++, exceptions, RTTI, thread_local and <filesystem>
# (examples/cxx26test.cpp), with threads, time zones (tzdata.zi in the
# sysroot, TZDIR) and the UTF-8 locale. AIX 3.2 has the library built for
# the POWER.
if [ "${CXXTEST:-yes}" != no ]; then
  TZDIR=$(cd "$SYSROOT" && pwd)/usr/share/zoneinfo
  export TZDIR
  for t in aix4.3:-O0:4 aix4.3:-O2:4 aix3.2:-O2:3; do
    v=${t%%:*} rest=${t#*:} o=${rest%%:*} rel=${rest#*:}
    n=$v$o
    if $CXX --target=powerpc-ibm-$v --sysroot=$SYSROOT -fuse-ld=lld -Wall -Werror \
        -std=c++26 -fexperimental-library $o "$here/examples/cxx26test.cpp" -o "$out/cxx26test-$n"; then
      ok "build cxx26test-$n"
      RELEASE=$rel; check "cxx26test-$n" 0 "cxx26test: static destructor ran" "./cxx26test-$n"
      RELEASE=
    else
      bad "build cxx26test-$n"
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
# What AIX's loader runs: a 32-bit XCOFF executable (magic 0x01DF) whose
# entry is the __start descriptor, with a loader section that imports the
# kernel calls from /unix.
readobj=${READOBJ:-$(dirname "$CC")/llvm-readobj}
h=$("$readobj" --file-headers --auxiliary-header --loader-section-header \
  --loader-section-symbols "$out/hello" 2>&1)
if echo "$h" | grep -q 'Magic: 0x1DF' &&
   echo "$h" | grep -q 'Flags: 0x1007' &&
   echo "$h" | grep -q 'Name: __start' &&
   echo "$h" | grep -q 'Name: kwritev' &&
   echo "$h" | grep -q 'Name: errno' &&
   echo "$h" | grep -q 'ImportFileID: 0x1'; then
  ok "hello is a 32-bit XCOFF program importing from /unix"
else
  bad "hello is not a 32-bit XCOFF program importing from /unix"; echo "$h"
fi
exit $fail
