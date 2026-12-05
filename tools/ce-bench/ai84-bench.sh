#!/bin/bash
set -e
cd "$(dirname "$0")"
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/ai84-bench.XXXXXXXX")
trap 'rm -rf "$build_dir"' EXIT
history_file="$HOME/Library/Application Support/AI84/history.json"
args=()
if [[ -f "$history_file" ]]; then args=(--history "$history_file"); fi
uv run --offline --no-project --with tivars python build_ai84.py --out "$build_dir" --linked "${args[@]}"
node ai84-shortcut.cjs ai84-refs/marker.bmp ai84-refs/selected.bmp 0x2d,5,5 --linked --refresh "$build_dir"
