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

## 授權

自有程式碼採用 MIT 授權。第三方元件授權於正式發布前整理至 `THIRD_PARTY_NOTICES.txt` 與 `licenses/`。
