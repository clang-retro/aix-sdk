# aix-sdk

[![built with clang-retro](https://clang-retro.github.io/assets/brand/badges/built-with.svg)](https://clang-retro.github.io/)
[![target: AIX](https://clang-retro.github.io/assets/brand/badges/aix.svg)](https://github.com/clang-retro/aix-sdk)

The AIX SDK lets you make programs for IBM AIX 3.2 to 7.2 on PowerPC and
for AIX PS/2 on x86, with clang from
[clang-retro/llvm](https://github.com/clang-retro/llvm). It has a C
library, the C++ library, examples and tests. You can build programs on
Linux and Windows. You do not need files from IBM.

Completeness: 34% of the AIX 4.3 C library API ([how we measure it](docs/completeness.md))

## Get started

- [Install the compiler and the SDK](docs/install.md). One command
  installs them on Linux. A Docker image is also available.
- [Start a CMake project](docs/cmake.md).
- [Build the sysroot yourself](docs/building.md).

## Documentation

- [All documentation and supported systems](docs/index.md)
- [C++](docs/cxx.md)
- [Running programs on Linux](docs/running.md)
- [AIX PS/2](docs/aixps2.md)

## License

The SDK is under the Apache License v2.0 with LLVM Exceptions, the
license of the LLVM Project. Refer to [LICENSE](LICENSE) and [docs/license.md](docs/license.md).
