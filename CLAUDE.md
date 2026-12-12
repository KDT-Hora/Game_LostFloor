# LOST FLOOR — エージェント向けガイド

UE 5.7 / C++ + Blueprint の三人称3D探索パズルゲーム。詳細は README.md。

## 仕様書
- 正本: `docs/LOST_FLOOR_ゲーム仕様書_ver3_レビュー反映.xlsx`（バイナリ・LFS）
- 参照はテキスト版 `docs/spec/LOST_FLOOR_spec_ver3.md` を Grep する。仕様IDは `LF-<分類>-<番号>`（例: LF-TEC-002）。
- 実装・コメント・コミットメッセージには根拠となる仕様IDを書く。
- 仕様と矛盾する変更が必要になったら、実装前にユーザーへ確認する。

## 守ること（仕様書の全体共通ルールより）
- 構造変更は `AFloorStructureManager` 経由のみ。他ActorからモジュールのTransformを直接変えない（LF-TEC-002）。
- モジュール種別は固定/移動の2種のみ。扉・接続口はComponent/Actor（GR-03）。
- 物理接続 / 通行可否(Traversal) / 電力(Power) は別状態として管理（GR-02）。
- 構造変更はLayout Data（`UFloorLayoutData`）から選択。ランダム生成はしない（GR-01）。
- HP・回復アイテムは作らない（GR-09）。戦闘を主軸にしない（GR-11）。
- 構造・接続・電力・検証はC++、個別ギミック・UI・演出はBlueprint（GR-13）。
- 表示文言は String Table。C++/BPに直書きしない（LF-REL-004）。
- デバッグ機能は Shipping で無効化（`#if !UE_BUILD_SHIPPING`）。

## ビルド
```bash
"/c/Program Files/Epic Games/UE_5.7/Engine/Build/BatchFiles/Build.bat" LostFloorEditor Win64 Development "-Project=$(pwd -W)/LostFloor.uproject" -WaitMutex
```
自動テスト（ビルド後に実行。終了コード0=全件成功）:
```bash
bash tools/run_tests.sh            # LostFloor.* 全部
bash tools/run_tests.sh LostFloor.Smoke
```
- テストは `Source/LostFloorTests/`（Editor専用モジュール）に Automation Spec で書く。テスト名は英数字のみ（`.` は階層区切り）、説明は日本語コメントで。
- 起動時の `LogAutomationTest: Error: Condition failed` ×8 はエンジン側の出力で無関係。

Blueprintの読み込み確認:
```bash
"/c/Program Files/Epic Games/UE_5.7/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$(pwd -W)/LostFloor.uproject" -run=CompileAllBlueprints -unattended -nopause
```

## 構成
- `Source/LostFloorTests/` 自動テスト（Editor専用）
- `Source/LostFloor/Structure/` 構造システム（Manager / Module / ConnectorComponent / LayoutData / FloorTypes）
- テンプレート由来のクラス `ALostFloorCharacter` 等は `TP_ThirdPerson` からリネーム済み。`Config/DefaultEngine.ini` の `[CoreRedirects]` で旧名を解決しているので、該当BPを再保存するまで消さない。
- Contentフォルダ構成と命名接頭辞は README.md 参照（LF-DEV-002 / LF-DEV-003）。

## 設計資料（実装前に必ず読む）
- `docs/design/01_着工前ゲート決定書.md` 座標規約（+X=東, +Y=北, 1スロット400cm）・データ形式の決定
- `docs/design/02_技術設計書.md` クラス構成・トランザクション・検証順序
- `docs/design/03_初期パズル詳細設計.md` 期待状態表 S0〜S5（自動テストの正解）
- `docs/design/04_Phase1_実装計画.md` タスク T01〜T15。タスクごとにビルド→テスト→push
- `docs/design/05_仕様確認事項.md` 仕様と違う判断をしたら追記する
- `docs/design/06_Phase2_実装計画.md` Phase 2（P2-01〜P2-08, 完了）
- `docs/design/07_Phase3_実装計画.md` Phase 3（P3-01〜P3-11）。§0 の確認事項 Q-26〜29 が承認されるまで内容制作に入らない
