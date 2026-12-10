# qaac-linux

Native Linux builds of [qaac](https://github.com/nu774/qaac), the command-line
AAC/ALAC encoder frontend, using Apple's Windows CoreAudio runtime without Wine.

This repository is an experimental Linux-focused fork of upstream
[`nu774/qaac`](https://github.com/nu774/qaac). It builds `qaac`, `refalac` and
`coreaudio-probe` as normal Linux executables. At runtime, `qaac` loads Apple's
proprietary Windows `CoreAudioToolbox.dll` dependency closure through the
bundled PE-loader compatibility layer derived from
[`taviso/loadlibrary`](https://github.com/taviso/loadlibrary). The DLL machine
code executes natively on the x86 CPU; no Wine process, Wine library, Windows
emulator or CPU emulator is involved.

The earlier [`milahu/qaac-unix`](https://github.com/milahu/qaac-unix) experiment
explored the same general idea. This repository is a fresh port of that concept
onto current upstream qaac.

Windows and macOS are outside the scope of this fork. Use upstream
[`nu774/qaac`](https://github.com/nu774/qaac) there, where native CoreAudio or
Windows system facilities are already available.

## Current status

- Based on upstream qaac 3.07.
- Supports x86-64 Linux with the modern 64-bit Apple CoreAudio runtime.
- Supports i386 Linux with the legacy 32-bit Apple CoreAudio runtime.
- Builds and tests `qaac`, `refalac` and `coreaudio-probe`.
- The first public release is `v3.07-coreaudio.1`:
  <https://github.com/luni/qaac-linux/releases/tag/v3.07-coreaudio.1>

The validated encode/decode paths cover AAC-LC, HE-AAC, ALAC, stereo and 48 kHz
5.1 WAV input, piped input, ADTS output, M4A retranscoding/decoding, MP3 input,
`--threading`, multiple input files and trim/seek operations. The tested Apple
component reports CoreAudioToolbox 7.10.9.0.

This is still a compatibility layer, not a complete Windows runtime. Less
common input formats, metadata combinations, DSP paths, playback and error
paths may encounter unimplemented Win32 or CoreFoundation functionality.

## Releases

Release archives are published on the
[releases page](https://github.com/luni/qaac-linux/releases):

- `linux-x86_64`: recommended 64-bit Linux build
- `linux-i386`: legacy 32-bit Linux build
- `source`: complete corresponding source, including the `loadlibrary`
  submodule content
- `SHA256SUMS`: checksums for the archives

The binary archives contain `qaac`, `refalac`, `coreaudio-probe`, license texts
and this README. They do **not** contain Apple's or Microsoft's proprietary
runtime DLLs. `qaac` cannot encode AAC until those runtime files are supplied
separately. `refalac` does not use CoreAudio and works without them.

Release binaries are built with the optional ALSA playback backend disabled so
they remain usable on minimal systems. Encoding is unaffected. Build locally
without `CMAKE_DISABLE_FIND_PACKAGE_ALSA` if `--play` output is needed.

## CoreAudio runtime files

The Apple and Microsoft DLLs are proprietary and are not distributed by this
repository. The executable architecture and DLL architecture must match.

For a 64-bit build, the runtime directory must contain:

```text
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

For a 32-bit build, it must contain:

```text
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

A pinned test/runtime assembly helper is included for convenience:

```bash
./test/download-coreaudio-runtime.sh x86_64 ~/.local/share/qaac/coreaudio-x86_64
# or
./test/download-coreaudio-runtime.sh i386 ~/.local/share/qaac/coreaudio-i386
```

Review that script before running it. It downloads pinned third-party QTFiles
archives and, for x86-64, a pinned Microsoft Visual C++ redistributable. You
are responsible for complying with the applicable Apple and Microsoft runtime
licenses.

At runtime the bridge searches, in order:

1. an explicit directory passed to `coreaudio-probe`
2. `QAAC_COREAUDIO_DIR`
3. `~/.wine/drive_c/qaac`
4. `/usr/local/lib/qaac`
5. `/opt/qaac`

A directory may contain the DLLs directly or in a nested `QTfiles64`/`QTfiles`
directory. The `~/.wine` path is only a convenient compatibility location for
existing qaac installations; Wine is not used.

## Use

```bash
export QAAC_COREAUDIO_DIR="$HOME/.local/share/qaac/coreaudio-x86_64"
./qaac --check
./qaac --tvbr 127 --quality 2 -o output.m4a input.wav
```

`coreaudio-probe` is a diagnostic executable which loads the same DLL closure
and exercises CoreFoundation string access plus CoreAudio converter creation:

```bash
./coreaudio-probe "$QAAC_COREAUDIO_DIR"
```

Useful diagnostics:

- `QAAC_PELOADER_DEBUG=1`: verbose PE-loader and unresolved-import diagnostics
- `QAAC_HEAP_GUARD=1`: expensive guard-page debugging for fault isolation

Optional codec libraries such as FLAC, libsndfile, Opus, WavPack and libsoxr
are loaded through native Linux `dlopen()` lookups. Windows codec DLLs placed
next to a Wine version of `qaac.exe` are not used.

## Build

The helper scripts build release-type binaries and validate their executable
architecture:

```bash
./test/build-linux-coreaudio.sh x86_64 build64
./test/build-linux-coreaudio.sh i386 build32
```

On Debian/Ubuntu, the important packages are:

```bash
sudo apt-get install build-essential cmake ninja-build file
# additionally for i386:
sudo apt-get install gcc-multilib g++-multilib libc6-i386 lib32stdc++6
```

A reproducible Ubuntu 24.04 multilib build image is provided by the root
`Dockerfile`:

```bash
docker build -t qaac-linux-build .
docker run --rm -u "$(id -u):$(id -g)" \
    -v "$PWD:/src" -w /src qaac-linux-build \
    /src/test/build-linux-coreaudio.sh x86_64 /src/build64
```

Direct CMake invocation also works. The essential configure option is:

```bash
cmake -B build -G Ninja -DQAAC_UNIX_COREAUDIO=ON .
cmake --build build
```

## Branch layout, CI and releases

`unix-coreaudio` is the default branch and contains this fork's Linux
CoreAudio work. `master` is intended to track upstream `nu774/qaac` and should
remain free of fork-specific changes so upstream updates can be merged or
rebased cleanly.

Automatic CI is intentionally Linux-only. The inherited upstream multi-platform
workflow is manual-only on this branch. The `Linux CoreAudio CI` workflow
builds x86-64 and i386 binaries, downloads pinned runtime artifacts, runs real
AAC/ALAC encode and decode smoke tests, and validates the release packaging.

Each architecture also runs a controlled A/B integration test against upstream's
official Windows qaac 3.07 executable hosted by Wine. Both sides use the same
pinned CoreAudio runtime files and encode the same pinned CC0/public-domain test
media. The stereo input is Kimiko Ishizaka's Open Goldberg Variations aria
hosted by SoniqTools; the 5.1 input is Joseph Sardin's BigSoundBank multichannel
test file. The test compares encoder initialization, codec metadata, duration
and decoded PCM. AAC-LC elementary streams in ADTS form must be byte-identical.
HE-AAC bitstream bytes must match exactly on x86-64. They are reported but are
not required to match exactly on i386: the legacy 32-bit HE-AAC path can differ
by tiny floating-point amounts, and exact equality is not stable even across
repeated Wine runs. Instead, each decoded i386 HE-AAC channel must match the
Wine reference with at least 80 dB signal-to-distortion ratio. Complete M4A
files are only reported, not required to match byte-for-byte, because MP4
container metadata and mux timestamps may legitimately differ even when the
audio bitstreams are identical.

The proprietary runtime DLLs are transient CI inputs only; they are never
uploaded as artifacts or included in releases.

Annotated tags matching `v*` trigger the `Linux release` workflow. It repeats
the architecture-specific builds and tests, then publishes both binary
archives, the corresponding source archive and `SHA256SUMS`.

## Known upstream AAC encoder issue

Upstream qaac warns that CoreAudioToolbox 7.9.8.x through at least 7.10.9.0 can
produce glitches in AAC **CBR** mode. CoreAudioToolbox 7.9.7.x is not affected,
but it requires a very old iTunes installer. See the upstream note and
[Hydrogenaudio discussion](https://hydrogenaud.io/index.php/topic,85135.msg1056191.html#msg1056191).
This repository cannot fix encoder bugs inside Apple's proprietary DLLs.

## License

The qaac source is distributed as public domain except for the vendored
components listed in `COPYING`. Those components carry their own licenses,
including GPL/LGPL/MPL, MIT, Apache-2.0 and Fraunhofer license terms. The
`loadlibrary` compatibility layer is GPL-licensed. Binary release archives
include the relevant license texts, and each release includes the complete
corresponding source archive.

Apple CoreAudio, CoreFoundation, ICU, Objective-C/runtime libraries and
Microsoft runtime DLLs are proprietary third-party software. They are not part
of this repository or its release artifacts.
