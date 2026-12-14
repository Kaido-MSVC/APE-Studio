# APE Studio P4 發布前回歸驗收

**P4 PASS／GO。**

基準 `55200c09e4a111582669d7faf35f687bf046873f`。在原工作目錄以既有 Release 與 ASan 快取驗收 Windows 11 x64 26200。沿用 MSVC 14.52、CMake／Ninja、C++23、Monkey’s Audio SDK 13.61 與 Slint 1.19.1。候選版包含 [P4 安全修正](p4-security-review.md)。

## 最終候選測試

| 門檻 | 結果與證據 |
|---|---|
| Windows x64 Release | 最終建置成功，CTest **8／8**（124.43 秒）。保留 `release-final.log`、`release-LastTest.log` 與 `release-binaries.csv`。 |
| AddressSanitizer | 最終候選重新建置，完整 CTest **7／7**（252.95 秒）。保留 `asan-final.log`、`asan-LastTest.log` 及較早候選的測試歷程。 |
| P0 資料保全 | Release 完成來源保護、同批次輸出碰撞、硬連結與合法覆寫，以及標籤交易失敗、回復及延時清理回歸。 |
| P1 SDK 核心 | Release 完成 APL 片段、舊版 APE、標籤遷移、代表容器與來源保全回歸。 |
| P2 相容性 | Release 完成 PCM 子型與邊界、長路徑、Unicode 及本機直接 UNC。8.3 未配置短別名的分支維持略過，超過 4 GiB 的容器全檔往返沿用 P2 的歷史證據。 |
| P3 GUI／CLI | Release 的 `gui` 與 `p3_gui_cli` 通過。五種壓縮等級的 GUI／CLI APE 逐對 SHA-256 相同，另驗輸入篩選、NTFS 受限目錄、參數、輸出通道、Ctrl+Break 及來源保全。原生拖放、關窗、UIA 和 125% 縮放的桌面操作沿用 P3 證據，本次 GUI 程式碼無變更。 [P3 桌面驗收](p3-gui-cli-verification.md#gui-桌面實測) |
| 13 個解碼輸出 | **13／13** 與原基準及 P3 的 SHA-256 一致，涵蓋五種壓縮等級與八個代表格式輸出。逐一紀錄於 `audio-hashes.csv`。 |
| P4 新增與加強驗證 | 在 `integration` 內加入 2 GiB、4 GiB、帶正負號的 64 位元上限算術回歸。在 ASan 的 `security` 組直接驗證 SDK 對不完整索引的拒絕及正常音框索引。 `p2_format_compatibility` 延續驗證容器及截斷拒絕。 [算術測試](../tests/core_tests.cpp) · [安全回歸](../tests/security-tests.ps1) |
| 標籤修改與 PCM | 兩個不同封面、Cuesheet、標題的測試檔，寫入前後與原始 WAV 的完整 SHA-256 均為 `1D0BC2492451300A8FBCFB365E94F509D8A388DA8B7DF5FD36A0551AD0D60D9B`。各自匯出的封面與原圖雜湊相符，Cuesheet 文字正規化行尾後也相符。見 `metadata/pcm-and-tags.json`。 |
| MSVC 靜態分析 | 初步 32 個翻譯單元，候選改動單元及最後修改的快速驗證單元另驗。新增的堆疊警告已修正，無新增未處理警告。見 `sast-baseline.log`、`sast-final.log`、`sast-quick-final.log` 與個別翻譯單元輸出。 |

本機證據位於 `out/p4-validation/`。第一輪與後續候選使用同一建置目錄，只有影響程式碼與靜態警告的修改才重跑必要驗收。最後一版的快速驗證使用固定大小的堆積緩衝，保持原有雜湊順序。

## 分類與涵蓋率

| 指標 | P3 | P4 |
|---|---:|---:|
| 功能項目合計 | 67 | 67 |
| COMPLETE／PARTIAL／MISSING | 43／3／4 | 43／3／4 |
| UNVERIFIED／OUT OF SCOPE／EXTRA | 6／5／6 | 6／5／6 |
| SDK 功能涵蓋率 | 31／35（88.6%） | 31／35（88.6%） |
| SDK 功能充分驗收率 | 29／35（82.9%） | 29／35（82.9%） |
| 已實作功能驗收覆蓋率 | 49／58（84.5%） | 49／58（84.5%） |

P4 補充程式安全與回歸證據，功能分類和分母沿用 P3。64 位元算術通過並未填補實際超過 2／4 GiB 的壓縮 APE 檔案證據。保留 8.3、跨主機 SMB、原生多螢幕 DPI、螢幕閱讀器及 GUI 封面／Cuesheet 跨文件完整互動的各自限制。 [功能矩陣](feature-matrix.tsv) · [剩餘風險](p4-security-review.md#剩餘風險與發布判定範圍)

正式 Cloudflare Quick 因 Windows 預檢限制為 **incomplete**。P5 的正式交付、包內授權文件、安裝與升級仍需獨立驗收。

## 版本識別

本報告與 P4 修正、功能矩陣由同一個本機提交交付。驗收停在 P4，尚未進入 P5 或交付發布。可用下列指令取得完整識別碼。

```powershell
git log -1 --diff-filter=A --format=%H -- docs/p4-regression-verification.md
```
