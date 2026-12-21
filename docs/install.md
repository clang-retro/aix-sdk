# Installing

You can install the AIX SDK in three ways:

- With the install script. The script installs the compiler and the
  sysroots on a Linux x86_64 computer.
- With the Docker image. The image contains the compiler and the
  sysroots. It operates on all computers that operate Docker.
- With the full toolchain package. The package contains the compiler and
  all of the sysroots.

## Use the install script

1. Make sure that `curl`, `tar` and `xz` are on your computer.
2. Run this command:

       curl -fsSL https://clang-retro.github.io/install.sh | sh -s -- aix

3. Add the compiler to `PATH`:

       export PATH="$HOME/.local/opt/clang-retro/bin:$PATH"

4. Compile a program:

       clang --config=aix.cfg -O2 hello.c -o hello

The script puts the files in these directories:

| Directory | Contents |
| --- | --- |
| `~/.local/opt/clang-retro/bin` | `clang`, the linkers, the LLVM tools and the `--config` files |
| `~/.local/opt/clang-retro/lib/clang` | The headers of clang |
| `~/.local/opt/clang-retro/powerpc-ibm-aix` | The AIX sysroot |
| `~/.local/opt/clang-retro/i386-ibm-aixps2` | The AIX PS/2 sysroot |
| `~/.local/opt/clang-retro/share/clang-retro` | Tools, examples and documents |

If you run the script as `root`, the script uses `/opt/clang-retro`.

The script accepts these options. Put them after `sh -s --`:

| Option | Function |
| --- | --- |
| `-p DIR` | Install in `DIR` |
| `-t TAG` | Install the release `TAG`, for example `v0.2.0`. The default is `nightly`. |
| `-l` | Show the names of the targets, and stop |

You can name more than one target, for example `aix atari`. The
name `all` installs all of the sysroots. When you run the script again,
it adds the sysroots that you name. It replaces a sysroot that you have
already. It downloads the compiler again only if the release has a
different compiler.

The script compares each file with the `SHA256SUMS` file of the release.
If a file is not correct, the script stops and does not install it.

## Use the Docker image

1. Get the image:

       docker pull ghcr.io/clang-retro/aix

2. Compile a program in the current directory:

       docker run --rm -v "$PWD:/src" ghcr.io/clang-retro/aix clang --config=aix.cfg -O2 hello.c -o hello

The image has these tags:

| Tag | Contents |
| --- | --- |
| `nightly` | The nightly release. The project makes it again each night. |
| `latest` | The most recent numbered release. If there is no numbered release, `latest` is the nightly release. You get this tag when you do not write a tag. |
| `v0.2.0` (for example) | The release `v0.2.0` |

The compiler is in `/opt/clang-retro`. The image uses `/src` as the
working directory. Give a `--config` option, as you do with the install script. The image runs the command as the owner of
`/src`, thus you own the output files.

The images for this SDK are `ghcr.io/clang-retro/aix`. The image
`ghcr.io/clang-retro/toolchain` contains all of the sysroots.

## Use the full toolchain package

Download `clang-retro-linux-x86_64.tar.xz` or
`clang-retro-windows-x86_64.zip` from the
[releases of toolchain](https://github.com/clang-retro/toolchain/releases).
Extract it in a directory, then add its `bin` directory to `PATH`.

The `powerpc-ibm-aix` and `i386-ibm-aixps2` sysroots alone are in the
[releases of aix-sdk](https://github.com/clang-retro/aix-sdk/releases), as
`clang-retro-sysroot-NAME.tar.xz`. The install script gets them from there.
