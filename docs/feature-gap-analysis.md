# APE Studio 功能盤點與規格差異

盤點基準為 `698f7c1`，目標是 Windows x64 的獨立 APE 桌面工具。GUI 與 CLI 共用 C++23 `ape-core`，分別由 Slint 1.19.1 與主控台提供入口。編解碼使用官方 Monkey’s Audio SDK 13.61。這一輪閱讀實作、規格、測試及既有紀錄，只交付文件。

目前狀態以 [功能矩陣](feature-matrix.tsv) 為準。P0 驗收資料保全，P1 驗收 SDK 核心，P2 補充格式、音訊規格及路徑邊界，P3 處理兩端的操作對等。後文標示為基準的段落保留 `698f7c1` 當時的觀察。 [P0 驗收紀錄](p0-data-preservation-verification.md) · [P1 驗收紀錄](p1-core-feature-verification.md) · [P2 驗收紀錄](p2-format-compatibility-verification.md)

## P4 功能凍結與剩餘風險

安全性修正與回歸新增了前置長度、PCM 規格、seek table、快速驗證、標籤區域及讀取資源保護證據。67 項分類維持 P3 口徑，SDK 涵蓋率 31／35、充分驗收率 29／35、已實作功能驗收覆蓋率 49／58。針對 P5 交付保留 ZIP／MSI、隨附授權及 Windows 10 若列入支援時的驗收條件。 [P4 安全審查與剩餘風險](p4-security-review.md#剩餘風險與發布判定範圍) · [P4 回歸驗收](p4-regression-verification.md)

## P3 後的範圍與缺口

- 矩陣維持 67 項。SDK 功能涵蓋率 **31／35（88.6%）**，同分母的充分驗收率 **29／35（82.9%）**。已實作功能的驗收覆蓋率由 **45／58（77.6%）** 增為 **49／58（84.5%）**，補齊 U05、U06、U16、S02 的相應驗收證據。
- GUI／CLI 共用輸入掃描，並在 Windows 11 實際驗證檔案／資料夾拖放、原生選擇器、取消與資料保全。已在 125% Slint 縮放下實際操作，跨螢幕 Windows DPI 切換及升級設定仍待驗。 [P3 驗收紀錄](p3-gui-cli-verification.md)
- D03、D05 的封裝與安裝驗收列入 P5。stdin、CUE 轉 APL 及任意二進位標籤編輯維持延後。

## P2 後的範圍與缺口

- SDK 功能涵蓋率為 **31／35（88.6%）**，同一分母的充分驗收率為 **29／35（82.9%）**，已實作功能的驗收覆蓋率為 **45／58（77.6%）**。矩陣維持 67 項。A24 高聲道代表、U11 路徑與 U15 平行上限具充分驗收證據。
- MISSING 仍有四項。A11 的 stdin 為 P1 選用項目，延後。A12–A14 的自訂 PCM／I/O、任意區段擷取與二進位 stdout 維持延後。
- PARTIAL 有五項。T09 任意二進位欄位的前端編輯延後。U06、S02 已有混合格式遞迴與重複缺檔回歸，GUI 標籤／資訊對話方塊及權限受限子資料夾仍有驗收缺口。D03、D05 的 MSI 與交付驗證當時尚未完成，現列入 P5。
- 已驗真實 3.98、代表 PCM 子型、短音訊、長路徑、UNC 與大於 4 GiB 的 RF64／W64。A25 仍待壓縮後的 APE 檔本身跨 2／4 GiB 驗收。U16 的巢狀輸出已有證據，權限受限子資料夾仍待實測。 [CLI 格式表](cli.md#格式實測範圍) · [開發路線圖](development-roadmap.md)

## 基準結論

- 核心轉檔已具備進入下一開發階段的基礎。五種壓縮等級、還原原始容器、再壓縮、快速／完整驗證與代表格式已有實際證據。基準的四組 CTest 通過，13 個更新前後的解碼輸出雜湊相同。 [相依更新驗收](dependency-update-2026-12-13.md)
- v1.0.0 尚有兩項應優先處理的資料保全問題。批次不同工作可能提交至同一輸出，標籤儲存失敗後的回復也缺乏可驗證保證。接著補代表性舊檔、少見容器、GUI 實機與最終交付驗收。
- 現有共用核心與兩個前端足以支援後續工作。需要共用的是輸出規劃和標籤儲存的結果契約，以及按模式定義的輸入政策。

## 基準功能數量、涵蓋率與證據口徑

[逐項功能矩陣](feature-matrix.tsv) 將操作功能、相容性邊界、交付能力分成 67 個可獨立判定的項目。特別分開「已驗證的普通案例」和「尚未驗證的邊界」，例如 RF64 小型檔與超過 4 GiB 的檔案。數量是矩陣項目數，涵蓋率依本次選定的能力集合計算。

| 分類 | 數量 | 判定方式 |
|---|---:|---|
| COMPLETE | 28 | 指定範圍已有實作與充分驗收證據。 |
| PARTIAL | 8 | 有可用入口，但仍有已確認的功能落差、資料保全缺口或規格差異。 |
| MISSING | 4 | SDK 已提供能力，專案尚無對應入口。 |
| UNVERIFIED | 16 | 已走到相應程式路徑，現行版結果或必要邊界的證據不足。 |
| OUT OF SCOPE | 5 | 超出 MACLib 能力或本次產品範圍。 |
| EXTRA | 6 | 專案自行提供，依證據欄獨立判定充分性。 |
| **合計** | **67** | **其中 58 項已有實作，含部分實作。** |

| 指標 | 計算 | 結果 |
|---|---|---:|
| SDK 功能涵蓋率 | 35 項 MACLib 能力及直接適用邊界中，31 項有應用程式路徑，含部分實作 | **88.6%** |
| SDK 功能已充分驗收 | 同一分母中，21 項有充分驗收證據 | **60.0%** |
| 已實作功能的驗收覆蓋率 | 58 項有實作，其中 28 項 COMPLETE 及 6 項有充分證據的 EXTRA | **58.6%** |

SDK 分母包含本次盤點適用的檔案 API、容器及相容性邊界、讀寫標籤、進度及低階串流選項。官方 MFC 應用程式的 CUE 轉 APL、外部編碼器、播放器、安裝功能及其他宿主功能不列入分母。應用自行處理的 Unicode 主控台、文字編碼或 GUI 限制，以矩陣各列範圍為準。這三個指標皆未量測程式碼行、分支覆蓋率或所有 SDK 呼叫的使用率。 [SDK 開發者文件](https://www.monkeysaudio.com/developers.html) · [官方應用程式說明](https://www.monkeysaudio.com/help.html)

| 矩陣證據索引 | 來源與使用方式 |
|---|---|
| `I` | `out/dependency-validation/candidate-final-integration-LastTest.log`，最終整合重驗。附數字時為本機紀錄的行號。 |
| `G`、`S` | `out/dependency-validation/candidate-LastTest.log` 中的 GUI 與 security 組。該輪的 integration 曾有四個跨版全檔比對失敗，最終結果以 `I` 為準。 |
| `AS` | `out/dependency-validation/asan-ctest.log` 中通過的 security 及 `asan-integration-recheck.log`，各自按實際通過範圍引用。 |
| `H13` | `out/dependency-validation/candidate-audio-compared.csv`，13 個解碼輸出的更新前後 SHA-256 比對。 |
| `D` | [698f7c1 相依更新驗收](dependency-update-2026-12-13.md)，含建置、靜態分析、測試與授權收集。 |
| `R` | [0.1.1 發布驗證](release-verification.md)，屬歷史產物與歷史回歸。 |
| `M` | [階段 C 人工驗收清單](manual-acceptance.md)，列操作及預期。單獨出現時不等同已執行。 |
| `P1` | [P1 驗收紀錄](p1-core-feature-verification.md)，含 `p1_core_features`、GUI／CLI 與 ASan 的代表回歸證據。 |
| `P3` | [P3 驗收紀錄](p3-gui-cli-verification.md)，含前端對照、原生 GUI 操作及受限子資料夾回歸。 |
| `P2` | [P2 驗收紀錄](p2-format-compatibility-verification.md)，含 `p2_format_compatibility` 及 >4 GiB 容器全檔往返。 |

矩陣中省略目錄的 SDK 標頭或實作均能在 `third_party/MAC_SDK/Source/MACLib`、`Source/Shared` 或 `Source/Console` 對照。官方範例以 `third_party/MAC_SDK/Compress`、`Decompress`、`Analyze` 為根。本次採用原始碼與繼承的驗收證據，未重新編譯、執行程式測試或安裝候選版。外部審查的歷史發現先與 `a390238`、現行原始碼及 `S` 對照。來源別名、GUI 未修改標籤、背景操作跨文件、CLI tag 取消及 WIC 縮圖等歷史問題已有處理與回歸證據，現況以基準程式碼為準。

## 基準的實作與規格差異

### 編解碼、容器與相容性

`ape-core/src/core.cpp:417`、`:462`、`:474`、`:487` 直接呼叫 SDK 的檔案 API。`read_info` 分別取得 APE 格式版本與編碼器版本。13.50 和 13.61 的四個樣本雙向解碼全檔相同，跨版 APE 位元組差異限這組樣本的編碼器版本欄位。同版 APE 比對的參考工具為同 SDK 編出的 Console。舊 APE 解碼已保留 SDK 相容路徑，但合成的 3.97 唯讀拒寫案例無法證明真實舊檔可完整解碼。見 A01–A10。

格式支援要區分檔名、原始容器、PCM 子型及實測矩陣。GUI 與 CLI 已接 `.aifc`、`.au`、`.snd`、`.caf`，但 AIFC、SND／AU、CAF 沒有完整往返證據。SDK 的 1–32 聲道是編碼參數檢查，已驗證的聲道代表值為單聲道、立體聲與 5.1。已驗 PCM 代表含整數 8／16／24／32-bit、32-bit 浮點與 96 kHz。取樣率與聲道組合、WAVE_FORMAT_EXTENSIBLE 聲道遮罩、音訊或輸出跨 2／4 GiB 仍應依容器分別驗證。SDK 的 8 MiB 原始標頭／尾部保護限額與音訊資料大小是不同限制。副檔名還原依容器類別，RF64 常見為 `.wav`，AU/SND 由 `.snd` 規則處理。見 A15–A26。 [官方支援格式](https://www.monkeysaudio.com/help.html) · [SDK 版本紀錄](https://www.monkeysaudio.com/versionhistory.html)

SDK 有 `CompressFileW2` 未知長度參數、可接 `IAPEIO` 的低階介面與 `GetData`／`Seek`。現行程式使用一般檔案及具名暫存檔，沒有串流正規入口。stdin 是最貼近 CLI 轉檔用途的候選；stdout、任意區段及嵌入式 API 各有自己的輸出與驗收契約。現行應用沒有公開這些能力。見 A11–A14。

現行檔案模式已將壓縮等級、每檔執行緒、快速驗證、進度與取消接到 SDK。`CompressFileW2` 的 `IID3v2Tag` 由呼叫端提供分析介面，專案目前自行解析及另行寫入 APEv2。`CreateIAPEDecompress` 在共用資訊流程採唯讀、先分析標籤並關閉整檔讀入選項。`IAPECompress::Start`／`StartEx` 的自訂 I/O、標頭資料與資料量界線，以及 `GetData` 的處理參數屬低階用法，可隨 A12 或 A13 一起評估。官方應用程式的自動驗證、失敗停止、作業優先權亦可由宿主組合，其存在不會改變檔案 API 的專案承諾。 [官方應用程式處理選項](https://www.monkeysaudio.com/help.html)

### 標籤、APL 與資料保全

APEv2 文字與封面、ID3v1 合併與保留、Cuesheet 欄位，以及編碼時轉入來源 ID3v2／LIST INFO 均有代表性證據。APEv1 的獨立正樣本仍缺。CUE 是文字匯入、儲存及匯出；規格 §5.5.1 提過 CUE 產生 APL，原廠對應實作位於 `Source/MAC/APLHelper.cpp` 的 MFC 應用程式層。依本次範圍列為延後，既有 APL 讀取與 Cuesheet 保留。合法 APL 可顯示片段資訊、讀標籤、解碼、完整驗證。若要對使用者承諾 APL 重新壓縮，先確認即使壓縮等級相同仍產生片段，以及輸出標籤與音訊範圍。見 T01–T11、L01–L04。

| 優先 | 靜態查證及影響 | 既有保護與待補證據 |
|---|---|---|
| P0：同批輸出碰撞 | CLI `assign_outputs` 與 GUI `output_for` 可為不同輸入產生同一目標。兩端派工集合目前追蹤來源身分；在目標已存在時採覆寫，第二個工作可取代前一個工作已成功提交的結果。 | 既有測試驗證輸出碰到同批來源時拒絕。缺少兩個不同工作共享輸出目標的專用回歸。見 U03。 |
| P0：標籤儲存的失敗回復 | `write_tags_unchecked` 在 SDK 原地寫入失敗時呼叫 `write_tail`，沒有處理回傳值。保留 ID3v1 的流程在 APEv2 存檔後才附回 ID3v1，附回失敗時可以回報失敗而留下已變更的檔尾。 | 既有測試涵蓋唯讀、既有格式保護與正常寫入。缺可控 I/O 失敗後對原檔雜湊、錯誤結果及回復狀態的證據。見 T08。 |
| P2：去重後錯標缺檔 | CLI `expand_inputs` 的 `add` 遇到重複名稱提前返回，呼叫端仍可能把缺檔狀態設在 `tasks.back()`，實際指向最後一個別的工作。 | 既有測試分別涵蓋重複與缺檔。缺同一批輸入同時含兩者時的狀態與結束碼驗證。見 S02。 |

以上是可追讀的程式行為與風險評估，動態結果須由各項驗收建立。本次保留已驗證的 APL／seek table／標籤界線和 WIC 資源控制。既有 ASan 與靜態分析支持代表案例，正式 Quick 預檢仍受本機 Windows 檔案驗證器限制。 [0.1.1 安全回歸](release-verification.md) · [基準安全檢查](dependency-update-2026-12-13.md#授權與安全性)

### GUI、CLI、路徑及交付

- 結果對等已有自動證據，入口仍有差異。GUI 會收 `.apl` 的資料夾項目，CLI 遞迴只收 `.ape`；兩者的掃描皆未收 SDK 可辨識的 `.mac`。採模式別政策可保留 APL 唯讀限制。GUI 提供逐項與總體進度，CLI 在單一工作且為終端機輸出時提供即時進度，JSON 與結束碼給自動化使用。原生拖放、標籤對話方塊、長工作操作取消、高 DPI 與視覺仍須以候選版互動驗收。見 U01–U14。
- 中文、空白及帶引號的路徑已有測試。`\\?\` 別名測試與超過 260 字元的合法路徑是不同案例。一般檔案的 UNC 入口與 APL 內嵌 UNC 的禁止政策也須分開。8.3 在本機未能驗證，補充平面檔名與實際長路徑需在對應 Windows 設定與 GUI／CLI 入口各驗。見 U10–U11。
- 目前工作規劃會降併發工作數，但每檔執行緒多於邏輯處理器時仍至少派一件工作，因此不符合 CLI 說明宣稱的絕對乘積上限。遞迴及相對路徑也缺巢狀樣本的驗收證據。見 U15–U16。
- 現有腳本可產生 ZIP、三語 MSI、第三方授權及 SHA-256。`dist` 的 0.1.1 ZIP 及三份 MSI 本次均與本機 `SHA256SUMS.txt` 相符。0.1.1 有 80 項歷史 MSI 自動驗收，8 項人工操作紀錄來自更早的 0.1.0。後續全域 WiX 規則指定單一英文 MSI，應保留固定 UpgradeCode，驗收歷史三語任一舊包升級至英文包。基準只驗證 Release 與授權收集，未驗最終候選 ZIP 或 MSI。README 宣稱 Windows 10／11，技術規格的目標平台是 Windows 11，Windows 10 是否列為正式支援須有明確決定與對應證據。見 D01–D05。 [封裝腳本](../tools/package/package.ps1) · [既有安裝驗收](release-verification.md#6-msi-實機測試需要你操作)

## v1.0.0 仍需完成的項目

先完成兩項 P0，接著確立並驗證正式支援的格式與 Windows 範圍，再處理 GUI／CLI 入口差異及文件。最後以同一候選提交建置、測試及封裝，驗證 ZIP、單一英文 MSI、授權資料與升級鏈。是否納入 stdin 可按使用需求決定；其他低階 API 與官方 MFC 功能不構成 v1.0.0 必要條件。各工作相依、難度、風險與通過條件見 [後續開發路線圖](development-roadmap.md)。
