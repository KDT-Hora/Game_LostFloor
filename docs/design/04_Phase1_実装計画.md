# 04 Phase 1 実装計画（技術検証 / コア試作）

- 根拠: LF-PLN-001（コア試作範囲）、LF-PLN-002（Phase 1）、LF-PLN-012（成果物）、LF-DEV-010（テストレベル）
- ゴール: **4モジュールで「移動・接続変更・固定上書き・プレビュー・掃引衝突・境界占有・電力依存扉」が成立し、Phase 1 対象の受入テストが通る**こと
- Phase 1 では見た目・UI・プレイヤーアクションは作り込まない（テンプレートのキャラ＋箱メッシュ＋デバッグ描画＋`lf.*` コマンドで確認）

## 1. タスク一覧（上から順に実施。依存関係順）

| # | タスク | 成果物 | 主な仕様 | 完了条件 |
|---|---|---|---|---|
| T01 | データ定義の整備（ZoneId・フットプリント・移動時間・接続口寸法・プレビュー分類） | `FloorTypes.h` ほか | 決定書 §3,§5,§6 | ビルド成功 ※準備段階で実施済み |
| T02 | 自動テスト用モジュール `LostFloorTests` 作成 | `Source/LostFloorTests/` | 技術設計 §8 | 空テストが Automation で実行できる |
| T03 | `FFloorTraversalGraph`（物理接続判定・通行エッジ・BFS到達性） | Structure/ | LF-CON-001〜009 | 単体テスト: 位置/高さ/法線/種別の境界値、扉閉で通行✘、片方向 |
| T04 | `FFloorPowerGraph` ＋ `UFloorPowerNodeComponent` | Power/ | LF-PWR-001〜008 | 単体テスト: 閉扉越し伝播、物理切断で停止、Switch OFF で停止 |
| T05 | `FFloorPlacementValidator`（Layout妥当性・固定上書き・最終重複・掃引セル・斜め軌道） | Structure/ | LF-LAY-007/010/013/014, LF-MOV-004〜007 | 単体テスト: 固定成立/衝突拒否、同フェーズ交差拒否、フェーズ分割で成立 |
| T06 | Manager に検証パイプライン統合（PreviewLayout）＋到達性シミュレーション＋分類 | Manager | 技術設計 §4 | 単体テスト: S0〜S5 の分類が期待状態表どおり |
| T07 | 占有判定（モジュール内・境界安全領域） | Structure/ | LF-MOV-001〜003 | 単体テスト: 境界±120cm の内外、またぎ状態 |
| T08 | `AFloorDoor`（4種・6状態・給電条件・FailState）＋ 接続口シャッター | Facility/ | LF-DR-001〜004, LF-PWR-009 | 単体/機能テスト: 電源ON前後の Traversal 切替 |
| T09 | トランザクション実行（シャッター→移動補間→確定→再計算→開放、入力ロック、ロールバック、エラー注入） | Manager | LF-LAY-008/009, LF-MOD-009/010, LF-MOV-014 | 機能テスト: 連打で1回、失敗注入で全戻し |
| T10 | モジュール内Actor追従（Attach・Physics停止/再開・敵AI停止フック） | Manager | LF-MOD-016, LF-MOV-008〜012 | 機能テスト: 移動後の相対位置維持 |
| T11 | スナップショット（取得/復元）とパズル初期化 | Manager | 技術設計 §9, LF-SAV-012 | 機能テスト: 初期化で S0 に戻る |
| T12 | デバッグコマンド `lf.*` と描画（接続・電力・占有・掃引） | Debug/ | LF-DEV-006/007/011, LF-CON-011 | 各コマンドが開発ビルドで動き、Shipping でコンパイルされない |
| T13 | `ValidateZone()`（エディタボタン） | Manager | LF-DEV-005, LF-TEC-014 | 故意に壊したデータで全種類のエラーが出る |
| T14 | テストマップ作成（§3） | Content/Levels/Test | LF-DEV-010 | §3 の手順で全ケースが再現できる |
| T15 | Phase 1 受入テスト実施と記録 | `docs/phase1/受入テスト結果.md` | LF-PLN-012 | §2 の対象が全て合格、既知課題を記録 |

## 2. Phase 1 で確認する受入テスト（20_テスト項目）

