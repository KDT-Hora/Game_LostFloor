# LOST FLOOR

巨大自律型建造物「THE STACK」の構造を観察・予測・操作して経路を切り開く、三人称3D探索アクション・パズルアドベンチャー。

- 仕様書（正本）: [`docs/LOST_FLOOR_ゲーム仕様書_ver3_レビュー反映.xlsx`](docs/LOST_FLOOR_ゲーム仕様書_ver3_レビュー反映.xlsx)
- 仕様書（検索用テキスト版）: [`docs/spec/LOST_FLOOR_spec_ver3.md`](docs/spec/LOST_FLOOR_spec_ver3.md)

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

## フォルダ構成

```
LostFloor.uproject
Config/                 プロジェクト設定
Source/LostFloor/       C++（構造・接続・電力・検証など。LF-TEC-001）
  Structure/            構造システム（Manager / Module / Connector / LayoutData）
Content/                アセット（LF-DEV-002）
  Core/                 GameMode・共通Blueprint
  Characters/           プレイヤー・敵（現在はテンプレートのマネキン）
  Modules/              部屋・通路モジュール（BP_Module_*）
  Levels/               レベル（MAIN SHAFT / AREA01〜04 / テストマップ）
  UI/                   UMG（WBP_*）
  Audio/  VFX/          サウンド・Niagara
  Data/                 Data Asset・Data Table・String Table
  Developer/            個人の作業用（本編から参照しない）
  ThirdPerson/ Input/ LevelPrototyping/   UE5.7 三人称テンプレート由来（試作用。順次Core等へ移行）
docs/                   仕様書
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
| Behavior Tree | `BT_` | `BT_Auditor` |
| Sound | `S_` | `S_Shaft_Move` |

C++クラスは構造システムを `Floor` 接頭辞（`AFloorStructureManager`, `AFloorModule` …）で統一します。
表示文言はC++/Blueprintに直書きせず String Table で管理します（LF-REL-004）。

## 開発の進め方（21_開発計画）

| Phase | 内容 | 状態 |
|---|---|---|
| 準備 | プロジェクト作成・Git/LFS・フォルダ/命名規約・コアクラス骨組み | ✅ 完了 |
| 着工前ゲート | 固定上書き・初期パズル電力状態・論理寸法などの確定（LF-PLN-013） | ⬜ |
| Phase 1 | 技術検証: 接続判定・到達性・トランザクション・占有確認（4モジュールのコア試作） | ⬜ |
| Phase 2 | プレイヤー基本操作・構造マップ/端末プレビューUI | ⬜ |
| Phase 3 | 縦切り: MAINTENANCE区画を導入〜クリアまで + ユーザーテスト | ⬜ |
| Phase 4 | システム拡張・RESIDENTIAL / INDUSTRIAL / ARCHIVE 制作 | ⬜ |
| Phase 5 | 演出・環境の仕上げ / 品質保証 | ⬜ |

各Phaseで「仕様更新・実装コミット・受入テスト結果・既知課題・再現手順」を記録します（LF-PLN-012）。

## Git運用

- `main` は常にビルドが通る状態を保つ。作業は `feature/<内容>` ブランチで行いPRでマージ。
- コミットメッセージやPRには関連する仕様ID（例: `LF-CON-005`）を書く。
- 同じ `.uasset` / `.umap` を複数人で同時に編集しない（バイナリはマージできない）。担当を決めてから触る。
