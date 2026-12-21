#!/bin/bash
# Use only the project's trusted test APK. This standalone check runs its fixture directly.
set -euo pipefail
[[ "$(uname -s)" == Darwin && "$(uname -m)" == x86_64 ]] || exit 1
root="$(cd "$(dirname "$0")/.." && pwd)"
apk="${1:-$root/testapks/composeapp/app/build/outputs/apk/debug/app-debug.apk}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
unzip -p "$apk" lib/x86_64/libonloadgrand.so > "$tmp/libonloadgrand.so"
clang -O2 -I"$root/native" "$root/native/elfloader.c" "$root/scripts/intel-loader-check.c" -o "$tmp/check"
(cd "$tmp" && ./check)
