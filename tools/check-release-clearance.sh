#!/usr/bin/env bash
# Gate public/draft release packaging until upstream dependency licenses,
# third-party notices, and a verified security reporting channel are in place.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

failures=0
fail() {
    echo "RELEASE BLOCKED: $1" >&2
    failures=$((failures + 1))
}

for required in \
    LICENSE \
    THIRD_PARTY_NOTICES.md \
    SECURITY.md \
    deps/cgltf/LICENSE \
    examples/workshop/assets/DejaVu-LICENSE.txt \
    examples/gltf-gallery/assets/DejaVu-LICENSE.txt; do
    if [[ ! -s "$required" ]]; then
        fail "Missing or empty required license/notice file: $required"
    fi
done

if [[ ! -s deps/RookLang.tar.gz ]]; then
    fail "Missing pinned archive: deps/RookLang.tar.gz"
else
    rook_entries=$(tar -tzf deps/RookLang.tar.gz)
    if ! grep -Eq '^(LICENSE(\.md|\.txt)?|COPYING)$' <<< "$rook_entries"; then
        fail "Pinned deps/RookLang.tar.gz does not contain a root license file (LICENSE/COPYING). Commit RookLang's license and re-run tools/pin-rook.sh."
    fi
    if ! grep -Eq '^deps/CastleVM\.tar\.gz$' <<< "$rook_entries"; then
        fail "Pinned deps/RookLang.tar.gz does not contain deps/CastleVM.tar.gz"
    else
        castle_entries=$(tar -xOf deps/RookLang.tar.gz deps/CastleVM.tar.gz | tar -tzf -)
        if ! grep -Eq '^(LICENSE(\.md|\.txt)?|COPYING)$' <<< "$castle_entries"; then
            fail "Nested deps/CastleVM.tar.gz inside deps/RookLang.tar.gz does not contain a root license file (LICENSE/COPYING). Commit CastleVM's license, re-run RookLang tools/pin-castlevm.sh, and re-run tools/pin-rook.sh."
        fi
    fi
fi

notice_text=$(tr '\n' ' ' < THIRD_PARTY_NOTICES.md; printf ' '; tr '\n' ' ' < README.md; printf ' '; tr '\n' ' ' < SDK.md)
if grep -qE 'Redistribution terms are unresolved|public (source and )?SDK distribution is not cleared|public distribution of this SDK is not cleared' <<< "$notice_text"; then
    fail "THIRD_PARTY_NOTICES.md, README.md, or SDK.md still records unresolved redistribution terms."
fi

# This public endpoint requires no token. A missing response cannot authorize a release.
repository=Fanorisky/CastrelEngine
report_url="https://github.com/$repository/security/advisories/new"
if ! grep -Fq "($report_url)" SECURITY.md; then
    fail "SECURITY.md must link to $report_url"
fi
if ! status=$(curl --fail --silent --show-error --retry 2 --max-time 20 \
    --header 'Accept: application/vnd.github+json' \
    "https://api.github.com/repos/$repository/private-vulnerability-reporting"); then
    fail "Could not verify private vulnerability reporting on GitHub."
elif ! jq -e '.enabled == true' >/dev/null <<< "$status"; then
    fail "GitHub did not confirm private vulnerability reporting is enabled on $repository."
fi

if (( failures > 0 )); then
    echo "Release clearance failed with $failures blocking item(s)." >&2
    exit 1
fi

echo "Release clearance checks passed."
