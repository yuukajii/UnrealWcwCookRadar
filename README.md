# WCW Cook Radar (Beta) — Unreal Engine Multi-Platform Static Asset & Cook-Spec Auditor

**Language / 言語**: **[English](#english) | [日本語](#日本語)**

**Version**: `0.5.4 (Beta)` | **License**: MIT License | **Supported Unreal Engine**: UE 5.3 – 5.8+

**Created by**: [WinterCrownWORKS](https://winter-crown-works.com)

## English

> **Beta Release Notice (`v0.5.4` Beta)**
>
> This plugin is currently released as **`v0.5.4` Beta** (`"IsBetaVersion": true` in `WcwCookRadar.uplugin`). As production field testing is still ongoing, issues and feedback are welcome!

`WCW Cook Radar` is a pure-C++, zero-runtime-overhead Unreal Engine 5 (`UE 5.3–5.8+`) Editor and Commandlet plugin that audits discrepancies between **authored asset intent (Intent)** and **per-platform cooked reality (`ITargetPlatform` + `UDeviceProfile` + `MinLOD`)** across **`Texture2D`**, **`StaticMesh`**, **`SkeletalMesh`**, and **`Material`** assets.

* **PDF Manual (English)**: [`Doc/WcwCookRadar_UserManual_v0.5.4_en.pdf`](Doc/WcwCookRadar_UserManual_v0.5.4_en.pdf)
* **PDF Manual (Japanese)**: [`Doc/WcwCookRadar_UserManual_v0.5.4_ja.pdf`](Doc/WcwCookRadar_UserManual_v0.5.4_ja.pdf)

### Demonstration Video (YouTube — 4K Captured in UE 5.8 `CitySample`)

[![WCW Cook Radar v0.5.4 4K Trailer](https://img.youtube.com/vi/wlteJv5uWbo/maxresdefault.jpg)](https://www.youtube.com/watch?v=wlteJv5uWbo)

| Demo Video | Key Workflow Shown | YouTube Link |
| ----- | ----- | ----- |
| **Full Overview Trailer** (`4K` / 1m14s) | 1-Click Quick Setup, 21,473-asset static audit (`~3.93 GB` reclaimable), live `Open` & `Message Log` Editor jump, `Folder Size Tree`, and `Texture2D / Mesh / Material` diffs | [https://www.youtube.com/watch?v=wlteJv5uWbo](https://www.youtube.com/watch?v=wlteJv5uWbo) |

### Key Features

* **1-Click Quick Setup (`Tools -> WCW Cook Radar -> Quick Setup`)**
  * Automatically creates `/Game/WcwCookRadar/DA_WcwCookRadar_DefaultRules` with 6 starter rules (`UI Texture`, `3D Texture + Unused Alpha`, `NormalMap`, `StaticMesh`, `SkeletalMesh`, `Material`), registers `ActiveRuleSet` in `Project Settings -> WcwExpansion -> WCW Cook Radar`, and saves `DefaultEditor.ini`.
  * `UWcwCookRadarRuleSet` overrides `NeedsLoadForClient()`, `NeedsLoadForServer()`, and `NeedsLoadForEditorGame()` to `false`, guaranteeing zero runtime package pollution even when stored under `/Game/`.
  * Includes **`DeduplicateStarterRules`** in `00_QuickActions` to clean up duplicate `*_1` / `*_2` starter rules accumulated from earlier plugin updates, while `PopulateDefaultSampleRules` adds only missing starter rules.
* **Production-Grounded Audits (`Texture2D` / `StaticMesh` / `SkeletalMesh` / `Material`)**
  * **Texture2D**: Non-multiple-of-4 `BGRA8` fallback (`CompressionDrop`), `Downscale` halving (`>> 1`) vs. `MaxTextureSize`, unintended Mip generation / Mip-blocked `Downscale`, `TextureGroup` folder policy mismatches, constant/99.9%-opaque unused Alpha doubling `DXT1` into `DXT5`, format drift (with ASTC equivalence), resize-free `BC7` conversion opportunities, and pixel-level Flat Normal / Constant Color detection.
  * **StaticMesh**: High-poly or Nanite `CTF_UseComplexAsSimple` Chaos trimesh bloat, Simple Collision primitive caps, Nanite material blend-mode incompatibilities & Masked `PreserveArea`, per-platform `MinLOD` resolved triangle budgets & missing LODs, null/duplicate material slots, UV channel caps, Lightmap UV/resolution checks, and forgotten `bAllowCPUAccess`.
  * **SkeletalMesh**: Per-platform `MinLod` resolved triangle budgets & LOD counts, material slot caps, active deforming bone caps, `>4` `ExtraBoneInfluences` skinning buffer alerts, excess UV channels, `AllowCPUAccess`, `EnablePerPolyCollision`, and `PhysicsAsset` body-count bloat.
  * **Material (Compile-Free Static Graph Audit)**: Recursive graph traversal across `UMaterial` and nested `UMaterialFunction`s (with cycle/depth guard) checking unique `MaterialParameterCollection` count (`Warn >= 2`, `Error >= 3`), `VertexInterpolator + CustomizedUVs` pressure (`Warn >= 2`, `Error >= 6`), and dedicated `SSM_FromTextureAsset` texture samplers (`Warn >= 8`, `Error >= 13`).
* **Interactive HTML Dashboard, Folder Size Tree & Local Editor Bridge**
  * Outputs standalone zero-dependency `Saved/CookRadarReports/CookRadar_Latest.html` & `.json` with 200-row pagination, 1-line collapsible rows (`Intent` vs. `Cooked` vs. `Action`), Severity / AssetType (`Texture2D` / `StaticMesh` / `SkeletalMesh` / `Material`) / Platform / Rule filters, sorting, and instant `JP / EN` toggle.
  * **Cross-Platform Coalescing**: Multi-platform audits (`DefaultTargetPlatforms` or `-TargetPlatform=PlatA+PlatB`) merge identical findings into a single `All` (or `PlatA, PlatB`) row while preserving platform-specific differences.
  * **Folder Size Tree**: Per-directory breakdown summing estimated cooked VRAM across all scanned `Texture2D` assets (including healthy textures), reclaimable memory, and Error/Warning counts.
  * **2-Stage Selective Load & Single-Pass Multi-Platform Audit (`v0.5.4`)**: Stage 1 evaluates folder/name filters and conservative `AssetRegistry` tags on unloaded assets to prune non-matching assets with zero accuracy loss, loads each matched asset at most once across all target platforms, and caches Mip-0 pixel scans across platforms.
  * **Instant-ACK Loopback Bridge (`127.0.0.1:38420..38434`)**: `Open` uses `file://`-safe JSONP/HTTP instant acknowledgment (`< 1 ms` pre-flight check + deferred next-tick asset load & Editor window focus, `15 s` timeout, and `window.focus` auto-reprobe) so heavy unloaded meshes and materials never time out in the browser.

![RuleSet Quick Actions](Doc/images/01_quick_actions.png)

![Preset Dropdown](Doc/images/02_preset_dropdown.png)

![HTML Dashboard v0.5.4 Overview (UE Connected & Selective Load Stats)](Doc/images/03_html_dashboard_material.png)

### Repository Directory Structure

Place `WcwCookRadar` under `Plugins/WcwCookRadar/` in your Unreal project. This plugin is Editor-only (`"Type": "Editor"`), adding zero runtime or ROM size overhead to packaged builds.

```text
WcwCookRadar/
├── WcwCookRadar.uplugin                 # Plugin descriptor (v0.5.4 Beta / Editor-only)
├── LICENSE                              # MIT License
├── Doc/                                 # PDF manuals (EN/JA) & README screenshots
│   ├── WcwCookRadar_UserManual_v0.5.4_en.pdf
│   ├── WcwCookRadar_UserManual_v0.5.4_ja.pdf
│   └── images/
├── README.md                            # Bilingual repository documentation (EN / JA)
└── Source/
    └── WcwCookRadarEditor/              # Editor & Commandlet static asset-audit module
```

### Quick Start & Commandlet Usage

1. Copy `WcwCookRadar` into `<YourProject>/Plugins/WcwCookRadar/`, regenerate project files, and build the Editor target.
2. Run **Tools > WCW Cook Radar > Quick Setup: Create & Register Default RuleSet**.
3. Run **Tools > WCW Cook Radar > Run Audit Now (Active RuleSet)** (or use `ExportPreviewHtmlAndOpen` inside the RuleSet asset for single-platform folder previews).

```bat
UnrealEditor-Cmd.exe YourProject.uproject -run=WcwCookRadar -TargetPlatform=WindowsClient -Strict -Lang=en
```

* Multiple platforms: `-TargetPlatform=PlatA+PlatB`
* Folder scope: `-Folder=/Game/Characters`
* Force full `/Game/` scan (ignore cooked `DevelopmentAssetRegistry.bin`): `-FullScan`
* Machine-readable CI output: `Saved/CookRadarReports/CookRadar_Summary.json`

### Operational Caveats

* **`Preview Target Platform` is single-target**: `RunQuickPreview` and `ExportPreviewHtmlAndOpen` inside a RuleSet only evaluate the single selected platform. Use `Tools -> WCW Cook Radar -> Run Audit Now` (configured via `DefaultTargetPlatforms`) or the Commandlet for multi-platform audits.
* **Upgrading from older versions**: If an existing RuleSet contains duplicate `*_1` / `*_2` starter rules, click `DeduplicateStarterRules` once and save.
* **Scope & exclusions**: Full scans automatically exclude `/Game/Developers/` and `DirectoriesToNeverCook`; enabling `AlwaysCook Directories Only` restricts scans to `DirectoriesToAlwaysCook`.

---

## 日本語

**[▲ Back to Top / English](#wcw-cook-radar-beta--unreal-engine-multi-platform-static-asset--cook-spec-auditor)**

> **ベータ版公開について（`v0.5.4` Beta）**
>
> 本プラグインは現在 **`v0.5.4` Beta**（`WcwCookRadar.uplugin` にて `"IsBetaVersion": true`）として公開されています。実プロジェクトでの運用テストを重ねている段階のため、不具合や改善要望があれば Issue 等でお知らせください。

`WCW Cook Radar` は、Unreal Engine 5（`UE 5.3–5.8+`）向けの純 C++（ランタイムオーバーヘッドゼロ）Editor & Commandlet プラグインです。**`Texture2D`** / **`StaticMesh`** / **`SkeletalMesh`** / **`Material`** を対象に、「アーティストが意図した設定（**Intent**）」と「プラットフォーム別の Cook 後実態（**`ITargetPlatform` + `UDeviceProfile` + `MinLOD`**）」の乖離を静的監査します。

* **PDFマニュアル（日本語版）**: [`Doc/WcwCookRadar_UserManual_v0.5.4_ja.pdf`](Doc/WcwCookRadar_UserManual_v0.5.4_ja.pdf)
* **PDFマニュアル（英語版）**: [`Doc/WcwCookRadar_UserManual_v0.5.4_en.pdf`](Doc/WcwCookRadar_UserManual_v0.5.4_en.pdf)

### 主な特徴

* **1 クリック初期セットアップ (`Tools -> WCW Cook Radar -> Quick Setup`)**
  * `/Game/WcwCookRadar/DA_WcwCookRadar_DefaultRules` に 6 種の標準ルール（`UI Texture` / `3D Texture + Unused Alpha` / `NormalMap` / `StaticMesh` / `SkeletalMesh` / `Material`）を自動生成し、`Project Settings -> WcwExpansion -> WCW Cook Radar` へ登録します。
  * `UWcwCookRadarRuleSet` は `NeedsLoadForClient()` / `NeedsLoadForServer()` / `NeedsLoadForEditorGame()` を `false` にオーバーライドしているため、`/Game/` 配下に置いてもパッケージへ一切混入しません。
  * `00_QuickActions` の **`DeduplicateStarterRules`** で過去バージョンからの更新時に重複したスタータールール（`*_1`, `*_2` 等）を 1 クリック整理でき、`PopulateDefaultSampleRules` も未登録のルールだけを追加します。
* **実務ベースの静的監査項目 (`Texture2D` / `StaticMesh` / `SkeletalMesh` / `Material`)**
  * **Texture2D**: 非 4 倍数や Downscale による `BGRA8` 非圧縮落ち（`CompressionDrop`）、`>> 1` 半減則に準拠した `MaxTextureSize` 判定、意図しない Mip 混入／Mip 欠落、TextureGroup 規約違反、無意味な Alpha による `DXT5` 倍増（`UnusedConstantAlpha`）、プラットフォーム別フォーマット逸脱（ASTC 等価変換考慮）、`BC7` 移行提案、画素解析による完全フラット NormalMap／単色テクスチャ検知。
  * **StaticMesh**: 高ポリ／Nanite での `CTF_UseComplexAsSimple` 肥大、Simple Collision プリミティブ超過、Nanite 非互換 BlendMode や Masked `PreserveArea` 漏れ、プラットフォーム別 `MinLOD` 解決後の三角形数予算・LOD 不足、空／重複マテリアルスロット、UV チャンネル超過、Lightmap UV・解像度チェック、`AllowCPUAccess` 消し忘れ。
  * **SkeletalMesh**: プラットフォーム別 `MinLod` 解決後の三角形数・LOD 数、マテリアルスロット数、アクティブボーン数、4 超ボーン影響数（`ExtraBoneInfluences`）、UV チャンネル超過、`AllowCPUAccess`、`EnablePerPolyCollision`、`PhysicsAsset` ボディ数超過。
  * **Material（コンパイル不要の静的グラフ解析）**: `UMaterial` および入れ子 `UMaterialFunction`（再帰上限ガード付き）を走査し、Unique MPC 数（Warn: 2 / Err: 3+）、`VertexInterpolator + CustomizedUVs` 合計（Warn: 2 / Err: 6+）、専用 Texture Sampler `SSM_FromTextureAsset` 数（Warn: 8 / Err: 13+）を検出。
* **HTML ダッシュボード・Folder Size Tree・エディタ連携**
  * 外部ネットワーク不要の単一 HTML（`Saved/CookRadarReports/CookRadar_Latest.html`）を出力。200 件ページング、1 行折りたたみ（展開で `Intent / Cooked / Action` 表示）、種別（`Material` 含む）・重大度・プラットフォーム・ルールフィルタ、ソート、および右上の **`JP / EN`** 即時切替に対応。
  * **複数プラットフォーム横断統合**: `DefaultTargetPlatforms` や Commandlet で複数プラットフォームを監査した際、同一結果の検出行は `All`（または `"PlatA, PlatB"`）へ 1 行統合されます。
  * **Folder Size Tree**: フォルダ別の容量・検出件数ツリー一覧。問題のない正常な `Texture2D` を含む全スキャンテクスチャの推定 Cook 容量・削減見込・Error/Warning 件数を俯瞰できます。
  * **2段階セレクティブロード & 単一パスマルチプラットフォーム監査 (`v0.5.4`)**: 検査精度を一切落とさず、Stage 1 でフォルダ・命名条件と未ロード資産の保守的 `AssetRegistry` タグ判定により対象外アセットの `GetAsset()` を事前枝刈りし、一致候補アセットも全プラットフォーム横断で最大 1 回のみロード（Mip0 ピクセル解析結果もキャッシュ共有）します。
  * **Instant-ACK ループバックブリッジ (`127.0.0.1:38420..38434`)**: `Open` ボタンは `< 1 ms` の `IAssetRegistry` 事前確認で即座に HTTP `200 OK` を返し、次 Tick で遅延ロード＆エディタ前面化を行う Instant-ACK 方式（`file://` 直開き対応 JSONP・複数エディタ起動時の自動ポートフォールバック・フォーカス復帰時の自動再接続）に対応し、未ロードの巨大メッシュやマテリアルでもブラウザ側タイムアウトが起きません。

### 導入手順・Commandlet 実行例

1. `WcwCookRadar` フォルダを `<Project>/Plugins/WcwCookRadar` に配置し、プロジェクトファイルを再生成して Editor ターゲットをビルドします。
2. **Tools > WCW Cook Radar > Quick Setup: Create & Register Default RuleSet** を実行します。
3. **Tools > WCW Cook Radar > Run Audit Now (Active RuleSet)** でプロジェクト全体を監査します（特定フォルダや単一プラットフォームのテスト確認には RuleSet 内の `ExportPreviewHtmlAndOpen` を使用してください）。

```bat
UnrealEditor-Cmd.exe YourProject.uproject -run=WcwCookRadar -TargetPlatform=WindowsClient -Strict -Lang=ja
```

* 複数プラットフォーム指定: `-TargetPlatform=PlatA+PlatB`
* フォルダ限定: `-Folder=/Game/Characters`
* Cook 済み `DevelopmentAssetRegistry.bin` を使わず `/Game/` 全体を走査: `-FullScan`
* 機械可読サマリー: `Saved/CookRadarReports/CookRadar_Summary.json`

### 運用上の注意点

* **`Preview Target Platform` は単一確認用です**: RuleSet 内の `RunQuickPreview` / `ExportPreviewHtmlAndOpen` は選択中の 1 プラットフォームのみを評価します。複数プラットフォームまとめての監査は `Tools -> WCW Cook Radar -> Run Audit Now`（`DefaultTargetPlatforms` 設定）または Commandlet を使用してください。
* **過去版から更新した場合**: 重複した `*_1`, `*_2` スタータールールが残っている場合は、`DeduplicateStarterRules` を 1 クリック実行して保存してください。
* **除外ルールと `AlwaysCook`**: 全体スキャンでは `/Game/Developers/` と `DirectoriesToNeverCook` が自動除外されます。また `AlwaysCook Directories Only` 使用時は `DirectoriesToAlwaysCook` 外がスキップされます。

## Development Note / 開発について

`WCW Cook Radar` was developed with the assistance of generative AI, and reviewed/tested manually by the developer. Feel free to open an issue if you find any bugs or have suggestions!

本プラグイン（`WCW Cook Radar`）の実装には生成AIを活用しています。コードの動作確認および調整は開発者が行っていますが、不具合や改善点があればIssue等でお知らせください。

## License / ライセンス

Released under the **MIT License**. Free for commercial and non-commercial use, modification, and redistribution (see [`LICENSE`](LICENSE) for details).

本プラグインは **MIT License** の下で公開・配布されています。商用・非商用を問わず、自由にご利用・改変・再配布いただけます（詳細は [`LICENSE`](LICENSE) をご参照ください）。

Copyright (c) 2026 WinterCrownWORKS — [https://winter-crown-works.com](https://winter-crown-works.com)
