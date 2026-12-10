#!/usr/bin/env bash

set -Eeuo pipefail

usage() {
    printf 'usage: %s x86_64|i386 BUILD_DIR TAG OUTPUT_DIR\n' "$0" >&2
    exit 2
}

log() {
    printf '[package-linux-release] %s\n' "$*" >&2
}

die() {
    log "error: $*"
    exit 1
}

require_file() {
    [[ -f "$1" ]] || die "required file missing: $1"
}

copy_license() {
    local source="$1"
    local destination="$2"
    require_file "$source"
    cp -- "$source" "$destination"
}

(( $# == 4 )) || usage

arch="$1"
build_dir="$2"
tag="$3"
output_dir="$4"
repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)

case "$arch" in
    x86_64|i386) ;;
    *) die "unsupported architecture: $arch" ;;
esac
[[ "$tag" =~ ^[A-Za-z0-9._+-]+$ ]] || die "tag contains unsafe characters: $tag"

for binary in qaac refalac coreaudio-probe; do
    [[ -x "$build_dir/$binary" ]] || die "missing executable: $build_dir/$binary"
done

mkdir -p -- "$output_dir"
output_dir=$(cd -- "$output_dir" && pwd -P)
package_name="qaac-linux-$tag-linux-$arch"
archive="$output_dir/$package_name.tar.gz"

staging_dir=$(mktemp -d /tmp/qaac-linux-package.XXXXXX)
trap 'rm -rf -- "$staging_dir"' EXIT
package_dir="$staging_dir/$package_name"
mkdir -p -- "$package_dir/bin" "$package_dir/licenses"

for binary in qaac refalac coreaudio-probe; do
    cp -- "$build_dir/$binary" "$package_dir/bin/$binary"
    strip --strip-unneeded "$package_dir/bin/$binary"
done

cp -- "$repo_root/README.md" "$package_dir/README.md"
copy_license "$repo_root/COPYING" "$package_dir/licenses/qaac-COPYING.txt"
copy_license "$repo_root/loadlibrary/LICENSE" "$package_dir/licenses/loadlibrary-GPL-2.0.txt"
copy_license "$repo_root/libsoundio/LICENSE" "$package_dir/licenses/libsoundio-MIT.txt"
copy_license "$repo_root/ALAC/LICENSE" "$package_dir/licenses/ALAC-Apache-2.0.txt"
copy_license "$repo_root/ogg/COPYING" "$package_dir/licenses/libogg.txt"
copy_license "$repo_root/taglib/COPYING.LGPL" "$package_dir/licenses/taglib-LGPL.txt"
copy_license "$repo_root/taglib/COPYING.MPL" "$package_dir/licenses/taglib-MPL.txt"
copy_license "$repo_root/taglib/COPYING.MPL" "$package_dir/licenses/uchardet-MPL-1.1.txt"

fraunhofer_license_source="$repo_root/mmtisobmff/src/mmtisobmff/service/boxreader.cpp"
require_file "$fraunhofer_license_source"
awk 'NR == 1,/^[-]+\*\/$/' "$fraunhofer_license_source" | sed '1d;$d' \
    > "$package_dir/licenses/Fraunhofer-FDK-MPEG-H.txt"
grep -q 'No PATENT LICENSE' "$package_dir/licenses/Fraunhofer-FDK-MPEG-H.txt" || \
    die 'could not extract the Fraunhofer license text'

cat >"$package_dir/NOTICE.txt" <<EOF
qaac-linux $tag - Linux $arch

This package contains native Linux qaac, refalac, and coreaudio-probe
executables. It does not contain Apple's proprietary CoreAudio DLLs or the
Microsoft runtime DLLs required by qaac at runtime. Those files must be
obtained separately as described in README.md.

The corresponding source code, including the loadlibrary submodule, is
published in the qaac-linux-$tag-source.tar.gz release asset.
EOF

source_date_epoch=$(git -C "$repo_root" log -1 --format=%ct)
tar --sort=name --owner=0 --group=0 --numeric-owner \
    --mtime="@$source_date_epoch" \
    -C "$staging_dir" -czf "$archive" "$package_name"

archive_listing="$staging_dir/archive.list"
tar -tzf "$archive" > "$archive_listing"
if grep -E '\.(dll|exe)$' "$archive_listing" >/dev/null; then
    die 'binary package unexpectedly contains a DLL or Windows executable'
fi
for required_license in \
    ALAC-Apache-2.0.txt \
    Fraunhofer-FDK-MPEG-H.txt \
    loadlibrary-GPL-2.0.txt \
    qaac-COPYING.txt \
    taglib-LGPL.txt \
    taglib-MPL.txt \
    uchardet-MPL-1.1.txt; do
    grep -q "/licenses/$required_license$" "$archive_listing" || \
        die "binary package is missing license file: $required_license"
done

(
    cd "$output_dir"
    sha256sum "$(basename -- "$archive")" > "$(basename -- "$archive").sha256"
)

log "created $archive"
