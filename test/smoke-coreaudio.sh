#!/usr/bin/env bash

set -Eeuo pipefail

usage() {
    printf 'usage: %s QAAC REFALAC COREAUDIO_PROBE RUNTIME_DIR [WORK_DIR]\n' "$0" >&2
    exit 2
}

log() {
    printf '[smoke-coreaudio] %s\n' "$*" >&2
}

die() {
    log "error: $*"
    exit 1
}

require_command() {
    command -v "$1" >/dev/null 2>&1 || die "required command not found: $1"
}

assert_stream_value() {
    local file="$1"
    local key="$2"
    local expected="$3"
    local actual

    actual=$(ffprobe -v error -select_streams a:0 \
        -show_entries "stream=$key" -of csv=p=0 "$file")
    [[ "$actual" == "$expected" ]] || \
        die "$file $key: expected <$expected>, got <$actual>"
}

(( $# == 4 || $# == 5 )) || usage

qaac_bin=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
refalac_bin=$(cd -- "$(dirname -- "$2")" && pwd -P)/$(basename -- "$2")
probe_bin=$(cd -- "$(dirname -- "$3")" && pwd -P)/$(basename -- "$3")
runtime_dir=$(cd -- "$4" && pwd -P)

[[ -x "$qaac_bin" ]] || die "qaac is not executable: $qaac_bin"
[[ -x "$refalac_bin" ]] || die "refalac is not executable: $refalac_bin"
[[ -x "$probe_bin" ]] || die "coreaudio-probe is not executable: $probe_bin"
[[ -d "$runtime_dir" ]] || die "runtime directory not found: $runtime_dir"

for cmd in ffmpeg ffprobe; do
    require_command "$cmd"
done

cleanup=0
if (( $# == 5 )); then
    work_dir="$5"
    mkdir -p -- "$work_dir"
else
    work_dir=$(mktemp -d /tmp/coreaudio-smoke.XXXXXX)
    cleanup=1
fi
if (( cleanup )); then
    trap 'rm -rf -- "$work_dir"' EXIT
fi
work_dir=$(cd -- "$work_dir" && pwd -P)

log "running CoreAudio probe"
"$probe_bin" "$runtime_dir" >"$work_dir/probe.log" 2>&1

log "running CoreAudio probe with a nested runtime layout"
if [[ -f "$runtime_dir/ucrtbase.dll" ]]; then
    nested_name=QTfiles64
else
    nested_name=QTfiles
fi
nested_root="$work_dir/nested-runtime"
mkdir -p -- "$nested_root/$nested_name"
cp -a -- "$runtime_dir/." "$nested_root/$nested_name/"
"$probe_bin" "$nested_root" >"$work_dir/probe-nested.log" 2>&1
QAAC_COREAUDIO_DIR="$nested_root" "$probe_bin" >"$work_dir/probe-nested-env.log" 2>&1

log "checking qaac runtime initialization"
QAAC_COREAUDIO_DIR="$runtime_dir" "$qaac_bin" --check >"$work_dir/check.log" 2>&1
grep -q 'CoreAudioToolbox' "$work_dir/check.log" || \
    die 'qaac --check did not report CoreAudioToolbox'

log "generating PCM test inputs"
ffmpeg -y -hide_banner -loglevel error \
    -f lavfi -i 'sine=frequency=440:sample_rate=44100' \
    -af 'pan=stereo|c0=c0|c1=c0' \
    -t 1 -c:a pcm_s16le "$work_dir/stereo.wav"
ffmpeg -y -hide_banner -loglevel error \
    -f lavfi -i 'anullsrc=channel_layout=5.1:sample_rate=48000' \
    -t 1 -c:a pcm_s24le "$work_dir/surround.wav"

log 'encoding 48 kHz 5.1 AAC-LC with qaac'
QAAC_COREAUDIO_DIR="$runtime_dir" "$qaac_bin" \
    --tvbr 127 --quality 2 -o "$work_dir/aac-lc.m4a" "$work_dir/surround.wav" \
    >"$work_dir/aac-lc.log" 2>&1
assert_stream_value "$work_dir/aac-lc.m4a" codec_name aac
assert_stream_value "$work_dir/aac-lc.m4a" profile LC
assert_stream_value "$work_dir/aac-lc.m4a" sample_rate 48000
assert_stream_value "$work_dir/aac-lc.m4a" channels 6

log 'encoding stereo HE-AAC with qaac'
QAAC_COREAUDIO_DIR="$runtime_dir" "$qaac_bin" \
    --he --cvbr 64 -o "$work_dir/aac-he.m4a" "$work_dir/stereo.wav" \
    >"$work_dir/aac-he.log" 2>&1
assert_stream_value "$work_dir/aac-he.m4a" codec_name aac
assert_stream_value "$work_dir/aac-he.m4a" profile HE-AAC
assert_stream_value "$work_dir/aac-he.m4a" sample_rate 44100
assert_stream_value "$work_dir/aac-he.m4a" channels 2

log 'encoding stereo ALAC with qaac'
QAAC_COREAUDIO_DIR="$runtime_dir" "$qaac_bin" \
    --alac -o "$work_dir/qaac-alac.m4a" "$work_dir/stereo.wav" \
    >"$work_dir/qaac-alac.log" 2>&1
assert_stream_value "$work_dir/qaac-alac.m4a" codec_name alac
assert_stream_value "$work_dir/qaac-alac.m4a" channels 2

log 'encoding stereo ALAC with refalac'
"$refalac_bin" -o "$work_dir/refalac.m4a" "$work_dir/stereo.wav" \
    >"$work_dir/refalac.log" 2>&1
assert_stream_value "$work_dir/refalac.m4a" codec_name alac
assert_stream_value "$work_dir/refalac.m4a" channels 2

log 'decoding AAC-LC with qaac'
QAAC_COREAUDIO_DIR="$runtime_dir" "$qaac_bin" \
    -D --bits-per-sample 16 -o "$work_dir/decoded.wav" "$work_dir/aac-lc.m4a" \
    >"$work_dir/decode.log" 2>&1
[[ -s "$work_dir/decoded.wav" ]] || die 'qaac decoding produced an empty WAV file'

log "all smoke tests passed; logs are in $work_dir"
