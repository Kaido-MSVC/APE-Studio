# APE Studio 技術規格 v1.0.0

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
| GUI 框架 | Slint 1.19.1（固定版本，CMake FetchContent，啟用 Skia 渲染器，保留預設的 femtovg 作為備援） |
| 編解碼核心 | Monkey's Audio SDK 13.61（`MAC_1361_SDK.zip`，固定版本） |
| 編譯器 | MSVC 19.52.37032（工具集 14.52） |
| IDE 工具鏈 | Visual Studio Community 2026（18.13.12503.80） |
| 建置系統 | CMake 4.5.1（最低 4.5） |
| 建置工具 | Ninja 1.13.2 |
| Rust 工具鏈 | Rust 1.100.1 stable-x86_64-pc-windows-msvc（僅供 Slint FetchContent 建置 Slint C++ 函式庫使用） |
| LLVM clang | 23.1.4（`C:\Program Files\LLVM`；Skia 建置相依，僅建置期使用） |
| VC++ Runtime | MSVC 14.52.37025 可再散布檔（`VC\Redist\MSVC\14.52.37025\x64\Microsoft.VC145.CRT`） |
| 目標平台 | Windows 11 x64 |
| 安裝包 | WiX 7.0.1 |
| 發布格式 | Portable ZIP、MSI |
| 自有程式碼授權 | MIT |
| 介面語言 | 繁體中文、英文、日文 |

上表工具版本為 2026-12-13 於開發主機實際查詢的結果（`cl`、`cmake --version`、`ninja --version`、`wix --version`、`rustc --version`、`clang --version`，以及 VS 安裝目錄下 `VC\Redist\MSVC` 的實際資料夾名稱）。

若 PATH 同時包含其他來源的 CMake 與 Ninja，建置時請確認解析到本節列出的版本。必要時可在 CMakePresets 中以絕對路徑指定 `CMAKE_MAKE_PROGRAM`。

工具升級時須重新確認版本並更新本表。

### 2.1 建置說明

- Monkey's Audio SDK 根目錄附有 `CMakeLists.txt`，但它是 GCC／MinGW 取向（`-municode`、`-Wl,...` 等選項），MSVC 不適用。SDK 原始碼解壓至 `third_party/MAC_SDK/`，保持官方內容不修改，由專案自行撰寫的 `third_party/CMakeLists.txt` 編譯 MACLib 靜態函式庫，供 `ape-core` 連結。
- MACLib 編譯所需的前置處理器定義、原始檔清單及編譯選項，以 SDK 內附的 VS2022 專案檔為準，不自行增刪原始檔。
- Slint 透過 `FetchContent` 取得 v1.19.1 原始碼。CMake 套用 `third_party/slint/Cargo.lock` 後，以 Corrosion 呼叫 Cargo 並以 `--locked` 建置。建置主機須有 Rust 工具鏈，執行期不需要 Rust。
- Skia 建置需要 LLVM clang：Slint 的 CMake 以 `find_program(clang)` 尋找 clang，並以 `CLANGCC`／`CLANGCXX` 傳給 Cargo（原型建置時實際解析到 `C:\Program Files\LLVM\bin\clang.exe` 23.1.4）。README 的建置需求須列出此項，版本以實際查詢結果為準。
- 建置設定使用 `CMakePresets.json`，沿用 `D:\cmake` 的共用 C++23 設定。

### 2.2 C++ Runtime 連結方式

| 目標 | 連結方式 | 說明 |
|---|---|---|
| `ape-studio.exe`（GUI） | `/MD`（動態 CRT） | `slint_cpp.dll` 本身以動態 CRT 建置，GUI 須一致。所需 VC++ Runtime DLL 隨程式散布（見 11.2），不需另外安裝 VC_redist。 |
| `ape-studio-cli.exe`（CLI） | `/MT`（靜態 CRT） | 單一執行檔即可執行，不依賴 VC++ Runtime DLL。 |

- 以 CMake 的 `MSVC_RUNTIME_LIBRARY` 目標屬性分別設定，不使用全域編譯旗標。
- `ape-core` 與 MACLib 同時被 GUI 與 CLI 連結，須建置兩種變體（例如 `ape-core`／`ape-core-static`、`MACLib`／`MACLib-static`），兩者原始檔與定義相同，只差 runtime 設定，不得混用。
- 測試工具沿用 `/MD` 即可。
- UCRT（`api-ms-win-crt-*.dll`）為 Windows 10 以上系統內建元件，不隨程式散布。

## 3. 開發原則

- 不使用 Qt。
- 不將 Monkey's Audio 核心重構成 Rust。
- Slint 透過 CMake FetchContent 管理，固定正式版本。
- Monkey's Audio SDK 固定版本及來源。
- 採用 Slint 官方標準功能配置。
  - **唯一例外**：Slint `backdrop-blur` 目前只有 Skia 渲染器支援，因此建置時啟用 `SLINT_FEATURE_RENDERER_SKIA=ON`，執行期優先選用 Skia 渲染器：在建立任何元件前呼叫 `slint::select_backend({ .backend = "winit", .renderer = "skia" })`（等同環境變數 `SLINT_BACKEND=winit-skia`；條件無法滿足時 Slint 會中止程式）。Skia 無法使用時改用 femtovg，見 6.1.2。其餘 Slint 功能維持官方預設。
  - 0.1.0 不裁減任何 Slint 預設功能（interpreter、testing、system-tray、software 渲染器、femtovg 等維持官方預設值）。femtovg 明確保留作為備援渲染器。
- 不刻意裁減渲染後端或進行極限容量最佳化。
- 另做一次「裁減建置」僅供量測容量：關閉 0.1.0 執行期用不到的 Slint 功能（`SLINT_FEATURE_INTERPRETER`、`SLINT_FEATURE_TESTING`、`SLINT_FEATURE_SYSTEM_TRAY`、`SLINT_FEATURE_RENDERER_SOFTWARE`，另量一組再關閉 `SLINT_FEATURE_RENDERER_FEMTOVG`），以獨立的 CMake preset 與建置目錄進行，只記錄 `slint_cpp.dll`、Release 資料夾與 ZIP 大小，結果寫入容量比較報告（見第 9 節），不發布、不併入正式建置設定。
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

WAV／AIFF 內的 ID3v2 與 LIST INFO 預設轉成 APEv2 標籤（5.5.5）。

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
- CUE／APL 曲目資訊處理（範圍見 5.5.1）。

