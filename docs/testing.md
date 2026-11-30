# Tests

    CC=$BIN/clang SYSROOT=sysroot tests/run-tests.sh tests-out

builds `examples/abitest.c` (calls, struct return, 64-bit, 128-bit and
floating point arithmetic, varargs, setjmp, static constructors, malloc,
files, directories, errors, the command line and time) at `-O0`, `-O2`
and `-Os`, for three CPUs and for AIX 3.2 (on the POWER, at the three
levels too), 4.3, 5.3 and 7.2, and
`examples/hello.c`, and runs them in aixrun with each release's names. It also checks the XCOFF headers. The CI does the same with clang
from clang-retro/llvm's `llvm-prebuilt` release.
