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
- `thread_local` variables. clang compiles them as emulated TLS
  (`__emutls_get_address` in picolibc), because these kernels give no
  thread pointer to a static program. On AIX, clang calls
  `__pt_atexit_np` for the destructors. picolibc supplies it.
- `std::chrono::steady_clock` and `system_clock`. The C library makes
  `clock_gettime` from `gettimeofday`. The monotonic clock does not go
  back when the date is set back.
- `std::random_device`, which reads `/dev/urandom` or `/dev/random`.
- 64-bit atomic operations. picolibc does them as plain operations. This
  is safe because the program has one thread.
- `<filesystem>`: paths, files, `file_size`, `remove` and `rename`.

## Limits

- Threads: there is no `std::thread`, `std::mutex` or other thread
  support. The C library has no threads for AIX or AIX PS/2.
- `<filesystem>` cannot list a directory, make links, change the
  permissions or the size of a file, read the current directory or the
  free space of a file system. These operations fail with `ENOSYS`
  (`std::errc::function_not_supported`). The names and numbers of these
  kernel calls are not known for each AIX release, thus the C library
  does not use them.
- Locales: only the `"C"` locale.
- Time zones: `std::chrono::tzdb` and `zoned_time` are not in the library.

## The test

`examples/cxx26test.cpp` checks the parts above.

- `tests/run-tests.sh` builds it for AIX 4.3 with `-O0` and `-O2`, and
  for AIX 3.2 with `-O2`, and runs it in aixrun.
- `tests/run-tests-ps2.sh` builds it with `-O0` and `-O2` and runs it in
  aixps2run.

Set `CXXTEST=no` to skip it. `build-sysroot.sh` and
`build-sysroot-ps2.sh` build the library with `tools/build-libcxx.sh`.
Set `CXXLIB=no` to build a sysroot without it.
