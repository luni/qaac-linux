# qaac - CLI QuickTime AAC/ALAC encoder

## Notice(2024-12-21)

It turned out that CoreAudioToolbox 7.9.8.x or greater (upto 7.10.9.0, the latest version at the moment) can produce glitches on the encoded result.  
The issue is only found on AAC **CBR** mode.

CoreAudioToolbox 7.9.7.x is OK, but you need very old iTunes installer for that version (it's released on 2012).

cf. https://hydrogenaud.io/index.php/topic,85135.msg1056191.html#msg1056191


## How to build

qaac/refalac are built with [CMake](https://cmake.org/) (`CMakeLists.txt` at
the repository root). The basic invocation is always the same:
```
cmake -B build -G Ninja .
cmake --build build
```
(drop `-G Ninja` to use the default generator instead -- e.g. `make` on
Linux/macOS, or a Visual Studio solution on Windows -- or pass `-G "Unix
Makefiles"` explicitly if you prefer `make` over `ninja`.)

### Windows

qaac needs the platform SDK (for the Win32 API) either way, so on Windows
you always build from a **Visual Studio Developer Command Prompt** (or a
shell that has run `vcvarsall.bat`/`Import-VisualStudioVars`), except when
using MinGW-w64. Several toolchains are known to work; pick whichever you
already have installed:

- **MSVC (`cl`)**, from a Developer Command Prompt:
  ```
  cmake -B build -G Ninja .
  cmake --build build
  ```
  Or, from Visual Studio 2017 or later: use "Open > Folder..." on this
  repository; Visual Studio's built-in CMake support will configure it and
  you can build/debug directly from the IDE.
- **clang-cl**, from a Developer Command Prompt:
  ```
  cmake -B build -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl .
  cmake --build build
  ```
- **clang** targeting the MSVC ABI, from a Developer Command Prompt:
  ```
  cmake -B build -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ ^
      -DCMAKE_C_COMPILER_TARGET=x86_64-pc-windows-msvc -DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc .
  cmake --build build
  ```
  (use `i686-pc-windows-msvc` for a 32-bit build)
- **MinGW-w64 GCC** (e.g. from MSYS2), no Developer Command Prompt needed:
  ```
  cmake -B build -G Ninja .
  cmake --build build
  ```
  Both the UCRT (MSYS2's UCRT64 environment) and the legacy MSVCRT (MINGW64
  environment) runtime variants build and work.
- **Cross-compiling from Linux with mingw-w64** (e.g.
  [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), or a distro's
  `mingw-w64-gcc`):
  ```
  cmake -B build -G Ninja -DCMAKE_SYSTEM_NAME=Windows \
      -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ .
  cmake --build build
  ```

### Linux

Ordinary upstream Linux builds only provide `refalac`. This branch additionally
has an experimental native `qaac` build (`QAAC_UNIX_COREAUDIO`) which loads
Apple's Windows CoreAudio DLL dependency closure through the bundled PE-loader
compatibility layer. Both the legacy 32-bit Apple runtime and the newer 64-bit
Apple runtime are supported on x86 Linux. The DLL code executes natively; no
Wine process, Wine library or CPU emulation is involved. The Apple and
Microsoft runtime DLLs are proprietary and are not part of this repository.

A reproducible Ubuntu 24.04 build image is provided by the root `Dockerfile`.
It contains the normal x86-64 compiler as well as the multilib packages needed
for the legacy 32-bit build:

```
docker build -t qaac-linux-build .
```

For the recommended 64-bit build:

```
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src qaac-linux-build \
    sh -c 'cmake -S /src -B /src/build64 -G Ninja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo -DQAAC_UNIX_COREAUDIO=ON && \
        cmake --build /src/build64 --target qaac coreaudio-probe'
```

For the legacy 32-bit build:

```
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src qaac-linux-build \
    sh -c 'cmake -S /src -B /src/build32 -G Ninja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo -DQAAC_UNIX_COREAUDIO=ON \
        -DCMAKE_C_FLAGS="-m32 -msse2 -mstackrealign" \
        -DCMAKE_CXX_FLAGS="-m32 -msse2 -mstackrealign" \
        -DCMAKE_EXE_LINKER_FLAGS="-m32" && \
        cmake --build /src/build32 --target qaac coreaudio-probe'
```

The same CMake invocations also work outside Docker on a host with the
corresponding development packages installed. On Debian/Ubuntu the important
build packages are `gcc-multilib`, `g++-multilib`, `cmake` and `ninja-build`.
Running a 32-bit binary directly also needs the 32-bit `libstdc++6:i386`,
`libgcc-s1:i386` and `libc6:i386` runtime libraries.

#### 64-bit CoreAudio runtime

The validated x64 runtime is the Apple payload distributed by current QTFiles
releases (tested with the v12.13.9.1 assets), the matching Visual C++ runtime
and the full ICU data DLL. Place these files in one directory:

```
ucrtbase.dll
vcruntime140.dll
vcruntime140_1.dll
msvcp140.dll
icudt62.dll
libicuuc.dll
libicuin.dll
objc.dll
ASL.dll
libdispatch.dll
CoreFoundation.dll
CoreAudioToolbox.dll
```

Notes on assembling that directory:

- `QTfiles64.7z` contains the Apple DLLs. Its `icudt62.dll` is only a small
  placeholder; replace it with the decompressed content of
  `QTfiles64-icudt62.dll.zst` (about 27 MiB uncompressed), for example with
  `zstd -d -c QTfiles64-icudt62.dll.zst > QTfiles64/icudt62.dll`. Correct ICU
  data is required for full CoreFoundation string, locale and collation
  behavior.
- `QTfiles64-MSVC.7z` contains the Microsoft `vcruntime140*` and `msvcp140*`
  files. Current archives do not contain `ucrtbase.dll`; copy that file from a
  legally obtained Windows 10/11 or Microsoft UCRT installation.
- The other `msvcp140_*`, `concrt140` and `vccorlib140` files are not needed
  by the validated CoreAudio dependency closure.
- A DTS2AAC runtime cache can be used only when it contains this full
  closure; older DTS2AAC bootstrap versions staged only `QTfiles64.7z`.

#### Legacy 32-bit CoreAudio runtime

A 32-bit build instead needs Apple's older 32-bit dependency set:

```
msvcr100.dll
msvcp100.dll
icudt55.dll
libicuuc.dll
libicuin.dll
objc.dll
ASL.dll
libdispatch.dll
CoreFoundation.dll
CoreAudioToolbox.dll
```

#### Runtime discovery and diagnostics

At runtime the bridge searches an explicit directory passed to the probe,
`QAAC_COREAUDIO_DIR`, `~/.wine/drive_c/qaac`, `/usr/local/lib/qaac` and
`/opt/qaac`, in that order. A directory may either contain the DLLs directly or
contain a nested `QTfiles64`/`QTfiles` directory. The `~/.wine` path is only a
convenient storage location for compatibility with existing qaac installations;
no Wine process, library or prefix mechanism is used.

The executable architecture and the `CoreAudioToolbox.dll` architecture must
match. The bridge reports an explicit error if, for example, a 64-bit `qaac` is
pointed at the legacy 32-bit DLLs.

Typical use:

```
export QAAC_COREAUDIO_DIR=/path/to/coreaudio-dlls
./build64/qaac --check
./build64/qaac --tvbr 100 -o output.m4a input.wav
```

`coreaudio-probe` is a small diagnostic executable which loads the same DLL
set and exercises CoreFoundation string access and CoreAudio converter
creation:

```
./build64/coreaudio-probe /path/to/coreaudio-dlls
```

`QAAC_PELOADER_DEBUG=1` enables verbose PE-loader and unresolved-import
diagnostics. `QAAC_HEAP_GUARD=1` is an expensive debugging mode which places
guard pages behind Win32 heap and virtual-memory allocations; it is intended
only for fault isolation, not routine encoding.

Optional codec libraries (FLAC, libsndfile, Opus, WavPack, libsoxr, ...) are
loaded at runtime via `dlopen()`, not linked at build time, so they aren't
required to build -- only to actually use the corresponding `--flac`
etc. features. These must be native Linux libraries; Windows codec DLLs placed
next to qaac.exe for the Wine version are not used.

ALSA development headers (`libasound2-dev` on Debian/Ubuntu) are optional.
The supplied Dockerfile intentionally matches the minimal verified build and
does not install them, so `--play` uses libsoundio's silent dummy backend in
that build. Install the ALSA development package before configuring if native
playback output is needed.

Validation and current limitations:

- The 64-bit runtime passed a 53-check matrix covering AAC-LC, HE-AAC, ALAC,
  stereo and 48 kHz 5.1 WAV input, piped input, ADTS file/stdout output,
  repeated deterministic encodes, M4A retranscoding/decoding, MP3
  decoding/transcoding, heap-guarded transcoding, `--threading`, float32 WAV,
  multiple input files, trim/seek operations and a 60-second 5.1 stress encode.
- The same matrix also passes with the legacy 32-bit runtime. The tested Apple
  component reports CoreAudioToolbox 7.10.5.0.
- The compatibility layer implements the Win32/CoreFoundation surface needed
  by these paths rather than a complete Windows runtime. Less commonly used
  qaac paths may still encounter unimplemented APIs.
- Thread, synchronization, x64 exception-unwinding and CRT emulation are
  functional enough for the validated encode/decode paths, including
  `--threading`, but remain less complete than Wine.
- More exotic input formats, DSP combinations, metadata encodings and playback
  need additional testing.

#### Branch layout, CI, and releases

`unix-coreaudio` is this fork's default branch and contains the native Linux
CoreAudio compatibility work. `master` is intended to track upstream
`nu774/qaac` and should remain free of fork-specific commits so upstream
changes can continue to be merged or rebased cleanly. Windows and macOS support
remains upstream's responsibility; the inherited multi-platform workflow is
manual-only on this branch.

The `Linux CoreAudio CI` workflow builds both x86-64 and i386 binaries,
downloads pinned CoreAudio runtime artifacts, and runs real encoder smoke
tests covering AAC-LC, HE-AAC, ALAC, decoding, `qaac --check` and
`coreaudio-probe`. The proprietary runtime DLLs are only transient CI inputs;
they are never uploaded as artifacts or included in releases.

Annotated tags matching `v*` trigger the `Linux release` workflow. The release
workflow repeats the architecture-specific builds and smoke tests, then
publishes:

- a Linux x86-64 binary tarball
- a Linux i386 binary tarball
- a complete corresponding source tarball, including the `loadlibrary`
  submodule content needed by the binary build
- a `SHA256SUMS` file

The binary tarballs contain `qaac`, `refalac`, `coreaudio-probe`, license
files and runtime instructions. They do not contain the proprietary Apple or
Microsoft runtime DLLs. To keep the release binaries usable on minimal systems,
the CI build disables the optional ALSA playback backend; build manually
without `CMAKE_DISABLE_FIND_PACKAGE_ALSA` if `--play` output is needed.
A suitable tag name for the first Linux CoreAudio release based on qaac 3.07 is
`v3.07-coreaudio.1`; increment the suffix for subsequent fork-specific releases
at the same upstream version. Create and push a release tag like this:

```
git switch unix-coreaudio
git tag -a v3.07-coreaudio.1 -m 'qaac-linux 3.07 CoreAudio release 1'
git push origin v3.07-coreaudio.1
```

### macOS

Needs the Xcode Command Line Tools (`clang`; also provides the SDK and
`iconv`), cmake, and ninja or make. As on Linux, optional codec libraries are
loaded at runtime via `dlopen()`, so install whichever ones you want to use
via Homebrew, e.g.:
```
brew install flac libsndfile opus wavpack libsoxr
```

```
cmake -B build -G Ninja .
cmake --build build
```
