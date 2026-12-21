# C++

The AIX and AIX PS/2 sysroots have the C++ standard library of LLVM:
libc++, libc++abi and libunwind. You can compile C++26 programs
(`-std=c++26`) and programs for all of the earlier standards. Exceptions
and RTTI operate.

    clang++ --config=aix.cfg -std=c++26 -O2 hello.cpp -o hello
    clang++ --target=i386-ibm-aixps2 -std=c++26 -O2 hello.cpp -o hello

Use `clang++` to link. It adds `-lc++`.

## How exceptions find the unwind data

- AIX (XCOFF): libunwind reads the traceback table that clang puts after
  each function. The sysroot builds libunwind with
  `LIBUNWIND_XCOFF_REGISTERS_IN_C`, which saves and restores the
  registers in C code.
- AIX PS/2 (COFF): the linker script defines `__eh_frame_start` and
  `__eh_frame_end` around the `.eh_frame` data. libunwind reads the
  unwind tables between these two symbols.

## What you can use

- Exceptions, RTTI, coroutines, `<ranges>`, `<format>`, `<print>`,
  `<expected>`, `<mdspan>`, `<flat_map>`, iostreams.
- Threads: `std::thread`, `std::jthread`, mutexes, condition variables,
  futures, latches and barriers. The threads are in user mode, on one
  kernel thread, and the scheduler is cooperative: a thread runs until it
  waits, sleeps or yields. On AIX (PowerPC) the context switch is
  `libos/unix/unix-context-xcoff.c` of picolibc.
- `thread_local` variables. clang compiles them as emulated TLS
  (`__emutls_get_address` in picolibc), because these kernels give no
  thread pointer to a static program. On AIX, clang calls
  `__pt_atexit_np` for the destructors. picolibc supplies it.
- `std::chrono::steady_clock` and `system_clock`. The C library makes
  `clock_gettime` from `gettimeofday`. The monotonic clock does not go
  back when the date is set back.
- The time zone database (`std::chrono::tzdb`, `locate_zone`,
  `zoned_time`), with `-fexperimental-library`. libc++ reads `tzdata.zi`
  from the directory in `TZDIR`, or else from `/usr/share/zoneinfo`. The
  sysroots have the file in `usr/share/zoneinfo`: copy it to the target
  system.
- The `"C.UTF-8"` locale.
- `std::random_device`, which reads `/dev/urandom` or `/dev/random`.
- 64-bit atomic operations. picolibc does them as plain operations. This
  is safe because only one thread runs at a time.
- `<filesystem>`: paths, files, `file_size`, `remove` and `rename`.
- AIX PS/2 also: `directory_iterator`, `remove_all`, hard links,
  permissions, `current_path`, `canonical` and `space`. These use the
  System V Release 3 calls (`link` 9, `chmod` 15, `utime` 30, `statfs`
  35, `fcntl` 62, `getdents` 81, `poll` 87), which AIX PS/2 numbers as
  System V does for its old calls.

## Limits

- AIX (PowerPC): `<filesystem>` cannot list a directory, make links,
  change the permissions or the size of a file, read the current
  directory or the free space of a file system. These operations fail
  with `ENOSYS` (`std::errc::function_not_supported`). The kernel exports
  these calls by name (`/unix`), and no source that we can use names them
  for each AIX release, thus the C library does not import them.
- AIX (PowerPC): a thread that sleeps waits in a loop that reads the
  clock, for the same reason (no sleep call is imported).
- AIX PS/2: symbolic links, `resize_file` and `fchmod` fail with
  `ENOSYS`. AIX PS/2 has these calls with numbers of its own, which are
  not known.
- Threads are cooperative: there is no parallel run.
- Locales: only `"C"` and `"C.UTF-8"`.

## The test

`examples/cxx26test.cpp` checks the parts above.

- `tests/run-tests.sh` builds it for AIX 4.3 with `-O0` and `-O2`, and
  for AIX 3.2 with `-O2` (all with `-fexperimental-library`), and runs it
  in aixrun with `TZDIR` set to the sysroot's `usr/share/zoneinfo`.
- `tests/run-tests-ps2.sh` builds it with `-O0` and `-O2` and runs it in
  aixps2run.

Set `CXXTEST=no` to skip it. `build-sysroot.sh` and
`build-sysroot-ps2.sh` build the library with `tools/build-libcxx.sh`.
Set `CXXLIB=no` to build a sysroot without it.
