#!/usr/bin/env bash
# Phase 1 のタスク（docs/design/04_Phase1_実装計画.md の T02〜T15）を GitHub Issue として登録する。
# 使い方（リポジトリ直下, Git Bash）: bash tools/github/create_phase1_issues.sh
# 必要: GitHub CLI (gh) にログイン済みであること（gh auth login）
# 同じタイトルの Issue が既にあればスキップするので、何度実行しても重複しない。
set -euo pipefail
REPO="KDT-Hora/Game_LostFloor"
MILESTONE="Phase 1"
PLAN="docs/design/04_Phase1_実装計画.md"

label() { gh label create "$1" --repo "$REPO" --color "$2" --description "$3" --force >/dev/null; }
label "phase1"   "1d76db" "Phase 1: 技術検証 / コア試作"
label "core"     "5319e7" "構造・接続・電力システム（C++）"
label "test"     "0e8a16" "自動テスト・テストマップ・受入テスト"
label "debug"    "fbca04" "デバッグ機能・エディタ検証"
label "task"     "c5def5" "実装計画のタスク"

if ! gh api "repos/$REPO/milestones?state=all" --jq '.[].title' | grep -qx "$MILESTONE"; then
  gh api "repos/$REPO/milestones" -f title="$MILESTONE" \
    -f description="LF-PLN-002: 接続判定・到達性・トランザクション・占有確認の技術検証（$PLAN）" >/dev/null
fi

EXISTING=$(gh issue list --repo "$REPO" --state all --limit 200 --json title --jq '.[].title')

issue() { # $1=title $2=labels $3=body
  if grep -qxF "$1" <<<"$EXISTING"; then echo "skip: $1"; return; fi
  gh issue create --repo "$REPO" --title "$1" --label "$2" --milestone "$MILESTONE" --body "$3" >/dev/null
  echo "created: $1"
}

common="

