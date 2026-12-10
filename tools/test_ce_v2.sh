#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
CGPT_TEST_BIN=$(mktemp "${TMPDIR:-/tmp}/cgpt-protocol.XXXXXX")
trap 'rm -f "$CGPT_TEST_BIN"' EXIT HUP INT TERM
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined tests/test_ce_protocol.cpp -o "$CGPT_TEST_BIN"
"$CGPT_TEST_BIN"
sh tests/ce_wifi/run.sh
sh tests/scan_history/run.sh
sh calculator-ce/tests/run-main-state.sh
