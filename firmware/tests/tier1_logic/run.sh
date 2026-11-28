#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
src="$repo_root/components/nav_safety"
out=$(mktemp -d)
trap 'rm -r -- "$out"' EXIT HUP INT TERM
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=undefined \
    -I"$src/include" "$repo_root/tests/tier1_logic/test_tier1_logic.c" \
    "$src/tier1_logic.c" "$src/beep.c" "$src/ultrasonic_filter.c" -o "$out/test_tier1_logic"
"$out/test_tier1_logic"
