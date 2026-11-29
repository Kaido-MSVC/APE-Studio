# APE Studio 技術規格 v0.1.0

## 1. 專案定位

開發完整的 Monkey's Audio（APE）音訊編碼、解碼、轉換、驗證及標籤管理工具，提供 GUI 與 CLI 兩種操作方式。

採用官方成熟編解碼核心，不重新實作音訊編解碼演算法。

本專案同時驗證 Slint 在 C++ 桌面應用程式上的可行性，以及相較 Qt Widgets 的發布容量、開發體驗與維護成本。

## 2. 開發環境

| 項目 | 規格 |
|---|---|
| 專案名稱 | APE Studio |
| 初始版本 | 0.1.0 |
| 主要語言 | C++23 |
| GUI 框架 | Slint 1.19.1（固定版本，CMake FetchContent，啟用 Skia 渲染器） |
| 編解碼核心 | Monkey's Audio SDK 13.50（`MAC_1350_SDK.zip`，固定版本） |
| 編譯器 | MSVC 19.52.37029（工具集 14.52） |
| IDE 工具鏈 | Visual Studio Community 2026（18.12.12412.261） |
| 建置系統 | CMake 4.5.0 |
| 建置工具 | Ninja 1.13.2 |
| Rust 工具鏈 | Rust 1.100.1 stable-x86_64-pc-windows-msvc（僅供 Slint FetchContent 建置 Slint C++ 函式庫使用） |
| 目標平台 | Windows 11 x64 |
| 安裝包 | WiX 7.0.1 |
| 發布格式 | Portable ZIP、MSI |
| 自有程式碼授權 | MIT |
| 介面語言 | 繁體中文、英文、日文 |

上表工具版本為 2026-11-29 於開發主機實際查詢的結果（`cl`、`cmake --version`、`ninja --version`、`wix --version`、`rustc --version`）。

注意：PATH 上另有 Strawberry Perl 附帶的 CMake 3.29.2 與 Ninja 1.12.0（`C:\Strawberry\c\bin`），排序在官方版本之後。建置時須確認實際解析到的是 CMake 4.5.0 與 Ninja 1.13.2，必要時在 CMakePresets 中以絕對路徑指定 `CMAKE_MAKE_PROGRAM`。

工具升級時須重新確認版本並更新本表。

### 2.1 建置說明

- Monkey's Audio SDK 未附 CMake 建置檔。SDK 原始碼解壓至 `third_party/MAC_SDK/`，保持官方內容不修改，由專案自行撰寫的 `cmake/MACLib.cmake`（或 `third_party/CMakeLists.txt`）編譯 MACLib 靜態函式庫，供 `ape-core` 連結。
- MACLib 編譯所需的前置處理器定義、原始檔清單及編譯選項，以 SDK 內附的 Visual Studio 專案檔為準，不自行增刪原始檔。
- Slint 透過 `FetchContent` 取得 v1.19.1 原始碼並以 Corrosion 呼叫 Cargo 建置，因此建置主機須有 Rust 工具鏈；執行期不依賴 Rust。
- 建置設定使用 `CMakePresets.json`，沿用 `D:\cmake` 的共用 C++23 設定。

## 3. 開發原則

- 不使用 Qt。
- 不將 Monkey's Audio 核心重構成 Rust。
- Slint 透過 CMake FetchContent 管理，固定正式版本。
- Monkey's Audio SDK 固定版本及來源。
- 採用 Slint 官方標準功能配置。
  - **唯一例外**：Slint `backdrop-blur` 目前只有 Skia 渲染器支援，因此建置時啟用 `SLINT_FEATURE_RENDERER_SKIA=ON`，執行期也必須選用 Skia 渲染器：在建立任何元件前呼叫 `slint::select_backend({ .backend = "winit", .renderer = "skia" })`（等同環境變數 `SLINT_BACKEND=winit-skia`；條件無法滿足時 Slint 會中止程式）。其餘 Slint 功能維持官方預設。
