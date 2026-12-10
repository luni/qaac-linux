#!/usr/bin/env bash

set -Eeuo pipefail

usage() {
    printf 'usage: %s TAG OUTPUT_FILE\n' "$0" >&2
    exit 2
}

die() {
    printf '[generate-release-notes] error: %s\n' "$*" >&2
    exit 1
}

(( $# == 2 )) || usage

current_tag=$1
output_file=$2

[[ "$current_tag" =~ ^[A-Za-z0-9._+-]+$ ]] || \
    die "unsupported release tag name: $current_tag"

git rev-parse -q --verify "refs/tags/$current_tag" >/dev/null || \
    die "tag not found locally: $current_tag"

current_commit=$(git rev-parse "$current_tag^{commit}")
previous_tag=''
while read -r tag; do
    if [[ "$tag" != "$current_tag" ]]; then
        previous_tag=$tag
        break
    fi
done < <(git tag --list 'v*' --sort=-version:refname)

{
    printf '## qaac-linux %s\n\n' "$current_tag"
    cat <<'EOF'
Native Linux x86 builds of qaac, refalac, and coreaudio-probe.

EOF

    if [[ -n "$previous_tag" ]]; then
        printf '### Changes since %s\n\n' "$previous_tag"
        if [[ "${GITHUB_REPOSITORY:-}" != '' ]]; then
            printf 'Full comparison: <https://github.com/%s/compare/%s...%s>\n\n' \
                "${GITHUB_REPOSITORY:-}" "$previous_tag" "$current_tag"
        fi
        if (( $(git rev-list --no-merges --count "$previous_tag..$current_commit") )); then
            git log --no-merges --reverse --format='- %h %s' \
                "$previous_tag..$current_commit"
        else
            printf -- '- No direct superproject changes.\n'
        fi
        printf '\n'

        previous_loader=$(git ls-tree "$previous_tag" loadlibrary | awk '$2 == "commit" { print $3 }')
        current_loader=$(git ls-tree "$current_commit" loadlibrary | awk '$2 == "commit" { print $3 }')
        if [[ -n "$previous_loader" && -n "$current_loader" && "$previous_loader" != "$current_loader" ]]; then
            printf '### loadlibrary submodule changes\n\n'
            if git -C loadlibrary cat-file -e "$previous_loader^{commit}" 2>/dev/null && \
               git -C loadlibrary cat-file -e "$current_loader^{commit}" 2>/dev/null; then
                if (( $(git -C loadlibrary rev-list --no-merges --count "$previous_loader..$current_loader") )); then
                    git -C loadlibrary log --no-merges --reverse --format='- %h %s' \
                        "$previous_loader..$current_loader"
                else
                    printf -- '- The submodule revision changed, but no non-merge commits are visible.\n'
                fi
            else
                printf -- "- Updated from \`%s\` to \`%s\`.\n" "$previous_loader" "$current_loader"
            fi
            printf '\n'
        fi
    else
        cat <<'EOF'
### Changes

Initial automated qaac-linux release. See the included README.md for the
project scope, runtime requirements, and build instructions.

EOF
    fi

    printf '### Assets\n\n'
    printf -- "- \`qaac-linux-%s-linux-x86_64.tar.gz\`: 64-bit x86 Linux binaries\n" "$current_tag"
    printf -- "- \`qaac-linux-%s-linux-i386.tar.gz\`: 32-bit x86 Linux binaries\n" "$current_tag"
    printf -- "- \`qaac-linux-%s-source.tar.gz\`: corresponding source, including the loadlibrary submodule\n" "$current_tag"
    cat <<'EOF'
- `SHA256SUMS`: SHA-256 checksums for the release archives

The binary packages do not contain Apple's proprietary CoreAudio DLLs or
the Microsoft runtime DLLs. qaac requires those runtime files at runtime;
obtain them separately as described in the included README.md. refalac
does not require the CoreAudio runtime.

Both binary archives are built and smoke-tested on Ubuntu 24.04 with real
AAC-LC, HE-AAC, and ALAC encodes before publication. They are also
compared against the corresponding upstream Windows qaac executables
hosted by Wine; the controlled AAC-LC elementary streams must be
byte-identical, and HE-AAC decoded output must closely match the
reference. The 32-bit package requires a host capable of running i386
Linux executables.
EOF
} > "$output_file"

printf '[generate-release-notes] wrote %s\n' "$output_file"
