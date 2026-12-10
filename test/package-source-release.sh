#!/usr/bin/env bash

set -Eeuo pipefail

usage() {
    printf 'usage: %s TAG OUTPUT_DIR\n' "$0" >&2
    exit 2
}

log() {
    printf '[package-source-release] %s\n' "$*" >&2
}

die() {
    log "error: $*"
    exit 1
}

(( $# == 2 )) || usage

tag="$1"
output_dir="$2"
repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)

[[ "$tag" =~ ^[A-Za-z0-9._+-]+$ ]] || die "tag contains unsafe characters: $tag"
[[ -d "$repo_root/loadlibrary" ]] || die "loadlibrary submodule is missing"
[[ -f "$repo_root/loadlibrary/intercept/subhook/subhook.h" ]] || \
    die 'loadlibrary/intercept/subhook is not initialized'
[[ -f "$repo_root/loadlibrary/intercept/zydis/CMakeLists.txt" ]] || \
    die 'loadlibrary/intercept/zydis is not initialized'
[[ -f "$repo_root/loadlibrary/intercept/zydis/dependencies/zycore/CMakeLists.txt" ]] || \
    die 'loadlibrary/intercept/zydis/dependencies/zycore is not initialized'

mkdir -p -- "$output_dir"
output_dir=$(cd -- "$output_dir" && pwd -P)
package_name="qaac-linux-$tag-source"
archive="$output_dir/$package_name.tar.gz"

staging_dir=$(mktemp -d /tmp/qaac-linux-source.XXXXXX)
trap 'rm -rf -- "$staging_dir"' EXIT
source_dir="$staging_dir/$package_name"
mkdir -p -- "$source_dir"

git -C "$repo_root" archive --format=tar HEAD | tar -x -C "$source_dir"
mkdir -p -- "$source_dir/loadlibrary"
(
    cd "$repo_root/loadlibrary"
    tar --exclude='.git' --exclude='./build' --exclude='build' -cf - .
) | tar -x -C "$source_dir/loadlibrary"

[[ -f "$source_dir/loadlibrary/LICENSE" ]] || \
    die 'packaged source is missing loadlibrary/LICENSE'
[[ -f "$source_dir/loadlibrary/intercept/subhook/subhook.h" ]] || \
    die 'packaged source is missing the subhook submodule'
[[ -f "$source_dir/loadlibrary/intercept/zydis/dependencies/zycore/CMakeLists.txt" ]] || \
    die 'packaged source is missing the recursive zydis submodule content'

source_date_epoch=$(git -C "$repo_root" log -1 --format=%ct)
tar --sort=name --owner=0 --group=0 --numeric-owner \
    --mtime="@$source_date_epoch" \
    -C "$staging_dir" -czf "$archive" "$package_name"

log "created $archive"
