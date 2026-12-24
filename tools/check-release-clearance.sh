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
    deps/RookLang/cmake/licenses/nlohmann-json.txt \
    examples/workshop/assets/DejaVu-LICENSE.txt \
    examples/gltf-gallery/assets/DejaVu-LICENSE.txt; do
    if [[ ! -s "$required" ]]; then
        fail "Missing or empty required license/notice file: $required"
    fi
done

for source in deps/RookLang deps/RookLang/deps/CastleVM; do
    if [[ ! -s "$source/CMakeLists.txt" || ! -s "$source/LICENSE" ]]; then
        fail "Missing sources or license in $source. Run git submodule update --init --recursive."
    fi
done
if [[ -e .git ]]; then
    if ! modules=$(git submodule status --recursive) ||
       grep -Eq '^[-+U]' <<< "$modules"; then
        fail "Submodules must match the committed Rook and CastleVM revisions."
    fi
    if ! git diff --quiet --ignore-submodules=untracked HEAD -- deps/RookLang; then
        fail "Commit or revert local dependency changes before release."
    fi
fi

notice_text=$(tr '\n' ' ' < THIRD_PARTY_NOTICES.md; printf ' '; tr '\n' ' ' < README.md; printf ' '; tr '\n' ' ' < SDK.md)
if grep -qE 'Redistribution terms are unresolved|public (source and )?SDK distribution is not cleared|public distribution of this SDK is not cleared' <<< "$notice_text"; then
    fail "THIRD_PARTY_NOTICES.md, README.md, or SDK.md still records unresolved redistribution terms."
fi

# These public endpoints require no token, but shared CI addresses run out of
# anonymous requests. API failures must block publication.
auth=()
if [[ -n ${GH_TOKEN:-} ]]; then auth=(--header "Authorization: Bearer $GH_TOKEN"); fi
check_reporting() {
    local repository="Fanorisky/$1" policy="$2/SECURITY.md" status
    local report_url="https://github.com/$repository/security/advisories/new"
    if ! grep -Fq "($report_url)" "$policy"; then
        fail "$policy must link to $report_url"
    fi
    if ! status=$(curl --fail --silent --show-error --retry 2 --max-time 20 \
        --header 'Accept: application/vnd.github+json' "${auth[@]}" \
        "https://api.github.com/repos/$repository/private-vulnerability-reporting"); then
        fail "Could not verify private vulnerability reporting on $repository."
    elif ! jq -e '.enabled == true' >/dev/null <<< "$status"; then
        fail "GitHub did not confirm private vulnerability reporting is enabled on $repository."
    fi
}
check_reporting CastrelEngine .
check_reporting RookLang deps/RookLang
check_reporting CastleVM deps/RookLang/deps/CastleVM

if (( failures > 0 )); then
    echo "Release clearance failed with $failures blocking item(s)." >&2
    exit 1
fi

echo "Release clearance checks passed."
