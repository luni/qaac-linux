#!/usr/bin/env bash

set -Eeuo pipefail

readonly X64_QTFILES_VERSION="12.13.9.1"
readonly X64_QTFILES_URL="https://github.com/AnimMouse/QTFiles/releases/download/v${X64_QTFILES_VERSION}/QTfiles64.7z"
readonly X64_QTFILES_SHA256="a81ac9146e8daec8c681e1c8d49548a950f62bb5fe44bdcdaca5aabe3afb3b8f"
readonly X64_ICU_URL="https://github.com/AnimMouse/QTFiles/releases/download/v${X64_QTFILES_VERSION}/QTfiles64-icudt62.dll.zst"
readonly X64_ICU_SHA256="3b40a2f936b52ae3f94eaf085bfd840069efb9a84108bf9a4e52b1f4c71250ce"
readonly X64_ICU_DLL_SHA256="45688da18174797bbf5df81f3c360af7fd65df5bc8339b0adf19d53a9ce0f001"
readonly X64_MSVC_URL="https://github.com/AnimMouse/QTFiles/releases/download/v${X64_QTFILES_VERSION}/QTfiles64-MSVC.7z"
readonly X64_MSVC_SHA256="3dcc6888507672a27210f9c24568bc5436aef7d72a2d634d4083bbd96fc46daa"
readonly X64_VCREDIST_VERSION="14.0.24123.0"
readonly X64_VCREDIST_URL="https://download.microsoft.com/download/0/6/4/064F84EA-D1DB-4EAA-9A5C-CC2F0FF6A638/vc_redist.x64.exe"
readonly X64_VCREDIST_SHA256="dd479820f34498c706bd61c4e7bdafc18a739e397762d7e16d7ad0b9a4cbd79f"
readonly X64_UCRT_CAB_SHA256="9e626c3a8ff5a31697994ac5ebfe749df96744038e822e65453ed9b2e9d6f73a"
readonly X64_UCRT_DLL_SHA256="7e9425672e6a1e00adab301f372e3d7145d2b8484d4b6823ef13484bdf67b858"

readonly X86_QTFILES_VERSION="12.9.2.6"
readonly X86_QTFILES_URL="https://github.com/AnimMouse/QTFiles/releases/download/v${X86_QTFILES_VERSION}/QTfiles.7z"
readonly X86_QTFILES_SHA256="e898b994c273a6ba1e2e306f468c7d7852c5badba18e2df6d5437062e70a134c"

usage() {
    printf 'usage: %s x86_64|i386 TARGET_DIR\n' "$0" >&2
    exit 2
}

log() {
    printf '[download-coreaudio-runtime] %s\n' "$*" >&2
}

die() {
    log "error: $*"
    exit 1
}

verify_sha256() {
    local file="$1"
    local expected="$2"

    if ! printf '%s  %s\n' "$expected" "$file" | sha256sum --check --status -; then
        die "SHA-256 verification failed for $file"
    fi
}

download() {
    local url="$1"
    local output="$2"
    local expected="$3"

    log "downloading ${url##*/}"
    curl --fail --location --proto '=https' --proto-redir '=https' \
        --retry 5 --retry-delay 2 --connect-timeout 20 \
        --output "$output" "$url"
    verify_sha256 "$output" "$expected"
}

require_file() {
    [[ -f "$1" ]] || die "required file missing after extraction: $1"
}

require_runtime_files() {
    local directory="$1"
    shift
    local file

    for file in "$@"; do
        require_file "$directory/$file"
    done
}