| テストID | 内容 | 確認手段 | 関連タスク |
|---|---|---|---|
| LF-TST-001 | モジュールID一意 | 単体 + ValidateZone | T13 |
| LF-TST-002 | 許可スロット | 単体 | T05 |
| LF-TST-003 | 接続口の位置/方向/高さ/種別 | 単体 | T03 |
| LF-TST-004 | 物理接続と通行の分離 | 単体 + Lvl_Test_Core4 | T03, T08 |
| LF-TST-005 | 到達性 | 単体（S0〜S5） | T06 |
| LF-TST-006 | トランザクション（失敗注入） | Lvl_Test_Core4 | T09 |
| LF-TST-007 | 固定数上限 | 単体 | T05 |
| LF-TST-008 | 固定中の配置上書き | 単体 + Lvl_Test_Anchor | T05 |
| LF-TST-009 | 占有（プレイヤー） ※敵の移送は Phase 4 | 単体 + Lvl_Test_Core4 | T07 |
| LF-TST-012 | 挟み込みなし | Lvl_Test_Core4 / Lvl_Test_Sweep | T09 |
| LF-TST-016 | 拒否理由（電力・占有・固定・データ） ※UI表示は Phase 2 | 単体（理由の列挙） | T06 |
| LF-TST-019 | 固定パターンの適用 | Lvl_Test_Anchor | T05 |
| LF-TST-020 | 物理接続と電力伝播 | 単体 + Lvl_Test_Core4 | T04, T08 |
| LF-TST-021 | 境界占有 | Lvl_Test_Core4 | T07 |
| LF-TST-022 | Actor追従（扉・スイッチ・小物） ※敵は Phase 4 | Lvl_Test_Core4 | T10 |
| LF-TST-026 | 複数モジュールの移動順序 | 単体 + Lvl_Test_Sweep | T05, T09 |
| LF-TST-027 | 安全シャッターと電力扉 | Lvl_Test_Core4 | T08, T09 |
| LF-TST-030 | 初期パズルの手順・電力Connector | 単体 + Lvl_Test_Core4 | T06, T08 |

Phase 1 対象外: 010/011/025（自動変更 → Phase 4）、013（敵 → Phase 4）、014/015/023/028/031（セーブ・復帰 → Phase 2-3）、017（性能 → 縦切り後）、018（パズル解法 → Phase 3）、024（マップUI → Phase 2）、029（HPなし → Phase 2）。

## 3. テストマップ（LF-DEV-010）

全て `Content/Levels/Test/` に置く。箱メッシュ（`LevelPrototyping` の Cube）でよい。

| マップ | 内容 | 主な確認 |
|---|---|---|
| `Lvl_Test_Core4` | 初期パズル A01P01（[03_初期パズル詳細設計](03_初期パズル詳細設計.md) と同じ配置） | S0〜S5、シャッター、境界占有、ロールバック、Actor追従 |
| `Lvl_Test_Anchor` | 移動モジュール3つ（うち1つ固定ポイント付き）、Layout 2つ | 固定したまま他を移動できる / 固定と終点が衝突すると拒否 / 固定上限 |
| `Lvl_Test_Sweep` | 交差する軌道を持つ移動モジュール2つ | 同フェーズ交差の拒否 / フェーズ分割での成功 / 静止モジュールとの掃引衝突 |
| `Lvl_Test_Power` | Source・Switch・Connector・Consumer（扉2つ） | 閉扉越しの伝播、切断で停止、Switch で停止、FailState |
| `Lvl_Test_EnemyTransport` | （Phase 4 で作成） | 敵の移送・AI再開 |
| `Lvl_Test_SaveRestore` | （Phase 2-3 で作成） | スナップショット復元 |

## 4. 作業ルール

- タスクは GitHub Issue（マイルストーン「Phase 1」）で管理する。登録は `bash tools/github/create_phase1_issues.sh`（2026-12-08 登録済み: T02=#1 〜 T15=#14、Issue番号 = タスク番号 − 1）。
- ブランチ: `feature/T03-traversal-graph` のようにタスク番号を付ける。PR 本文に `Closes #<Issue番号>` を書いて main へマージ。
- コミット/PR には仕様IDとタスク番号を書く。
- 1タスクが終わるたびに: ビルド成功 → `Automation RunTests LostFloor` 成功 → push。
- 仕様と違う実装が必要になったら、先に [05_仕様確認事項](05_仕様確認事項.md) に追記して相談する。

## 5. Phase 1 の終了条件（LF-PLN-012）

1. §2 のテストが全て合格し、結果を `docs/phase1/受入テスト結果.md` に記録している
2. 既知課題と再現手順が記録されている
3. 未解決の高優先度不具合がない
4. 決定書 §8 の仮値について、試作で確かめた結果を決定書に反映している
