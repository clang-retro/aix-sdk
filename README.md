# aix-sdk

[![built with clang-retro](https://clang-retro.github.io/assets/brand/badges/built-with.svg)](https://clang-retro.github.io/)
[![target: AIX](https://clang-retro.github.io/assets/brand/badges/aix.svg)](https://github.com/clang-retro/aix-sdk)

The AIX SDK has a sysroot, examples and tests for IBM AIX on 32-bit
PowerPC and for AIX PS/2 on 32-bit x86. Use it with clang and its XCOFF
linker from [clang-retro/llvm](https://github.com/clang-retro/llvm). You
can build programs on Linux and Windows. You do not need files from IBM.

Completeness: 34% of the AIX 4.3 C library API. Refer to
[docs/completeness.md](docs/completeness.md).

| System | Releases | State |
|---|---|---|
| IBM AIX | 3.2 (POWER) | static programs work, tested in aixrun |
| IBM AIX | 4.1 to 5.3 (32-bit) | static programs work, tested in aixrun |
| IBM AIX | 7.2 | static programs for the 604 and later work, tested in aixrun |
| IBM AIX | 6.1, 7.1 | assumed to match 7.2; not checked |
| IBM AIX PS/2 | 1.2.1, 1.3 (x86) | static programs work, tested in aixps2run |
| IBM AIX PS/2 | 1.1 | assumed to match 1.2.1; not checked |

No program has operated on a real AIX system yet.

The sysroots also have the C++ standard library (C++26), with threads
and time zones. Refer to [docs/cxx.md](docs/cxx.md).

## Quick start

Install the compiler and the AIX sysroots with one command
(Linux x86_64):

```sh
curl -fsSL https://clang-retro.github.io/install.sh | sh -s -- aix
export PATH="$HOME/.local/opt/clang-retro/bin:$PATH"
clang --config=aix.cfg -O2 hello.c -o hello
```

Or use the Docker image (any host that runs Docker):

```sh
docker run --rm -v "$PWD:/src" ghcr.io/clang-retro/aix clang --config=aix.cfg -O2 hello.c -o hello
```

Refer to [Installing](docs/install.md) for all of the options, and to
[Building](docs/building.md) to build the sysroot yourself.

To start a CMake project, use the [CMake template](https://github.com/clang-retro/cmake-template):

```sh
cmake -B build -DCLANG_RETRO_TARGET=aix
cmake --build build
```

Refer to [Start a CMake project](docs/cmake.md).

## Documentation

Refer to [docs/index.md](docs/index.md) and
[Installing](docs/install.md).

## License

The SDK is under the Apache License v2.0 with LLVM Exceptions, the
license of the LLVM Project.
Refer to [LICENSE](LICENSE) and [docs/license.md](docs/license.md).
