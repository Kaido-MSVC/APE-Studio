# APE Studio P5 封裝與安裝驗收

**P5 PASS／GO。**

基準為 P4 驗收提交 `8bc5527aa4b5d450e7227df7b2cae9221ac07fb5`。發布候選提交 `85b7d6e`（版本 1.0.0、單一英文 MSI、文件），封裝即由該提交建置。2026-12-14 於 Windows 11 x64 組建 26200、NTFS 驗收，沿用 MSVC 14.52、CMake／Ninja、C++23、Monkey's Audio SDK 13.61、Slint 1.19.1、WiX 7.0.1+642f1a0 與 WixToolset.UI.wixext 7.0.1；未更新任何相依套件或工具鏈。開始時 Git 工作目錄乾淨，前次 P5 執行沒有留下變更或建置、msiexec 背景程序。

## 發布產物

| 檔案 | 大小（位元組） | SHA-256 |
|---|---:|---|
| `APE-Studio-1.0.0-win-x64.zip` | 17,087,468 | `0839bd4520e5da479f459c64ba68e2a4375b8dc974ed0fdfd4d2c833b604019f` |
| `APE-Studio-1.0.0-win-x64.msi` | 12,875,768 | `c5a2068c286c99974b34bfd65fd3bfe68966abe4b649c3557a265e51bb3cd033` |

`SHA256SUMS.txt` 只列上表兩個檔案。測試用的 `dist\upgrade-test\rollback\APE-Studio-1.0.0-win-x64-rollbacktest.msi` 會在 InstallFinalize 前故意失敗，不可發布，也不列入 SHA256SUMS。

## 封裝變更

