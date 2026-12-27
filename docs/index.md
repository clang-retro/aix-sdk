# AIX SDK documentation

- [Installing](install.md): the install script and the Docker image
- [Building the sysroot](building.md)
- [What a program is](programs.md): the XCOFF layout, system calls,
  releases and CPUs.
- [Running programs on Linux](running.md) with aixrun.
- [Tests](testing.md)
- [Completeness](completeness.md): how much of the AIX C library API
  the sysroot has.
- [AIX PS/2](aixps2.md): the 32-bit x86 target.
- [C++](cxx.md): libc++, exceptions and their limits.
- [License](license.md)

## Supported systems

| System | Releases | State |
|---|---|---|
| IBM AIX | 3.2 (POWER) | static programs work, tested in aixrun |
| IBM AIX | 4.1 to 5.3 (32-bit) | static programs work, tested in aixrun |
| IBM AIX | 7.2 | static programs for the 604 and later work, tested in aixrun |
| IBM AIX | 6.1, 7.1 | assumed to match 7.2; not checked |
| IBM AIX PS/2 | 1.2.1, 1.3 (x86) | static programs work, tested in aixps2run |
| IBM AIX PS/2 | 1.1 | assumed to match 1.2.1; not checked |

No program has operated on a real AIX system yet.
