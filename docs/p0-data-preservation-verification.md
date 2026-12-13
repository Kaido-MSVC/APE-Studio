# APE Studio P0 資料保全修正與驗收

基準為相依套件更新 `698f7c1`，功能盤點先獨立提交為 `7ef4199`。範圍包含 GUI／CLI 的共用輸出資料保全、既有標籤儲存與失敗回復，以及對應回歸。依賴鎖定檔與發布產物未變更。

## 實作與行為

| 範圍 | 行為與保全方式 |
|---|---|
| 批次目標 | GUI 與 CLI 在派工前使用共用 `OutputPlan`。正規化路徑用 Windows 不分大小寫比較，現有檔案也以檔案身分辨識硬連結及路徑別名。兩個工作共享一個要求的目標時，拒絕全部衝突工作。已存在且指到來源的目標優先回報來源保護錯誤。 |
| 既有覆寫政策 | 合法的單一覆寫照常提交。改名的編號候選會跳過其他工作的預定目標，實際改名請求保留不覆寫語意。CLI 的批次封面／CUE 匯出也使用共用規則。 |
| 暫存輸出 | 工作在目的資料夾內建立獨佔名稱的暫存目錄。正常完成、處理失敗或取消時清除該工作的暫存資料，清除失敗時回報保留位置。程序遭強制中止時可能留下 `.apestudio-*.tmp` 目錄；尚未提交的副本不會覆寫原始來源或上一筆正式輸出。 |
| 標籤儲存 | 原檔先以檔案身分和 Win32 共用模式檢查，標籤及 ID3v1 都先寫到同磁碟區暫存副本。檢查存檔、實際標籤區間與欄位數、FlushFileBuffers 和 Win32 回傳值，再以 `ReplaceFileW` 保留備份後提交。已使用原本暫存輸出的 encode 仍在自身暫存處理標籤。 |
| 替換失敗與回復 | Windows 替換若已移動原檔，驗證備份身分後，以不覆寫新檔的方式嘗試恢復原名。回復失敗回報 `tag_recovery_failed` 並留下復原資料。若提交成功但備份清理失敗，以 `tag_backup_retained` 說明已提交及保留位置。 |

Windows 檔案替換行為依官方文件核對。 [ReplaceFileW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-replacefilew) · [MoveFileExW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-movefileexw)

## 驗收紀錄

**PASS／GO（P0 本機提交）**。Windows 11 x64 組建 26200、NTFS，沿用原有 Release 和 ASan 建置目錄。

| 驗收 | 結果 | 原始紀錄（`out/p0-validation/`） |
|---|---|---|
| Windows x64 Release 建置 | 通過。GUI、CLI、核心與測試工具均建置成功。 | `build-release-acceptance.log` |
| 既有及新增 CTest | **5／5**，96.59 秒。`integration`、`gui`、`security`、`translations` 與 `p0_data_preservation` 全數通過。 | `release-acceptance.log`、`release-LastTest.log` |
| 輸出資料保全 | GUI、CLI 各以一個及兩個工作驗證同名與大小寫衝突。另驗相對路徑、既有硬連結、其他來源拒絕、批次 CUE 匯出、保留編號目標、合法覆寫及強制結束前的暫存隔離。 | `release-LastTest.log` 的 `p0_data_preservation` 及 `security` |
| 標籤資料保全 | 真實 Win32 分段寫入拒絕、檔案鎖定和 NTFS 權限拒絕均保留原檔。受控替換失敗驗證可回復及無法回復兩條路徑，後者逐位元組核對保留的備份。標籤修改前後的還原容器與 PCM 一致。 | `release-LastTest.log`、`tag-real-sample.log` |
| 13 個解碼輸出 | **13／13** 與 `698f7c1` 前保存的逐檔 SHA-256 完全相同。 | `audio-hashes.csv`、原始 `out/dependency-validation/baseline-audio.csv` |
| 實際音訊樣本 | 33,704,392 位元組 APE 的單次標籤儲存約 112 ms，修改前後的完整解碼 WAV 雜湊一致。另以同檔測試硬連結，收到 `tag_multiple_links` 且雜湊不變。此時間僅為本機單次量測。 | `tag-real-sample.log` |
| AddressSanitizer | ASan 建置成功，`security` 與 `p0_data_preservation` **2／2**，29.83 秒。 | `build-asan-acceptance.log`、`asan-acceptance.log`、`asan-LastTest.log` |
| MSVC 靜態分析 | 以 `/analyze:only` 分析新流程和兩端派工，共五個翻譯單元完成。`tag.cpp` 的 C6287（CUE 文字解碼）為原有非阻塞警告。 | `sast-final.log`、`sast-*.log` |
| 相依與正式 Quick 預檢 | RustSec 掃描仍有基準的 `curve25519-dalek` 上游工作區通報，不在先前已驗證的 Windows 建置依賴圖，鎖定檔保持原雜湊。Quick 的 findings、coverage ledger 驗證器仍因 Windows 缺少必要的 no-follow／nonblocking 檔案保護而停止，正式流程記為 **未完成**。一般防禦性審查依 P0 範圍實際完成。 | `cargo-audit.json`、`quick-preflight.log` |

初次連結發現既有 Ninja 快取未正確辨識本機繁中 MSVC 的標頭相依字首。以編譯器實際輸出的 UTF-8 字首修正兩個既有快取內的設定，重新編譯受影響的目標，確認 GUI 物件已記錄 51 項標頭相依。早期 ASan 執行曾缺少開發環境的執行期搜尋路徑，最終由 Visual Studio 開發環境執行。首輪既有安全回歸指出來源保護錯誤碼的優先順序變更，已恢復原有語意並重驗。

## 剩餘限制

- 標籤交易需要同磁碟區暫存空間及替換權限，成本隨 APE 檔案大小增加。檔案有多個硬連結時拒絕標籤儲存，以保留既有連結的語意；讀取、驗證與轉檔仍走原入口。已驗收的 Windows 11 x64／NTFS 不代表 SMB、非 NTFS 或跨系統環境有同等保證。
- 批次規劃以同一批工作的路徑與 Windows 檔案身分為依據。外部程序若在 Windows API 替換窗口同時重新命名或重配目錄別名，單一程序內的預檢無法保證檔案名稱空間不變。標籤提交前後會核對檔案身分，遇到替換狀態不明則保留復原資料。
- 強制終止或斷電時系統可能無法執行清理，專案保留暫存或備份供判讀。強制終止測試的觀察範圍為提交前，未模擬真實斷電。
