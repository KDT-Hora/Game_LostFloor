#!/usr/bin/env bash
# 仕様書 xlsx からテキスト版 docs/spec/LOST_FLOOR_spec_ver3.md を再生成する。
# 使い方（リポジトリ直下で, Git Bash）: bash tools/spec/regen_spec.sh
# 必要: Node.js, unzip
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
XLSX=$(ls "$ROOT"/docs/*.xlsx | head -1)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
unzip -q -o "$XLSX" -d "$TMP/x"
node "$ROOT/tools/spec/xlsx_dump.js" "$TMP/x" "$TMP/spec.txt" >/dev/null
node "$ROOT/tools/spec/dump_to_md.js" "$TMP/spec.txt" "$ROOT/docs/spec/LOST_FLOOR_spec_ver3.md"
echo "Regenerated docs/spec/LOST_FLOOR_spec_ver3.md from $(basename "$XLSX")"
