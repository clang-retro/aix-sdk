# What a program is

clang's AIX driver links a 32-bit XCOFF executable with xcoff-ld, the
way IBM documents static linking (`ld -bnso -bI:/lib/syscalls.exp`):

- `.text` at 0x10000000 and `.data` (with the TOC at its end) at
  0x20000000, where AIX's binder puts them. The entry point is the
  `__start` function descriptor.
- AIX has no system call numbers. The kernel exports its calls by name
  from `/unix`, and the system loader binds a program's imports to them
  when it starts. xcoff-ld makes the glue code (glink) that calls them
  through their descriptors.
- A few calls changed names between releases (`getpid` became `_getpid`
  in 5.1, `gettimer` became `appgettimer`, and 7 has `kopen` where earlier
  releases have `open`). So the sysroot has `usr/lib/aix4` (4.1 to 4.3),
  `aix5` (5.1 to 5.3) and `aix7` (6.1 and later), each with the release's
  `unix.exp` import list and a small `libaix.a`. clang picks one from the
  target's version: `powerpc-ibm-aix4.3`, `powerpc-ibm-aix5.3`,
  `powerpc-ibm-aix7.2`. A triple with no version means `aix7`.
- The kernel stores the error number of a failed call in its own `errno`,
  which programs import from `/unix`; the C library maps AIX's error
  numbers to its own when the program reads `errno`.
- Static constructors and destructors (clang's `__sinit` and `__sterm`
  functions) are collected by xcoff-ld and run by the startup code and
  `exit`.
- The code is for the PowerPC 601, clang's default for AIX 4 and 5, so
  it runs on every machine those releases support. For AIX 3
  (`powerpc-ibm-aix3.2`), clang's default is `-mcpu=rios1`, the POWER
  processors of the first RS/6000s: it leaves out the PowerPC-only
  instructions (`divw`, `mulhw`, `extsb`, `subf`, single-precision
  arithmetic, `fctiwz`, `lwarx`), and the sysroot's `usr/lib/aix3` has
  the C library and builtins built that way. Code for the POWER runs on
  the later PowerPCs too. `-mcpu=603` and
  `-mcpu=604` work too. Leave `pwr3`, `pwr4` and `pwr5` alone for now:
  clang turns on AltiVec for them, which those processors lack.

Every name the C library imports was checked against the
`/usr/lib/syscalls.exp` (`syscalls.imp` from 5.1) of AIX 3.2.5, 4.1,
4.2, 4.3, 5.1, 5.2, 5.3 and 7.2. AIX 3.2 exports the same calls as 4.1
to 4.3, with the same error numbers, open flags and `struct stat`, so
`aix3` uses AIX 4's import list. AIX 6.1 and 7.1 were not checked and are assumed
to match 7.2. Not done yet: 64-bit programs, and linking against AIX's
shared `libc.a`.