- 不刻意裁減渲染後端或進行極限容量最佳化。
- GUI 與 CLI 共用相同 C++ 核心。
- 優先使用 C++ 標準函式庫及成熟的官方 API。
- 避免不必要的第三方相依套件。
- 避免過度工程化及不必要的防禦性程式碼。

## 4. 程式架構

採用共用核心架構：

- `ape-core`：編碼、解碼、轉換、驗證、標籤及工作管理。
- `ape-gui`：Slint GUI。
- `ape-cli`：命令列工具。
- `tests`：單元測試、整合測試及相容性測試。

GUI 不直接操作底層編解碼器，統一由共用核心提供功能。

GUI 與 CLI 必須保持核心功能一致，不得分別實作編解碼邏輯。

## 5. 核心功能

### 5.1 APE 編碼

完整支援官方 SDK 提供的五種壓縮等級：

- Fast
- Normal
- High
- Extra High
- Insane

預設採用 Normal。

支援官方 SDK 可處理的音訊容器、取樣率、位元深度、浮點 PCM 及聲道配置。

### 5.2 APE 解碼

- APE 無損解碼。
- 原始音訊容器還原。
- 保留官方核心支援的音訊資訊。
- 舊版 APE 格式相容性。
- 損毀檔案偵測與錯誤回報。

### 5.3 音訊轉換

- 官方 SDK 支援的未壓縮音訊格式轉 APE。
- APE 解碼至官方支援的輸出格式。
- APE 重新壓縮及壓縮等級轉換。
- 不必要時不得重新取樣或改變位元深度。
- 不額外引入有損音訊編解碼器。

實際格式支援範圍須以官方 SDK API 與 CLI 功能為準，不自行宣稱未經驗證的格式支援。

### 5.4 驗證功能

- 快速驗證。
- 完整解碼驗證。
- 音訊完整性檢查。
- 批次檔案驗證。
- 驗證結果及錯誤報告。
- 與官方 Monkey's Audio 工具進行交叉驗證。

### 5.5 標籤管理

完整支援官方 SDK 提供的 APEv2 標籤功能：

- 標籤讀取、編輯及刪除。
- 自訂欄位。
- 專輯封面。
- 轉檔時保留標籤。
- Unicode 字元及多國語言。
- 舊版標籤相容性。
- CUE／APL 曲目資訊處理。

以下項目的實作方式**需依 SDK 原始碼確認**，確認前不得對外宣稱支援：

| 項目 | 推測方式（待確認） |
|---|---|
| 專輯封面 | APEv2 二進位欄位（推測為 `Cover Art (Front)` 等欄位，內容為「檔名 + `\0` + 圖片資料」） |
| CUE 曲目資訊 | APEv2 `Cuesheet` 文字欄位 |
| APL | APELink（`.apl` 連結檔，指向 APE 檔及曲目區段） |

### 5.6 音訊資訊

顯示官方 SDK 能取得的資訊：

- 音訊格式。
- 壓縮等級。
- 取樣率。
- 位元深度。
- 聲道數。
- 音訊長度。
- 位元率。
- 原始大小。
- 壓縮後大小。
- 壓縮比例。
- APE 格式版本。
- 標籤資訊。

## 6. GUI 設計

### 6.1 視覺風格

採用現代化 Aero Glass 風格，參考 Windows Vista／Windows 7 的玻璃質感，但保留現代桌面應用程式的排版。

- 毛玻璃效果（分兩層，見下方）。
- 半透明背景及設定面板。
- 柔和漸層。
- 細緻邊框及陰影。
- 適度圓角。
- 清晰的文字及操作層級。
- 不使用過度動畫。
- 不強制統一所有元件的主色。

提供：

- 淺色模式。
- 深色模式。
- 跟隨系統。
- 關閉透明效果。

#### 毛玻璃效果分層

