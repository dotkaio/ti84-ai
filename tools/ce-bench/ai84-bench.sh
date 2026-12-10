#!/bin/bash
set -e
cd "$(dirname "$0")"
if [[ "${1:-}" == "--install" ]]; then
  build_dir=$(mktemp -d "${TMPDIR:-/tmp}/ai84-bench.XXXXXXXX")
  trap 'rm -rf "$build_dir"' EXIT
  history_file="$HOME/Library/Application Support/AI84/history.json"
  args=()
  if [[ -f "$history_file" ]]; then args=(--history "$history_file"); fi
  if [[ -x ../../.venv/bin/python ]]; then
    ../../.venv/bin/python build_ai84.py --out "$build_dir" --linked "${args[@]}"
  else
    uv run --no-project --with tivars --with pillow python build_ai84.py --out "$build_dir" --linked "${args[@]}"
  fi
  node ai84-shortcut.cjs --install "$build_dir"
fi
if [[ "${1:-}" == "--menu-only" ]]; then
  exec node ai84-shortcut.cjs --menu-only
fi
exec node ai84-shortcut.cjs --home
