#!/usr/bin/env bash
# Set should_build=true when the release codephrase "giv it" is present.
# Reads EVENT_NAME, INPUT_CODEPHRASE, COMMIT_MESSAGE, BEFORE_SHA and AFTER_SHA.
# Writes should_build=true|false to GITHUB_OUTPUT.
set -euo pipefail
export LC_ALL=C

codephrase="giv it"
output="${GITHUB_OUTPUT:?GITHUB_OUTPUT must point to a file}"

normalize() {
    printf '%s' "$1" | tr '[:upper:]' '[:lower:]' | tr -cs '[:alnum:]' ' ' | sed 's/^ //;s/ $//'
}

matches_codephrase() {
    local normalized
    normalized="$(normalize "$1")"
    [[ " $normalized " == *" $codephrase "* ]]
}

matches_exact_codephrase() {
    local normalized
    normalized="$(normalize "$1")"
    [[ "$normalized" == "$codephrase" ]]
}

result=false
event_name="${EVENT_NAME:-}"

if [ "$event_name" = "workflow_dispatch" ]; then
    if matches_exact_codephrase "${INPUT_CODEPHRASE:-}"; then
        result=true
    else
        echo "Codephrase did not match. Release was not built."
    fi
elif [ "$event_name" = "push" ]; then
    found=false
    before="${BEFORE_SHA:-}"
    after="${AFTER_SHA:-}"
    zero_sha="0000000000000000000000000000000000000000"

    # Check every new commit in the push, so the phrase still counts when the
    # push also brings a later commit. Fall back to the head commit message
    # when the previous commit is not available (for example, a new branch).
    if [ -n "$before" ] && [ "$before" != "$zero_sha" ] && [ -n "$after" ] \
        && git cat-file -e "${before}^{commit}" 2>/dev/null; then
        while IFS= read -r commit; do
            [ -n "$commit" ] || continue
            message="$(git show -s --format=%B "$commit")"
            if matches_codephrase "$message"; then
                found=true
                break
            fi
        done < <(git rev-list "${before}..${after}")
    fi
    if [ "$found" = false ] && matches_codephrase "${COMMIT_MESSAGE:-}"; then
        found=true
    fi

    if [ "$found" = true ]; then
        result=true
    else
        echo "Commit message does not contain the release codephrase. Release was not built."
    fi
else
    echo "Unsupported event: ${event_name:-unknown}. Release was not built."
fi

if [ "$result" = true ]; then
    echo "Release codephrase found. Release will be built."
fi
echo "should_build=$result" >> "$output"
