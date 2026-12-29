Unshield
========

[![Packaging status](https://repology.org/badge/tiny-repos/unshield.svg)](https://repology.org/project/unshield/versions)
[![Homebrew package](https://repology.org/badge/version-for-repo/homebrew/unshield.svg)](https://repology.org/project/unshield/versions)

Unshield lists and extracts the files in InstallShield cabinets, without
running the installer. It is a command-line tool and a C library for Linux,
macOS, Windows and other systems.


Why Unshield?
-------------

Many Windows programs and games, especially older ones, were distributed with
an InstallShield installer. The files are packed in InstallShield's own
cabinet format, usually as `data1.cab` and `data1.hdr`, sometimes followed by
`data2.cab` and so on.

Use Unshield when you want to:

- get the files out on a system that cannot run the installer, such as Linux
  or macOS
- get the files out when the installer no longer runs on your version of
  Windows
- see what an installer contains, or pick out single files, without
  installing anything

InstallShield cabinets are **not** Microsoft Cabinet files, although both are
named `.cab`. The first bytes tell them apart: `ISc(` is InstallShield and
`MSCF` is Microsoft. For Microsoft Cabinet files, use a tool such as
[cabextract](https://www.cabextract.org.uk/) instead.


Installation
------------

### Linux

| Distribution   | Command                         |
|----------------|---------------------------------|
| Debian, Ubuntu | `sudo apt install unshield`     |
| Fedora         | `sudo dnf install unshield`     |
| Arch Linux     | `sudo pacman -S unshield`       |
| openSUSE       | `sudo zypper install unshield`  |
| Alpine Linux   | `sudo apk add unshield`         |

Some distributions carry an older version. See
[all packages and their versions](https://repology.org/project/unshield/versions),
which also covers other distributions and the BSDs.

### macOS

With [Homebrew](https://brew.sh/):

``` sh
brew install unshield
```

Or with [MacPorts](https://www.macports.org/):

``` sh
sudo port install unshield
```

### Windows

Download `unshield-<version>-windows-x64.zip` from the
[latest release](https://github.com/twogood/unshield/releases/latest) and
unpack it. `unshield.exe` needs no installation. For 32-bit Windows, use the
`x86` file.

To check that a file was built by this repository's GitHub Actions, use the
[GitHub CLI](https://cli.github.com/):

``` powershell
gh attestation verify unshield-<version>-windows-x64.zip --repo twogood/unshield
```

Or with [Scoop](https://scoop.sh/):

``` powershell
scoop install unshield
```

### Build from source

You need CMake 3.27 or later, a C compiler and zlib. OpenSSL is optional.

On Linux and macOS, install the dependencies:

``` sh
# Debian, Ubuntu
sudo apt install build-essential cmake git zlib1g-dev libssl-dev

# macOS (zlib comes with the Xcode Command Line Tools)
brew install cmake openssl
```

Some distributions package a CMake that is too old, for example Debian 12
(3.25) and Ubuntu 22.04 (3.22). Check with `cmake --version`. If needed, get a
newer one from [cmake.org](https://cmake.org/download/) or, on Ubuntu, from
[Kitware's APT repository](https://apt.kitware.com/).

Then build and install:

``` sh
git clone https://github.com/twogood/unshield.git
cd unshield
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build
```

On Windows, build with [MSYS2](https://www.msys2.org/) or with Visual Studio
and [vcpkg](https://vcpkg.io/). The CI workflows show the exact steps for
[MSYS2](.github/workflows/build.yml) and
[Visual Studio](.github/workflows/build-msvc.yml).


About Unshield
--------------

Unshield consists of the `unshield` command-line tool and the `libunshield`
library, which other programs can use to read InstallShield cabinets. It:

- supports cabinets from InstallShield 5 and later, and some older ones
- works on both little-endian and big-endian systems
- uses the permissive MIT license

### Background

Unshield began as a way to install Pocket PC applications from Linux. The
device only needed a Microsoft Cabinet file, but many applications were
distributed as InstallShield installers for Windows, with that file locked
inside an InstallShield cabinet.

The InstallShield cabinet format is not officially documented. Two Windows
tools with source code, i5comp and i6comp, could read it, but they relied on
closed-source InstallShield code for decompression. That code turned out to
use the open source [zlib](https://zlib.net/) library, which made a fully open
and portable implementation possible. Unshield is that implementation, with
i5comp and i6comp used as references.


Usage
-----

List the files in an InstallShield cabinet, or extract them to a directory:

``` sh
unshield l data1.cab
unshield -d extracted x data1.cab
```

Some single-file installers (`setup.exe`) contain the cabinet. Unshield can
open those that store their files without encoding, without unpacking them
first (version 1.7.0 and later):

``` sh
unshield -d extracted x setup.exe
```

See `unshield -h` or the [manual page](man/unshield.1) for more options.

### Names with special characters

Cabinets do not say which encoding their file names have. Unshield selects it
from the languages of the installer, and tells which one it uses. If the names
are wrong, or have codes such as `%83`, use `-e` with another encoding. Try it
with `l` first:

``` sh
unshield -e CP932 l data1.cab
```

| Encoding | Languages                                               |
|----------|---------------------------------------------------------|
| `CP1252` | Western European, such as French, German and Spanish    |
| `CP1250` | Central European, such as Czech, Hungarian and Polish   |
| `CP1251` | Cyrillic, such as Bulgarian and Russian                 |
| `CP932`  | Japanese                                                |
| `CP949`  | Korean                                                  |
| `CP936`  | Chinese (Simplified)                                    |
| `CP950`  | Chinese (Traditional)                                   |

Cabinets from InstallShield 17 and later use Unicode, and do not need this.

### Troubleshooting extraction failures

First check that you have the latest version. Compare the output of
`unshield -V` with the
[latest release](https://github.com/twogood/unshield/releases/latest). If your
package manager has an older version, you can
[build from source](#build-from-source).

If extraction still fails, enable debug logging with `-D 3`:

``` sh
unshield -D 3 -d extracted-debug x data1.cab
```

Use a new output directory for each attempt. An unsuccessful extraction
can still leave successfully extracted files behind; their presence alone
does not mean that the whole cabinet was extracted. Check the exit status
and any reported errors.

If the latest version cannot extract your cabinet,
[report the problem](https://github.com/twogood/unshield/issues). Include the
Unshield version, the command used and relevant `-D 3` diagnostics. Review logs
for private paths or other sensitive information before sharing them.


Untrusted input
---------------

Unshield is written for the happy path: extracting real InstallShield
cabinets that you already trust. It does little validation of file
contents, so a malformed or crafted file can easily make it crash or
read out of bounds.

Don't run Unshield on untrusted files outside a sandbox (container,
VM, seccomp, etc.).

Crashes on malformed input are not security vulnerabilities in this
project. Please don't report them as issues; send a pull request with
the fix instead. See [SECURITY.md](SECURITY.md).


Support Unshield development
----------------------------

- [PayPal](https://www.paypal.com/cgi-bin/webscr?cmd=_s-xclick&hosted_button_id=SQ7PEFMJK36AU)


License
-------

Unshield uses the MIT license. The short version is "do as you
like, but don't blame me if anything goes wrong".

See the file LICENSE for details.
