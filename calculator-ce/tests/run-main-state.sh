#!/bin/sh
# Exercises production main.c with deterministic USB/key/clock shims.
set -eu
tests_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/tiai-main-state.XXXXXX")
trap 'rm -rf "$build_dir"' EXIT HUP INT TERM
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$tests_dir/main-shims" "$tests_dir/test_main_state.c" \
  -o "$build_dir/main-state"
"$build_dir/main-state"
