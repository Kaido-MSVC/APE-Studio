# 變更紀錄

格式參考 [Keep a Changelog](https://keepachangelog.com/zh-TW/1.1.0/)，版本號採用 [語意化版本](https://semver.org/lang/zh-TW/)。

## [1.0.0] - 2026-12-14

第一個正式版。0.1.1 之後依 [開發路線圖](docs/development-roadmap.md) 完成 P0 資料保全、P1 SDK 核心、P2 格式相容性、P3 GUI／CLI 對等、P4 安全審查及 P5 封裝與安裝驗收；各階段證據見 `docs/p0-*.md`～`docs/p5-*.md`。

### 變更

- Monkey's Audio SDK 由 13.50 更新為 **13.61**（原廠 BSD-3-Clause，授權條文未變）。
- Slint 維持 1.19.1，GUI 的 Rust 相依由 `third_party/slint/Cargo.lock` 鎖定；`url` 2.5.9、`serde_json` 1.0.157 修補 RUSTSEC-2026-0592、0649、0650、0659。
- **MSI 改為單一英文安裝精靈** `APE-Studio-<版本>-win-x64.msi`（不再提供繁中、日文 MSI）。應用程式本身仍支援繁體中文、English、日本語。已安裝 0.1.0／0.1.1 任何語言 MSI 的電腦可直接以 1.0.0 MSI 原地升級，沿用安裝位置與捷徑選擇。
- 正式支援平台明確為 **Windows 11 x64**。Windows 10 未經驗收，不列入正式支援。

### 資料保全

- 同一批次有多個工作指向同一個目的檔時，涉及的工作一律回報 `output_conflict`，不再由後完成的工作覆蓋前一個結果；「自動加上編號」不會占用同批次其他工作的目標。CLI 與 GUI 共用同一套規劃。
- 輸出先寫入目的資料夾下獨占的暫存目錄，完成後才改名；失敗或取消時清除暫存資料。
- 標籤儲存改為交易式：先寫入同磁碟區的暫存副本並驗證，再以 `ReplaceFileW` 取代原檔。回復失敗回報 `tag_recovery_failed` 並指出保留的資料；已儲存但無法清除備份時回報 `tag_backup_retained`；多個硬連結共用的檔案回報 `tag_multiple_links`。

### 新增

- `convert` 可把 APL 連結的音軌匯出為獨立 APE，保留 APL 的標籤；APL 與映像檔都受來源保護。
- 讀取、驗證、解碼、轉檔及標籤匯出接受 `.ape`、`.mac`、`.apl`，CLI 資料夾掃描與 GUI 相同。
- APEv1 標籤可讀取，具可驗證音訊尾端的檔案編輯後寫為 APEv2，保留未編輯的文字與旗標。
- 遞迴處理且指定輸出資料夾時保留相對層級；無法列舉的子資料夾個別回報失敗，其他目錄繼續處理；不進入 junction 等重新解析點。
- CLI `export-cover`／`export-cue` 接受資料夾；`--jobs` 可指定 1～256；JSON 回報實際的 `jobs` 與 `threads_per_job`。
- 支援 `\\?\` 長路徑，以及系統啟用 `LongPathsEnabled` 時的一般長路徑。

### 修正

- 每檔 SDK 執行緒數以 32 與邏輯處理器數的較小值為上限，再依剩餘容量調整平行工作數。
- CLI 文字模式把個別失敗與診斷寫到 stderr，成功與摘要寫到 stdout；`--lang` 可放在子命令前後，`--` 之後一律視為輸入路徑。
- `info` 與 `tag` 在檔案之間檢查取消。

### 安全性

- APE 描述區塊與 PCM 宣告在進入帶正負號運算前先檢查 64 位元範圍；SDK 先驗 PCM 規格、音框與索引數（P4-01）。
- 快速驗證改以固定 16 KiB 緩衝串流計算 MD5，不再依描述區塊長度配置整段緩衝；APL 完整驗證同時檢查映像檔的標籤範圍（P4-02）。
- AIFF／AIFF-C 的 COMM 延伸資料只讀需要的 4 個位元組（P4-03）。
- ID3v2 之後的零填充最多跳過 1 MiB（P4-04）。

### 已驗證的格式範圍

- WAV、RF64、W64、AIFF、AIFF-C、SND／AU、CAF 的代表子型往返逐位元組相同，含超過 4 GiB 的 RF64／W64 PCM；歷史 APE 3.97、3.98、3.99。詳見 `docs/cli.md` 的「格式實測範圍」。

### 已知限制

- 壓縮後本身超過 2／4 GiB 的 APE 檔未實測（64 位元算術已有回歸測試）。
- 8.3 短檔名別名、跨主機 SMB、多螢幕不同 DPI、螢幕閱讀器未實測。
- stdin 輸入、由 CUE 產生 APL 延後。
- 安裝檔與執行檔未經數位簽章。

## [0.1.1] - 2026-12-01

安全修正版。依外部安全審查報告（以 0.1.0 `d9bcafd` 為基準）逐項查證，修正確認成立的項目；查證結論與測試見 `docs/release-verification.md` 第 8 節，SDK 相關問題見 `docs/sdk-issues.md` 第 4、5 項。

### 安全性

- **批次輸出與匯出不再覆寫來源檔**：派工前以磁碟區序號與檔案索引收集整批來源的實際身分，輸出指到任何一個來源時一律拒絕（新錯誤 `output_is_source`），涵蓋硬連結、8.3 短檔名、大小寫差異、junction、`\\?\` 字首等別名；APL 連結的映像檔也算來源。CLI 的 `export-cover`／`export-cue` 與 GUI 的封面／CUE 匯出套用同樣的檢查。0.1.0 在 `--overwrite overwrite` 時，批次中某個工作的輸出可能取代同批次的另一個來源檔，`export-cover -o <來源>` 會把 APE 換成圖片。
- **APL 預檢與 SDK 一致**：SDK 會當成 APL 的檔名（例如檔名就是 `.apl`）與內容含連結檔頭的檔案都會檢查；`Image File=` 須為有效 UTF-8 且只含 BMP 字元，路徑以 SDK 的解碼結果判斷，另拒絕 `\??\` 路徑。0.1.0 對檔名 `.apl` 略過檢查（SDK 堆疊緩衝區溢位），且以過長編碼的 `\` 可繞過 UNC／裝置路徑限制。
- **seek table 不完整的 APE 不交給 SDK**：項目數少於音框數時回報 `invalid_seek_table`（verify 判定為損毀），避免 SDK 13.50 的堆積越界讀取。
- **標籤寫入限制**：APL 依規格只能讀取（`apl_read_only`）；3.98 以前的 APE 無法可靠取得音訊結尾，標籤寫入一律拒絕（`tag_legacy_format`），避免 SDK 依標籤 footer 截到音訊。
- **封面預覽**：限制來源圖片的寬高（16,384）與像素總數（6,400 萬），縮圖失敗時改顯示預設圖，不再改用原始尺寸配置像素緩衝區。

### 修正

- GUI 標籤編輯器儲存時只送出實際變更的欄位；沒有編輯過的欄位保留原始值（包含分號、前後空白、NUL 分隔的多值與空值）。0.1.0 即使只改封面，也會把含分號的值拆成多值、去掉前後空白。
- GUI 背景匯入封面或 CUE 時切換檔案，較晚完成的匯入不再寫進新檔案的待儲存狀態；同一欄位以最後發起的匯入為準。儲存中不允許換檔（拖放與按鈕相同）。
- GUI 封面預覽失敗時仍可匯出、刪除封面（預覽與「有封面資料」分開判斷）。
- GUI 標籤頁：欄位名稱與值超出寬度時以「…」截斷，滑鼠停留時以 tooltip 顯示完整內容（純文字，不解讀 Markdown）；點一下或以 Tab 移到欄位上即可編輯。
- GUI 標籤頁：Title、Artist、Album、Album Artist、Year、Track、Genre 等標準欄位固定排在前面，其他欄位依名稱排序。只影響顯示，不影響存檔內容；沒有實際變更（例如改了又改回、新增空白列）時不算「已變更」。
- GUI 標籤頁：只能檢視的檔案（APL、3.98 以前的 APE、標籤範圍異常）連欄位與刪除按鈕也停用；提示依檔案類型只顯示適用的原因。
- 文件註明：存檔後欄位順序依 SDK 規則排列（與官方 MAC.exe 相同），畫面顯示順序不受影響。
- GUI 新增 `--open <檔案>`（在標籤頁開啟，驗收用）與測試用環境變數 `APE_STUDIO_TEST_COVER_SCALER_FAIL=1`（模擬封面縮圖失敗）。
- GUI 佇列頁：模式切換按鈕（編碼／解碼／轉換／驗證）改以強調色標示目前模式。原本用 checkable 按鈕，點選時按鈕會自行反轉選取狀態，可能和實際模式不一致。
- GUI 佇列頁：切換到「驗證」模式後，「開始驗證」按鈕的文字不再被裁切。
- 授權：THIRD_PARTY_NOTICES.txt 記錄 Slint 官方對隨附 `slint_cpp.dll` 的確認（slint-ui/slint Discussions #15247）；新增 `dependencies.md`。
- CLI `tag` 批次在處理每個檔案前檢查 Ctrl+C，取消後不再修改後續檔案，結束代碼 130（依 `docs/cli.md`）。0.1.0 會繼續處理全部檔案並回傳 0。

### 測試

- 新增 `tests/security-tests.ps1`（CTest `security`）、`gui_logic_tests`、`core_tests` 的檔案身分與 SDK 規則測試；惡意測試檔（APL、seek table、PNG）在測試時產生。
- 新增 `asan` preset（MSVC `/fsanitize=address`，含 SDK），只用來跑惡意測試檔；另以 `sdk_seek_repro` 重現 SDK 本身的越界讀取。

## [0.1.0] - 未公開發布（內部發布候選；由 0.1.1 取代）

第一個版本。Windows 11 x64，GUI（Slint）與命令列工具（ape-studio-cli）共用同一個核心（ape-core，Monkey's Audio SDK 13.50）。

### 新增

- **編碼、解碼、轉換、驗證**：支援 SDK 的五種壓縮等級；WAV、RF64、AIFF、W64 實測，SND、CAF 依 SDK 支援；解碼逐位元組還原原始檔；快速（MD5）與完整驗證。輸出先寫入暫存檔，完成後才改名，取消或失敗時不留下不完整的檔案。
- **批次處理**：同時處理多個檔案（平行數 × 執行緒數不超過邏輯處理器數）、個別與整體進度、取消、重複項目略過、四種覆寫政策（停止並回報、略過、自動加上編號、覆寫）。
- **APEv2 標籤**：讀寫、多值、自訂欄位、Unicode；封面（front／back）設定與匯出；Cuesheet 匯入匯出（自動判斷編碼，匯出 UTF-8 含 BOM）；讀取 APEv1 與 ID3v1（寫入時預設移除 ID3v1，可保留）；APL 讀取。
- **encode 時的標籤轉換**：WAV／AIFF 內的 ID3v2.3／2.4（沒有時用 LIST INFO）轉成 APEv2 標籤，可關閉（`--no-import-tags`、GUI 設定）。
- **安全檢查**：標籤大小超出檔案或與音訊重疊時拒絕處理（避免 SDK 截到音訊或無限迴圈）；APL 的 `Image File=` 長度與 UNC 路徑檢查；ID3v2 視為不可信輸入，檢查所有長度並設定上限。詳見 `docs/sdk-issues.md`。
- **GUI**：工作佇列、標籤編輯器、音訊資訊、設定、關於（含 Made with Slint 標示）；拖放加入檔案；淺色／深色／跟隨系統；透明效果三擇一（毛玻璃、系統 Mica、關閉）；Skia 渲染器，無法使用時自動改用 femtovg。
- **三種語言**：繁體中文、English、日本語，GUI 可在執行中切換，CLI 以 `--lang` 指定。
- **CLI**：`encode`、`decode`、`convert`、`verify`、`info`、`tag`，可輸出 JSON。說明見 `docs/cli.md`。
- **發布**：Portable ZIP 與 MSI（繁體中文、英文、日文三種安裝精靈），VC++ Runtime 與程式放在同一個資料夾，不需另外安裝。

### 已知限制

- 標籤損毀時只拒絕處理，救援模式列入後續版本。
- 由 CUE 產生 APL 延到 0.2.0。
- 安裝檔與執行檔未經數位簽章。