#### 5.5.1 0.1.0 實作範圍（已依 SDK 13.50 原始碼確認，2026-11-29）

| 項目 | 0.1.0 範圍 | SDK 依據 |
|---|---|---|
| APEv2 標籤 | 讀取、新增／修改、刪除欄位、清除全部；自訂欄位；多值欄位；Unicode（UTF-8） | MACLib `CAPETag`。名稱限 ASCII 0x20–0x7E；最多 65,536 個欄位、欄位總計 256 MB |
| 舊版標籤 | 讀取 APEv1（依系統 ANSI 字碼頁）與 ID3v1；存檔一律寫成 APEv2.0 | `CAPETag::Analyze` |
| 專輯封面 | 讀寫 `Cover Art (front)`（SDK 標準欄位）；`Cover Art (back)` 等其他名稱標註為「業界慣例」，同樣以二進位欄位讀寫；可匯出圖片 | 內容為「副檔名 + `\0` + 圖片資料」；舊檔第一段可能是檔名，讀取時取最後一個點之後的部分 |
| CUE | 以 `Cuesheet` 文字欄位讀寫（foobar2000／EAC 慣例，SDK 無專屬支援）；可匯入、匯出 `.cue` 檔；不解析 CUE 內容 | 一般文字欄位 |
| APL | 只做讀取（解碼、驗證、資訊、標籤），交給 SDK 前先經 ape-core 安全檢查（見 5.5.3）。標籤寫入一律拒絕（`apl_read_only`；0.1.1 起實際強制，0.1.0 的實作仍允許寫入） | MACLib `CAPELink` |
| 由 CUE 產生 APL | **延到 0.2.0**（MACLib 不提供，官方實作在 MFC GUI 的 `APLHelper`，需自行實作；0.2.0 以 UTF-8 寫入 `Image File=`） | — |
| WAV／AIFF 內 ID3v2、LIST INFO 轉 APE 標籤 | **0.1.0 實作**（第五次修訂拉回）：ape-core 自行實作 ID3v2.3／2.4 解析器，見 5.5.5 | MACLib 不提供；官方實作在 MFC GUI 的 `CID3v2Tag`，**不移植** |

轉檔時標籤的處理：

- APE → APE（convert）：APE 標籤與 ID3v1 原樣保留（SDK 行為）。
- WAV／AIFF → APE（encode）：預設把 ID3v2（沒有時用 LIST INFO）轉成 APEv2 標籤附加在檔尾（5.5.5），`--no-import-tags` 與 GUI 設定可關閉。WAV 內的 `LIST`、`id3 ` 等區塊照樣存在 APE 內，解碼時逐位元組還原。
- APE → WAV（decode）：APE 標籤不寫入 WAV。

#### 5.5.2 標籤寫入規則

- 直接修改原檔（與官方工具相同：截去檔尾舊標籤後寫入新標籤，音訊資料不變）。
- 存檔後欄位順序依 SDK 規則排列（`CAPETag::Save` 依欄位大小重新排序），與官方 MAC.exe 相同；畫面顯示順序不受影響（GUI 標籤頁固定把 Title、Artist、Album、Album Artist、Year、Track、Genre、Disc、Composer、Conductor、Comment、Publisher、Copyright、ISRC 排在前面，其他依名稱排序）。不另外實作標籤寫入流程（2026-11-30 使用者決定）。沒有編輯時不寫檔。
- GUI 的唯讀提示依檔案類型只顯示適用的原因：APL 為「APL 連結檔只能讀取」，3.98 以前的 APE 為「沒有記錄音訊資料的結尾位置」。
- 寫入前先檢查：檔案唯讀屬性、檔案是否被其他程式鎖住（以獨占寫入方式試開）。有問題直接回報錯誤，不嘗試修改。
- 寫入前把原有標籤區（含 ID3v1）保留在記憶體；寫入失敗時嘗試寫回原標籤。
- 預設移除 ID3v1（SDK 存檔時會一併移除，ID3v1 的內容已在讀取時併入 APEv2 欄位）。原檔有 ID3v1 且被移除時，文字輸出須明確提示，JSON 以 `id3v1_removed: true` 表示。
- `--keep-id3v1`：寫入 APEv2 後把原本的 ID3v1（128 位元組）原樣附加回檔尾。
- 唯讀欄位（`TAG_FIELD_FLAG_READ_ONLY`）預設不得修改，回報錯誤。
- 標籤範圍檢查（實作時依 SDK 原始碼發現）：SDK 的 `CAPETag::Remove` 依 footer 宣告的大小直接截斷檔案，沒有檢查是否截到音訊；宣告大小超出檔案時，`Seek` 失敗後會無限迴圈。因此 ape-core 寫入前依 `Remove` 的迴圈規則模擬截斷位置，並與 APE 描述區塊算出的音訊結尾比較；超出檔案或與音訊重疊時回報 `tag_overlaps_audio`，不呼叫 SDK。同一檢查也套用到 decode、convert（SDK 會依錯誤的標籤大小輸出錯誤的尾端資料或標籤）與 verify（判定為損毀，結束代碼 3）。
- 只有能可靠取得音訊結尾的檔案才寫入標籤（0.1.1）：3.98 以後的 APE 由描述區塊計算音訊結尾（ape-core 自行解析，與 SDK `APE_INFO_FILE_INFO` 相同的公式）；3.98 以前沒有描述區塊的 APE 一律拒絕寫入（`tag_legacy_format`），不交給 SDK；APL 依 5.5.1 唯讀（`apl_read_only`）。這兩種檔案仍可讀取與匯出，GUI 標籤頁顯示「只能檢視」。
- 欄位結構損毀（例如欄位大小異常）時，讀取回報 `corrupt` 並列出可讀的欄位；`tag set` 拒絕寫入（`corrupt_tag`），`tag clear` 可清除。
- GUI 儲存時只送出實際變更的欄位（0.1.1）：沒有編輯過的欄位不寫入，保留檔案中的原始值（含分號、前後空白、NUL 分隔的多值與空值）；改名但值未變時沿用原始值；標籤損毀需整個重寫時，未編輯的欄位以原始值寫回。背景匯入（封面、CUE）與儲存只套用到發起時的文件，儲存中不換檔。
- ID3v1 併入規則：同時有 APE 標籤與 ID3v1 時，只採用 APE 標籤內實際存在的欄位（不讓 SDK 由 ID3v1 帶入的欄位混入）；只有 ID3v1 時轉為 APEv2，略過 SDK 為空白 ID3v1 填入的 `Genre=Undefined`、`Track=0`。

