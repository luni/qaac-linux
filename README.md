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
Apple's 32-bit Windows CoreAudio DLL dependency closure through the bundled
PE-loader compatibility layer. It executes the DLL code natively on x86 Linux;
it does not invoke Wine or emulate x86 instructions. The Apple DLLs are
proprietary and are not part of this repository.

The resulting executable is a 32-bit Linux binary, so the build requires a
multilib compiler and the runtime requires the usual 32-bit C/C++ runtime
libraries. A reproducible Ubuntu 24.04 build image is provided by the root
`Dockerfile`:

```
docker build -t qaac-linux-build .
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src qaac-linux-build \
    sh -c 'cmake -S /src -B /src/build32 -G Ninja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo -DQAAC_UNIX_COREAUDIO=ON \
        -DCMAKE_C_FLAGS="-m32 -msse2 -mstackrealign" \
        -DCMAKE_CXX_FLAGS="-m32 -msse2 -mstackrealign" \
        -DCMAKE_EXE_LINKER_FLAGS="-m32" && \
        cmake --build /src/build32 --target qaac coreaudio-probe'
```

The same CMake invocation also works outside Docker on a host with the
corresponding 32-bit development packages installed. On Debian/Ubuntu the
important build packages are `gcc-multilib`, `g++-multilib`, `cmake` and
`ninja-build`; running the resulting binary directly needs the 32-bit
`libstdc++6:i386`, `libgcc-s1:i386` and `libc6:i386` runtime libraries.

Copy Apple's 32-bit DLLs from a legally obtained iTunes or Apple Application
Support installation into one directory. The loader currently needs:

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

At runtime the bridge searches an explicit directory passed to the probe,
`QAAC_COREAUDIO_DIR`, `~/.wine/drive_c/qaac`, `/usr/local/lib/qaac` and
`/opt/qaac`, in that order. The `~/.wine` path is only a convenient storage
location for compatibility with existing qaac installations; no Wine process,
library or prefix mechanism is used. A typical setup is therefore:

```
export QAAC_COREAUDIO_DIR=/path/to/apple-coreaudio-dlls
./build32/qaac --check
./build32/qaac --tvbr 100 -o output.m4a input.wav
```

`coreaudio-probe` is a small diagnostic executable which loads the same DLL
set and exercises basic CoreFoundation and CoreAudio converter creation:

```
./build32/coreaudio-probe /path/to/apple-coreaudio-dlls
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

Current limitations of the native CoreAudio port:

- x86 Linux only, and currently only the 32-bit Apple DLL ABI. The validation
  corpus used CoreAudioToolbox 7.10.5.0; other Apple releases may exercise
  additional untested compatibility surface.
- The compatibility layer implements the Win32/CoreFoundation surface needed
  by the encoder rather than a complete Windows runtime. Less commonly used
  qaac paths may still encounter unimplemented APIs.
- Thread, synchronization and threadpool emulation is functional enough for
  the validated encode/decode paths, including `--threading`, but remains
  less complete than Wine.
- AAC-LC, HE-AAC and ALAC encoding, WAV/PCM input, M4A/AAC retranscoding,
  MP3 decoding/transcoding, pipes and multichannel output have been validated.
  More exotic input formats, DSP combinations, metadata encodings and playback
  need additional testing.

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
