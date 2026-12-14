# 0.1.1 發布驗證報告

> 本文件為 0.1.1 的歷史紀錄。1.0.0 的封裝與安裝驗收見 [P5 封裝與安裝驗收](p5-packaging-verification.md)；0.1.1 產物已移到 `dist\previous\0.1.1\`。

0.1.1 是安全修正版（外部安全審查報告的查證與修正，見第 8 節）。第 1～7 節原為 0.1.0 階段 D（封裝）的紀錄，0.1.1 重新封裝後更新產物、自動檢查與 MSI 測試；0.1.0 的歷史結果保留並標明版本。依規格第 11 節與 `D:\tools\msi-packaging-rules.md` 第 10、12 節。**已於 2026-12-01 正式發布**：tag `v0.1.1`（`663b140`），[GitHub Release](https://github.com/Kaido-MSVC/APE-Studio/releases/tag/v0.1.1) 的附加檔即第 2 節列出的封裝（SHA-256 相同）。

## 1. 工具鏈與版本（2026-11-29 實際查詢）

| 項目 | 版本／路徑 |
|---|---|
| WiX Toolset | 7.0.1+642f1a0（`%USERPROFILE%\.dotnet\tools\wix.exe`；環境手冊記為 7.0.0，已過時） |
| WixToolset.UI.wixext | 7.0.1（全域擴充套件快取，與 WiX 主程式一致） |
| WiX OSMF EULA | 本機已接受（`wix build` 不需 `-acceptEula` 即可執行）；本專案未執行任何接受動作 |
| VC++ Runtime | `VC\Redist\MSVC\14.52.37025\x64\Microsoft.VC145.CRT`，檔案版本 14.52.37029.0 |
| 7-Zip | 只用於核對 MSI 內容（`C:\Program Files\7-Zip\7z.exe`） |

建置與封裝：`build.cmd release` → `pwsh -File tools\package\package.ps1`。

## 2. 產物

| 檔案 | 說明 |
|---|---|
| `dist\APE-Studio-0.1.1-win-x64.zip` | Portable ZIP（解壓後直接執行） |
| `dist\APE-Studio-0.1.1-win-x64-zh-TW.msi` | MSI，繁體中文安裝精靈 |
| `dist\APE-Studio-0.1.1-win-x64-en-US.msi` | MSI，英文安裝精靈 |
| `dist\APE-Studio-0.1.1-win-x64-ja-JP.msi` | MSI，日文安裝精靈 |
| `dist\SHA256SUMS.txt` | 只含上列四個公開發布的檔案 |

0.1.1 的 SHA-256（2026-12-01 06:05 以 commit `9e4e536` 重新封裝，含佇列頁模式按鈕與「開始驗證」裁切的修正，以及 THIRD_PARTY_NOTICES.txt 的 Slint 官方確認；`dist\SHA256SUMS.txt`）：

```
cebddbc25d79d8cf69654a652d74c7a55762eee988fd6cc4469215da54ce7eb0 *APE-Studio-0.1.1-win-x64.zip
8d3766ba11aa447a8cbb72b1fb2fcae4582740a4347f627ab0a44031c20de406 *APE-Studio-0.1.1-win-x64-zh-TW.msi
e7867c6eae0a79698bfc5358686648ca3cd2bf6e6ee7b517787de5f9a1cb5876 *APE-Studio-0.1.1-win-x64-en-US.msi
08b3a45db9ca5e34a58b7b8ba3d67081a989f248ca6fdaef8cf2e90fbaeaf7dc *APE-Studio-0.1.1-win-x64-ja-JP.msi
```

封裝內的 `CHANGELOG.md`、`LICENSE` 與 commit `9e4e536` 的內容逐位元組相同；`README.md`、`docs\cli.md` 只有換行字元不同（工作目錄依 `core.autocrlf` 為 CRLF，儲存庫內為 LF），內容相同。

0.1.0 → 0.1.1 升級（2026-12-01，zh-TW）：先解除安裝本機的 0.1.1，安裝 `dist\previous\0.1.0\APE-Studio-0.1.0-win-x64-zh-TW.msi`（ape-studio.exe 0.1.0），再安裝上列 zh-TW MSI，結束代碼都是 0。升級後只註冊 0.1.1 一筆，安裝目錄 470 個檔案（授權檔 458 個）與 ZIP 逐檔 SHA-256 相同。

本次驗證（2026-12-01；以下 ZIP、administrative extract 與安裝循環是在 `12fc95bf…` 那次封裝上做的，該次與上列封裝只差 `CHANGELOG.md` 一個字；上列封裝另外重跑 ICE、MSI 與 ZIP 一致性檢查與升級測試）：CTest 4/4 通過；ICE 0 行，MSI 與 ZIP 的 470 個檔案一致；ZIP 解開後 GUI 啟動、模式切換與「關於」頁正常，CLI 編碼→驗證→解碼位元相同；zh-TW MSI 的 administrative extract 與 ZIP 逐檔相同；實際解除安裝舊的 0.1.1 建置、安裝、解除安裝（目錄已移除）、重新安裝都成功。授權檔與來源逐位元組相同（SDK `License.txt`、Slint `LICENSE.md` 與 `LicenseRef-Slint-Royalty-free-2.0.md`、自有 `LICENSE`）。MSI 升級測試（msi-test.ps1）未重新執行：安裝程式設定未變更。

（先前四次封裝（`2162aa99…` 起、`729caad0…` 起、`bd43eaf8…` 起、`12fc95bf…` 起）已由上列取代、不再存在。）

舊版：0.1.0 的 ZIP、三個 MSI 與 SHA256SUMS.txt 移到 `dist\previous\0.1.0\`（逐檔核對與備份 `APE-Studio-0.1.0-dist.zip` 相同），作為 MSI 升級測試的舊版；0.1.0 的 MSI 測試紀錄、stage、obj 一併移入。`dist\` 最上層只有 0.1.1。

測試用（不可發布，不在 SHA256SUMS）：`dist\upgrade-test\rollback\APE-Studio-0.1.1-win-x64-rollbacktest-zh-TW.msi`（以 0.1.1 程式碼產生、會在 InstallFinalize 前故意失敗的 MSI，只能用 `-RollbackTest` 產生；0.1.1 起 `-RollbackTest` 不產生 ZIP）。0.1.0 時期的 `dist\upgrade-test\0.1.1\`（以 0.1.0 程式碼、暫時改版本號建置）與舊的故障回復 MSI 已刪除，避免與正式 0.1.1 同名但內容不同的檔案並存。

MSI 的語言：依規則第 5 節評估，Windows Installer 沒有正式支援「依顯示語言自動套用內嵌語言轉換」，因此提供三個獨立 MSI。三者 UpgradeCode 相同；ProductCode 由版本產生（同版本的三種語言相同），所以同版本的其他語言 MSI 會被 Windows Installer 以 1638 擋下，不會產生重複的產品登錄；不同版本之間可跨語言升級。

## 3. 已自動完成的檢查

| 檢查 | 結果 |
|---|---|
| EXE 版本資源 | `ape-studio.exe`、`ape-studio-cli.exe` 的 ProductVersion／FileVersion 為 0.1.1、CompanyName 為 Kaido-MSVC，與 CMake、MSI ProductVersion、檔名一致（封裝腳本會檢查，不符就停止） |
| `dumpbin /dependents` | GUI 需要 `msvcp140.dll`、`msvcp140_atomic_wait.dll`、`vcruntime140.dll`、`vcruntime140_1.dll`（比原型多 `msvcp140_atomic_wait.dll`）；`slint_cpp.dll` 需要前兩者之外的 `msvcp140.dll`、`vcruntime140.dll`；CLI 只依賴 kernel32、user32。`D3DCOMPILER_47.dll`、UCRT 為 Windows 內建，不附。紀錄：`dist\logs\dependents.txt` |
| ICE 驗證（`wix msi validate`） | 三個 MSI 都沒有錯誤或警告。紀錄：`dist\logs\ice-*.txt` |
| ZIP 與 MSI 內容一致 | 三個 MSI 各含 470 個檔案，全部的 SHA-256 都與發布資料夾（ZIP 的內容）相同；主要執行檔與共用檔逐一比對。紀錄：`dist\logs\msi-vs-zip-sha256.txt` |
| Portable ZIP 乾淨資料夾測試 | （0.1.0 實測）解壓到新的空資料夾後直接執行：CLI encode → decode 逐位元組還原；GUI 正常啟動，執行中載入的 `msvcp140*.dll`、`vcruntime140*.dll`、`slint_cpp.dll` 都來自解壓資料夾（`ucrtbase.dll`、`D3DCOMPILER_47.dll` 來自 System32）。0.1.1 的檔案組成與 0.1.0 相同（470 個檔案、相同的 4 個 VC++ Runtime DLL），未重做 |
| 0.1.1 封裝內容 | 發布資料夾的兩個 EXE 為 0.1.1；`THIRD_PARTY_NOTICES.txt` 由目前的 `collect-licenses.ps1` 重新產生，已含 Slint Discussions #15247 的詢問紀錄（審查報告指出 0.1.0 產物的通知早於詢問紀錄，0.1.1 已重新產生）；封裝內的 CLI 對惡意 `.apl` 回報 `invalid_apl` |
| 自動測試 | 0.1.1：CTest 四組（integration、gui、security、translations）全部通過（2026-11-30，338 項 ok、0 項失敗，83.6 秒）；ASan 建置的惡意測試檔 59 項全部通過（第 8 節） |

## 4. 安全：cargo audit（Slint 1.19.1 的 Cargo.lock）

以 cargo-audit 0.22.2 掃描 `out\build\release\_deps\slint-src\Cargo.lock`（整個 Slint workspace，978 個套件；RustSec 資料庫 2026-11-29 取得，1,571 筆通報）。**依指示只回報，不修改 Slint 的相依版本。**

| 通報 | 套件 | 類型 | 是否連結進 `slint_cpp.dll` |
|---|---|---|---|
| RUSTSEC-2026-0592 `Url::origin()` 處理巢狀 `blob:` URL 時堆疊溢位（修正版 ≥ 2.5.9） | url 2.5.8 | **漏洞** | **是**（經 `i-slint-compiler`（interpreter）與 `webbrowser`（winit 後端）） |
| RUSTSEC-2026-0543 | chrono 0.4.45 | 未維護 | 是 |
| RUSTSEC-2026-0441 | pin-utils 0.1.1 | 未維護 | 是 |
| RUSTSEC-2025-0141 | bincode 2.0.1 | 未維護 | 否 |
| RUSTSEC-2024-0436 | paste 1.0.15 | 未維護 | 否（proc-macro，只在建置時使用） |
| RUSTSEC-2026-0206、-0192 | rustybuzz 0.20.1、ttf-parser 0.25.1 | 未維護 | 否 |
| RUSTSEC-2024-0449 | unsafe-libyaml 0.2.11 | 未維護 | 否 |
| RUSTSEC-2026-0370～0372 | zbus_names、zvariant、zvariant_derive | 未維護 | 否（Linux 用） |

### 4.1 安全審查：RUSTSEC-2026-0592（url 2.5.8）

**決定（2026-11-30）：0.1.0 不升版。** 已修正的版本是 **url 2.5.9**；等 Slint 釋出更新 `url` 的下一個修正版後，再跟著更新 Slint。

漏洞內容：`Url::origin()` 處理巢狀的 `blob:` URL 時，`url::origin::url_origin` 會遞迴解析內層 URL，可能造成堆疊溢位；`url::quirks::origin()` 只是包裝 `Url::origin()`。觸發條件是程式對攻擊者可控的 URL 呼叫這兩個函式。

程式碼搜尋（2026-11-30，以字串搜尋 `quirks::origin`、`.origin()`、`Url::origin`、`url::`）：

| 範圍 | 結果 |
|---|---|
| Slint 1.19.1 原始碼（`out\build\release\_deps\slint-src`，含 `internal/`、`api/`、`helper_crates/`） | 沒有呼叫 `Url::origin` 或 `quirks::origin`。`.origin()` 只出現在 `VRcMapped::origin`（Slint 自己的元件樹型別）與幾何、範例程式，和 `url` 無關。Slint 使用 `url` 的地方（`i-slint-compiler` 的 `source_path.rs` 等）只呼叫 `Url::parse`、`Url::from_file_path`、`scheme()` |
| 連結進 `slint_cpp.dll` 的 crates.io 套件（`cargo tree -e normal,no-proc-macro` 的 257 個，原始碼在 Cargo registry） | 沒有任何套件呼叫 `quirks::`。`.origin()` 只出現在 accesskit、kurbo、skia-safe 的幾何／影像型別，與 `url` 無關。使用 `url` 的只有 `webbrowser` 1.2.7（只呼叫 `Url::parse`、`Url::from_file_path`）；`windows` 0.62.2 的命中是 COM vtable 欄位名稱，不是 `url` crate |
| `url` 2.5.8 本身 | `url_origin` 只由 `Url::origin()` 呼叫，`Url::origin()` 只由 `quirks::origin()` 呼叫（其餘為文件範例） |

APE Studio 的執行路徑：

- APE Studio 不處理外部 URL：GUI 與 CLI 的輸入都是檔案路徑，開啟輸出資料夾使用 Win32 Shell API，不經過 Slint 或 `url`。
- 自有程式碼（`ape-gui/src`、`ape-gui/ui`）沒有使用 Slint 的 `open-url`，也沒有使用 Slint interpreter。
- Slint 唯一會開啟的網址是 `AboutSlint` 元件內固定的 `https://slint.dev`（`Platform.open-url` → winit 後端的 `webbrowser::open`），其中只做 `Url::parse`。

