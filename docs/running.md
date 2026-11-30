# Running programs on Linux

`tools/aixrun.c` builds with any C compiler (Linux, macOS or Windows) into
an interpreter for 32-bit PowerPC that loads a static AIX program,
applies its loader relocations, binds its `/unix` imports to emulated
kernel calls and runs it.

    aixrun [-v] [-k] [-p] [-r 3|4|5|7] PROGRAM [ARGS...]

`-v` prints each kernel call and `-k` lists the calls aixrun knows. `-r`
binds only the names that release's `/unix` exports, so a program that
would not load there fails. `-p` stops at any instruction the POWER
lacks; `-r 3` implies it. Only the calls the sysroot's C library makes
are emulated.
