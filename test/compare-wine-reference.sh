#!/usr/bin/env bash

set -Eeuo pipefail

usage() {
    printf 'usage: %s ARCH NATIVE_QAAC COREAUDIO_DIR WORK_DIR\n' "$0" >&2
    exit 2
}

log() {
    printf '[compare-wine-reference] %s\n' "$*" >&2
}

die() {
    log "error: $*"
    exit 1
}

require_command() {
    command -v "$1" >/dev/null 2>&1 || die "required command not found: $1"
}

download_verify() {
    local url="$1"
    local target="$2"
    local expected_sha256="$3"
    local actual

    mkdir -p -- "$(dirname -- "$target")"
    curl -fL --retry 3 --proto '=https' --proto-redir '=https' \
        -o "$target" "$url"
    actual=$(sha256sum "$target" | awk '{print $1}')
    [[ "$actual" == "$expected_sha256" ]] || \
        die "SHA-256 mismatch for $target: expected $expected_sha256, got $actual"
}

probe_stream() {
    ffprobe -v error \
        -show_entries stream=codec_name,profile,sample_rate,channels,channel_layout \
        -of csv=p=0 "$1"
}

probe_format_duration() {
    ffprobe -v error -show_entries format=duration -of csv=p=0 "$1"
}

report_line() {
    printf '%s\n' "$*" >>"$report"
}

(( $# == 4 )) || usage

arch="$1"
native_qaac_input="$2"
runtime_input="$3"
work_input="$4"

for cmd in curl ffmpeg ffprobe wine wineboot winepath 7z file sha256sum; do
    require_command "$cmd"
done

native_qaac="$(cd -- "$(dirname -- "$native_qaac_input")" && pwd -P)/$(basename -- "$native_qaac_input")"
runtime_dir=$(cd -- "$runtime_input" && pwd -P)
mkdir -p -- "$work_input"
work_dir=$(cd -- "$work_input" && pwd -P)

[[ -x "$native_qaac" ]] || die "native qaac is not executable: $native_qaac"
[[ -f "$runtime_dir/CoreAudioToolbox.dll" ]] || \
    die "CoreAudioToolbox.dll missing from $runtime_dir"

case "$arch" in
    i386)
        native_pattern='ELF 32-bit'
        runtime_pattern='Intel 80386'
        reference_member='x86/qaac.exe'
        reference_name='qaac.exe'
        soxr_member='x86/libsoxr.dll'
        qaac_exe_sha256=670f0164dfe27a2046050b35681a2725540760dc215c93d9d94f63f70fb36389
        ;;
    x86_64)
        native_pattern='ELF 64-bit'
        runtime_pattern='x86-64'
        reference_member='x64/qaac64.exe'
        reference_name='qaac64.exe'
        soxr_member='x64/libsoxr64.dll'
        qaac_exe_sha256=6c982e8536d83f09ee08212daa43a41973559bb20133cec52f10137f54681b99
        ;;
    *)
        die "unsupported architecture for Wine comparison: $arch"
        ;;
esac
file "$native_qaac" | grep -q "$native_pattern" || \
    die "native qaac is not a $arch executable: $native_qaac"
file "$runtime_dir/CoreAudioToolbox.dll" | grep -q "$runtime_pattern" || \
    die "CoreAudio runtime architecture does not match $arch"

qaac_zip_sha256=1fb3ab4aa81725e2607ac1b31afa0e13d2617ee6eb5900f5070c092f5271cbb3
music_sha256=0136b792207495a5c64ce58c9f1bac2d88a7b688cb4ed268648fd9426a8420dd
surround_sha256=838649788a83c15b3aef801b657eea6a05119c3c50e1a111f47b83e662870efe

qaac_zip_url='https://github.com/nu774/qaac/releases/download/v3.07/qaac_3.07.zip'
music_url='https://soniqtools.com/assets/audio/test-audio-wav-16bit-44khz.wav'
surround_url='https://bigsoundbank.com/UPLOAD/bwf/3122.wav?v=d'

download_dir="$work_dir/downloads"
media_dir="$work_dir/media"
logs_dir="$work_dir/logs"
mkdir -p -- "$download_dir" "$media_dir" "$logs_dir"
report="$work_dir/comparison-report.txt"
: >"$report"

# CC0/public-domain test inputs:
# - Open Goldberg Variations aria, Kimiko Ishizaka, hosted by SoniqTools.
# - Test 5.1 multichannel voice calibration file by Joseph Sardin, BigSoundBank 3122.
log 'downloading pinned Windows qaac and CC0 test media'
download_verify "$qaac_zip_url" "$download_dir/qaac_3.07.zip" "$qaac_zip_sha256"
download_verify "$music_url" "$media_dir/music.wav" "$music_sha256"
download_verify "$surround_url" "$download_dir/surround-source.wav" "$surround_sha256"

log 'normalizing the 5.1 input channel layout'
ffmpeg -y -hide_banner -loglevel error \
    -i "$download_dir/surround-source.wav" \
    -af 'channelmap=channel_layout=5.1' \
    -c:a pcm_s24le "$media_dir/surround.wav"

