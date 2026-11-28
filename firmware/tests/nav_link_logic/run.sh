#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
src="$repo_root/components/nav_link"
out=$(mktemp -d)
trap 'rm -r -- "$out"' EXIT HUP INT TERM
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=undefined \
    -I"$src/include" "$repo_root/tests/nav_link_logic/test_nav_link_logic.c" \
    "$src/nav_link_logic.c" -o "$out/test_nav_link_logic"
"$out/test_nav_link_logic"