| 層級 | 內容 | 要求 |
|---|---|---|
| 必做 | 視窗內的 Slint `backdrop-blur` | 模糊視窗內容中位於面板下方的部分（背景漸層、圖片等）。需要 Skia 渲染器（見第 3 節例外）。 |
| 選做 | DWM Mica／Acrylic 視窗背景 | 透過 `DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE)` 讓視窗背景呈現桌面材質。需要取得 Slint 視窗的 HWND。 |

選做層規則：

- 取得 HWND 的方式依 Slint C++ API 實測結果決定（原型階段驗證）。
- 必須有備援顯示：API 失敗、HWND 無法取得、Windows 版本不支援、或系統關閉透明效果時，改用不透明漸層背景，畫面仍完整可讀。
- 設定中可單獨關閉 DWM 背景材質；「關閉透明效果」同時關閉兩層。

渲染器需求：`backdrop-blur` 只有 Skia 渲染器支援，其他渲染器會畫出無模糊的矩形。程式啟動時須確認實際使用 Skia，若因故改用其他渲染器，介面須改用不依賴模糊的半透明配色。

不得因透明效果影響文字可讀性及正常操作。

### 6.2 主要介面

包含以下功能區域：

- 編碼。
- 解碼。
- 轉換。
- 驗證。
- 標籤管理。
- 音訊資訊。
- 設定。
- 關於與授權。

主畫面直接顯示目前選擇的操作模式、壓縮等級及輸出位置。

### 6.3 批次處理

- 新增檔案。
- 新增資料夾。
- 拖曳檔案及資料夾。
- 移除選取項目。
- 清空佇列。
- 重複項目處理。
- 個別檔案進度。
- 整體工作進度。
- 成功、失敗及取消狀態。
- 工作取消。
- 完成後開啟輸出資料夾。
- 輸出檔案衝突處理。

檔案與資料夾加入方式：

- 「新增檔案」「新增資料夾」使用 Win32 COM `IFileOpenDialog`（資料夾選取使用 `FOS_PICKFOLDERS`），詳見 6.4。
- 從檔案總管拖入檔案：先確認 Slint 1.19.1 的 `DropArea` 能否在 Windows 上接收檔案總管拖入的檔案並取得路徑（官方文件只寫「在有支援的平台上」可接收其他應用程式的拖放）。若不行，改用 Win32 `IDropTarget`（`RegisterDragDrop` 註冊到 Slint 視窗的 HWND，讀取 `CF_HDROP`）。實際採用方式以原型驗證結果為準。

### 6.4 Windows 整合

- 原生 Windows 檔案選取器：Slint 沒有內建檔案對話方塊，使用 Win32 COM `IFileOpenDialog`（多選使用 `FOS_ALLOWMULTISELECT`，輸出位置使用 `IFileSaveDialog`）。
- 原生資料夾選取器：`IFileOpenDialog` 搭配 `FOS_PICKFOLDERS`。
- 對話方塊的擁有者視窗為 Slint 主視窗的 HWND；在 GUI 執行緒上呼叫，該執行緒須先 `CoInitializeEx(COINIT_APARTMENTTHREADED)`。
- 外部檔案拖放：依 6.3 的驗證結果採用 Slint `DropArea` 或 Win32 `IDropTarget`。
- 記住上次確認的路徑。
- 高 DPI 顯示。
- 視窗大小調整。
- 多螢幕相容性。
- Unicode 路徑及檔名。
- GUI 執行緒不得因編解碼工作阻塞。

## 7. CLI 規格

獨立提供 `ape-studio-cli.exe`。

建議子命令：

- `encode`
- `decode`
- `convert`
- `verify`
- `info`
- `tag`
- `help`
- `version`

CLI 必須支援：

- 單檔及批次處理。
- 指定輸出檔案或資料夾。
- 壓縮等級選擇。
- 驗證模式選擇。
- 覆寫政策。
- 標籤操作。
- 明確的錯誤訊息。
- 一致且可供腳本判斷的結束代碼。
- JSON 格式資訊及結果輸出。
- Ctrl+C 安全取消。

JSON 輸出做法：

