#!/usr/bin/env bash
# LOST FLOOR の自動テスト（Automation Spec）をヘッドレスで実行する。
# 使い方（リポジトリ直下, Git Bash）: bash tools/run_tests.sh [テストフィルタ（既定: LostFloor）]
# 事前に LostFloorEditor をビルドしておくこと。終了コード 0 = 全件成功。
# 注: 起動時に "LogAutomationTest: Error: Condition failed" が8行出るが、エンジン側の出力でテスト結果とは無関係。
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd -W 2>/dev/null || pwd)"
FILTER="${1:-LostFloor}"
UE="${UE_ROOT:-/c/Program Files/Epic Games/UE_5.7}"
LOG="$ROOT/Saved/Logs/LostFloor.log"

"$UE/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$ROOT/LostFloor.uproject" \
  -ExecCmds="Automation RunTests $FILTER; Quit" \
  -unattended -nopause -nullrhi -nosplash -NoSound >/dev/null 2>&1
CODE=$?

grep -E "Found [0-9]+ automation tests|Test Completed\. Result=" "$LOG" \
  | sed -E 's/^\[[^]]*\]\[[^]]*\]//; s/LogAutomation(Controller|CommandLine): Display: //'
if [ "$CODE" -eq 0 ]; then echo "ALL TESTS PASSED"; else echo "TESTS FAILED (exit code $CODE). See $LOG"; fi
exit "$CODE"