---
計画: \`$PLAN\` / 設計: \`docs/design/02_技術設計書.md\`
完了時: ビルド成功 → \`Automation RunTests LostFloor\` 成功 → main へマージ・push"

issue "T02 自動テスト用モジュール LostFloorTests を作成" "phase1,task,test" "Editor 専用モジュール \`Source/LostFloorTests/\` を作り、Automation Spec テストを実行できるようにする。

**完了条件**
- [ ] 空の Spec テスト \`LostFloor.Smoke\` がコマンドラインで実行・成功する
- [ ] 実行コマンドを CLAUDE.md / README に記載$common"

issue "T03 FFloorTraversalGraph（物理接続・通行・到達性）" "phase1,task,core" "物理接続判定、通行エッジ、BFS による到達性を素の C++ クラスで実装する。

**仕様**: LF-CON-001〜009, LF-DR-006, Q-19
**完了条件**
- [ ] 位置/高さ（10cm）・法線・種別の境界値テスト
- [ ] 扉が閉なら物理接続=true・通行=false（LF-TST-004）
- [ ] 片方向通行で逆方向の到達性が不成立$common"

issue "T04 FFloorPowerGraph と UFloorPowerNodeComponent" "phase1,task,core" "Source / Switch / Connector / Consumer による ON/OFF 伝播を Traversal とは独立に実装する。

**仕様**: LF-PWR-001〜008, LF-PUZ-019
**完了条件**
- [ ] 閉じた扉を挟んでも伝播する
- [ ] モジュールの物理切断で伝播が止まる
- [ ] Switch OFF で下流が無給電になる（LF-TST-020）$common"

issue "T05 FFloorPlacementValidator（固定上書き・最終配置・掃引セル）" "phase1,task,core" "Layout の妥当性、固定上書き後の最終セル重複、軸平行軌道、掃引セル、MovePhase の交差を検証する。

**仕様**: LF-LAY-007/010/013/014, LF-MOV-004〜007, 決定書 §1 §5
**完了条件**
- [ ] 固定モジュールを残して他を動かせる / 終点衝突のみ拒否（LF-TST-008, 019）
- [ ] 同一フェーズの交差を拒否、フェーズ分割で成功（LF-TST-026）
- [ ] 斜め軌道・許可外スロット・記載漏れを InvalidData にする（LF-TST-002）
- [ ] 固定数上限（LF-TST-007）$common"

issue "T06 PreviewLayout の検証パイプライン統合と到達性分類" "phase1,task,core" "技術設計書 §4 の順で検証し、接続・電力をシミュレートして Executable / ConnectedButLocked / DestinationUnreachable / NotExecutable に分類する。

**仕様**: LF-LAY-005〜007/015, LF-CON-008/012, LF-TST-005/016/030
**完了条件**
- [ ] 初期パズル期待状態表 S0〜S5 の分類がテストで一致（docs/design/03_初期パズル詳細設計.md §5）
- [ ] 拒否理由を全て列挙して返す$common"

issue "T07 占有判定（モジュール内・境界安全領域）" "phase1,task,core" "プレイヤーカプセルと、モジュール占有セル・接続口の安全領域（両側120cm）を幾何計算で判定する。

**仕様**: LF-MOV-001〜003, LF-MOD-008, LF-TST-009/021
**完了条件**
- [ ] 境界 ±120cm の内外・またぎをテスト
- [ ] 手動変更は PlayerOccupied / BoundaryOccupied で拒否$common"

issue "T08 AFloorDoor と接続口の安全シャッター" "phase1,task,core" "扉4種・状態6種・給電条件・FailState（既定=状態保持, Q-11）と、全接続口の安全シャッター（未接続なら閉, Q-09）を実装する。

**仕様**: LF-DR-001〜005, LF-PWR-009, LF-TST-027
**完了条件**
- [ ] 電源ON前後で C-D の通行が切り替わる
- [ ] 停電で扉が現在状態を保持する
- [ ] 未接続の接続口のシャッターは常に閉$common"

issue "T09 構造変更トランザクション（移動・確定・ロールバック）" "phase1,task,core" "シャッター閉 → MovePhase 順の補間移動 → スナップ → 再計算 → シャッター開。入力ロック、多重実行防止、失敗注入とロールバック。

**仕様**: LF-LAY-008/009, LF-MOD-009/010, LF-MOV-014, LF-TST-006/012
**完了条件**
- [ ] 連打しても1回だけ実行
- [ ] \`lf.Debug.FailNextMove\` で全モジュールが旧配置へ戻る
- [ ] 移動中に未確定の接続へ進入できない$common"

issue "T10 モジュール内 Actor の追従" "phase1,task,core" "モジュールに Attach された Actor を相対位置のまま移送。物理小物は移動中 Physics 停止、敵 AI 停止/再開のフックを用意。

**仕様**: LF-MOD-016, LF-MOV-008〜012, LF-TST-022
**完了条件**
- [ ] 扉・スイッチ・小物が移動後も相対位置を維持
- [ ] 小物が飛散しない$common"

issue "T11 区画スナップショットとパズル初期化" "phase1,task,core" "FFloorZoneSnapshot（Layout・配置・電力・扉・固定）の取得/復元と、パズル初期化を実装する。

**仕様**: LF-SAV-003/011/012, 技術設計書 §9
**完了条件**
- [ ] 初期化で S0（PS_C も OFF）に戻る$common"

issue "T12 デバッグコマンド lf.* と可視化" "phase1,task,debug" "技術設計書 §7 のコンソールコマンドと、接続口・法線・通行・電力・占有・掃引セル・Waypoint の描画。

**仕様**: LF-DEV-006/007/011/013, LF-CON-011
**完了条件**
- [ ] 全コマンドが開発ビルドで動作
- [ ] Shipping ビルドに含まれない（#if !UE_BUILD_SHIPPING）
- [ ] 診断ログを key=value 形式で出力$common"

issue "T13 ValidateZone（エディタ検証）" "phase1,task,debug" "Manager の Call In Editor ボタンで ID重複・未定義接続口・許可外スロット・Layout 検証・電力断線を一括チェックする。

**仕様**: LF-DEV-005, LF-TEC-014, LF-TST-001
**完了条件**
- [ ] 故意に壊したデータで全種類のエラーが ID と Actor 名付きで出る$common"

issue "T14 テストマップ作成（Core4 / Anchor / Sweep / Power）" "phase1,task,test" "Content/Levels/Test/ に Lvl_Test_Core4・Lvl_Test_Anchor・Lvl_Test_Sweep・Lvl_Test_Power を作る（計画書 §3）。

**仕様**: LF-DEV-010
**完了条件**
- [ ] Core4 が docs/design/03_初期パズル詳細設計.md と同じ配置
- [ ] 各マップで計画書 §2 のケースを再現できる$common"

issue "T15 Phase 1 受入テストの実施と記録" "phase1,task,test" "計画書 §2 の18件を実施し、docs/phase1/受入テスト結果.md に結果・既知課題・再現手順を記録する。仮値（決定書 §8）の検証結果を決定書に反映する。

**仕様**: LF-PLN-012
**完了条件**
- [ ] 対象テスト全て合格
- [ ] 高優先度の未解決不具合なし$common"

echo "done."
