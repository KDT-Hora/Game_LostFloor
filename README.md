# LOST FLOOR

巨大自律型建造物「THE STACK」の構造を観察・予測・操作して経路を切り開く、三人称3D探索アクション・パズルアドベンチャー。

- 仕様書（正本）: [`docs/LOST_FLOOR_ゲーム仕様書_ver3_レビュー反映.xlsx`](docs/LOST_FLOOR_ゲーム仕様書_ver3_レビュー反映.xlsx)
- 仕様書（検索用テキスト版）: [`docs/spec/LOST_FLOOR_spec_ver3.md`](docs/spec/LOST_FLOOR_spec_ver3.md)
  - xlsx を更新したら `bash tools/spec/regen_spec.sh` で再生成する（Git Bash / Node.js）

### 設計資料（docs/design）

| 資料 | 内容 |
|---|---|
| [01_着工前ゲート決定書](docs/design/01_着工前ゲート決定書.md) | LF-PLN-013 の6項目の確定、座標規約・寸法・データ形式 |
| [02_技術設計書](docs/design/02_技術設計書.md) | クラス構成、構造変更トランザクション、検証パイプライン、グラフ、デバッグ |
| [03_初期パズル詳細設計](docs/design/03_初期パズル詳細設計.md) | A01P01 の配置・接続口・電力ノード・期待状態表（テストの正解） |
| [04_Phase1_実装計画](docs/design/04_Phase1_実装計画.md) | タスク T01〜T15、受入テスト対応表、テストマップ |
| [05_仕様確認事項](docs/design/05_仕様確認事項.md) | 仕様の不足・曖昧点と暫定決定（レビュー待ち） |

## 開発環境

| 項目 | バージョン |
|---|---|
| Unreal Engine | **5.7**（固定。LF-DEV-001。アップグレードは専用ブランチで検証してから） |
| IDE | Visual Studio 2022（「C++によるゲーム開発」ワークロード） |
| Git / Git LFS | Git LFS必須（`.uasset` / `.umap` / 画像・音声・xlsx をLFS管理） |
| 対象プラットフォーム | Windows PC |

## セットアップ

```bash
git lfs install
git clone https://github.com/KDT-Hora/Game_LostFloor.git
cd Game_LostFloor
```

1. `LostFloor.uproject` を右クリック →「Generate Visual Studio project files」
2. `LostFloor.sln` を開き、構成 `Development Editor` / `Win64` でビルド
3. `LostFloor.uproject` をダブルクリックしてエディタを起動

コマンドラインでビルドする場合:

```bat
"C:\Program Files\Epic Games\UE_5.7\Engine\Build\BatchFiles\Build.bat" LostFloorEditor Win64 Development -Project="%CD%\LostFloor.uproject" -WaitMutex
```

## 自動テスト

エディタをビルドした後、Git Bash でリポジトリ直下から実行します（終了コード 0 = 全件成功）。

```bash
bash tools/run_tests.sh                 # LostFloor.* を全部実行
bash tools/run_tests.sh LostFloor.Smoke # 絞り込み
```

エディタ内では「ツール → テスト自動化（Session Frontend）」から `LostFloor` を選んで実行できます。

## 遊び方（Phase 2 プロトタイプ）

エディタで `Content/Levels/Test/Lvl_Test_Core4` を開いて Play（起動マップに設定済み）。初期パズル A01P01 です。

操作: WASD 移動 / 左 Shift 走る / C しゃがむ / **E** 端末 / **F** スキャン / **M** 構造マップ（パッドにも対応）。
2 階層の構造マップは `Lvl_Test_MapUI` で確認できます。

1. 開始室 A の構造制御端末で **E** → **↑↓** で「P1 経路を開く」を選び **E**（現在 / 変更後の比較マップと、プレビュー「接続済み・ロック中」が出る）
2. 動いた電源室 C の電源端末で **E**（制御室 D の扉が開く）
3. D に入るとクリア。端末の「パズルを初期化」でやり直し

他のテストマップと手順・デバッグコマンドは [docs/phase1/テストマップ手順.md](docs/phase1/テストマップ手順.md)。

## フォルダ構成

