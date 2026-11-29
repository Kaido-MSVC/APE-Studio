# 0.1.0 發布候選驗證報告

階段 D（封裝）。依規格第 11 節與 `D:\tools\msi-packaging-rules.md` 第 10、12 節。**尚未正式發布**：不建立 GitHub Release、不 push。

## 1. 工具鏈與版本（2026-11-29 實際查詢）

| 項目 | 版本／路徑 |
|---|---|
| WiX Toolset | 7.0.1+642f1a0（`C:\Users\max00\.dotnet\tools\wix.exe`；環境手冊記為 7.0.0，已過時） |
| WixToolset.UI.wixext | 7.0.1（全域擴充套件快取，與 WiX 主程式一致） |
| WiX OSMF EULA | 本機已接受（`wix build` 不需 `-acceptEula` 即可執行）；本專案未執行任何接受動作 |
| VC++ Runtime | `VC\Redist\MSVC\14.52.37025\x64\Microsoft.VC145.CRT`，檔案版本 14.52.37029.0 |
| 7-Zip | 只用於核對 MSI 內容（`C:\Program Files\7-Zip\7z.exe`） |

建置與封裝：`build.cmd release` → `pwsh -File tools\package\package.ps1`。

## 2. 產物

| 檔案 | 說明 |
|---|---|
| `dist\APE-Studio-0.1.0-win-x64.zip` | Portable ZIP（解壓後直接執行） |
| `dist\APE-Studio-0.1.0-win-x64-zh-TW.msi` | MSI，繁體中文安裝精靈 |
| `dist\APE-Studio-0.1.0-win-x64-en-US.msi` | MSI，英文安裝精靈 |
| `dist\APE-Studio-0.1.0-win-x64-ja-JP.msi` | MSI，日文安裝精靈 |
| `dist\SHA256SUMS.txt` | 只含上列四個公開發布的檔案 |

測試用（不可發布，不在 SHA256SUMS）：`dist\upgrade-test\0.1.1\`（版本暫時改為 0.1.1 建置，之後已改回 0.1.0）、`dist\upgrade-test\rollback\`（會在 InstallFinalize 前故意失敗的 MSI，只能用 `-RollbackTest` 產生）。

MSI 的語言：依規則第 5 節評估，Windows Installer 沒有正式支援「依顯示語言自動套用內嵌語言轉換」，因此提供三個獨立 MSI。三者 UpgradeCode 相同；ProductCode 由版本產生（同版本的三種語言相同），所以同版本的其他語言 MSI 會被 Windows Installer 以 1638 擋下，不會產生重複的產品登錄；不同版本之間可跨語言升級。

## 3. 已自動完成的檢查

| 檢查 | 結果 |
|---|---|
| EXE 版本資源 | `ape-studio.exe`、`ape-studio-cli.exe` 的 ProductVersion／FileVersion 為 0.1.0、CompanyName 為 Kaido-MSVC，與 CMake、MSI ProductVersion、檔名一致（封裝腳本會檢查，不符就停止） |
| `dumpbin /dependents` | GUI 需要 `msvcp140.dll`、`msvcp140_atomic_wait.dll`、`vcruntime140.dll`、`vcruntime140_1.dll`（比原型多 `msvcp140_atomic_wait.dll`）；`slint_cpp.dll` 需要前兩者之外的 `msvcp140.dll`、`vcruntime140.dll`；CLI 只依賴 kernel32、user32。`D3DCOMPILER_47.dll`、UCRT 為 Windows 內建，不附。紀錄：`dist\logs\dependents.txt` |
| ICE 驗證（`wix msi validate`） | 三個 MSI 都沒有錯誤或警告。紀錄：`dist\logs\ice-*.txt` |
| ZIP 與 MSI 內容一致 | 三個 MSI 各含 470 個檔案，全部的 SHA-256 都與發布資料夾（ZIP 的內容）相同；主要執行檔與共用檔逐一比對。紀錄：`dist\logs\msi-vs-zip-sha256.txt` |
| Portable ZIP 乾淨資料夾測試 | 解壓到新的空資料夾後直接執行：CLI encode → decode 逐位元組還原；GUI 正常啟動，執行中載入的 `msvcp140*.dll`、`vcruntime140*.dll`、`slint_cpp.dll` 都來自解壓資料夾（`ucrtbase.dll`、`D3DCOMPILER_47.dll` 來自 System32） |
| 自動測試 | CTest（integration、gui、translations）全部通過 |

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
- **Slint 授權的判斷（2026-11-30 決定）**：0.1.0 採用 Royalty-free 2.0。理由：`slint_cpp.dll` 依 Slint 1.19.1 官方文件放在執行檔旁，屬於「作為應用程式的一部分散布」（第 1 條）；APE Studio 沒有把 Slint API 提供給第三方使用（第 3 條）；`AboutSlint` 標示已做到（第 2(a) 條）。判斷記錄於 THIRD_PARTY_NOTICES.txt 與規格 11.1，並註明尚未經 SixtyFPS 確認。已於 2026-11-30 在 Slint 官方 GitHub Discussions 詢問，等候回覆（https://github.com/slint-ui/slint/discussions/15247 ，不另外寄信；見 [`slint-license-inquiry.md`](slint-license-inquiry.md)）。
- 安裝檔與執行檔都**未經數位簽章**。

## 6. MSI 實機測試（需要你操作）

perMachine 安裝需要系統管理員權限，本次的工作階段沒有提升權限，所以 MSI 的實際安裝、升級與解除安裝**尚未執行**，以下由你操作。測試前請確認沒有安裝任何版本的 APE Studio。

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

### 6.2 人工操作部分（2026-11-30 使用者實測：M1～M8 全部通過，階段 D 驗收完成）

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

- Slint 授權確認：已於 2026-11-30 在 GitHub Discussions 詢問（slint-ui/slint#15247），等候回覆。收到回覆後更新規格 11.1 與 THIRD_PARTY_NOTICES.txt 並重新封裝；目前 `dist\` 內的 THIRD_PARTY_NOTICES.txt 是詢問前的版本。
- RUSTSEC-2026-0592：0.1.0 不升版（第 4.1 節），等 Slint 下一個修正版再更新。
- 數位簽章：未簽章，不宣稱已簽章。
- 裁減建置：只量容量，未做完整功能測試（見 `docs\size-report.md`）。
- 高 DPI 下的安裝精靈畫面由 Windows Installer 標準對話方塊處理，未另外驗證。