#### 5.5.3 APL 安全檢查

SDK 13.50 的 `CAPELink::ParseData` 把 `Image File=` 一行複製到 `char[MAX_PATH + 1]` 時沒有檢查長度（最多讀入 4096 位元組），後續 `wcscpy_s` 遇到過長路徑也會使程式中止。因此任何 `.apl` 檔交給 SDK 前，ape-core 先依相同規則自行解析並檢查：

- **檢查範圍與 SDK 一致**（0.1.1）：哪些檔案是 APL，依 SDK `CreateIAPEDecompress` 的規則判斷（從整個路徑字串最後一個「.」起比對 `.apl`，例如檔名就是 `.apl` 也算）；另外前 4096 位元組含 `[Monkey's Audio Image Link File]` 的檔案也一律檢查。
- **檢查的路徑就是 SDK 開啟的路徑**（0.1.1）：`Image File=` 必須是有效的 UTF-8（拒絕過長編碼與代理字元）且只含 BMP 字元；之後的判斷一律使用與 SDK `GetUTFNFromUTF8` 逐位元相同的解碼結果，組合後的路徑即 SDK 實際開啟的映像檔。
- `Image File=` 一行不得超過 259 位元組；`.apl` 檔本身的路徑、以及組合後的映像檔路徑都不得超過 259 個字元。
- **只限 APL 檔內 `Image File=` 的值**：以 `\\` 或 `//` 開頭（UNC、`\\?\`、`\\.\` 裝置路徑）或 `\??\`（NT 物件路徑，0.1.1）一律拒絕，避免不可信的 APL 讓程式連線到網路位置。
- 一般輸入路徑（使用者直接指定的檔案或資料夾，包括 `.apl` 檔本身的位置）仍支援 UNC；`Image File=` 為相對檔名時，相對於 `.apl` 所在資料夾解析，該資料夾是 UNC 也可以。
- 不符合時回報錯誤 `invalid_apl`，不呼叫 SDK。
- **seek table**（0.1.1）：SDK 13.50 依 seek table 的長度配置陣列，卻以音框數作為索引上限（堆積越界讀取，見 `docs/sdk-issues.md` 第 5 項）。所有開啟 SDK 解碼器的入口（資訊、解碼、轉換、驗證、標籤）都先由 ape-core 依 SDK 的規則解析檔頭（APL 檢查其映像檔），項目數為負或少於音框數時回報 `invalid_seek_table`，verify 判定為損毀。

#### 5.5.4 CUE 匯入與匯出的編碼

- 匯入：有 UTF-8 BOM 或內容是有效 UTF-8 時視為 UTF-8；有 UTF-16 BOM 時依 BOM 解讀；其他情況使用系統 ANSI 字碼頁。可用 `--cue-encoding utf8|ansi|<字碼頁編號>` 手動指定。存入 `Cuesheet` 欄位時一律轉成 UTF-8（APEv2 規定）。
- 匯出：一律 UTF-8（含 BOM）。

#### 5.5.5 encode 時的標籤轉換（ID3v2、LIST INFO → APEv2）

驗收時發現：EAC 等程式抓出的 WAV 把中繼資料放在 `data` 之後的 `LIST INFO` 與 `id3 ` 區塊，SDK 編碼時只把這些區塊原樣存進 APE，不產生 APE 標籤，標籤頁與播放器都看不到。因此 0.1.0 加入轉換：

- **來源與優先順序**：掃描 RIFF／RF64（little-endian）與 AIFF／AIFC（big-endian）的區塊。有 ID3v2（`id3 ` 或 `ID3 ` 區塊）時以 ID3v2 為準；沒有 ID3v2、ID3v2 損毀或沒有可轉換的欄位時，才用 WAV 的 `LIST INFO`。W64、SND、CAF 不轉換。
- **ID3v2 解析器**：ape-core 自行實作（`id3v2.cpp`），不使用 SDK，也不移植官方 MFC 程式碼。支援 v2.3 與 v2.4；四種文字編碼（ISO-8859-1、有 BOM 的 UTF-16、UTF-16BE、UTF-8）；以 NUL 分隔的多值欄位；unsynchronisation（v2.3 為整個標籤、v2.4 為每個 frame 或標頭旗標）；extended header（只略過，不使用其內容）；v2.4 的 grouping 與 data length indicator。不支援 v2.2、壓縮或加密的 frame（略過並說明）。v2.4 frame 大小的最高位元為 1 時依一般整數解讀（相容舊版 iTunes）。
- **對應規則**：

  | ID3v2 | APEv2 |
  |---|---|
  | `TIT2` | Title |
  | `TPE1` | Artist |
  | `TPE2` | Album Artist |
  | `TALB` | Album |
  | `TRCK` | Track |
  | `TDRC`／`TYER`／`TORY` | Year（依此順序取第一個存在的） |
  | `TCON` | Genre（`(13)`、`13` 轉成 ID3v1 genre 名稱，`(RX)`→Remix、`(CR)`→Cover） |
  | `TPUB` | Publisher |
  | `TSRC` | ISRC |
  | `COMM` | Comment（只轉沒有說明的 COMM；有說明的多半是程式自用資料，例如 `iTunNORM`，略過並說明） |
  | `TXXX` | 與說明同名的自訂欄位（名稱不符合 APEv2 規則，或與上列標準欄位同名時略過並說明） |
  | `APIC` 類型 3 | Cover Art (front) |
  | `APIC` 類型 4 | Cover Art (back) |

  其他 APIC 類型、同類型的第二張圖、只連結外部檔案的 APIC、無法辨識格式的圖片都略過並在報告中說明；圖片格式依內容判斷，判斷不出時才用 MIME。其他沒有對應的 frame 列出 ID 供參考。同名 frame 重複時合併為多值。
- **LIST INFO**：`INAM`→Title、`IART`→Artist、`IPRD`→Album、`ITRK`／`IPRT`→Track、`ICRD`→Year、`IGNR`→Genre、`ICMT`→Comment、`ICOP`→Copyright。整個區塊一起依 5.5.4 的規則判斷編碼（有效 UTF-8 視為 UTF-8，否則系統 ANSI 字碼頁），報告中說明實際使用的編碼。已經在寫入時損壞的字元（例如 EAC 以 ANSI 寫入的 `é`、`‐` 變成 `?`）無法還原，這也是以 ID3v2 為準的原因。
- **開關**：encode 預設轉換；CLI `--no-import-tags`、GUI 設定頁「編碼時把 ID3v2／LIST INFO 轉成 APE 標籤」可關閉。WAV 內原本的區塊不論是否轉換都照樣保留，解碼後逐位元組還原。
- **寫入時機**：SDK 把音訊寫完暫存檔後、改名為正式檔名之前附加 APEv2 標籤；寫入失敗時整個 encode 失敗（`tag_write`），不留下半成品。來源檔只讀取。
- **安全（不可信輸入）**：
  - 所有長度都先與實際可用的範圍比對再讀取：RIFF／AIFF 區塊大小不得超出檔案（RF64 依 `ds64` 取得 `data` 大小）；ID3v2 標頭宣告的大小不得超出區塊；frame 大小不得超出標籤；extended header 不得超出標籤。
  - 上限：整個 ID3v2 標籤 64 MB、單一 frame 16 MB、LIST INFO 1 MB、最多掃描 100,000 個區塊。
  - 結構損毀（標頭無效、標籤大小造假、frame 長度超出範圍）時整個 ID3v2 不採用，改用 LIST INFO，並在報告說明原因；單一 frame 內容有問題（例如 APIC 的 MIME 或說明沒有結尾 NUL、未知的文字編碼、frame 超過上限）只略過該 frame。
  - 無效的 UTF-8 與不成對的 UTF-16 代理字元換成 U+FFFD。
  - 中繼資料損毀不影響音訊編碼結果。
- **報告**：CLI 文字輸出列出轉換的欄位數與「注意：」行；JSON 的 `tag_import` 含 `source`（`id3v2`、`riff_info` 或 `null`）、`field_count`、`notes`。GUI 佇列在完成項目的說明列顯示轉換欄位數與略過項數。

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
- APE 格式版本（`APE_INFO_FILE_VERSION`，例如 13.50 編出的檔案為 3.99）。
- 編碼程式版本（`APE_INFO_PROGRAM_VERSION`，與格式版本分開顯示；舊檔沒有此資訊時顯示「不明」）。
- 標籤資訊。

GUI、CLI 文字輸出與 JSON 輸出都須把「格式版本」與「編碼程式版本」列為兩個欄位，不得合併。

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

提供兩組獨立設定：

- 色彩主題：淺色模式／深色模式／跟隨系統（預設）。
- 透明效果（三擇一）：毛玻璃（預設）／系統 Mica／關閉透明。

#### 6.1.1 透明效果模式

原型驗證發現：套用 Mica 時視窗內不再繪製背景色塊，面板下方沒有可模糊的內容，`backdrop-blur` 幾乎看不出效果。因此兩種材質設計成互斥，不同時啟用。

| 模式 | 視窗背景 | 面板 | 需求與備援 |
|---|---|---|---|
| 毛玻璃（預設） | 視窗內自繪的柔和漸層與色塊 | Slint `backdrop-blur` + 半透明底色 | 需要 Skia 渲染器。實際使用 femtovg 時，自動改為「不依賴模糊的半透明配色」，設定頁顯示原因。 |
| 系統 Mica | DWM Mica（`DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE, DWMSBT_MAINWINDOW)`），視窗內不繪製背景 | 淡色半透明面板，不使用 `backdrop-blur` | 不依賴渲染器種類。API 失敗、HWND 無法取得或 Windows 版本不支援時，改用「關閉透明」的配色，設定頁顯示原因。 |
| 關閉透明 | 不透明漸層 | 不透明面板 | 一律可用。 |

- HWND 由 Slint 的 `win32_hwnd` 取得（原型已驗證）。
- Windows「透明效果」系統設定關閉時，不論使用者選哪一種，都以「關閉透明」配色顯示，並在設定頁說明原因；系統設定恢復後自動還原。
- 切換模式不需重新啟動程式。
- Mica 的深淺色跟隨色彩主題（`DWMWA_USE_IMMERSIVE_DARK_MODE`）。
- 不得因透明效果影響文字可讀性及正常操作；三種模式的文字對比都須符合可讀性要求。

#### 6.1.2 渲染器選擇與備援

Skia 在 Windows 上透過 wgpu 使用 D3D12（相依 `d3d12.dll`、`D3DCOMPILER_47.dll`）。Skia 或 D3D12 無法使用時，自動改用 femtovg（OpenGL）。

限制（依 Slint 1.19.1 原始碼與原型觀察）：

- `slint::select_backend()` 在同一程序內只能呼叫一次，條件無法滿足會中止程式，無法在同一程序內「先試 Skia、失敗再換 femtovg」。
- Skia 的 D3D12 surface 在視窗第一次顯示時才建立，失敗時 Slint 可能中止程式或讓顯示失敗。
- 使用 Skia 時 `set_rendering_notifier` 回呼不會被呼叫，不能用它判斷第一幀是否成功。

因此採用三層處理：

1. **啟動前預檢**：呼叫 `select_backend` 前，先以 `D3D12CreateDevice(預設介面卡, D3D_FEATURE_LEVEL_11_0)` 檢查 D3D12 是否可用。失敗就直接選 femtovg。
2. **啟動標記**：選用 Skia 前，在 `%LOCALAPPDATA%\APE Studio\` 寫入啟動標記檔（內容為渲染器名稱與程式版本）；事件迴圈開始執行、主視窗顯示後，以 `slint::Timer` 延遲約 2 秒刪除。下次啟動時若標記仍在，表示上次 Skia 啟動中途失敗，本次自動改用 femtovg。此時設定頁的渲染器區塊須顯示提示「上次啟動失敗，已改用 femtovg」，並提供「重新嘗試 Skia」按鈕；按下後清除失敗紀錄，下次啟動時重新嘗試 Skia（不另建探測子程序）。
3. **手動指定**：設定頁提供「渲染器：自動（預設）／Skia／femtovg」；另支援命令列參數 `--renderer=skia|femtovg` 供疑難排解。使用者手動選 Skia 時仍執行第 1 層預檢，失敗時改用 femtovg 並提示。

- 自動改用 femtovg 後，記錄失敗原因與時間；程式版本變更或使用者在設定頁按「重新嘗試 Skia」時，清除紀錄並重新嘗試。
- 實際採用的渲染器顯示在「關於與授權」頁及診斷資訊中。
- femtovg 不支援 `backdrop-blur`，「毛玻璃」模式依 6.1.1 改用不依賴模糊的配色。
- 不另外建立渲染器探測子程序；若日後實測顯示第 2 層不足，再另行評估。

### 6.2 主要介面

包含以下功能區域：

- 編碼。
- 解碼。
- 轉換。
- 驗證。
- 標籤管理。封面預覽（0.1.1）：來源圖片的寬或高超過 16,384、像素總數超過 6,400 萬時不解碼；預覽長邊上限 1,024（預設 512）；縮圖失敗時顯示預設圖，不改用原始尺寸配置像素緩衝區。預覽失敗不影響封面的匯出與刪除。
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
- 從檔案總管拖入檔案：採用 Win32 `IDropTarget`（原型已驗證）。Slint 1.19.1 的 `DropArea` 只有 Qt 後端實作外部拖放，winit 後端無法接收檔案總管拖入的檔案。
  - 以 `RegisterDragDrop` 註冊到 Slint 主視窗的 HWND，讀取 `CF_HDROP`，整個視窗都可接收拖放。
  - GUI 執行緒必須以 `OleInitialize` 初始化 COM（`CoInitializeEx` 會使 `RegisterDragDrop` 固定失敗）。
  - winit 已先在同一 HWND 註冊自己的拖放目標，須先 `RevokeDragDrop` 再註冊本程式的目標。
  - 拖放進入時顯示視窗層級的放置提示，只接受檔案與資料夾。

### 6.4 Windows 整合

- 原生 Windows 檔案選取器：Slint 沒有內建檔案對話方塊，使用 Win32 COM `IFileOpenDialog`（多選使用 `FOS_ALLOWMULTISELECT`，輸出位置使用 `IFileSaveDialog`）。
- 原生資料夾選取器：`IFileOpenDialog` 搭配 `FOS_PICKFOLDERS`。
- 對話方塊的擁有者視窗為 Slint 主視窗的 HWND；在 GUI 執行緒上呼叫。GUI 執行緒以 `OleInitialize` 初始化（等同 STA，並滿足拖放需求），不另外呼叫 `CoInitializeEx`。
- 外部檔案拖放：Win32 `IDropTarget`，見 6.3。
- 記住上次確認的路徑。
- 高 DPI 顯示。
- 視窗大小調整。
- 多螢幕相容性。
- Unicode 路徑及檔名。
- GUI 執行緒不得因編解碼工作阻塞。

### 6.5 介面語言（三語系）

- 繁體中文（zh_TW）、英文（en）、日文（ja）。原文（msgid）為英文；翻譯表只有一份：`lang/<語言>/LC_MESSAGES/ape-studio.po`。
- GUI：Slint 1.19.1 bundled translations（`SLINT_BUNDLE_TRANSLATIONS`，不使用預設翻譯 context），以 `slint::select_bundled_translation()` 在執行中切換，所有 `@tr` 文字立即更新，不需重新啟動。
- CLI 與 ape-core：建置時由 `tools/po2cpp` 把同一份 `.po` 轉成 C++ 翻譯表（`ape::tr`／`ape::trf`），錯誤訊息也一併翻譯；JSON 的 `id` 欄位維持英文，不受語言影響。
- 預設跟隨 Windows 顯示語言（zh-TW、zh-HK、zh-MO、zh-Hant → 繁體中文；ja → 日文；其他 → 英文）。GUI 在設定頁切換，CLI 以 `--lang en|zh-TW|ja|system` 指定。
- `po2cpp` 檢查每筆翻譯的佔位符數量與原文一致，不一致時建置失敗；`tests/check-translations.ps1`（CTest `translations`）確認原始碼用到的每個原文在兩份 `.po` 都有翻譯。
- 語言名稱在選單中以各自的語言顯示，不翻譯。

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
  - 使用者可調整平行工作數，但程式須依總上限自動調整。
  - SDK 執行緒數設定方式（已依 SDK 13.50 原始碼確認）：編碼使用 `CompressFileW2` 的 `nThreads` 參數；解碼與驗證使用解碼器的 `SetNumberOfThreads()`。
- 依 SDK 能力提供工作取消。
- 取消或失敗時清理未完成的輸出。
- 不得破壞既有來源檔案。0.1.1 起具體規則：批次派工前以 `GetFileInformationByHandle` 收集整批來源檔的磁碟區序號與檔案索引（APL 另加入 SDK 實際開啟的映像檔），任何輸出（含封面與 CUE 匯出）指到其中一個來源時一律拒絕（`output_is_source`），不論覆寫政策；硬連結、8.3 短檔名、大小寫差異、junction、`\\?\` 字首等別名都視為同一個檔案。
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

「官方工具」的定義：

- **主要**：Monkey's Audio 官方發布且數位簽章有效的 `MAC.exe`，可用與 SDK 同版的 13.61，或上一版 13.50 作為跨版本相容性基準。下載安裝檔前須先向使用者報告網址與大小並取得同意。下載檔放在專案外的獨立目錄，記錄 SHA-256。
- **備援**：無法取得符合條件的官方 `MAC.exe` 時，使用由 SDK 13.61 內附 Console 原始碼編出的版本，並在報告中註明。

### 渲染器備援測試

- 正常環境：「自動」模式實際選用 Skia，毛玻璃效果正常。
- 預檢失敗：以開發用環境變數（例如 `APE_STUDIO_TEST_RENDER_FAIL=preflight`）模擬 D3D12 預檢失敗，確認自動改用 femtovg、介面完整可讀、設定頁顯示原因。
- 啟動中失敗：以 `APE_STUDIO_TEST_RENDER_FAIL=startup`（寫入啟動標記後、刪除前結束程序）模擬 Skia 啟動中途失敗，確認下次啟動自動改用 femtovg 並提示。
- 「重新嘗試 Skia」與程式版本變更後，能清除失敗紀錄並恢復使用 Skia。
- `--renderer=femtovg` 與設定頁手動指定 femtovg 能正確生效。
- femtovg 下三種透明效果模式都能正常顯示（毛玻璃模式改為不依賴模糊的配色）。
- 模擬用環境變數只在測試與疑難排解時使用，於 README 註明。

### Slint 實驗驗收

- C++ SDK／CMake 整合。
- GUI 操作及渲染穩定性。
- 毛玻璃效果與三種透明效果模式。
- 渲染器備援。
- 原生檔案選取器。
- 冷啟動速度。
- 閒置記憶體占用。
- 完整 Release 發布資料夾容量。
- Portable ZIP 容量。
- MSI 容量。
- 與既有 FLAC Studio 的發布容量進行參考比較。

容量比較須註明不同音訊核心及功能範圍造成的差異。

### 容量比較報告

報告放在 `docs/size-report.md`，至少包含：

- 正式建置（官方標準配置 + Skia）：各檔案大小、Release 資料夾合計、ZIP、MSI。
- VC++ Runtime DLL 所占容量（單獨列出）。
- 裁減建置（見第 3 節）兩組結果，以及與正式建置的差異；註明裁減建置未發布、未經完整功能測試。
- 原型量測基準：`slint_cpp.dll` 30,941,184 位元組，約占 Release 資料夾（不含 VC++ Runtime）的 97%。
- 與 FLAC Studio 的參考比較及差異說明。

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

**0.1.0 的判斷（2026-11-30，使用者決定）**：採用 Slint Royalty-free Desktop, Mobile, and Web Applications License 2.0。

- 第 1 條「作為應用程式的一部分散布」：`slint_cpp.dll` 是 Slint C++ 的執行期函式庫。Slint 1.19.1 官方文件說明 Windows 上的 C++ 程式要把它放在執行檔旁（Windows Packaging：「Put `slint_cpp.dll` next to the executable in the package layout」；C++ Getting Started：「On Windows, copy the Slint DLL next to the application binary so that it's found.」）。APE Studio 只把它當作程式的一部分散布（Portable ZIP、MSI），不單獨散布。
- 第 3 條「不得散布公開 Slint API 的應用程式」：APE Studio 沒有把 Slint API 提供給第三方使用（沒有外掛、腳本、SDK 或其他以 Slint 為基礎的對外介面），也不說明或支援其他程式使用這個 DLL。DLL 本身匯出 C 介面，是 Slint C++ 部署方式的技術結果，不是本專案提供的 API。
- 第 2 條標示：「關於」頁以 `AboutSlint` 元件顯示（2(a)）。
- **Slint 官方已確認（2026-11-30）**：在 Slint 官方 GitHub Discussions 詢問（https://github.com/slint-ui/slint/discussions/15247 ，不寄信；原本的信件草稿 `docs/slint-license-inquiry.md` 保留作為詢問內容的紀錄）。Slint maintainer ogoffart 的回覆（標為採納答案）表示：隨程式散布 `slint_cpp.dll` 沒有問題，是散布應用程式的正常方式，本身不視為公開 Slint API。回覆連結：https://github.com/slint-ui/slint/discussions/15247#discussioncomment-20034635 。THIRD_PARTY_NOTICES.txt 與 `dependencies.md` 已記錄此確認。

### 11.2 VC++ Runtime 散布

依 `D:\tools\微軟元件授權與再散布規則.md` 處理，並以 Visual Studio Community 2026 授權條款所附的可再散布程式碼清單（Distributable Code／REDIST 清單）為準；階段 D 須確認該清單涵蓋實際散布的每個檔案，並把依據（清單名稱、版本、網址）寫進 THIRD_PARTY_NOTICES.txt。

- 不使用 VC_redist 安裝程式，MSI 也不以 merge module 或 bootstrapper 安裝 VC_redist。
- 從 `VC\Redist\MSVC\<實際版本>\x64\Microsoft.VC145.CRT\` 複製 GUI 需要的 DLL，放在 `ape-studio.exe` 旁（app-local），ZIP 與 MSI 都附。目前實際版本為 14.52.37025。
- 散布清單以 `dumpbin /dependents` 對 `ape-studio.exe` 與 `slint_cpp.dll` 的實測結果為準，只放需要的檔案，不整包複製。原型實測需要：`msvcp140.dll`、`vcruntime140.dll`、`vcruntime140_1.dll`。**0.1.0 實測（階段 D）**：另需 `msvcp140_atomic_wait.dll`（GUI 使用 `std::atomic::wait`／`std::jthread`），共 4 個檔案，版本 14.52.37029.0；封裝腳本每次都以 dumpbin 重新決定。
- 再散布依據：VS 2026 的 `Licenses\1033\Redist.txt` 指向「Distributable Code for Microsoft Visual Studio 2026」（https://learn.microsoft.com/visualstudio/releases/2026/redistribution ，頁面日期 2025-11-11），其中 `[VisualStudioFolder]\VC\redist` 資料夾條目允許隨程式散布該資料夾與子資料夾中未修改的檔案（`debug_nonredist` 除外）。頁面未逐一列出 DLL 名稱，以資料夾條目為依據，已寫入 THIRD_PARTY_NOTICES.txt。
- 只使用 `Microsoft.VC145.CRT` 內的原廠檔案，不得使用 `debug_nonredist` 內的檔案，不修改、不重新簽章。
- CLI 以 `/MT` 靜態連結，不需要這些 DLL（見 2.2）。
- THIRD_PARTY_NOTICES.txt 列出檔案名稱、版本、來源路徑與適用授權；依規則第 3 節，對開源專案以 Portable ZIP 散布等官方未明確說明的事項，以防禦性宣告公開揭露，不宣稱已取得微軟認可。
- VC++ Runtime 版本更新時，依規則第 4 節檢查授權與再散布清單是否變更。

### 11.3 封裝實作（階段 D）

依 `D:\tools\msi-packaging-rules.md`。建置：`build.cmd release` → `pwsh -File tools\package\package.ps1`。驗證結果見 `docs/release-verification.md`。

- **版本一致**：CMake `project(VERSION)` 為唯一來源；`cmake/version.rc.in` 產生兩個 EXE 的 VERSIONINFO（CompanyName `Kaido-MSVC`）與圖示；封裝腳本檢查 EXE 版本與 CMake 一致後才封裝，MSI ProductVersion 與檔名使用同一個版本。
- **發布資料夾**：ZIP 與 MSI 使用同一份（執行檔、`slint_cpp.dll`、VC++ Runtime、`LICENSE`、`THIRD_PARTY_NOTICES.txt`、`licenses/`、`README.md`、`CHANGELOG.md`、`docs/cli.md`）；腳本核對 MSI 內每個檔案的 SHA-256 都與 ZIP 相同。
- **MSI**：WiX 7.0.1 + WixToolset.UI.wixext 7.0.1；perMachine，預設 `Program Files\APE Studio`，可自訂位置（磁碟根目錄與 Windows 資料夾之下會被拒絕）；`WixUI_FeatureTree`（歡迎、MIT 授權、功能與位置、確認、進度、完成）；功能：主程式（必要）、開始功能表捷徑、桌面捷徑（預設都安裝）；完成畫面的「啟動 APE Studio」在 UI 序列執行，以使用者一般權限啟動。
- **升級**：UpgradeCode 固定為 `{495997D4-69F9-4D12-9185-356104593308}`，不得變更。ProductCode 由版本產生（UUID v5，名稱空間 `B1A0B9C0-8DD1-4116-9E10-9BA308180FCD`，名稱 `APE Studio/x64/<版本>`）。`MajorUpgrade` 排在 `InstallInitialize` 之後（舊版移除與新版安裝在同一交易內，失敗整體回復）；`IgnoreLanguage="yes"`，0.1.x 三種語言的 MSI 都能升級到新版、並被阻擋降版（預設值只找同語言的舊版，msi-test 實測發現後修正）；預設阻擋降版，不允許同版本 MajorUpgrade。安裝位置記在 `HKLM\Software\Kaido-MSVC\APE Studio\InstallFolder`，升級時沿用。
- **安裝精靈語言**：1.0.0 起依 `D:\tools\msi-packaging-rules.md` 第 1 節只提供一個英文 MSI（`APE-Studio-<版本>-win-x64.msi`，ProductLanguage 1033，自訂文字在 `installer/Package.en-US.wxl`）；應用程式的多國語言與安裝程式語言分離。0.1.0、0.1.1 曾發布 zh-TW（1028）、en-US（1033）、ja-JP（1041）三種 MSI，因此 `IgnoreLanguage="yes"` 保留，六個歷史 MSI 都能升級到 1.0.0 並被阻擋降版。封裝腳本檢查 UpgradeCode、ProductLanguage、ProductVersion、ProductCode 與 Template（`x64;1033`），紀錄在 `dist\logs\msi-identity-en-US.txt`。
- **授權文件**：`tools\package\collect-licenses.ps1` 依 release 建置實際的 Cargo 參數執行 `cargo tree -e normal,no-proc-macro`，原樣複製每個 Rust 套件附的授權檔；Skia 與其預建檔可能包含的第三方程式庫保守列入；SPDX 條文取自 `D:\licenses`。
- **測試用建置**（不可發布）：`-RollbackTest -Out dist\upgrade-test\rollback` 產生在 `InstallFinalize` 前故意失敗的 MSI（`APE-Studio-<版本>-win-x64-rollbacktest.msi`，不產生 ZIP），用於升級故障回復測試。升級測試的舊版一律使用 `dist\previous\<版本>\` 的正式發布 MSI。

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

### v0.1.0 第二次修訂（2026-11-29，原型驗證後）

版本號維持 v0.1.0。依原型驗證報告的 8 點建議與使用者決定修訂。

| 節次 | 修訂內容 | 依據 |
|---|---|---|
| 2 | 表格新增 LLVM clang 23.1.4 與 VC++ Runtime 14.52.37025；GUI 框架註明保留 femtovg 備援。 | 使用者決定 6、1 |
| 2.1 | 更正「SDK 未附 CMake」：SDK 附有 GCC／MinGW 取向的 CMakeLists，MSVC 不適用，改自行撰寫並以 VS2022 專案檔為準。新增 LLVM clang 為 Skia 建置相依，README 須記錄。 | 建議 1；使用者決定 6 |
| 2.2（新增） | GUI 維持 `/MD`、CLI 改為 `/MT`；`ape-core` 與 MACLib 建置兩種 runtime 變體。 | 建議 7；使用者決定 1 |
| 3 | 0.1.0 不裁減 Slint 預設功能，femtovg 保留為備援；新增只量容量、不發布的裁減建置。 | 建議 8；使用者決定 2 |
| 5.6 | APE 格式版本（`APE_INFO_FILE_VERSION`）與編碼程式版本（`APE_INFO_PROGRAM_VERSION`）分開顯示。 | 建議 5 |
| 6.1 | 透明效果改為「毛玻璃（預設）／系統 Mica／關閉透明」三擇一，Mica 與 backdrop-blur 互斥（6.1.1）；新增渲染器選擇與 femtovg 自動備援（6.1.2）。 | 建議 3；使用者決定 3、4 |
| 6.3、6.4 | 拖放確定採用 Win32 `IDropTarget`（winit 後端不支援外部拖放），GUI 執行緒改用 `OleInitialize`，註冊前先撤銷 winit 的拖放目標。 | 建議 2 |
| 8 | SDK 執行緒數設定方式結案：編碼 `CompressFileW2` 的 `nThreads`，解碼 `SetNumberOfThreads()`。 | 建議 4 |
| 9 | 定義「官方工具」：以官方發布的 MAC.exe 為主、SDK 原始碼編出的版本為備援，下載前須取得同意；新增渲染器備援測試；新增容量比較報告內容（含裁減建置與 VC++ Runtime）。 | 建議 6、8；使用者決定 4、5 |
| 11.2（新增） | VC++ Runtime 以 app-local 方式隨 ZIP 與 MSI 散布，不使用 VC_redist；依微軟可再散布清單與 `微軟元件授權與再散布規則.md` 處理。 | 建議 7；使用者決定 1 |
### v0.1.0 第三次修訂（2026-11-29，階段 B 範圍確認）

| 節次 | 修訂內容 |
|---|---|
| 5.5.1（新增） | 依 SDK 13.50 原始碼確認的 0.1.0 標籤範圍：APEv2 完整功能、封面（front 為標準欄位，其他名稱為業界慣例）、Cuesheet 讀寫與匯入匯出、APL 只讀取；由 CUE 產生 APL 延到 0.2.0；ID3v2 轉 APE 標籤不在 0.1.0 範圍。 |
| 5.5.2（新增） | 標籤直接修改原檔；寫入前檢查唯讀屬性與檔案鎖定；預設移除 ID3v1 並明確提示（JSON `id3v1_removed`），`--keep-id3v1` 保留。實作時補上標籤範圍檢查（SDK `Remove` 可能截到音訊或無限迴圈），並套用到 decode、convert、verify；欄位損毀時拒絕 `set`、允許 `clear`；ID3v1 併入規則。 |
| 5.5.3（新增） | APL 安全檢查：補 SDK `CAPELink::ParseData` 未檢查長度的問題；只限 `Image File=` 的值拒絕 UNC，一般輸入路徑仍支援 UNC。 |
| 5.5.4（新增） | CUE 匯入依 BOM／UTF-8 有效性判斷，否則用 ANSI，可用 `--cue-encoding` 指定；匯出一律 UTF-8（含 BOM）。 |

### v0.1.0 第四次修訂（2026-11-29，階段 C）

| 節次 | 修訂內容 |
|---|---|
| 6.5（新增） | 三語系：GUI 與 CLI 共用 `lang/*/LC_MESSAGES/ape-studio.po`；GUI 以 Slint bundled translations 在執行中切換；CLI 以 `po2cpp` 產生的翻譯表與 `--lang` 參數；JSON 的 `id` 不翻譯。 |

### v0.1.0 第五次修訂（2026-11-29，階段 C 驗收）

| 節次 | 修訂內容 |
|---|---|
| 5.5.1 | 「WAV／AIFF 內 ID3v2 轉 APE 標籤」由「不在 0.1.0 範圍」改為 0.1.0 實作；encode 預設產生 APE 標籤。原因：驗收時 EAC 抓取的 WAV 編碼後，標籤頁與播放器都看不到中繼資料。 |
| 5.5.5（新增） | 自行實作 ID3v2.3／2.4 解析器（不移植 MFC 程式碼）；對應規則；ID3v2 優先、沒有時用 LIST INFO（編碼依 5.5.4）；`--no-import-tags` 與 GUI 設定；保留原區塊、解碼逐位元組還原；不可信輸入的長度檢查與上限（標籤 64 MB、frame 16 MB）。 |

### v0.1.0 第六次修訂（2026-11-29，階段 D）

| 節次 | 修訂內容 |
|---|---|
| 11.2 | VC++ Runtime 實測為 4 個 DLL（新增 `msvcp140_atomic_wait.dll`）；記錄再散布依據（VS 2026 Distributable Code 的 `VC\redist` 資料夾條目）。 |
| 11.3（新增） | 封裝實作：版本資源與版本一致檢查、ZIP 與 MSI 共用發布資料夾並核對 SHA-256、MSI 設計（perMachine、FeatureTree 精靈、安裝位置檢查、固定 UpgradeCode、由版本產生的 ProductCode、MajorUpgrade 排程）、三個語言的獨立 MSI、授權文件產生方式、測試用建置。 |
| 3 | 裁減建置的 preset 名稱為 `size-trim1`、`size-trim2`（`tools\build-size-trim.ps1`），結果見 `docs/size-report.md`。 |

### v0.1.0 第七次修訂（2026-11-30，階段 D 驗收後）

| 節次 | 修訂內容 |
|---|---|
| 11.1 | 記錄 0.1.0 採用 Slint Royalty-free 2.0 的判斷與理由（`slint_cpp.dll` 依官方文件隨程式散布、不把 Slint API 提供給第三方、已有 AboutSlint 標示），已於 2026-11-30 在 GitHub Discussions 詢問（slint-ui/slint#15247），不另外寄信；同日 Slint maintainer 回覆確認隨程式散布 `slint_cpp.dll` 不視為公開 API（discussioncomment-20034635）。 |
| 10 | RUSTSEC-2026-0592（url 2.5.8）不升版：程式碼搜尋確認散布的程式不呼叫 `Url::origin`／`quirks::origin`，等 Slint 下一個修正版再更新。見 `docs/release-verification.md` 第 4 節。 |

### v0.1.1 修訂（2026-11-30，外部安全審查報告查證）

版本號升為 v0.1.1（安全修正版）。依外部審查報告逐項查證（結論見 `docs/release-verification.md` 第 8 節），修正確認成立的項目。

| 節次 | 修訂內容 |
|---|---|
| 8 | 「不得破壞既有來源檔案」的具體規則：派工前收集整批來源的檔案身分（磁碟區序號＋檔案索引），輸出與封面／CUE 匯出指到任何來源時一律拒絕（`output_is_source`），涵蓋硬連結、8.3 短檔名、大小寫、junction、`\\?\` 字首等別名。 |
| 5.5.1 | APL 的標籤寫入一律拒絕（`apl_read_only`）。0.1.0 的規格已規定 APL 唯讀，但實作仍允許寫入。 |
| 5.5.2 | 3.98 以前的 APE 無法可靠取得音訊結尾，標籤寫入一律拒絕（`tag_legacy_format`）；音訊結尾改由 ape-core 自行解析描述區塊。GUI 儲存只送出實際變更的欄位；背景匯入與儲存只套用到發起時的文件。GUI 驗收後補充：存檔後欄位順序依 SDK 規則排列（與官方 MAC.exe 相同，不自行實作寫入流程），畫面顯示順序不受影響；唯讀提示依檔案類型只顯示適用的原因。 |
| 5.5.3 | APL 的判定規則與路徑解碼改為與 SDK 完全一致（含依內容檔頭判斷）；`Image File=` 須為嚴格 UTF-8、只含 BMP 字元；另拒絕 `\??\`。新增 seek table 檢查（`invalid_seek_table`）。 |
| 6.2 | 封面預覽：來源寬高上限 16,384、像素總數上限 6,400 萬、預覽長邊上限 1,024；縮圖失敗時顯示預設圖，不配置原始尺寸的緩衝區。 |
| 7 | CLI `tag` 批次在處理每個檔案前檢查 Ctrl+C，取消時結束代碼 130。 |
| 9 | 新增 `security` 測試組與 `asan` preset（AddressSanitizer，只跑惡意測試檔）。 |
| 11 | 0.1.0 的產物移到 `dist\previous\0.1.0\` 作為升級測試的舊版；MSI 升級測試改為正式 0.1.0 → 正式 0.1.1。 |

### v1.0.0 修訂（2026-12-14，正式版）

版本號升為 v1.0.0。P0～P4 的功能與安全修正見 `CHANGELOG.md` 與各階段驗收文件；本次修訂只涵蓋封裝。

| 章節 | 修訂 |
|---|---|
| 11.3 | MSI 改為單一英文 `APE-Studio-<版本>-win-x64.msi`；保留 UpgradeCode 與 `IgnoreLanguage`，讓 0.1.x 三種語言的 MSI 都能升級；封裝腳本新增 MSI 識別資訊檢查。 |
| 11.3 | 故障回復測試 MSI 改以 `-RollbackTest` 產生（檔名 `-rollbacktest.msi`）；0.1.1 產物移到 `dist\previous\0.1.1\` 作為升級測試的舊版。 |
| 1 | 目標平台維持 Windows 11 x64（不變），1.0.0 以此為正式支援平台；Windows 10 未經驗收，不列入正式支援。 |
