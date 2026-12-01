# Completeness

Completeness is the percentage of the AIX C library API that the
sysroot has. The reference is the C library of IBM AIX 4.3.2.

**Result: 34%** (427 of 1262 functions).

## Result for each area

Sysroot: the `powerpc-ibm-aix` sysroot that the Check workflow built
from aix-sdk `da091b3` on 30 November 2026.

| Area | Present | Reference | Completeness |
|---|---:|---:|---:|
| ISO C headers | 250 | 313 | 80% |
| Math library (libm) | 72 | 79 | 91% |
| POSIX and X/Open headers | 70 | 284 | 25% |
| Networking and RPC | 33 | 306 | 11% |
| AIX and other extensions | 2 | 280 | 1% |
| **Total** | **427** | **1262** | **34%** |

The areas are:

- **ISO C headers**: functions that an ISO C header declares, for
  example `stdio.h`, `stdlib.h`, `string.h`, `time.h` and `wchar.h`.
  AIX also declares some of its own functions in these headers, for
  example `fopen64` and `wsprintf`.
- **Math library (libm)**: the functions in AIX's `libm.a`.
- **POSIX and X/Open headers**: functions that a POSIX or X/Open
  header declares, for example `unistd.h`, `signal.h`, `termios.h`,
  `sys/stat.h`, `pwd.h` and `semaphore.h`.
- **Networking and RPC**: functions in `sys/socket.h`, `netdb.h`,
  `resolv.h`, `arpa/`, `netinet/`, `rpc/` and `rpcsvc/`.
- **AIX and other extensions**: all other functions, for example the
  `usersec.h` security calls, `NLregexp.h`, `fpxcp.h` and `ldfcn.h`.

When more than one header declares a function, the first area in the
list above that applies is used.

## The large gaps

- Processes and signals: `fork`, `waitpid`, `sigaction`, `alarm` and
  the signal set functions.
- File descriptors: `dup`, `dup2`, `fcntl`, `ioctl`, `lstat`,
  `getcwd`.
- Terminals: the `tc*` and `cf*` functions.
- Sockets and the resolver: all of `sys/socket.h`, `netdb.h` and
  `arpa/inet.h`. Only the XDR functions are present.
- Message catalogs: `catopen`, `catgets`, `catclose`.
- Real-time functions: `sem_*`, `mq_*`, `sched_*`, `timer_*`.

## Method

### The reference

1. Read the `bos.rte.libc` and `bos.adt` install images from AIX
   4.3.2 CD 1.
2. Get the functions that `libc.a` exports. These are the exported
   symbols of the descriptor class (`XMC_DS`) in the loader section of
   its `shr.o` member.
3. Get the functions in the global symbol table of `libm.a`.
4. Remove each name that starts with `_`. These names are internal.
5. Remove each function that no header in `/usr/include` declares.
   These functions are internal too.
6. Put each function in an area. The headers that declare it and the
   library that has it give the area.
7. Count a function that is in `libc.a` and `libm.a` one time only, in
   the math area.

The CD 1 image that gave the result above has this SHA-256:
`246c5fed5d00da7aa5b4c7352cbb45621d515534500f060d700aafdbc3f6532e`.

AIX 4.3 is the reference because it is in the middle of the releases
that the SDK supports, and its C library is UNIX 98 branded.

### The sysroot

A function is present when `libc.a`, `libm.a` or
`libclang_rt.builtins.a` in the sysroot defines it as a global symbol.
`llvm-nm -g --defined-only` gives these symbols.

### Limits

- The method counts functions. It does not count macros, types,
  variables or headers.
- The method does not test what a function does. A present function
  can return an error on AIX, for example `ENOSYS`.
- All functions have the same weight. `printf` and `xdr_u_hyper` count
  the same.
- The reference is only `libc.a` and `libm.a`. Other AIX libraries,
  for example `libpthreads.a`, `libcurses.a`, `libX11.a` and
  `libbsd.a`, are not in the reference.
- On AIX, the kernel exports some system calls, for example `open`,
  `close` and `kill`. `libc.a` does not export them, so they are not in
  the reference.
- The AIX PS/2 sysroot is not measured. There is no AIX PS/2
  reference yet.

## Measure again

You must have your own copy of the AIX 4.3.2 CD 1 image. Do not commit
the reference list to this repository, because it comes from IBM's
files.

1. Make the reference list. This step takes approximately 2 minutes.

        python3 tools/completeness.py ref aix-4.3.2-cd1.iso aix432-ref.tsv

2. Build the sysroot. Refer to [building.md](building.md). Or download
   the `powerpc-ibm-aix-sysroot` artifact of the Check workflow.
3. Compare the sysroot with the reference list.

        python3 tools/completeness.py measure aix432-ref.tsv sysroot/powerpc-ibm-aix --markdown

   The command writes the table to standard output. It writes each
   function that is not present to standard error.
4. Update the table in this file and the percentage in
   [README.md](../README.md).