結論：散布的程式中沒有任何呼叫 `Url::origin`／`quirks::origin` 的程式碼，APE Studio 的執行路徑碰不到這個漏洞。`url` 2.5.8 仍包含在 `slint_cpp.dll` 中，cargo audit 會持續回報，直到 Slint 更新。

## 5. 授權

- 自有程式碼：`LICENSE`（MIT，`D:\licenses\MIT.txt` 的複本，只在複本替換年份與著作權人）。
- `THIRD_PARTY_NOTICES.txt` 與 `licenses\`：由 `tools\package\collect-licenses.ps1` 產生。Monkey's Audio（BSD-3-Clause）、Slint（採 Royalty-free 2.0，「關於」頁有 `AboutSlint`）、Skia（BSD-3-Clause）與其預建檔可能含的第三方程式庫（zlib、libpng、libjpeg-turbo、wuffs、expat、D3D12MemoryAllocator，保守列入）、Rust 套件 270 個（`cargo tree -e normal,no-proc-macro`）、VC++ Runtime（依據與防禦性宣告）、WiX（MS-RL）。
- 原廠授權檔原樣複製；SPDX 條文取自 `D:\licenses`，未修改。17 個 Rust 套件沒有附授權檔，以 Cargo.toml 的 authors 列為著作權人，條文見 `licenses\spdx\`。
- **Slint 授權的判斷（2026-11-30 決定）**：0.1.0 採用 Royalty-free 2.0。理由：`slint_cpp.dll` 依 Slint 1.19.1 官方文件放在執行檔旁，屬於「作為應用程式的一部分散布」（第 1 條）；APE Studio 沒有把 Slint API 提供給第三方使用（第 3 條）；`AboutSlint` 標示已做到（第 2(a) 條）。判斷記錄於 THIRD_PARTY_NOTICES.txt 與規格 11.1。已於 2026-11-30 在 Slint 官方 GitHub Discussions 詢問（https://github.com/slint-ui/slint/discussions/15247 ，不另外寄信；見 [`slint-license-inquiry.md`](slint-license-inquiry.md)），同日 Slint maintainer ogoffart 回覆確認：隨程式散布 `slint_cpp.dll` 沒有問題，本身不視為公開 API（https://github.com/slint-ui/slint/discussions/15247#discussioncomment-20034635 ，見 [`../dependencies.md`](../dependencies.md)）。
- 安裝檔與執行檔都**未經數位簽章**。

## 6. MSI 實機測試（需要你操作）

perMachine 安裝需要系統管理員權限，Claude 的工作階段沒有提升權限，MSI 的實際安裝、升級與解除安裝由你操作。測試前請確認沒有安裝任何版本的 APE Studio。

0.1.1 起，`msi-test.ps1` 的舊版是 `dist\previous\0.1.0\` 的**正式 0.1.0**，新版是 `dist\` 的**正式 0.1.1**（不再使用以 0.1.0 程式碼暫時改版本號建置的 0.1.1）；B 組的故障回復 MSI 以 0.1.1 程式碼產生：

```
pwsh -File tools\package\package.ps1 -RollbackTest -MsiVersion 0.1.1 -Out dist\upgrade-test\rollback -Cultures zh-TW
```

（已於 2026-11-30 產生；檔案數改由各版本的 ZIP 計算。）

### 6.1 自動化部分（靜默安裝，約 3～5 分鐘）

1. 以「以系統管理員身分執行」開啟 PowerShell 7。
2. `cd D:\projects\APE-Studio`
3. `pwsh -File tools\package\msi-test.ps1`
4. 結束後把 `dist\msi-test\result.txt` 的內容貼給我（詳細記錄在同一資料夾的 `*.log`）。

腳本涵蓋：

| 組 | 內容 |
|---|---|
| A0 | 指定磁碟根目錄（`D:\`）與 Windows 資料夾之下為安裝位置：被拒絕（1603），沒有安裝任何東西 |
| A | C 槽預設位置全新安裝 0.1.0 → 升級 0.1.1 → 降版 0.1.0 被擋（1603）→ 同版本其他語言被擋（1638）→ 解除安裝 |
| B | 安裝 0.1.0 → 會故意失敗的 0.1.1 升級（1603）→ 確認回復為 0.1.0、檔案完整、`ape-studio.exe` 與升級前相同 → 解除安裝 |
| C | D 槽（NTFS）自訂位置以其他語言的 MSI 安裝 0.1.0、不選桌面捷徑 → 以繁中 MSI 升級 0.1.1（跨語言，沿用位置與功能選擇）→ 以其他語言的 0.1.0 降版被擋（C2b）→ 解除安裝 |
| 全程 | 只有一筆產品登錄、檔案數與 ZIP 相同、捷徑與安裝位置登錄、`%APPDATA%\APE Studio` 不受影響、記錄中沒有 1926 或存取被拒 |

### 6.1.1 第一次執行結果（2026-11-29 23:32，已修正）

A0、A、B 組全部通過；C 組的**跨語言升級失敗**：以 zh-TW 0.1.1 升級 en-US 0.1.0 時沒有移除舊版，變成兩筆產品並存（6 項失敗）。

- 原因：WiX `MajorUpgrade` 的 `IgnoreLanguage` 預設為 `no`，Upgrade 資料表的 Language 欄填入本 MSI 的語言（1028），FindRelatedProducts 只找得到同語言的舊版。
- 修正：`MajorUpgrade` 加上 `IgnoreLanguage="yes"`（Language 欄為空）；`package.ps1` 建置後檢查 Upgrade 資料表不得限定語言；`msi-test.ps1` 新增 C2b（跨語言降版阻擋）。
- 同版本的其他語言仍由相同的 ProductCode 擋下（A4，1638），不受此修正影響。
- 第一次執行的記錄保存在 `dist\msi-test-run1-cross-language-fail\`。
- 測試後殘留一筆 zh-TW 0.1.1（`D:\APE Studio MSI Test\APE Studio`），須先以系統管理員身分執行 `msiexec /x {558ADC06-3FF5-5CBD-AD6F-BAC9EF0530B1}` 移除，再重新執行 6.1。

### 6.1.2 第二次執行結果（2026-11-29 23:56，修正後）

**全部通過（80 項，0 項失敗）**，Windows 10.0.26200。A0、A、B、C（含新增的 C2b 跨語言降版阻擋）都符合預期；C2 跨語言升級後只有一筆產品登錄，沿用 D 槽自訂位置與「不安裝桌面捷徑」的選擇。

記錄掃描（`dist\msi-test\*.log`，共 14 個）：「傳回值 3」只出現在預期失敗的 5 個步驟（A0 兩次、A3、B2、C2b）；成功的 9 個步驟沒有失敗的動作，所有記錄都沒有 1926、存取被拒或其他 Windows Installer 錯誤。測試結束後沒有殘留的產品登錄、安裝資料夾或捷徑。

### 6.1.3 0.1.1 執行結果

> 以下是第一次封裝的 0.1.1 的結果。之後因 GUI 介面修正（第 9 節）重新封裝，依使用者指示**不重跑升級測試**；重新封裝的 MSI 只確認 ICE 驗證（三個都沒有錯誤或警告）與檔案清單（各 470 個檔案，SHA-256 與 ZIP 逐一相符）。安裝程式（`installer\`）與封裝腳本在兩次封裝之間沒有變更，只有 `ape-studio.exe` 與文件不同。

**全部通過（80 項，0 項失敗）**，2026-11-30 07:21，Windows 10.0.26200，使用者以系統管理員身分執行。這次的 A2、C2 是正式 0.1.0 → 正式 0.1.1 的升級（C2 為 en-US 0.1.0 → zh-TW 0.1.1 跨語言，沿用 D 槽自訂位置與「不安裝桌面捷徑」），A3、C2b 是 0.1.1 安裝後以正式 0.1.0 降版（1603，WIX_DOWNGRADE_DETECTED）；B2 以 0.1.1 程式碼的故障回復 MSI 失敗後回復為 0.1.0，`ape-studio.exe` 與升級前相同。每個步驟的安裝資料夾都是 470 個檔案，與該版本的 ZIP 相同。

記錄掃描（`dist\msi-test\*.log`，共 14 個）：「傳回值 3」只出現在預期失敗的 5 個步驟（A0 兩次、A3、B2、C2b）；B2 的錯誤 1722 是故意失敗的 `RollbackTestFail` 動作（`cmd.exe /c exit 1`）；其他記錄沒有 1926、存取被拒或其他 Windows Installer 錯誤。測試結束後沒有殘留的產品登錄、安裝資料夾或捷徑。

### 6.2 人工操作部分（0.1.0：2026-11-30 使用者實測 M1～M8 全部通過，階段 D 驗收完成；0.1.1 未要求重做）

| # | 操作 | 預期 |
|---|---|---|
| M1 | 在檔案總管連按兩下 `dist\APE-Studio-0.1.0-win-x64-zh-TW.msi` | 依序：歡迎 → 授權（MIT 英文原文＋第三方說明）→ 自訂安裝（功能樹：APE Studio、開始功能表捷徑、桌面捷徑；「瀏覽」可改位置）→ 準備安裝 → UAC 提示（發行者顯示「未知」，因未簽章）→ 進度 → 完成 |
| M2 | M1 的完成畫面保持勾選「啟動 APE Studio」，按「完成」 | APE Studio 啟動；工作管理員「詳細資料」頁加上「提高權限」欄，顯示「否」 |
| M3 | 檢查開始功能表與桌面 | 都有 APE Studio 捷徑，圖示正確；從捷徑啟動正常 |
| M4 | 「設定 > 應用程式 > 已安裝的應用程式」 | 顯示 APE Studio、0.1.0、Kaido-MSVC、圖示；只有一筆 |
| M5 | 從 M4 解除安裝 | 程式資料夾與捷徑移除；`%APPDATA%\APE Studio` 的設定保留 |
| M6 | 執行 en-US 與 ja-JP 的 MSI，看過每個畫面後在「準備安裝」按「取消」 | 精靈文字為對應語言；取消後顯示取消訊息，沒有安裝任何東西 |
| M7 | 再安裝一次，在進度畫面按「取消」 | 回復，沒有殘留檔案或產品登錄 |
| M8 | 在 M1 的自訂安裝畫面按「瀏覽」，改成 `D:\`（磁碟根目錄）後一路按到「安裝」 | 顯示「不能安裝到 D:\…」的訊息並結束，沒有安裝任何東西（`C:\Windows` 底下同樣被拒絕；兩者也由 6.1 的 A0 自動測試） |

## 7. 未完成或未驗證的項目

- GUI 標籤頁：已以截圖確認「只能檢視」提示（英文、繁中）、封面縮圖失敗時的預設圖、欄位排序與「…」截斷（日文、繁中）；tooltip 需要實際移動滑鼠，自動化工具在無頭模式下不能移動游標，**由使用者人工確認**（第 9 節）。
- 8.3 短檔名別名：專案所在的 D: 磁碟區沒有 8.3 短檔名，CTest 中略過；另在 C: 的暫存資料夾執行 `core_tests` 確認通過。
- RUSTSEC-2026-0592：不升版（第 4.1 節），等 Slint 下一個修正版再更新；0.1.1 未重新執行 cargo audit（Slint 與 Cargo.lock 未變更）。
- 數位簽章：未簽章，不宣稱已簽章。
- 裁減建置：只量容量，未做完整功能測試（見 `docs\size-report.md`）。
- 高 DPI 下的安裝精靈畫面由 Windows Installer 標準對話方塊處理，未另外驗證。

## 8. 外部安全審查報告的查證（0.1.1，2026-11-30）

報告：另一個 AI 以 security-audit（Full Audit Mode、Quick profile）唯讀審查 0.1.0（`d9bcafd`），4 項功能缺失、5 項待驗證風險（原始報告在專案外，只讀取、未修改；內容只作參考）。每一項都讀原始碼確認，並以 **0.1.0 正式發布的 CLI**（SHA-256 與 0.1.0 ZIP 內的檔案相同）做最小重現，再以 0.1.1 的回歸測試確認修正。

| # | 報告項目 | 結論 | 0.1.0 重現結果 | 0.1.1 修正 | 回歸測試 |
|---|---|---|---|---|---|
| 1 | 批次覆寫破壞同批次的其他來源；CLI 封面／CUE 匯出缺少同檔檢查 | **確認** | `convert src\a.ape out\a.ape -o out --overwrite overwrite`：第一個工作的輸出取代第二個來源（3 秒的檔案變成 10 秒）；`tag export-cover x.ape -o x.ape --overwrite overwrite`：250 KB 的 APE 變成 58 位元組的 PNG | 派工前以 `GetFileInformationByHandle` 收集整批來源的磁碟區序號與檔案索引（`ape::SourceSet`），precheck 與覆寫前再確認；`output_is_source`。CLI、GUI 佇列、CLI／GUI 匯出都套用；APL 的映像檔也算來源 | `core_tests`（大小寫、`\\?\`、硬連結、junction、8.3 五種別名 × encode／convert／write_file）；`security-tests.ps1` 第 1 項 |
| 2 | GUI 儲存標籤時改寫未編輯的欄位 | **確認** | 原始碼：載入時以「; 」連接、儲存時一律送出並以「;」拆開、去空白、略過空值。單元測試重現 `" Lead space; semi "`、`["AC;DC","  padded  "]`、`["Rock","","Pop"]` 三種值經「連接→拆開」都會改變 | 抽出 `tag_edit.cpp`：只送出名稱或值實際變更的欄位；改名但值未變沿用原始值陣列；標籤損毀需整個重寫時，未編輯欄位以原始值寫回 | `gui_logic_tests` 第 2 項（經 ape-core 實際寫入讀回，逐值比對） |
| 3 | 背景匯入封面／CUE 時切換檔案，結果寫進新檔案 | **確認** | 原始碼：完成回呼直接寫 `pending_covers_`／`pending_cuesheet_`，沒有檢查文件；拖放的 `load()` 不受忙碌條件限制；儲存完成的重新載入也沒有檢查 | `DocumentSession`：每次載入文件世代加一，匯入與儲存在發起時取得 Ticket（含同欄位的操作序號），完成時對象不同就丟棄；儲存中拒絕換檔 | `gui_logic_tests` 第 3 項（模擬 A 發起、切到 B 後完成；同欄位較早發起較晚完成；重新載入後一律不套用） |
| 4 | CLI tag 批次不檢查 Ctrl+C | **確認** | 以 `ctrlbreak`（讀到第一行輸出後送出 CTRL_BREAK_EVENT）執行 400 個檔案的 `tag set`：0.1.0 全部修改、結束代碼 0 | 每個檔案開始前檢查停止旗標，之後的檔案標記 `cancelled`，結束代碼 130 | `security-tests.ps1` 第 4 項（實測：處理 39 個、取消 361 個，取消的檔案雜湊不變，結束代碼 130） |
| 5 | APL 預檢與 SDK 判斷不一致 | **確認**（兩條路徑都成立） | 檔名為 `.apl`：0.1.0 略過檢查，SDK 堆疊溢位，`info` 以 0xC0000409 結束。`Image File=` 以過長編碼 `C1 9C` 寫成 `\\?\C:\…`：0.1.0 放行，SDK 開啟成功（結束代碼 0）；一般寫法被拒 | 逐字移植 SDK 的副檔名規則（`sdk_file_kind`）與 UTF-8 解碼（`sdk_utf8_to_wide`）；內容含連結檔頭的檔案也檢查；`Image File=` 須為嚴格 UTF-8、只含 BMP 字元；所有判斷以 SDK 解碼後的路徑進行，另拒絕 `\??\`。見 `sdk-issues.md` 第 4 項 | `core_tests` 的 SDK 規則；`security-tests.ps1` 第 5 項 7 種惡意 APL × info／verify／tag show／decode，合法 APL 3 種 |
| 6 | 規格規定 APL 唯讀，核心卻允許寫入；舊版 APE 可能進入 SDK 截斷 | **確認** | APL：`tag set` 成功（違反規格 5.5.1）。3.97 格式檔尾放一個宣告 1532 位元組的合法空標籤：`tag set` 成功，檔案由 4068 變成 2583 位元組（截掉 1532 位元組的音框資料） | APL 標籤寫入一律拒絕（`apl_read_only`）；無法可靠取得音訊結尾（3.98 以前）一律拒絕（`tag_legacy_format`）；音訊結尾改由 ape-core 解析描述區塊計算，不再開啟 SDK。GUI 對這兩種檔案只允許檢視 | `security-tests.ps1` 第 6 項（set／clear 都拒絕、雜湊不變；3.98 以後照常寫入） |
| 7 | SDK seek table 索引上限與配置元素數不一致 | **確認** | Release 建置不會當掉（0.1.0 回報 `input_file_too_small`），但 `ScheduleFrameDecode` 先以超出範圍的索引讀取陣列。ASan 建置直接呼叫 SDK：`heap-buffer-overflow`，`APEInfo.cpp:327`，配置於 `Convert32BitSeekTable` 的 16 位元組（2 項）陣列 | 不修改 SDK：`check_seek_table` 依 SDK 規則自行解析檔頭，項目數為負或少於音框數時回報 `invalid_seek_table`；所有開啟 SDK 解碼器的入口都先檢查。見 `sdk-issues.md` 第 5 項 | `security-tests.ps1` 第 7 項 5 種惡意 APE × info／verify／decode／convert＋tag set；ASan 下 `sdk_seek_repro` 重現 |
| 8 | WIC 縮圖失敗時改用原始尺寸配置 | **部分成立** | 程式缺陷屬實：縮圖失敗分支改用檔頭宣告的原始寬高配置 RGBA 緩衝區。但以惡意 PNG（IHDR 宣告 60000×60000、16000×16000）實測，Windows 內建 WIC 的縮圖器 Initialize 都成功，BMP／GIF 的超大尺寸則在解碼器階段就被拒絕；在一般環境下沒能觸發這個分支（記憶體不足或第三方 WIC 解碼器可能觸發） | 依指示修正：來源寬高上限 16,384、像素總數上限 6,400 萬、預覽長邊上限 1,024；縮圖失敗或超過上限時回傳失敗並顯示預設圖，不配置原始尺寸；實際輸出尺寸須與規劃相同。GUI 的「有封面資料」與「預覽成功」分開，預覽失敗仍可匯出 | `gui_logic_tests` 第 8 項（以測試掛勾模擬縮圖失敗；惡意 PNG 3 種；峰值記憶體增加 < 64 MB） |
| 9 | 報告中的其他項目 | 見下 | | | |

第 9 項（報告中其他敘述）：

- **0.1.0 產物內的通知文件早於 Slint 授權詢問紀錄**：屬實（第 7 節原本就有記錄）。0.1.1 以目前的 `collect-licenses.ps1` 重新封裝，`THIRD_PARTY_NOTICES.txt` 已含詢問紀錄。
- **既有取消測試只從程式內發出停止要求，CLI tag 的 Windows 主控台路徑未測**：屬實，已由第 4 項的 `ctrlbreak` 實際送出主控台事件補上。限制：`GenerateConsoleCtrlEvent` 無法對指定程序群組送 CTRL_C，因此送 CTRL_BREAK；CLI 以同一個處理常式處理兩者。
- **延後的覆蓋範圍**（更多原生音訊容器的解析、原生 DLL 載入與最新相依通報、MSI 自訂位置在提升權限下的 ACL／重新解析點、Windows 共用路徑與檔案別名）：報告本身沒有提出具體缺失，這次不另外審查。其中「檔案別名」已由第 1 項的檔案身分比對涵蓋輸出保護的部分。
- 報告的「本機 SHA-256 與 SHA256SUMS 相符」、「LastTest.log 記錄三組通過」等敘述屬實，但都是 0.1.0 的狀態。

**ASan**（`asan` preset，MSVC 14.52 `/fsanitize=address`，ape-core、SDK、CLI 與測試工具全部以 ASan 建置；只執行 `security-tests.ps1 -MaliciousOnly -Asan`）：59 項全部通過。惡意 APL、APE、PNG 經 ape-core 處理時 ASan 沒有任何報告；`sdk_seek_repro` 直接呼叫 SDK 時回報 heap-buffer-overflow（重現第 7 項），正常檔案則沒有報告。

## 9. GUI 驗收時的介面修正（0.1.1，2026-11-30）

| 項目 | 實作 | 確認 |
|---|---|---|
| 欄位名稱與值超出寬度時顯示「…」，滑鼠停留顯示完整內容 | Slint 1.19.1 的 `LineEdit` 不支援省略號：未編輯時顯示外觀相近的顯示框（`Text` 的 `overflow: elide`＋`Tooltip`），點一下或以 Tab 移到上面時換成 `LineEdit`，失去焦點後換回。`Tooltip` 的 `text` 是 styled-text（需 `@markdown`，會解讀標籤值中的 `*`、`_`、`[`），因此改用自訂內容以純文字顯示 | 截圖：日文、繁中、英文三種介面的長名稱與長值（含繁中、日文）都以「…」截斷；tooltip 由使用者確認 |
| 標準欄位固定在前、其他依名稱排序 | `display_order()`：Title、Artist、Album、Album Artist、Year、Track、Genre、Disc、Composer、Conductor、Comment、Publisher、Copyright、ISRC，其他依名稱（不分大小寫）。只是畫面列號到原始列的對照表，`rows_` 維持檔案中的順序；新增的列放在最後，編輯中不重新排序 | `gui_logic_tests`（排序結果、rows 不變、經畫面位置編輯與直接編輯的 TagEdit 相同）；截圖 |
| 沒編輯過的檔案不得判定為已變更 | 「已變更」改由 `has_changes()` 比對畫面內容與檔案：改了又改回、新增空白列或只有名稱的列、刪除不存在的封面都不算變更 | `gui_logic_tests`；截圖：開啟後「儲存」為停用 |
| 只能檢視的檔案 | 欄位與刪除按鈕在 `blocked` 時也停用（原本只停用新增與儲存） | 截圖：舊版 3.97（英文）、APL（繁中） |

**存檔時的欄位順序**：顯示排序不會傳到存檔，沒有編輯就不寫檔。但 SDK 13.50 的 `CAPETag::Save` 每次存檔都會依欄位大小重新排序（`SortFields`，官方 MAC.exe 相同），所以只要按下儲存，檔案中的欄位順序就會變成 SDK 的大小順序，這是 0.1.0 起就有的 SDK 行為，與這次的顯示排序無關。若要保留原始順序，需要由 ape-core 自行寫出標籤、不經過 SDK 的 `Save`。**使用者決定（2026-11-30）：維持現狀**，於 `docs/cli.md` 與規格 5.5.2 註明「存檔後欄位順序依 SDK 規則排列，與官方 MAC.exe 相同；畫面顯示順序不受影響」。

**使用者驗收結果（2026-11-30）**：排序、名稱省略號、舊版 3.97 唯讀、小圖封面、APL 解碼、封面縮圖失敗掛勾（顯示預設圖，「匯出」「移除」仍可操作）正常；7 個補充的排序欄位（Disc、Composer、Conductor、Comment、Publisher、Copyright、ISRC）照用。依回饋修改：唯讀提示改為依檔案類型只顯示適用的那一句（APL：「APL 連結檔只能讀取」；3.98 以前的 APE：「沒有記錄音訊資料的結尾位置」），三種語言都已翻譯。

**驗收用測試檔**：`pwsh -File tests\make-gui-acceptance.ps1` 產生到 `out\gui-acceptance\`：`舊版 3.97.ape`、`APL\連結.apl`、`長欄位與排序.ape`、`封面 大圖.ape`（1200×800）、`封面 小圖.ape`（200×200）。GUI 以 `--open <檔案>` 直接在標籤頁開啟；`APE_STUDIO_TEST_COVER_SCALER_FAIL=1` 模擬封面縮圖失敗。

**測試**：gui（含 GUI 與 CLI 輸出逐位元組一致）與 translations 兩組通過（唯讀提示分句後再跑一次，同樣通過；截圖確認 APL（日文）與 3.97（繁中）各自只顯示適用的那一句）；`gui_logic_tests` 另外執行通過（新增 13 項）。依指示未重跑其他測試組與 MSI 升級測試。