for media in music surround; do
    case "$media" in
        music) expected='44100,2' ;;
        surround) expected='48000,6' ;;
    esac
    actual=$(ffprobe -v error -show_entries stream=sample_rate,channels \
        -of csv=p=0 "$media_dir/$media.wav")
    [[ "$actual" == "$expected" ]] || \
        die "$media input metadata mismatch: expected $expected, got $actual"
done

log 'extracting the pinned upstream Windows qaac release'
extract_dir="$work_dir/windows-qaac"
mkdir -p -- "$extract_dir"
7z x -y -o"$extract_dir" "$download_dir/qaac_3.07.zip" >/dev/null
reference_exe="$extract_dir/qaac_3.07/$reference_member"
[[ -f "$reference_exe" ]] || die "$reference_name missing from the upstream release archive"
actual=$(sha256sum "$reference_exe" | awk '{print $1}')
[[ "$actual" == "$qaac_exe_sha256" ]] || \
    die "SHA-256 mismatch for $reference_name: expected $qaac_exe_sha256, got $actual"

wine_runtime="$work_dir/wine-runtime"
mkdir -p -- "$wine_runtime"
cp -a -- "$runtime_dir/." "$wine_runtime/"
cp -- "$reference_exe" "$wine_runtime/$reference_name"
cp -- "$extract_dir/qaac_3.07/$soxr_member" "$wine_runtime/$(basename -- "$soxr_member")"

export WINEPREFIX="$work_dir/wineprefix"
export WINEDEBUG=-all

log 'initializing the throwaway Wine prefix'
wineboot --init >"$logs_dir/wineboot.log" 2>&1 || {
    cat "$logs_dir/wineboot.log" >&2
    die 'wineboot --init failed'
}

log 'checking native and Wine CoreAudio initialization'
if ! QAAC_COREAUDIO_DIR="$runtime_dir" "$native_qaac" --check \
    >"$logs_dir/native-check.log" 2>&1; then
    cat "$logs_dir/native-check.log" >&2
    die 'native qaac --check failed'
fi
if ! (cd "$wine_runtime" && wine "./$reference_name" --check) \
    >"$logs_dir/wine-check.log" 2>&1; then
    cat "$logs_dir/wine-check.log" >&2
    die "Wine $reference_name --check failed"
fi

native_check=$(grep -m1 '^qaac ' "$logs_dir/native-check.log" | tr -d '\r' || true)
wine_check=$(grep -m1 '^qaac ' "$logs_dir/wine-check.log" | tr -d '\r' || true)
report_line "native check:  $native_check"
report_line "wine check:    $wine_check"

failures=0
if [[ -z "$native_check" || "$native_check" != "$wine_check" ]]; then
    report_line 'encoder check comparison: MISMATCH'
    failures=$((failures + 1))
else
    report_line 'encoder check comparison: identical'
fi

run_native_encode() {
    local input="$1"
    local output="$2"
    local mode="$3"
    local logfile="$4"
    shift 4
    local codec_args=("$@")
    local extra=()

    [[ "$mode" == adts ]] && extra=(--adts)
    if ! QAAC_COREAUDIO_DIR="$runtime_dir" "$native_qaac" \
        "${codec_args[@]}" --verbose "${extra[@]}" \
        -o "$output" "$input" >"$logfile" 2>&1; then
        cat "$logfile" >&2
        die "native encode failed for $input ($mode)"
    fi
}

run_wine_encode() {
    local input="$1"
    local output="$2"
    local mode="$3"
    local logfile="$4"
    shift 4
    local codec_args=("$@")
    local extra=()
    local windows_input windows_output

    [[ "$mode" == adts ]] && extra=(--adts)
    windows_input=$(winepath -w "$input")
    windows_output=$(winepath -w "$output")
    if ! (cd "$wine_runtime" && wine "./$reference_name" \
        "${codec_args[@]}" --verbose "${extra[@]}" \
        -o "$windows_output" "$windows_input") >"$logfile" 2>&1; then
        cat "$logfile" >&2
        die "Wine encode failed for $input ($mode)"
    fi
}

