# AIX PS/2

AIX PS/2 (1.1 to 1.3, for the PS/2 models 70 and 80 and later) is a
different system on the 80386: a System V Release 3 kernel from Locus with
BSD additions, and i386 COFF programs. clang's `i386-ibm-aixps2` target
compiles for it; its sysroot is picolibc with its AIX PS/2 layer
(`libos/aixps2`) and the builtins, for the i386.

    BIN=.../bin LLVM_SRC=llvm PICOLIBC_SRC=picolibc ./build-sysroot-ps2.sh <bin>/../i386-ibm-aixps2
    clang --target=i386-ibm-aixps2 hello.c -o hello
    cc -o aixps2run tools/aixps2run.c && ./aixps2run ./hello

clang links with ld.lld and the sysroot's `aixps2.ld` and then writes the
COFF program (magic 0x175, demand paged) with `llvm-elf2coff`: the text at
0x100d0, the data at 0x400000 plus the text's end modulo 4K, so that each
section's address matches its offset in the file as the kernel pages them
in. AIX PS/2's own `ld` puts the text 64K lower, in page 0; the higher
one leaves the low pages unmapped and lets Linux load the program, which
maps nothing below `vm.mmap_min_addr` (64K on most distributions).

System calls go through `lcall $7,$0`, with the System V numbers for the
old calls and AIX PS/2's own for `rename`, `gettimeofday`, `statx` and
`fstatx`, all as in AIX PS/2 1.3's libc. The library also uses the
System V calls `link`, `chmod`, `utime`, `fcntl`, `getdents`, `statfs`,
`fstatfs`, `poll` and `pause`. The numbers of `symlink`, `readlink`,
`truncate` and `fchmod` on AIX PS/2 are not known, thus these calls fail
with `ENOSYS`. `tools/aixps2run.c` runs the
programs on an x86 Linux host that runs 32-bit programs: it wraps the COFF
file in an ELF one for Linux to load and follows the program with ptrace,
making the Linux call for each AIX PS/2 one, like sco-sdk's scorun.
`tests/run-tests-ps2.sh` builds abitest and hello at `-O0`, `-O2` and
`-Os` and for the i486, and the C++26 test, and runs them there. None of it has run on a real
AIX PS/2 system yet.
