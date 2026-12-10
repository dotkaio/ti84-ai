#!/bin/sh
set -eu
cd "$(dirname "$0")"
test_binary="$(mktemp -t cgpt-ce-wifi.XXXXXX)"
trap 'rm -f "$test_binary"' EXIT HUP INT TERM
for source in test_ce_wifi.cpp test_wifi_profile.cpp; do
    c++ -std=c++17 -Wall -Wextra -Werror -I. "$source" -o "$test_binary"
    "$test_binary"
done
