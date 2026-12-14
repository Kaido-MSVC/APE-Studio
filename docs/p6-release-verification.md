# APE Studio P6 正式發布與發布後清理

**P6 PASS／GO：APE Studio 1.0.0 已正式發布，轉入維護階段。**

前置條件：[P5 封裝與安裝驗收](p5-packaging-verification.md) PASS／GO。發布由使用者明確授權（推送 main、建立 v1.0.0 標籤、建立 GitHub Release 並標記為 Latest）。

## 發布

| 項目 | 結果 |
|---|---|
| 發布提交 | `e2349ee29f4c0ed8ee23bb276a959f4fb997345e`（封裝建置自 `85b7d6e`；之後到 `e2349ee` 的提交只變更封裝以外的文件與 `msi-test.ps1`，原始碼與封裝內的 README、CHANGELOG、LICENSE、`docs/cli.md` 皆未變更） |
| 標籤 | `v1.0.0`（附註標籤物件 `8fec67fc23f93ccb28926efacbb4125e49373fd4`）→ `e2349ee` |
| 遠端 | 推送前遠端 main 為 `de0c930`，快轉推送到 `e2349ee`；`git ls-remote` 確認 `refs/heads/main` 與 `refs/tags/v1.0.0^{}` 都是 `e2349ee` |
| GitHub Release | https://github.com/Kaido-MSVC/APE-Studio/releases/tag/v1.0.0 ，標題「APE Studio 1.0.0」，2026-12-14T14:19:06Z 發布，非草稿、非預先發布；API `releases/latest` 回傳 `v1.0.0` |
| 發布說明 | [繁體中文與英文](release-notes/v1.0.0.md) |
| 推送前檢查 | 推送的 10 個提交差異中沒有本機帳號路徑、電子郵件或憑證；唯一命中的是 Windows Common Controls manifest 的公開 `publicKeyToken` |

本報告與維護階段紀錄在發布後另以文件提交推送到 main，標籤 `v1.0.0` 維持指向發布提交 `e2349ee`。

## 發布附件與重新下載核對

以未登入的 `curl` 從公開下載網址重新下載到新的空資料夾，與本機產物比對：

| 附件 | 大小（位元組） | SHA-256 | 本機 | GitHub digest |
|---|---:|---|---|---|
| `APE-Studio-1.0.0-win-x64.zip` | 17,087,468 | `0839bd4520e5da479f459c64ba68e2a4375b8dc974ed0fdfd4d2c833b604019f` | 相同 | 相同 |
| `APE-Studio-1.0.0-win-x64.msi` | 12,875,768 | `c5a2068c286c99974b34bfd65fd3bfe68966abe4b649c3557a265e51bb3cd033` | 相同 | 相同 |
| `SHA256SUMS.txt` | 192 | `e77d1be57f2e4e5f1ef577108f9a011ed1e2f4424e8977c7001c09bd352f0253` | 相同 | 相同 |

下載的 `SHA256SUMS.txt` 以 `sha256sum -c` 核對下載的 ZIP 與 MSI，兩者都是 OK。紀錄：`out/p6-validation/public-download-sha256.txt`（核對後刪除下載副本）。

## 發布後清理（2026-12-14 22:22）

| 指標 | 清理前 | 清理後 | 差異 |
|---|---:|---:|---:|
| 專案資料夾檔案數（含 `.git`） | 38,905 | 19,218 | −19,687 |
| 目錄數 | 12,699 | 5,513 | −7,186 |
| 檔案總大小 | 10.19 GiB | 3.85 GiB | −6.34 GiB（6,810,706,522 位元組） |
| D: 可用空間 | 75.51 GiB | 81.70 GiB | +6.19 GiB |

可用空間的增加略小於刪除的檔案大小，差異來自配置單位與同時間的其他磁碟活動。紀錄：`out/p6-validation/cleanup-before.json`、`cleanup-after.json`、`cleanup-removed.txt`。

**已刪除**（都能以腳本重新產生，或已有雜湊與紀錄留存）：

- `out/build/size-trim1`、`size-trim2`：只量容量的裁減建置（約 4.2 GiB），結果已記在 [`size-report.md`](size-report.md)，可用 `tools/build-size-trim.ps1` 重建。
- `out/build/release/test-work`、`out/build/asan/test-work`：CTest 的暫存測試資料，執行 CTest 時重新產生。
- `out/manual-test`：Ctrl+C 人工測試用的 10 分鐘音訊，可用 `wavtool gen` 重新產生。
- `out/p0-validation` 的 3 個測試音訊、`out/p3-validation/desktop` 的 130 個測試音訊：雜湊已記在各階段報告，紀錄、截圖、JSON、CSV 保留。
- `out/p5-validation/artifacts`：ZIP 解壓、MSI 管理映像與 CLI 測試的暫存資料，結果在 `artifact-verification.txt`。
- `out/p6-validation/public-download`：重新下載的副本，雜湊已記錄。
- `dist/obj`、`dist/upgrade-test`（含不可發布的故障回復測試 MSI，可用 `package.ps1 -RollbackTest` 重新產生）、`dist/previous/0.1.0` 與 `0.1.1` 的 `obj`、`stage`。

**保留**：

- 正式發布產物：`dist/` 的 1.0.0 ZIP、MSI、`SHA256SUMS.txt`（核對 OK），以及 `dist/stage`（`msi-test.ps1` 逐檔比對用）、`dist/logs`、`dist/msi-test`（32 個 MSI 詳細記錄）。
- 歷史正式產物：`dist/previous/0.1.0`、`0.1.1` 的 ZIP、MSI 與 SHA256SUMS（核對無差異）及其 MSI 測試記錄，作為之後升級測試的舊版。
- 必要的編譯快取：`out/build/release`（含 Slint／Skia 建置，重建成本最高）、`out/build/asan`、`out/build/release-cli`。
- 驗收證據：`out/p0-validation`～`out/p6-validation` 的紀錄、`out/dependency-validation`、`out/p1-fixtures`（離線 CTest 需要的歷史 APE 樣本）、`out/gui-acceptance`。
- 原始碼、規格、授權文件與 Git 歷史。

**未處理，留待使用者決定**：專案根目錄的 `APE-Studio-0.1.0-d9bcafd.bundle`、`APE-Studio-0.1.1-fc5e6b3.bundle`（兩個提交都已在遠端 main 的歷史中）與 `APE-Studio-0.1.0-dist.zip`（與 `dist/previous/0.1.0` 相同的備份）。這三個是使用者先前建立的備份，不屬於建置產物，因此不刪除。

## 維護階段

- 功能凍結結束，1.0.0 為維護基準。後續修正依開發路線圖的 DEFERRED 項目與 P4／P5 剩餘風險表重新評估。
- 下一版封裝前，把 `dist/` 的 1.0.0 產物移到 `dist/previous/1.0.0/` 作為升級測試的舊版，並在 `msi-test.ps1` 加入 1.0.0 → 新版的升級與降版阻擋。
- 追蹤項目：RustSec 停止維護提示（`chrono`、`paste`、`pin-utils`）、Slint 後續修正版、未簽章的發行者提示、Windows 10 支援（需另外驗收）。
