#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out="$(mktemp -d /tmp/cgpt-scan-history.XXXXXX)"
trap 'rm -rf "$out"' EXIT
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -Itests/scan_history -I.pio/libdeps/xiao_esp32s3_ce/ArduinoJson/src tests/scan_history/test_scan_history.cpp -o "$out/test"
"$out/test"
