# Phase 3 受入記録（07 §2）

記録日: 2026-12-15 / main `P3-11` 時点 / 自動テスト `bash tools/run_tests.sh` 257 件すべて成功、`CompileAllBlueprints` エラー 0、
`Lvl_A01_Maintenance` を `-game` で読み込み、全 6 区画の検証 Issues=0（起動ログ）。

判定: ○ = 合格 / △ = 自動は合格、人による確認待ち / — = ユーザー側で実施

| テストID / 仕様 | 内容 | 自動テスト | 人による確認 | 判定 |
|---|---|---|---|---|
| LF-PLN-005 / LF-AREA-004 | AREA01 を導入からクリアまで通せる | `LostFloor.Area01.Walkthrough.ShaftToLobby`、`Area01.Data.*`、`Maps.Area01` | [通し手順](P3-11_通し手順.md) §2 | △ |
| LF-TST-018 | 意図した解法でクリア、詰みなし | `Area01.Solver.*`（P01〜P03）、`Structure.PuzzleSolver`、`Area01.P03.PowerLockStates` | 通しで誤操作から復帰 | △ |
| LF-TST-010 / 011 | 自動変更の予兆・延期と再開 | `Structure.AutoEvent`、`Area01.Entry.*`、`Area01.P04.*` | P04 で待避 | △ |
| LF-TST-025 | 固定中のモジュールを動かす自動イベントは Pending | `Structure.AutoEvent`（テスト区画） | — | ○ |
| LF-TST-014 | 保存 → 終了 → 再起動で同じ安定状態 | `Save.Foundation` | 各チェックポイントで保存 → コンティニュー | △ |
| LF-TST-015 | 不整合セーブからの復旧 | `Save.LoadValidation` | — | ○ |
| LF-TST-023 / 028 | 落下・緊急復帰・端末初期化、永続記録の保持 | `Gameplay.Respawn`、`Gameplay.EmergencyReturn` | 通しで緊急復帰 | ○ |
| LF-TST-031 | 3 スロット独立、手動保存とオートセーブ、保存禁止の拒否 | `Save.Foundation` | 連絡室の整備端末で手動保存 | △ |
| LF-TST-017 | 構造変更負荷 | `Perf.StructureLoad`（[計測](P3-10_負荷計測.md)） | `stat unit` で描画込み 60fps | △ |
| LF-FLW-001〜005 / 013 | タイトル・スロット・ポーズ・操作ガイド | `Gameplay.ScreenFlow` | キーボード / パッドで全画面 | △ |
| LF-PLN-006 | 初見ユーザーテスト | — | [観察記録](P3-11_観察記録テンプレート.md) | — |

## 人による確認の結果

（通しプレイ・ユーザーテストの後に記入。日付・ビルド・確認者・結果・起こしたタスク）

| 日付 | ビルド | 確認者 | 項目 | 結果 | タスク |
|---|---|---|---|---|---|
| | | | | | |

## 既知課題

[通し手順 §3](P3-11_通し手順.md#3-既知課題テスト前に把握しておく) を参照（警告灯・イベント対象のマップ表示、ブロックアウトの標示、ヒント条件の近似、Slate の仮 UI）。
