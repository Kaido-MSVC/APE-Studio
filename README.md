# APE Studio

Monkey's Audio（APE）編碼、解碼、驗證及標籤管理工具，提供 GUI（Slint）與 CLI。最新正式版 **1.0.0**（2026-12-14），下載：[GitHub Releases](https://github.com/Kaido-MSVC/APE-Studio/releases/tag/v1.0.0)。

技術規格見 [`APE Studio 技術規格.md`](APE%20Studio%20技術規格.md)，變更紀錄見 [`CHANGELOG.md`](CHANGELOG.md)。

## 安裝與使用

正式支援 **Windows 11 x64**（實測 Windows 11 組建 26200、NTFS）。Windows 10 未經驗收，不列入正式支援；32 位元 Windows 不支援（MSI 會拒絕安裝），ARM64 Windows 未驗證。兩種版本的程式檔案逐位元組相同，都已附上需要的 Microsoft Visual C++ Runtime，不需另外安裝。

- **Portable ZIP**（`APE-Studio-<版本>-win-x64.zip`）：解壓縮到任意資料夾，執行 `ape-studio.exe`（GUI）或 `ape-studio-cli.exe`（命令列）。設定儲存在 `%APPDATA%\APE Studio`。
- **MSI**（`APE-Studio-<版本>-win-x64.msi`）：英文安裝精靈（應用程式本身支援繁體中文、English、日本語）。0.1.x 的繁中、英文、日文 MSI 安裝都可直接以此 MSI 升級。預設安裝到 `C:\Program Files\APE Studio`（可自訂，但不能是磁碟根目錄或 Windows 資料夾），可選擇開始功能表與桌面捷徑。安裝新版本時會原地升級並沿用原本的位置；不允許降版。解除安裝請用「設定 > 應用程式」，使用者設定會保留。
- 下載後可用 `SHA256SUMS.txt` 核對檔案：`Get-FileHash <檔案> -Algorithm SHA256`。
- 安裝檔與執行檔未經數位簽章，執行時 Windows 可能顯示發行者不明的提示。