compare_case() {
    local case_name="$1"
    local input="$2"
    local sample_rate="$3"
    local channels="$4"
    local layout="$5"
    local profile="$6"
    shift 6
    local codec_args=("$@")
    local pair_dir="$work_dir/$case_name"
    local native_m4a="$pair_dir/native.m4a"
    local wine_m4a="$pair_dir/wine.m4a"
    local native_adts="$pair_dir/native.adts"
    local wine_adts="$pair_dir/wine.adts"
    local native_meta wine_meta native_duration wine_duration

    mkdir -p -- "$pair_dir"
    log "encoding $case_name with native qaac and Wine qaac"
    run_native_encode "$input" "$native_m4a" m4a \
        "$logs_dir/$case_name-native-m4a.log" "${codec_args[@]}"
    run_wine_encode "$input" "$wine_m4a" m4a \
        "$logs_dir/$case_name-wine-m4a.log" "${codec_args[@]}"
    run_native_encode "$input" "$native_adts" adts \
        "$logs_dir/$case_name-native-adts.log" "${codec_args[@]}"
    run_wine_encode "$input" "$wine_adts" adts \
        "$logs_dir/$case_name-wine-adts.log" "${codec_args[@]}"

    for output in "$native_m4a" "$wine_m4a" "$native_adts" "$wine_adts"; do
        [[ -s "$output" ]] || die "encoder did not create $output"
    done

    native_meta=$(probe_stream "$native_m4a")
    wine_meta=$(probe_stream "$wine_m4a")
    expected_meta="aac,$profile,$sample_rate,$channels,$layout"
    report_line "$case_name native metadata: $native_meta"
    report_line "$case_name wine metadata:    $wine_meta"
    if [[ "$native_meta" != "$expected_meta" || "$wine_meta" != "$expected_meta" ]]; then
        report_line "$case_name metadata comparison: MISMATCH (expected $expected_meta)"
        failures=$((failures + 1))
    else
        report_line "$case_name metadata comparison: identical"
    fi

    native_duration=$(probe_format_duration "$native_m4a")
    wine_duration=$(probe_format_duration "$wine_m4a")
    report_line "$case_name durations: native=$native_duration wine=$wine_duration"
    if ! awk -v a="$native_duration" -v b="$wine_duration" \
        'BEGIN { d = a - b; if (d < 0) d = -d; exit (d <= 0.001 ? 0 : 1) }'; then
        report_line "$case_name duration comparison: MISMATCH"
        failures=$((failures + 1))
    fi

    if cmp -s "$native_m4a" "$wine_m4a"; then
        report_line "$case_name m4a container bytes: identical"
    else
        report_line "$case_name m4a container bytes: different (allowed; MP4 metadata may differ)"
    fi

    strict_adts=true
    minimum_sdr=0
    if [[ "$profile" == HE-AAC && "$arch" == i386 ]]; then
        strict_adts=false
        minimum_sdr=80
    fi

    if cmp -s "$native_adts" "$wine_adts"; then
        report_line "$case_name ADTS bitstream bytes: identical"
    elif [[ "$strict_adts" == true ]]; then
        report_line "$case_name ADTS bitstream bytes: MISMATCH"
        failures=$((failures + 1))
    else
        report_line "$case_name ADTS bitstream bytes: different (allowed for HE-AAC; checking decoded PCM)"
    fi

    ffmpeg -y -hide_banner -loglevel error \
        -i "$native_m4a" -map 0:a:0 -c:a pcm_s32le "$pair_dir/native-decoded.wav"
    ffmpeg -y -hide_banner -loglevel error \
        -i "$wine_m4a" -map 0:a:0 -c:a pcm_s32le "$pair_dir/wine-decoded.wav"
    if cmp -s "$pair_dir/native-decoded.wav" "$pair_dir/wine-decoded.wav"; then
        report_line "$case_name decoded PCM bytes: identical"
    elif [[ "$minimum_sdr" == 0 ]]; then
        report_line "$case_name decoded PCM bytes: MISMATCH"
        failures=$((failures + 1))
    else
        sdr_log="$pair_dir/asdr.log"
        ffmpeg -hide_banner \
            -i "$pair_dir/native-decoded.wav" -i "$pair_dir/wine-decoded.wav" \
            -filter_complex '[0:a][1:a]asdr' -f null - >"$sdr_log" 2>&1
        metric_summary=$(awk '
            /SDR ch/ {
                line = $0
                sub(/^.*SDR /, "SDR ", line)
                printf "%s%s", separator, line
                separator = "; "
            }' "$sdr_log")
        if awk -v minimum="$minimum_sdr" '
            /SDR ch/ {
                value = $0
                sub(/^.*SDR ch[^:]*: /, "", value)
                sub(/ dB.*$/, "", value)
                count++
                if (value != "inf" && value + 0 < minimum)
                    bad++
            }
            END { exit (count > 0 && bad == 0 ? 0 : 1) }' "$sdr_log"; then
            report_line "$case_name decoded PCM SDR: $metric_summary (required >= $minimum_sdr dB)"
        else
            report_line "$case_name decoded PCM SDR: MISMATCH ($metric_summary; required >= $minimum_sdr dB)"
            failures=$((failures + 1))
        fi
    fi
}

compare_case music "$media_dir/music.wav" 44100 2 stereo LC \
    --tvbr 127 --quality 2
compare_case surround "$media_dir/surround.wav" 48000 6 '5.1' LC \
    --tvbr 127 --quality 2
compare_case music-he "$media_dir/music.wav" 44100 2 stereo HE-AAC \
    --he --cvbr 64

report_line "hard comparison failures: $failures"
cat "$report"

if (( failures != 0 )); then
    die 'Wine/native comparison failed'
fi
log 'Wine and native reference comparisons passed'
