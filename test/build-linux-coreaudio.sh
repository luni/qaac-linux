#!/usr/bin/env bash

set -Eeuo pipefail

usage() {
    printf 'usage: %s x86_64|i386 [BUILD_DIR]\n' "$0" >&2
    exit 2
}

log() {
    printf '[build-linux-coreaudio] %s\n' "$*" >&2
}

die() {
    log "error: $*"
    exit 1
}

(( $# == 1 || $# == 2 )) || usage

arch="$1"
repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_dir="${2:-$repo_root/build-$arch}"

configure_args=(
    -S "$repo_root"
    -B "$build_dir"
    -G Ninja
    -DCMAKE_BUILD_TYPE=Release
    -DQAAC_UNIX_COREAUDIO=ON
    -DCMAKE_DISABLE_FIND_PACKAGE_ALSA=TRUE
)

case "$arch" in
    x86_64)
        expected_machine='ELF 64-bit'
        ;;
    i386)
        expected_machine='ELF 32-bit'
        configure_args+=(
            '-DCMAKE_C_FLAGS=-m32 -msse2 -mstackrealign'
            '-DCMAKE_CXX_FLAGS=-m32 -msse2 -mstackrealign'
            '-DCMAKE_EXE_LINKER_FLAGS=-m32'
        )
        ;;
    *)
        die "unsupported architecture: $arch"
        ;;
esac

log "configuring $arch in $build_dir"
cmake "${configure_args[@]}"

log "building qaac, refalac, and coreaudio-probe"
cmake --build "$build_dir" --target qaac refalac coreaudio-probe

for binary in qaac refalac coreaudio-probe; do
    binary_path="$build_dir/$binary"
    [[ -x "$binary_path" ]] || die "missing executable: $binary_path"
    file_output=$(file -b "$binary_path")
    [[ "$file_output" == "$expected_machine"* ]] || \
        die "$binary has unexpected architecture: $file_output"
done

log "validated $arch executables"
