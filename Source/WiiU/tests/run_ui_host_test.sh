#!/usr/bin/env bash
# Builds and runs the GL-free UI tests with the host C++ compiler (no devkitPPC needed).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${1:-${TMPDIR:-/tmp}/rmg_ui_host_test}"
c++ -std=c++17 -Wall -Wextra -Werror -I"$HERE/../ui/include" \
    "$HERE/ui_host_test.cpp" \
    "$HERE/../ui/src/input_script.cpp" \
    "$HERE/../ui/src/memory_settings_store.cpp" \
    "$HERE/../ui/src/rom_list.cpp" \
    "$HERE/../ui/src/vertex_layout.cpp" \
    -o "$OUT"
"$OUT"