```
LostFloor.uproject
Config/                 プロジェクト設定
Source/LostFloorTests/  自動テスト（Editor専用モジュール, Automation Spec）
Source/LostFloorEditorTools/  エディタ専用ツール（テストマップ生成コマンドレット FloorBuildTestMaps）
Source/LostFloor/       C++（構造・接続・電力・検証など。LF-TEC-001）
  Structure/            構造システム（Manager / Module / Connector / LayoutData）
  Power/                電力（Power Graph / PowerNodeComponent）
  Facility/             扉（AFloorDoor と開閉規則）
  Gameplay/             移動・カメラ・端末・スキャン・構造マップ・チェックポイント復帰・HUD・String Table 参照（05 Q-20）
  Debug/                lf.* コンソールコマンドとデバッグ描画（Shipping 除外）
Content/                アセット（LF-DEV-002）
  Core/                 GameMode・共通Blueprint
  Characters/           プレイヤー・敵（現在はテンプレートのマネキン）
  Modules/              部屋・通路モジュール（BP_Module_*）
  Levels/               レベル（MAIN SHAFT / AREA01〜04 / テストマップ）
    Test/               Lvl_Test_Core4 / Anchor / Sweep / Power（手順は docs/phase1/テストマップ手順.md）
  UI/                   UMG（WBP_*）
  Audio/  VFX/          サウンド・Niagara
  Data/                 Data Asset・Data Table・String Table
    Layouts/            DA_Layout_*（Layout Data）
    StringTables/       ST_UI.csv（表示文言, LF-REL-004）
  Developer/            個人の作業用（本編から参照しない）
  ThirdPerson/ Input/ LevelPrototyping/   UE5.7 三人称テンプレート由来（試作用。順次Core等へ移行）
docs/                   仕様書・設計資料
tools/                  補助スクリプト（仕様書テキスト化など）
```

## 命名規約（LF-DEV-003）

| 種類 | 接頭辞 | 例 |
|---|---|---|
| Blueprint Actor | `BP_` | `BP_Module_A_Entry` |
| Widget Blueprint | `WBP_` | `WBP_StructureMap` |
| Data Asset | `DA_` | `DA_Layout_A01_P1` |
| Data Table | `DT_` | `DT_LogEntries` |
| Static Mesh | `SM_` | `SM_Corridor_Straight` |
| Material / Instance | `M_` / `MI_` | `MI_Wall_Metal` |
| Texture | `T_` | `T_Wall_Metal_D` |
| Animation Blueprint | `ABP_` | `ABP_Player` |
| Level | `Lvl_` | `Lvl_Test_Core4`, `Lvl_A01_Maintenance` |
| Behavior Tree | `BT_` | `BT_Auditor` |
| Sound | `S_` | `S_Shaft_Move` |

C++クラスは構造システムを `Floor` 接頭辞（`AFloorStructureManager`, `AFloorModule` …）で統一します。
表示文言はC++/Blueprintに直書きせず String Table で管理します（LF-REL-004）。

## 開発の進め方（21_開発計画）

| Phase | 内容 | 状態 |
|---|---|---|
| 準備 | プロジェクト作成・Git/LFS・フォルダ/命名規約・コアクラス骨組み | ✅ 完了 |
| 着工前ゲート | 固定上書き・初期パズル電力状態・論理寸法などの確定（LF-PLN-013） | ✅ 完了（仕様確認事項 Q-01〜18 承認済み、Q-19 のみ確認待ち） |
| Phase 1 | 技術検証: 接続判定・到達性・トランザクション・占有確認（4モジュールのコア試作） | ✅ [受入テスト結果](docs/phase1/受入テスト結果.md) |
| Phase 2 | プレイヤー基本操作・構造マップ/端末プレビューUI | ✅ [受入テスト結果](docs/phase2/受入テスト結果.md)（[実装計画](docs/design/06_Phase2_実装計画.md)） |
| Phase 3 | 縦切り: MAINTENANCE区画を導入〜クリアまで + ユーザーテスト | 🔄 [実装計画](docs/design/07_Phase3_実装計画.md)（Q-26〜29 確認待ち） |
| Phase 4 | システム拡張・RESIDENTIAL / INDUSTRIAL / ARCHIVE 制作 | ⬜ |
| Phase 5 | 演出・環境の仕上げ / 品質保証 | ⬜ |

各Phaseで「仕様更新・実装コミット・受入テスト結果・既知課題・再現手順」を記録します（LF-PLN-012）。

## Git運用

- `main` は常にビルドが通る状態を保つ。作業は `feature/<内容>` ブランチで行いPRでマージ。
- コミットメッセージやPRには関連する仕様ID（例: `LF-CON-005`）を書く。
- 同じ `.uasset` / `.umap` を複数人で同時に編集しない（バイナリはマージできない）。担当を決めてから触る。