操作方式見 [CLI 使用說明](docs/cli.md)及 [GUI 使用說明](docs/manual-acceptance.md#gui-操作方式)。

目前原始碼的 GUI 與 CLI 共用資料夾掃描及格式政策，均支援以 `.ape`、`.mac`、`.apl` 進行讀取操作。GUI 標籤及資訊對話方塊會列出這三類檔案。格式邊界與本機驗收結果見 [P2 驗收紀錄](docs/p2-format-compatibility-verification.md)及 [P3 驗收紀錄](docs/p3-gui-cli-verification.md)。

P2 補驗了原廠 3.98、更多 PCM 子型、超過 4 GiB 的 RF64／W64、Windows 長路徑與直接 UNC 輸入。 [P2 相容性矩陣](docs/p2-format-compatibility-verification.md)

## 建置需求

| 工具 | 版本 | 用途 |
|---|---|---|
| Visual Studio Community 2026（MSVC 工具集 14.52） | 18.13 / MSVC 19.52.37032 | C++23 編譯器 |
| CMake | 4.5.1（最低 4.5） | 建置系統 |
| Ninja | 1.13.2 | 建置工具 |
| Rust（stable-x86_64-pc-windows-msvc） | 1.100.1 | 建置 Slint C++ 函式庫（僅 GUI；執行期不需要） |
| LLVM clang | 23.1.4 | Skia 建置相依（Slint 的 CMake 以 `find_program(clang)` 尋找並傳給 Cargo；僅 GUI） |
| WiX Toolset | 7.0.1 | 建置 MSI（僅封裝時） |

以上為 2026-12-13 開發主機的工具版本。GUI 的 Rust 相依套件由 [`third_party/slint/Cargo.lock`](third_party/slint/Cargo.lock) 鎖定。只建置 CLI（`release-cli` preset）時不需要 Rust 與 LLVM。

注意：若 PATH 上有其他 CMake／Ninja（例如 Strawberry Perl 附帶的版本），須確認實際解析到的是上表版本。

## 建置

```cmd
build.cmd            rem 預設 release（GUI + CLI）
build.cmd debug
build.cmd release-cli
```

產物輸出到 `out\build\<preset>\bin\`。CLI 用法見 [`docs/cli.md`](docs/cli.md)。

## 測試

```powershell
pwsh -NoProfile -File tests/p1-tests.ps1 -FetchLegacy
ctest --test-dir out/build/release --output-on-failure
```

- 需要 PowerShell 7（`pwsh`）。首次測試以 `-FetchLegacy` 取得兩個歷史 APE 樣本。腳本驗證固定的 SHA-256 並存入 `out/p1-fixtures`，之後執行 CTest 可離線使用。其他測試資料由腳本或 `wavtool` 產生，輸出在對應建置目錄的 `test-work`。
- 交叉驗證使用官方發布版 Monkey's Audio 的 `MAC.exe`，預設路徑 `D:\Program Files\Monkey's Audio x64\MAC.exe`，可用 CMake 快取變數 `APE_STUDIO_OFFICIAL_MAC` 變更。測試接受數位簽章有效的 13.61 或相容性基準 13.50。跨版驗證檢查雙向解碼與原檔一致，整個 APE 檔的逐位元組比對則使用同版工具。找不到符合條件的版本時，改用 SDK 13.61 原始碼編出的 `MAC.exe`（備援），並在結果中註明。
- 測試只讀取官方安裝資料夾，不在其中寫入任何檔案。
- 標籤轉換（ID3v2／LIST INFO → APEv2）另用一個 EAC 抓取的實際 WAV 測試，路徑由 CMake 快取變數 `APE_STUDIO_EAC_SAMPLE` 指定。測試只讀取並複製該檔案，找不到時略過這組測試並註明。

含 GUI 的 Release 建置有七組 CTest。

| 名稱 | 內容 |
|---|---|
| `integration` | CLI 主要流程、官方 MAC.exe 交叉驗證、標籤、encode 的標籤轉換（含損毀的 ID3v2）、安全測試、多語系 |
| `security` | 0.1.1 安全修正的回歸測試（`tests\security-tests.ps1`）：來源檔保護、CLI tag 取消、APL／seek table／PNG 惡意測試檔、標籤寫入限制、GUI 的資料處理（`gui_logic_tests`） |
| `gui` | GUI 與 CLI 輸出逐位元組一致、渲染器備援（預檢失敗、啟動中途失敗、重新嘗試 Skia、版本變更）。需要互動式桌面，會短暫開啟 GUI 視窗 |
| `p0_data_preservation` | 批次輸出碰撞、標籤交易、原檔與暫存清理 |
| `p1_core_features` | 代表容器、歷史 APE、APEv1 遷移、APL 片段、來源保全與 GUI／CLI 一致性 |
| `p2_format_compatibility` | 3.98、容器與 PCM 邊界、標籤與 APL、Windows 路徑、CLI 與 GUI 批次相容性 |
| `p3_gui_cli` | 五種壓縮等級、CLI 參數與輸出通道、明確指定來源的檔頭辨識、受限子資料夾及 GUI／CLI 結果對照 |
| `translations` | GUI 與 CLI 用到的每個原文都有繁體中文與日文翻譯 |

GUI 測試以 `ape-studio.exe --self-test` 執行，並以環境變數 `APE_STUDIO_DATA_DIR` 指定獨立的資料夾，不會動到使用者的設定。疑難排解用的環境變數：

- `APE_STUDIO_TEST_RENDER_FAIL=preflight`：模擬 D3D12 預檢失敗。
- `APE_STUDIO_TEST_RENDER_FAIL=startup`：模擬 Skia 啟動中途失敗（程序立即結束，下次啟動自動改用 femtovg）。
- `APE_GUI_KEEP_OPEN=1`：自我測試結束後不關閉視窗（截圖用）。
- `APE_STUDIO_TEST_COVER_SCALER_FAIL=1`：封面預覽的縮圖步驟一律失敗（確認需要縮圖的封面改顯示預設圖）。

GUI 也接受 `--renderer=skia|femtovg`、`--lang`、`--theme light|dark|system`、`--transparency glass|mica|off`、`--page queue|tags|info|settings|about`、`--open <APE 或 APL 檔>`（在標籤頁開啟）。標籤頁人工驗收用的測試檔可用 `pwsh -File tests\make-gui-acceptance.ps1` 產生（輸出在 `out\gui-acceptance\`）。

## 翻譯

翻譯表在 `lang/<語言>/LC_MESSAGES/ape-studio.po`（原文為英文），GUI 與 CLI 共用。新增或修改介面文字後，執行下列指令可列出缺少的翻譯，並產生包含所有原文的範本：

```cmd
pwsh -File tests\check-translations.ps1 -Root . -WritePot ape-studio.pot
```

## 封裝

```cmd
build.cmd release
pwsh -File tools\package\package.ps1
```

產物在 `dist\`：Portable ZIP、英文 MSI、`SHA256SUMS.txt`。腳本會檢查 EXE 版本資源與 CMake 版本一致、以 `dumpbin /dependents` 決定要附的 VC++ Runtime DLL、產生授權文件（`tools\package\collect-licenses.ps1`）、執行 ICE 驗證，並核對 MSI 與 ZIP 內每個檔案的 SHA-256。

- MSI 原始檔在 `installer\`（WiX 7.0.1 + WixToolset.UI.wixext 7.0.1）。
- MSI 安裝測試：`pwsh -File tools\package\msi-test.ps1`（需系統管理員權限，會實際安裝與解除安裝）。以 `dist\previous\0.1.0\`、`dist\previous\0.1.1\` 的六個正式歷史 MSI 為舊版、`dist\` 的 MSI 為新版；測試前須先以 `pwsh -File tools\package\package.ps1 -RollbackTest -Out dist\upgrade-test\rollback` 產生故障回復測試用的 MSI（不可發布）。步驟與結果見 [P5 封裝與安裝驗收](docs/p5-packaging-verification.md)。
- AddressSanitizer：`asan` preset（只建置 CLI 與測試），在 VS 開發環境執行 `pwsh -File tests\security-tests.ps1 -BinDir out\build\asan\bin -RefDir out\build\asan\reference -WorkDir out\build\asan\test-work -MaliciousOnly -Asan`，只跑惡意測試檔。
- 容量比較：[`docs/size-report.md`](docs/size-report.md)；裁減建置（只量容量，不發布）：`pwsh -File tools\build-size-trim.ps1`。
- 應用程式圖示由 `tools\icon\make-icon.py` 產生（自行繪製，只用 Python 標準函式庫）。

## 授權

自有程式碼採用 MIT 授權（[`LICENSE`](LICENSE)）。第三方元件（Monkey's Audio SDK、Slint、Skia、Rust 套件、Microsoft Visual C++ Runtime 等）不屬於 MIT 授權範圍，各自適用其原始授權，見發布檔內的 `THIRD_PARTY_NOTICES.txt` 與 `licenses/`。