(( $# == 2 )) || usage

arch="$1"
target_dir="$2"

if [[ -e "$target_dir" ]]; then
    [[ -d "$target_dir" ]] || die "target exists and is not a directory: $target_dir"
    [[ -z "$(find "$target_dir" -mindepth 1 -print -quit 2>/dev/null)" ]] || \
        die "target directory is not empty: $target_dir"
else
    mkdir -p -- "$target_dir"
fi

tmp_dir=$(mktemp -d /tmp/coreaudio-runtime.XXXXXX)
trap 'rm -rf -- "$tmp_dir"' EXIT
staging_dir="$tmp_dir/runtime"
mkdir -p -- "$staging_dir"

case "$arch" in
    x86_64)
        download "$X64_QTFILES_URL" "$tmp_dir/QTfiles64.7z" "$X64_QTFILES_SHA256"
        download "$X64_ICU_URL" "$tmp_dir/icudt62.dll.zst" "$X64_ICU_SHA256"
        download "$X64_MSVC_URL" "$tmp_dir/QTfiles64-MSVC.7z" "$X64_MSVC_SHA256"
        download "$X64_VCREDIST_URL" "$tmp_dir/vc_redist.x64.exe" "$X64_VCREDIST_SHA256"

        mkdir -p -- "$tmp_dir/qtfiles" "$tmp_dir/msvc" "$tmp_dir/vcredist"
        7z e -y "$tmp_dir/QTfiles64.7z" -o"$tmp_dir/qtfiles" >/dev/null
        7z e -y "$tmp_dir/QTfiles64-MSVC.7z" -o"$tmp_dir/msvc" >/dev/null
        cabextract -q -F a10 -d "$tmp_dir/vcredist" "$tmp_dir/vc_redist.x64.exe"
        require_file "$tmp_dir/vcredist/a10"
        verify_sha256 "$tmp_dir/vcredist/a10" "$X64_UCRT_CAB_SHA256"
        cabextract -q -F ucrtbase.dll -d "$tmp_dir/qtfiles" "$tmp_dir/vcredist/a10" 2>/dev/null
        zstd -q -d -c "$tmp_dir/icudt62.dll.zst" > "$tmp_dir/qtfiles/icudt62.dll"
        verify_sha256 "$tmp_dir/qtfiles/icudt62.dll" "$X64_ICU_DLL_SHA256"
        verify_sha256 "$tmp_dir/qtfiles/ucrtbase.dll" "$X64_UCRT_DLL_SHA256"

        cp -- "$tmp_dir/msvc/msvcp140.dll" \
              "$tmp_dir/msvc/vcruntime140.dll" \
              "$tmp_dir/msvc/vcruntime140_1.dll" \
              "$tmp_dir/qtfiles/"
        cp -a -- "$tmp_dir/qtfiles/." "$staging_dir/"

        require_runtime_files "$staging_dir" \
            ASL.dll CoreAudioToolbox.dll CoreFoundation.dll icudt62.dll \
            libdispatch.dll libicuin.dll libicuuc.dll msvcp140.dll objc.dll \
            ucrtbase.dll vcruntime140.dll vcruntime140_1.dll
        file -b "$staging_dir/CoreAudioToolbox.dll" | grep -q 'x86-64' || \
            die 'CoreAudioToolbox.dll is not a 64-bit x86 PE DLL'
        ;;
    i386)
        download "$X86_QTFILES_URL" "$tmp_dir/QTfiles.7z" "$X86_QTFILES_SHA256"
        7z e -y "$tmp_dir/QTfiles.7z" -o"$staging_dir" >/dev/null

        require_runtime_files "$staging_dir" \
            ASL.dll CoreAudioToolbox.dll CoreFoundation.dll icudt55.dll \
            libdispatch.dll libicuin.dll libicuuc.dll msvcp100.dll msvcr100.dll \
            objc.dll
        file -b "$staging_dir/CoreAudioToolbox.dll" | grep -q 'Intel 80386' || \
            die 'CoreAudioToolbox.dll is not a 32-bit x86 PE DLL'
        ;;
    *)
        die "unsupported architecture: $arch"
        ;;
esac

cat >"$tmp_dir/manifest" <<EOF
architecture=$arch
EOF
if [[ "$arch" == x86_64 ]]; then
    cat >>"$tmp_dir/manifest" <<EOF
qtfiles_version=$X64_QTFILES_VERSION
vcredist_version=$X64_VCREDIST_VERSION
EOF
else
    cat >>"$tmp_dir/manifest" <<EOF
qtfiles_version=$X86_QTFILES_VERSION
icudt55_note=small dummy data DLL from the pinned QTfiles archive
EOF
fi
mv -- "$tmp_dir/manifest" "$staging_dir/RUNTIME-MANIFEST.txt"

cp -a -- "$staging_dir/." "$target_dir/"
log "installed $arch CoreAudio runtime in $target_dir"
