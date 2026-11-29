# APE Studio

Monkey's Audio（APE）編碼、解碼、驗證及標籤管理工具，提供 GUI（Slint）與 CLI。開發中，尚未發布。

技術規格見 [`APE Studio 技術規格.md`](APE%20Studio%20技術規格.md)。

## 建置需求

| 工具 | 版本 | 用途 |
|---|---|---|
| Visual Studio Community 2026（MSVC 工具集 14.52） | 18.12 / MSVC 19.52.37029 | C++23 編譯器 |
| CMake | 4.5.0 | 建置系統 |
| Ninja | 1.13.2 | 建置工具 |
| Rust（stable-x86_64-pc-windows-msvc） | 1.100.1 | 建置 Slint C++ 函式庫（僅 GUI；執行期不需要） |
| LLVM clang | 23.1.4 | Skia 建置相依（Slint 的 CMake 以 `find_program(clang)` 尋找並傳給 Cargo；僅 GUI） |
| WiX Toolset | 7.0.1 | 建置 MSI（僅封裝時） |

以上為 2026-11-29 開發主機實際使用的版本。只建置 CLI（`release-cli` preset）時不需要 Rust 與 LLVM。

注意：若 PATH 上有其他 CMake／Ninja（例如 Strawberry Perl 附帶的版本），須確認實際解析到的是上表版本。

## 建置

```cmd
build.cmd            rem 預設 release（GUI + CLI）
build.cmd debug
build.cmd release-cli
```

產物輸出到 `out\build\<preset>\bin\`。CLI 用法見 [`docs/cli.md`](docs/cli.md)。

## 測試

```cmd
cd out\build\release
ctest --output-on-failure
```

- 需要 PowerShell 7（`pwsh`）。測試資料由 `wavtool` 產生，輸出在 `out\build\release\test-work\`。
- 交叉驗證使用官方發布版 Monkey's Audio 13.50 的 `MAC.exe`，預設路徑 `D:\Program Files\Monkey's Audio x64\MAC.exe`，可用 CMake 快取變數 `APE_STUDIO_OFFICIAL_MAC` 變更。測試會先確認版本為 13.50 且數位簽章有效；不符或找不到時，改用 SDK 原始碼編出的 `MAC.exe`（備援），並在結果中註明。
- 測試只讀取官方安裝資料夾，不在其中寫入任何檔案。
- 標籤轉換（ID3v2／LIST INFO → APEv2）另用一個 EAC 抓取的實際 WAV 測試，路徑由 CMake 快取變數 `APE_STUDIO_EAC_SAMPLE` 指定。測試只讀取並複製該檔案，找不到時略過這組測試並註明。

CTest 共有三組：

| 名稱 | 內容 |
|---|---|
| `integration` | CLI 主要流程、官方 MAC.exe 交叉驗證、標籤、encode 的標籤轉換（含損毀的 ID3v2）、安全測試、多語系 |
| `gui` | GUI 與 CLI 輸出逐位元組一致、渲染器備援（預檢失敗、啟動中途失敗、重新嘗試 Skia、版本變更）。需要互動式桌面，會短暫開啟 GUI 視窗 |
| `translations` | GUI 與 CLI 用到的每個原文都有繁體中文與日文翻譯 |

GUI 測試以 `ape-studio.exe --self-test` 執行，並以環境變數 `APE_STUDIO_DATA_DIR` 指定獨立的資料夾，不會動到使用者的設定。疑難排解用的環境變數：

- `APE_STUDIO_TEST_RENDER_FAIL=preflight`：模擬 D3D12 預檢失敗。
- `APE_STUDIO_TEST_RENDER_FAIL=startup`：模擬 Skia 啟動中途失敗（程序立即結束，下次啟動自動改用 femtovg）。
- `APE_GUI_KEEP_OPEN=1`：自我測試結束後不關閉視窗（截圖用）。

GUI 也接受 `--renderer=skia|femtovg`、`--lang`、`--theme light|dark|system`、`--transparency glass|mica|off`、`--page queue|tags|info|settings|about`。

## 翻譯

翻譯表在 `lang/<語言>/LC_MESSAGES/ape-studio.po`（原文為英文），GUI 與 CLI 共用。新增或修改介面文字後，執行下列指令可列出缺少的翻譯，並產生包含所有原文的範本：

```cmd
pwsh -File tests\check-translations.ps1 -Root . -WritePot ape-studio.pot
```

## 授權

自有程式碼採用 MIT 授權。第三方元件授權於正式發布前整理至 `THIRD_PARTY_NOTICES.txt` 與 `licenses/`。
