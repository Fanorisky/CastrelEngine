# Install the Emscripten version that Castrel is tested with and put it on PATH.
# Usage: source tools/emsdk.sh DIRECTORY
castrel_emscripten=7.0.5
if [[ ! -d "$1" ]]; then
    git clone -q --depth 1 --branch "$castrel_emscripten" https://github.com/emscripten-core/emsdk "$1"
fi
"$1/emsdk" install "$castrel_emscripten"
"$1/emsdk" activate "$castrel_emscripten"
EMSDK_QUIET=1 source "$1/emsdk_env.sh"
