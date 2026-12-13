# APE Studio 開發前相依套件更新與驗收

日期為 2026-12-13，更新前 Git 基準為 `de0c930`。範圍是 Windows x64 的 C++23／CMake 專案、CLI 與 Slint GUI，以及建置與安全檢查。本次沿用正式專案目錄和 `release`、`asan` 既有建置快取。

## 版本與相容性

| 元件 | 原版本或文件紀錄 | 候選實測版本 | 最新正式版與決定 |
|---|---|---|---|
| Monkey’s Audio SDK | 13.50 | **13.61** | [13.61](https://www.monkeysaudio.com/developers.html)。更新官方原始碼，保留專案的 MACLib 編譯方式。 |
| Slint | 1.19.1 | 1.19.1 | [1.19.1](https://github.com/slint-ui/slint/releases/tag/v1.19.1)。保留上游標籤；更新該工作區可相容的鎖定相依。 |
| Corrosion | 0.6.1 | 0.6.1 | [0.6.1](https://github.com/corrosion-rs/corrosion/releases/tag/v0.6.1)，沿用 Slint 上游設定。 |
| `skia-safe`／`skia-bindings` | 0.157.0 | 0.157.0 | [0.158.0](https://docs.rs/crate/skia-safe/0.158.0)。Slint 1.19.1 宣告 `^0.157.0`，0.158 不在相容範圍；升級須修改 Slint renderer 的相依限制，並重新驗收 D3D12。 |
| `url`、`serde_json` | 2.5.8、1.0.154 | **2.5.9、1.0.157** | Cargo 相容升級，已涵蓋本次掃描找到的安全修補版。 |
| `curve25519-dalek` | 4.1.3 | 4.1.3 | 上游 `spake2` 0.4.0 維持 4.x。修補版 [5.1.0 起](https://rustsec.org/advisories/RUSTSEC-2026-0620.html) 涉及主版本升級。 |
| CMake／Ninja | 4.5.0（文件）／1.13.2 | 4.5.1／1.13.2 | [4.5.1](https://github.com/Kitware/CMake/releases/tag/v4.5.1)／[1.13.2](https://github.com/ninja-build/ninja/releases/tag/v1.13.2) 已安裝。CMake 最低版本仍為 4.5。 |
| Visual Studio 2026／MSVC | 18.12／19.52.37029（文件） | 18.13.12503.80／19.52.37032 | [18.13.0](https://learn.microsoft.com/en-us/visualstudio/releases/2026/release-notes) 已安裝，仍用 14.52 工具集。CRT 來源目錄仍為 14.52.37025。 |
| Windows SDK | 10.0.28000 系列 | 10.0.28000.2957（`rc.exe` 版本） | [微軟下載頁](https://learn.microsoft.com/en-us/windows/apps/windows-sdk/downloads)列出 10.0.28000.3231；依專案安全審查規則保留現有 VS SDK 元件。 |
| Rust／Cargo（建置 Slint） | 1.100.1 | 1.100.1 | [1.100.1](https://blog.rust-lang.org/2026/11/27/Rust-1.100.1/) 已安裝；Slint 宣告 Rust 1.95。 |
| LLVM／Clang（Skia 建置工具） | 23.1.4 | 23.1.4 | [23.1.7](https://github.com/llvm/llvm-project/releases/tag/llvmorg-23.1.7)。依專案安全審查規則保留已安裝的全域工具。 |
| PowerShell（測試及封裝） | 7.x（文件） | 7.7.1 | [7.7.1](https://github.com/PowerShell/PowerShell/releases/tag/v7.7.1) 已安裝。 |
| WiX／UI 擴充套件（封裝） | 7.0.1／7.0.1 | 7.0.1／7.0.1 | [7.0.1](https://github.com/wixtoolset/wix/releases/tag/v7.0.1)，沿用既有安裝；本階段未建置 MSI。 |

SDK 13.61 壓縮檔 SHA-256 為 `B733ABC63555D5AE1CC70075A07D2AB1BD6527A6093C820382F82DD6A9DBD10C`。以官方 VS2022 專案檔交叉檢查 MACLib 編譯清單及前置處理器定義，兩者均沿用原有項目。`MACLib.h` 的變更比對未顯示 API 異動，既有 APL、seek table 與標籤寫入前置檢查繼續適用於候選版本。套件包含原廠更新的編解碼實作與專案檔，既有專案仍以 `/MT` 和 `/MD` 分別建置。Context7 未收錄 Monkey’s Audio SDK，SDK 版本與變更改以官網、封存檔和隨附標頭比對。[官方版本紀錄](https://www.monkeysaudio.com/versionhistory.html)

Slint 保持 `v1.19.1`（`5d235f5fbf237c74d18c1c6af4dd1821fe46acd0`）。CMake 套用 [專案鎖定檔](../third_party/slint/Cargo.lock) 後才載入 Slint C++ 建置，兩個 Cargo 建置目標皆傳入 `--locked`。若用 `FETCHCONTENT_SOURCE_DIR_SLINT` 指定外部來源，該來源須已有相同鎖定檔，CMake 會先核對 SHA-256。已套用的鎖定檔 SHA-256 為 `5644C733FB11DA6867E512948C004B5DD02B96DF513871E2DEEB6516EC122C6E`。`cargo update` 依上游宣告和 Rust 相容性規則解析。本次新增或升級的套件均來自既有依賴鏈，且為正式版。

[完整相依套件盤點（TSV）](dependency-inventory-2026-12-13.tsv)涵蓋更新前後 818 個 crates.io 套件名稱、索引最新未撤回的穩定版、Windows 選用範圍及本機可讀取的授權宣告。113 個名稱的鎖定集合有變動，其中 54 個位於候選 `slint-cpp` 或 `slint-compiler` 的 Windows 建置圖。索引最新版本可能超出上游 SemVer 或 Rust 版本限制，保留原因以 `out/dependency-validation/cargo-update.log` 的 `Unchanged` 解析紀錄為準。TSV 的 `—` 代表不適用或沒有本機資料，例如其他平台套件的授權宣告。

GUI 使用 Windows SDK 提供的 WIC、DWM、COM 與 Shell API。這些系統程式庫由 Windows 維護；專案建置直接連入的音訊編解碼庫是 MACLib。

## 授權與安全性

- SDK 13.61 與 13.50 的原廠授權檔逐位元組相同，仍為 BSD-3-Clause。現有 Git 路徑與新增原廠檔案中的 414 個保留檔均與 13.61 封存檔相符。Slint 固定同一上游來源及 Royalty-free 2.0 授權，Skia 維持同一套件版本。[套件授權紀錄](../dependencies.md)
- 候選 Windows Rust 建置圖內變動套件的本機 SPDX 授權宣告無差異。既有授權收集器以實際 Cargo features 產生暫存清單，辨識 270 個 Rust 套件並收集 458 份授權檔。授權條文依 `D:\licenses` 的既有規則處理。
- `cargo audit` 0.22.2 使用 RustSec 資料庫 `9af89d8dc6de67777f9d58b78106c8add835ea2b`，全鎖定檔的漏洞通報由 5 筆降至 1 筆，撤回套件警告由 5 筆降至 0，停止維護警告仍為 10 筆。已修補 `url` 的 RUSTSEC-2026-0592，以及 `serde_json` 的 RUSTSEC-2026-0649、0650、0659。[RustSec 資料庫](https://rustsec.org/advisories/)
- 留存的 RUSTSEC-2026-0620 經 `cargo tree` 溯源為 `spake2` → Slint live preview／編輯器等上游工具，不在候選 `slint-cpp` 或 `slint-compiler` 的 Windows 選用圖。停止維護警告中，`chrono`、`paste`、`pin-utils` 出現在候選 Windows 建置圖。掃描對原生 SDK 與 Skia 內嵌 C/C++ 程式碼的覆蓋有限，這些部分以原廠來源、公告、應用程式入口及回歸證據評估。[RustSec RUSTSEC-2026-0620](https://rustsec.org/advisories/RUSTSEC-2026-0620.html)
- Slint 公開的兩件遠端預覽通報屬本產品未啟用的 live preview 功能。官方 13.61 更新說明未將變更標示為 SDK 漏洞修補。本次只把專案層的既有 APL、標籤與 seek table 保護納入回歸結果。[Slint 安全通報](https://github.com/slint-ui/slint/security) · [Monkey’s Audio 版本紀錄](https://www.monkeysaudio.com/versionhistory.html)
- Cppcheck 2.14.0 本機安裝缺 `std.cfg`。改用 MSVC `/analyze:only` 檢查核心、標籤、ID3v2、CLI 入口及 WIC 封面共五個翻譯單元，均完成。一件既有 `tag.cpp:689` C6287 冗餘運算警告列為非阻塞，未在本階段改動功能原始碼。
- Cloudflare Security Audit Skill 指定 Full Audit Mode、`quick`。本機 Windows 在檔案驗證器預檢時，findings 與 coverage ledger 驗證器都回報 `OS no-follow and nonblocking input protection is unavailable`；本機也無 WSL 發行版可用。正式流程標記 `run_status: incomplete`，在預檢終止，未產生正式漏洞確認或覆蓋結論。一般防禦性檢查依本機安全審查規則獨立執行。

## 驗收結果

更新前 `integration`、`gui`、`security`、`translations` 四組測試全部通過。更新前後各輪證據儲存在 `out/dependency-validation/`。

候選第一輪的 `integration` 中，四筆跨版 APE 全檔比對失敗。四筆檔案長度相同且都只差兩個編碼器版本欄位位元組，數值由 13500 變為 13610。這些檔案在已驗簽的官方 13.50 工具與 APE Studio 之間雙向解碼，各自產出的 WAV、W64、RF64 與來源逐位元組一致。已將整檔比對固定為同版工具，並保留跨版雙向解碼、原始容器比對與官方工具驗證。

| 項目 | 結果 | 證據 |
|---|---|---|
| Windows x64 Release | PASS | `build.cmd release` 完成 GUI、CLI、Slint DLL 與測試工具建置。 |
| `integration` | PASS，29.06 秒 | 包含 `core_tests`、五種壓縮等級、整數／浮點 PCM、AIFF／W64／RF64、標籤、實際 EAC 樣本及既有 CLI 流程。同版 13.61 的四個壓縮檔逐位元組相等。 |
| `gui` | PASS，56.71 秒 | GUI／CLI 輸出一致；Skia 正常啟動，並通過 femtovg 備援與恢復測試。 |
| `security` | PASS，5.16 秒 | 音訊／標籤入口、來源檔保護及 `gui_logic_tests` 的既有案例通過。 |
| `translations` | PASS，0.94 秒 | 英文原文與繁中／日文翻譯表對應完整。 |
| 更新前後音訊輸出 | PASS，13/13 | 五種壓縮等級與八個代表格式的解碼輸出，完整檔案 SHA-256 逐一相同。 |
| MSVC AddressSanitizer 建置、`security` 與整合重驗 | PASS | 沿用 `asan` preset，`security` 組 11.71 秒通過。調整跨版比較後，整合腳本重驗成功。實際 EAC 樣本在第一輪的 ASan 測試中已通過，重驗沿用該次證據。 |

Windows 測試磁碟區沒有 8.3 短檔名，相關案例依原測試規則略過。此次在 Windows 11 x64 上執行，Windows 10、獨立官方 13.61 安裝版 `MAC.exe`、MSI 安裝升級與解除安裝都沒有另行驗證。

## 判定

**PASS／GO（依賴更新提交）**。Release、必要回歸、一般防禦性檢查及授權核對已完成。依本機安全審查原則，選用的正式 Quick 預檢限制不單獨構成本階段阻塞。本次結果適用於這批相依更新的本機提交；公開版本與安裝包發行不在這次驗收範圍內。