- 自行實作一個只負責輸出的簡單 JSON writer（物件、陣列、字串、整數、浮點數、布林、null），放在 `ape-core`，GUI 與 CLI 共用。
- 不引入第三方 JSON 函式庫；CLI 不需要解析 JSON 輸入。
- 字串一律以 UTF-8 輸出，正確跳脫 `"`、`\`、控制字元（`\u00XX`）。
- 浮點數使用 `std::to_chars` 輸出，避免受地區設定影響。
- 若日後需要讀取 JSON（例如設定檔或批次工作描述），再另行評估。

CLI 不應依賴 Slint GUI 函式庫。

實際命令與參數須有完整文件及使用範例。

## 8. 工作管理

- 編解碼工作與 GUI 執行緒分離。
- 支援合理的批次平行處理。
- 避免與官方核心內部多執行緒形成過度競爭：
  - 「批次平行工作數 × 每個工作的 SDK 內部執行緒數」須設總上限，預設不超過邏輯處理器數。
  - 例：16 個邏輯處理器、SDK 每個工作使用 4 個執行緒時，最多同時處理 4 個檔案。
  - 使用者可調整平行工作數，但程式須依總上限自動調整；SDK 執行緒數的設定方式需依 SDK 原始碼確認。
- 依 SDK 能力提供工作取消。
- 取消或失敗時清理未完成的輸出。
- 不得破壞既有來源檔案。
- 預設不得無提示覆寫既有檔案。
- 保持合理的記憶體占用。
- 不重複實作官方 SDK 已提供的功能。

## 9. 測試與驗收

### 功能測試

- 五種壓縮等級。
- 官方支援的音訊格式及位元深度。
- 浮點 PCM。
- 多聲道音訊。
- 大型音訊檔案。
- 舊版 APE 格式。
- 批次編解碼。
- 標籤及封面保留。
- 快速與完整驗證。
- Unicode 路徑。
- 取消工作及輸出衝突。

### 相容性測試

- 官方工具編碼，APE Studio 解碼。
- APE Studio 編碼，官方工具解碼。
- 解碼後 PCM 資料一致性。
- 適用時進行浮點位元資料一致性比對。
- 原始容器資訊還原。
- GUI 與 CLI 結果一致性。

### Slint 實驗驗收

- C++ SDK／CMake 整合。
- GUI 操作及渲染穩定性。
- 毛玻璃效果。
- 原生檔案選取器。
- 冷啟動速度。
- 閒置記憶體占用。
- 完整 Release 發布資料夾容量。
- Portable ZIP 容量。
- MSI 容量。
- 與既有 FLAC Studio 的發布容量進行參考比較。

容量比較須註明不同音訊核心及功能範圍造成的差異。

## 10. 安全與品質

依實際音訊工具的攻擊面進行安全審查：

- 不可信音訊檔案。
- 損毀或異常標籤。
- 路徑及檔案操作。
- 整數溢位及緩衝區安全。
- 多執行緒競態。
- 資源釋放。
- 暫存檔案清理。
- 異常退出及工作取消。
- 第三方函式庫已知漏洞。

避免無實際效益的過度工程化。優先修正具體且可重現的缺失。

## 11. 授權與發布

正式發布前確認：

- Monkey's Audio SDK 的 BSD-3-Clause 授權。
- Slint 適用授權及必要商標標示。
- Slint 渲染後端及其他第三方相依授權。
- MSVC Runtime 及 Windows 元件再散布條件。
- 字體、圖示及其他資源授權。

提供：

- LICENSE
- THIRD_PARTY_NOTICES.txt
- licenses/
- README.md
- CHANGELOG.md
- CLI 使用文件
- SHA256SUMS.txt

發布產物：

- Windows x64 Portable ZIP。
- Windows x64 MSI。
- SHA-256 校驗清單。

MSI 支援正常安裝、升級、解除安裝及安裝失敗回復。

### 11.1 Slint 授權方案

Slint 為多重授權，須在正式發布前選定一種並記錄於 THIRD_PARTY_NOTICES.txt：

| 方案 | 適用條件 | 對本專案的影響 |
|---|---|---|
| Royalty-free License | 桌面應用程式免費使用；須依條款提供 Slint 標示 | 建議採用；自有程式碼可維持 MIT |
| GPLv3 | 整體依 GPLv3 散布 | 與「自有程式碼 MIT」的散布方式衝突，不建議 |
| 商業授權 | 付費 | 個人專案不需要 |

表中各方案的條件為摘要，選定方案時以 Slint 1.19.1 原始碼內附的授權條文為準（`LICENSE.md` 及 `LICENSES/`），授權條文依 `D:\licenses` 規則取用與保存。

「關於」頁面的 Slint 標示需求（Royalty-free License）：

- 在「關於與授權」頁面放置 Slint 官方 `AboutSlint` 元件（`std-widgets.slint`，顯示「Made with Slint」徽章），不自行繪製或修改徽章。
- 標示須清楚可見，並附上 Slint 官方網站連結。
- 授權條款若另有替代標示方式（例如在網站或下載頁面放置徽章），以條款原文為準。

## 12. 專案限制

- 不使用 Qt。
- 不重構官方編解碼核心。
- 不引入不必要的音訊格式核心。
- 不追求極限包體縮減。
- 不犧牲 GUI 外觀及功能換取少量容量改善。
- 不在未完成驗收前正式發布。
- 不在未獲使用者確認前建立 GitHub Release。

最終目標為功能完整、介面美觀、穩定、容易維護的 APE 桌面工具，並建立可供未來 C++＋Slint 專案參考的開發架構。

## 修訂紀錄

### v0.1.0 修訂（2026-11-29）

版本號維持 v0.1.0。

| 節次 | 修訂內容 |
|---|---|
| 2 | Slint 固定為 v1.19.1；Monkey's Audio SDK 固定為 13.50（`MAC_1350_SDK.zip`）。依實際查詢結果寫入 MSVC 19.52.37029、Visual Studio Community 2026 18.12、CMake 4.5.0、Ninja 1.13.2、WiX 7.0.1、Rust 1.100.1；註明 PATH 上另有 Strawberry 的 CMake 3.29.2／Ninja 1.12.0。 |
| 2.1（新增） | 建置說明：SDK 原始碼放在 `third_party/MAC_SDK/`，由自行撰寫的 CMake 編譯 MACLib 靜態函式庫；Slint 經 FetchContent 建置需要 Rust 工具鏈。 |
| 3 | 明確啟用 `SLINT_FEATURE_RENDERER_SKIA`，執行期以 `slint::select_backend` 選用 Skia；註明這是「官方標準配置」原則的唯一例外。 |
| 5.5 | 封面、CUE、APL 的實作方式標註為「需依 SDK 原始碼確認」（推測為 APEv2 二進位欄位、`Cuesheet` 欄位、APELink）。 |
| 6.1 | 毛玻璃效果拆成兩層：必做 Slint `backdrop-blur`；選做 DWM Mica／Acrylic（需 HWND、必須有備援顯示、可在設定中關閉）。補充 Skia 渲染器需求。 |
| 6.3 | 新增檔案／資料夾改用 `IFileOpenDialog`；外部拖放先驗證 Slint `DropArea`，不行則改用 `IDropTarget`。 |
| 6.4 | Slint 沒有原生檔案對話方塊，改用 Win32 COM `IFileOpenDialog`／`IFileSaveDialog`，並註明 COM 初始化與擁有者視窗。 |
| 7 | JSON 輸出改為自行實作只負責輸出的簡單 JSON writer，不引入第三方函式庫。 |
| 8 | 新增「批次平行數 × SDK 內部執行緒數」總上限，預設不超過邏輯處理器數。 |
| 11.1（新增） | Slint 授權方案選擇（建議 Royalty-free License），以及「關於」頁面以 `AboutSlint` 元件顯示 Slint 標示的需求。 |