- 版本 0.1.1 → 1.0.0，CMake `project(VERSION)` 為唯一來源。
- 依 `D:\tools\msi-packaging-rules.md` 第 1、10 節改為單一英文 MSI `APE-Studio-<版本>-win-x64.msi`，移除 zh-TW、ja-JP 的安裝字串檔。應用程式本身仍支援三種語言。
- UpgradeCode `{495997D4-69F9-4D12-9185-356104593308}` 不變。`MajorUpgrade IgnoreLanguage="yes"` 保留：0.1.0、0.1.1 曾發布 ProductLanguage 1028、1033、1041 三種 MSI，必須都能升級並被阻擋降版。
- `package.ps1` 新增 MSI 識別資訊檢查；`msi-test.ps1` 改為 1.0.0 的升級矩陣，並能處理本機已安裝的 0.1.x 或 1.0.0。
- 0.1.1 產物移到 `dist\previous\0.1.1\`。移動前核對 4 個檔案與 SHA256SUMS.txt，和 GitHub v0.1.1 公開附件的 digest 完全相同；0.1.0 產物與其 SHA256SUMS 相符。

## 自動與靜態檢查

| 檢查 | 結果 |
|---|---|
| Release 建置與 CTest | 1.0.0 二進位檔 CTest **8／8** 通過（121.6 秒）：integration、gui、security、p0～p3、translations |
| 版本資訊 | `ape-studio.exe`、`ape-studio-cli.exe` 的 ProductVersion／FileVersion 為 1.0.0，CompanyName 為 Kaido-MSVC，ProductName 為 APE Studio；CLI `--version` 與 `info --json` 回報 1.0.0；GUI 的版本與 CLI 共用同一個編譯期常數 |
| MSI 識別資訊 | ProductVersion 1.0.0、ProductLanguage 1033、Template `x64;1033`、ProductCode `{9DA6DFDF-EEEF-59EA-9CF9-16E7618A62B9}`（UUID v5，與 0.1.x 不同）、UpgradeCode 與 0.1.x 相同。Upgrade 資料表兩列的 Language 為空：`< 1.0.0` 為升級（WIX_UPGRADE_DETECTED），`> 1.0.0` 只偵測（WIX_DOWNGRADE_DETECTED） |
| ICE | `wix msi validate` 沒有錯誤或警告 |
| VC++ Runtime | `dumpbin /dependents` 決定 4 個檔案：`msvcp140.dll`、`msvcp140_atomic_wait.dll`、`vcruntime140.dll`、`vcruntime140_1.dll`，版本 14.52.37029.0，與 VS 2026 `VC\Redist\MSVC\14.52.37025\x64\Microsoft.VC145.CRT` 原檔相同，Microsoft 簽章有效。隨附 DLL 只有這 4 個加 `slint_cpp.dll`；沒有 pdb、lib 或 `debug_nonredist` 檔案。CLI 只依賴 kernel32、user32 等系統 DLL |
| ZIP 與 MSI 一致 | ZIP 解壓結果與 MSI 管理映像（`msiexec /a`）各 470 個檔案，**相對路徑與 SHA-256 完全相同**；兩者與發布資料夾也相同。`ape-studio.exe`、`ape-studio-cli.exe`、`slint_cpp.dll` 在 ZIP 與 MSI 內的雜湊一致 |
| 授權與說明 | `LICENSE`（MIT）、`THIRD_PARTY_NOTICES.txt`（Monkey's Audio 13.61、Slint Royalty-free 2.0 與 Discussions #15247 確認、Skia、Rust 套件 270 個、VC++ Runtime 再散布依據、WiX）、`licenses\` 458 個授權檔、SDK `License.txt` 原樣。`README.md`、`CHANGELOG.md`、`docs\cli.md`、`LICENSE` 與提交 `85b7d6e` 內容相同（不計換行字元）。MSI 授權頁含 MIT 條文與第三方聲明說明 |
| ZIP 乾淨資料夾執行 | 解壓到新的空資料夾：CLI encode → verify full → decode 結束代碼皆為 0，解碼 WAV 與原檔 SHA-256 相同；GUI 啟動並顯示視窗，載入的 VC++ Runtime 與 `slint_cpp.dll` 全部來自解壓資料夾，關閉視窗後正常結束 |
| zhtw-guard | 封裝內的 README、CHANGELOG 無問題 |

## MSI 實機測試

使用者於 2026-12-14 22:12 以系統管理員身分執行 `tools\package\msi-test.ps1`（Windows 10.0.26200，即 Windows 11 組建 26200），結果 **250 項 ok、1 項 FAIL**。該項 FAIL 是記錄掃描的判斷錯誤，不是安裝行為失敗，說明如下。

| 組 | 內容與結果 |
|---|---|
| 手動 | 使用者先以安裝精靈把本機原有的 0.1.1 zh-TW 升級為 1.0.0，確認可升級、可啟動。之後非提升權限核對：只有一筆產品登錄（1.0.0／1033），位置沿用 `C:\Program Files\APE Studio\`，470 個檔案與發布資料夾逐檔相同，開始功能表與桌面捷徑指向安裝的 `ape-studio.exe`，使用者設定保留 |
| R | 本機的 1.0.0 檢查後解除安裝：產品登錄、安裝資料夾、捷徑、安裝位置登錄都已移除，`%APPDATA%\APE Studio` 保留 |
| A0 | 磁碟根目錄 `D:\` 與 `C:\WINDOWS\APE Studio Test\` 被拒絕（1603），沒有安裝任何東西 |
| E | C 槽全新安裝 → 同版本再執行同一個 MSI（維護模式，0）→ 刪除 `README.md`、`docs\cli.md` 後修復 `/fa`，檔案還原且逐檔相同 → 解除安裝 |
| A | 0.1.1 zh-TW（1028）→ 1.0.0 英文升級 → 0.1.1 zh-TW 與 0.1.0 ja-JP 降版被阻擋（1603、WIX_DOWNGRADE_DETECTED），1.0.0 保持不變 → 解除安裝 |
| B | 0.1.1 ja-JP → 故意失敗的 1.0.0 升級（1603）→ 回復為 0.1.1／1041，470 個檔案，`ape-studio.exe` 與升級前相同 → 解除安裝 |
| C | D 槽（NTFS）自訂位置安裝 0.1.0 en-US、不選桌面捷徑 → 1.0.0 升級沿用自訂位置與功能選擇，沒有另外安裝到 Program Files → 0.1.1 en-US 降版被阻擋 → 解除安裝 |
| H | 0.1.0 zh-TW、0.1.0 ja-JP、0.1.1 en-US、0.1.1 ja-JP 各自安裝 → 升級 1.0.0 → 解除安裝，全部通過 |
| Z | 依原本的位置與捷徑選擇裝回 1.0.0，測試後本機狀態與測試前相同 |

六個歷史 MSI（0.1.0、0.1.1 × zh-TW、en-US、ja-JP）都已實際升級到英文 1.0.0，產品語言由 1028／1041 變為 1033，每次都只有一筆產品登錄，安裝資料夾 470 個檔案與發布資料夾逐檔相同。

**唯一的 FAIL（記錄掃描）**：A4 以 0.1.0 ja-JP 降版時，Windows Installer 依該套件語言以日文寫出動作記錄（`操作終了 … LaunchConditions。 戻り値 3。`），腳本只比對 `Return value 3` 與 `傳回值 3`，因此誤判為「沒有失敗的動作」。A4 本身的判定（1603、WIX_DOWNGRADE_DETECTED、1.0.0 不變）已通過。以加入日文的樣式重新掃描全部 32 個記錄（`log-rescan.txt`）：失敗的動作只出現在預期失敗的 6 個步驟（A0 兩次、A3、A4、B2、C3），Windows Installer 引擎回傳值與預期相符，沒有 1926、2911、1321 或存取被拒（英文、繁中、日文）。`msi-test.ps1` 已修正比對樣式；修正只影響記錄掃描，未重跑安裝。

## 正式支援平台

- **Windows 11 x64**（實測組建 26200、NTFS）。
- Windows 10 未經驗收，不列入正式支援。依 P4 的剩餘風險表，若要承諾 Windows 10，須另外驗收 GUI、CLI、渲染器與安裝。
- 32 位元 Windows 不支援（MSI 的 `VersionNT64` 條件會拒絕安裝）；ARM64 Windows 未驗證。

## 已知限制與未驗證項目

- 安裝檔與執行檔**未經數位簽章**，UAC 與 SmartScreen 會顯示發行者不明。
- 英文安裝精靈各畫面的人工逐頁檢視、高 DPI 下的安裝精靈畫面未另外驗證（使用者已實際以精靈完成升級並啟動）。
- 沿用 P4 剩餘風險：壓縮後超過 2／4 GiB 的 APE、8.3 短檔名別名、跨主機 SMB 與換路徑競態、多螢幕 DPI 與螢幕閱讀器、GUI 封面／Cuesheet 跨文件全組合未驗證；stdin 與由 CUE 產生 APL 延後。
- RustSec：沿用 P4 的離線掃描結論；`curve25519-dalek`（RUSTSEC-2026-0620）不在 Windows 建置圖中，`chrono`、`paste`、`pin-utils` 停止維護的提示持續追蹤。正式 Cloudflare Quick 維持 incomplete（選用）。

## 證據

本機證據在 `out/p5-validation/`：`build-release.log`、`release-ctest.log`、`package.log`、`package-rollbacktest.log`、`dependents.txt`、`ice-en-US.txt`、`msi-identity-en-US.txt`、`msi-vs-zip-sha256.txt`、`artifact-verification.txt`（及產生它的 `verify-artifacts.ps1`）、`msi-test/result.txt`、`msi-test/log-rescan.txt`。完整 MSI 詳細記錄在 `dist\msi-test\*.log`（32 個）。

## 判定

ZIP 與單一英文 MSI 由同一提交建置，產品二進位與所有檔案逐檔一致；版本、VC++ Runtime、授權與說明文件完整；封裝後 GUI、CLI 可正常執行；安裝、同版本維護、修復、六個歷史 MSI 升級、降版阻擋、故障回復、自訂位置、解除安裝與使用者資料保留皆有實測證據。**P5 PASS／GO，可進入 P6。**
