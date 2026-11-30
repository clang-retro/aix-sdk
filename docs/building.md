# Building the sysroot

Use these commands to build the sysroot, compile a program and run it:

    BIN=.../bin LLVM_SRC=llvm PICOLIBC_SRC=picolibc ./build-sysroot.sh <bin>/../powerpc-ibm-aix
    clang --target=powerpc-ibm-aix4.3 hello.c -o hello
    cc -o aixrun tools/aixrun.c -lm && ./aixrun ./hello

The variables are:

- `BIN`: the directory that has clang, xcoff-ld and the LLVM tools.
- `LLVM_SRC`: a checkout of clang-retro/llvm. The script uses it for
  compiler-rt.
- `PICOLIBC_SRC`: a checkout of clang-retro/picolibc.

By default, clang finds the sysroot in `<bin>/../powerpc-ibm-aix`. If you
put the sysroot in a different directory, give it with `--sysroot` and
add `-fuse-ld=lld`.

The C library is [picolibc](https://github.com/clang-retro/picolibc) with
its AIX layer (`libos/aix`). The repository and the sysroot do not have
files from IBM.
