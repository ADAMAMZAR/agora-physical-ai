#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
src="$repo_root/components/nav_safety"
out=$(mktemp -d)
trap 'rm -r -- "$out"' EXIT HUP INT TERM
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=undefined \
    -I"$src/include" "$repo_root/tests/ultrasonic_filter/test_ultrasonic_filter.c" \
    "$src/ultrasonic_filter.c" -o "$out/test_ultrasonic_filter"
"$out/test_ultrasonic_filter"
