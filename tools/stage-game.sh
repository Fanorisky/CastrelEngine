#!/usr/bin/env bash
# Android and Web share the source resolver and the same explicit trust gate.
castrel_stage_game() {
    local compiler=$1 input=$2 build=$3 target=$4 mode=$5
    local command output stage previous
    local -a packages=() trust=()
    case "$mode" in
        native) command=emit-c; output=game.c ;;
        bytecode) command=build; output=game.rbc ;;
        *) echo "error: expected bytecode or native mode" >&2; return 1 ;;
    esac
    if [[ ${CASTREL_ROOK_OFFLINE:-0} == 1 ]]; then packages+=(--offline); fi
    if [[ ${CASTREL_ROOK_FROZEN:-0} == 1 ]]; then packages+=(--frozen); fi
    if [[ ${CASTREL_TRUST_PLUGINS:-0} == 1 ]]; then trust+=(--trust-plugins); fi

    # Only remove temporary directories created by this invocation. Keep past
    # stages usable by Gradle and CMake when multiple games share a build tree.
    stage=$(mktemp -d "$build/rook-stage.XXXXXXXX") || return 1
    if ! "$compiler" stage-plugins "$input" "${packages[@]}" "${trust[@]}" \
            --target "$target" -o "$stage/plugins" ||
       ! "$compiler" "$command" "$input" "${packages[@]}" -o "$stage/$output"; then
        rm -rf "$stage"
        return 1
    fi

    # Reuse identical input paths so Gradle can use its existing native build.
    for previous in "$build/rook-stage-$target-$mode".*; do
        if [[ -d "$previous" && ! -L "$previous" ]] &&
           diff -qr --no-dereference "$stage" "$previous" >/dev/null; then
            rm -rf "$stage"
            CASTREL_GAME_STAGE=$previous
            return 0
        fi
    done
    CASTREL_GAME_STAGE="$build/rook-stage-$target-$mode.${stage##*.}"
    if [[ -e "$CASTREL_GAME_STAGE" || -L "$CASTREL_GAME_STAGE" ]]; then
        echo "error: staging directory already exists" >&2
        rm -rf "$stage"
        return 1
    fi
    mv "$stage" "$CASTREL_GAME_STAGE"
}
