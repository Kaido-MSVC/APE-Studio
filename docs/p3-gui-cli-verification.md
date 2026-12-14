# APE Studio P3 GUI／CLI 驗收

**P3 PASS／GO。**

開發基準為 `14920b8105fb77d6237eb12d7f8990ea7cf581f2`，沿用 P0～P2 的資料保全、SDK 功能與格式驗收。驗收環境為 Windows 11 x64 26200、MSVC 14.52.37025、CMake／Ninja、C++23、Monkey’s Audio SDK 13.61 與 Slint 1.19.1。使用原有 Release 與 ASan 快取。 [P0](p0-data-preservation-verification.md) · [P1](p1-core-feature-verification.md) · [P2](p2-format-compatibility-verification.md)

## 功能對照

| 功能 | GUI | CLI | 驗收 |
|---|---|---|---|
| PCM 容器輸入 | 編碼選擇器提示 WAV／WAVE／RF64、AIFF／AIFC、W64、SND／AU、CAF。明確加入檔案時由 SDK 辨識檔頭。 | `encode` 使用相同的資料夾副檔名規則及明確指定檔案的 SDK 辨識方式。 | P1、P2 容器回歸，P3 的 `.WAVE` 與明確指定 `.pcm` 檔頭案例。 |
| APE 來源與資料夾 | 解碼、轉檔、驗證、資訊與標籤接受 `.ape`、`.mac`、`.apl`。掃描完成後才能啟動批次。 | 同一套讀取及批次資料夾掃描。標籤批次修改只掃描 `.ape`、`.mac`，明確指定 APL 仍由核心回報唯讀。 | P2 巢狀混合大小寫，P3 原生選擇器與 NTFS 權限拒絕實測。 |
| 編碼與重新壓縮 | 五種壓縮等級與每檔執行緒、併發設定、標籤匯入選項。 | `--level`、`--threads`、`--jobs`、`--no-import-tags`。 | 五種等級的 GUI／CLI APE 逐對 SHA-256 相同，既有標籤匯入及轉檔組通過。 |
| 解碼與 APL 片段 | 解碼還原容器，轉檔可輸出獨立 APL 音軌。 | `decode`、`convert` 使用相同核心與片段規則。 | P1 代表片段與同級輸出、P2 容器與歷史 APE、13 個基準解碼雜湊。 |
| 完整性驗證 | Quick 與 Full，顯示實際採用的驗證方式。 | `--mode quick\|full`，可從 JSON 讀取實際方式。 | P1／P2 舊版與 APL 回退、既有 GUI 與 CLI 損毀判定回歸。 |
| 輸出與碰撞 | 來源旁或自訂資料夾，同資料夾重新壓縮在檔名附上壓縮等級。 | 支援單檔明確指定輸出檔名，`convert` 必須提供輸出路徑。 | 兩端共用失敗、略過、編號改名、覆寫與來源保護。P0 保護硬連結、來源別名、不同工作碰撞與獨立目的地。 |
| 狀態與取消 | 顯示單筆及整批進度、成功、失敗、略過、取消。取消或關閉時等待進行中的工作完成清理。 | 文字結果可即時從管線讀取。JSON 提供固定狀態、錯誤識別碼、批次摘要與結束代碼。取消透過 Ctrl+C／Ctrl+Break。 | 實際 GUI 操作及雜湊核對，P3 CLI 部分成功、無效及互斥參數、輸出通道與 Ctrl+Break。 |
| 資訊與標籤 | 原生選檔、資訊、標籤編輯、封面、Cuesheet。切換檔案或關窗前確認未儲存修改。 | `info`、`tag show\|set\|clear\|export-cover\|export-cue`。 | 原生選擇器開啟 `.MAC`，GUI 寫入文字欄位，CLI 讀回並比對完整解碼雜湊。P0／P1 維持標籤交易及唯讀政策。 |

共用掃描依操作選取副檔名，維持每個來源根目錄的相對結構。列舉失敗的路徑有自己的結果，可讀的同層工作繼續。遞迴子資料夾的重新解析點不會展開，避免經由 junction 走入其他目錄或形成循環。 [輸入掃描](../ape-core/src/batch.cpp#L63) · [CLI 依輸入建立工作](../ape-cli/src/main.cpp#L327)

GUI 背景掃描與轉檔互斥。開始時擷取佇列與設定快照，連同本次重試略過的來源一起建立 `SourceSet`，所有輸出仍經 P0 的 `OutputPlan` 與暫存提交。換模式會清除舊狀態並保留來源。關窗會先要求取消，待派工回收且完成清理後才關閉。 [GUI 掃描與派工](../ape-gui/src/queue_controller.cpp#L231) · [關窗回呼](../ape-gui/src/main.cpp#L343)

CLI 將 `--` 後的值保留為檔名，標籤命令也接受等號寫法。帶值的開關、缺少值及操作不支援的參數回報結束代碼 2。遇到部分失敗時，仍輸出其他已處理項目的結果。文字批次每筆結果會刷新 stdout，呼叫端可在下一個工作進行時發出 Ctrl+Break。 [CLI 參數與派工](../ape-cli/src/main.cpp#L208) · [P3 回歸](../tests/p3-tests.ps1) · [GUI／CLI 操作說明](cli.md)

## GUI 桌面實測

由 Codex 以 agent-desktop 操作 Release 的實際視窗，使用獨立設定資料夾。證據存於本機 `out/p3-validation/desktop/`。

| 操作 | 實際結果 | 證據 |
|---|---|---|
| 檔案總管拖放 | 先拖入 1 個 WAV，再拖入含 2 個 WAV 的資料夾，畫面依序顯示 1 與 3 筆。首次測到拖放無反應，修正 `CF_HDROP` 控制代碼後重新執行同一操作。 | `after-file-drop.json`、`after-folder-drop.json`。 [拖放程式](../ape-gui/src/win32_drop_target.cpp#L66) · [Microsoft CF_HDROP 格式說明](https://learn.microsoft.com/en-us/windows/win32/shell/clipboard#cf_hdrop) |
| 佇列、鍵盤與清空 | 將焦點移到列的選取方塊，按空白鍵勾選，以「移除選取」從 3 筆降為 2 筆。另以原生資料夾選擇器加入 120 筆，使用「清空」回到空佇列。 | `keyboard-selected-final.json`、`after-remove-final.json`、`scaled-120.json`、`after-clear.json`。 |
| 進度、取消及關窗 | 第一筆已成功，第二筆建立暫存目錄後按取消。第二、三筆顯示取消，開始按鈕恢復。重啟剩餘 2 筆後，在有暫存輸出時關窗，程序正常結束。兩輪都確認既有目的檔雜湊相同、無殘留暫存。首輪另逐檔比對來源 SHA-256。 | `running.json`、`after-cancel.json`、`cancel-preservation.json`、`before-inflight-close.json`、`close-preservation.json`。 |
| 資訊、標籤及未儲存確認 | 兩個原生選擇器的預設篩選均列出 `.MAC`。資訊頁顯示格式版本及取樣率。GUI 加入 `Title=P3 標籤驗收`，關窗提示選擇保留後再儲存。CLI 讀回完全相同的值，修改前後的解碼 WAV SHA-256 均為 `1A92CF8B551FE72108D1A8DB5815FF03DF6A576EDF66E050D14ED066921B60FB`。 | `information-opened.json`、`tags-picker.json`、`tags-discard-prompt-final.json`、`tags-cli-confirm.json`、`tag-pcm-hashes.csv`。 |
| 縮放、清單及語言 | 100% 淺色與 125% 深色實際視窗。以 Slint 125% 啟動後，拖拉原生視窗邊框至最小尺寸，UIA 回報 1200 × 850 實體像素的視窗內容區域，對應 960 × 680 邏輯像素。120 筆清單可呈現 Unicode 與長檔名省略號，UIA 保留全名。於執行中切換繁中、日文並確認頁籤更新。 | `before-fixed-drag.json`、`scaled-minimum.json`、`queue-125-120-items.png`、`language-zh-TW.json`、`language-ja.json`。 |

125% 由 `SLINT_SCALE_FACTOR=1.25` 套用於實際執行的視窗，Windows 桌面的縮放維持 100%。GUI 可及性驗證涵蓋 UIA 控制項、焦點及空白鍵選取，實際螢幕閱讀器與系統多螢幕 DPI 切換仍未驗證。

## 建置、回歸與安全性

| 項目 | 結果及本機證據（`out/p3-validation/`） |
|---|---|
| Release | Windows x64 Release 建置成功。首次完整 CTest **8／8**，146.04 秒。修正原生拖放及 CLI 文字刷新後，最終 Release CTest **8／8**，120.96 秒。見 `release-final.log`。 |
| ASan | 完整 CTest **7／7**，274.03 秒，含 P0、P1、P2 與新增的 P3。CLI 文字刷新後增量建置並重跑受影響的 `p3_gui_cli`，**1／1**，6.62 秒。既有 ASan preset 涵蓋 CLI 與共用核心。見 `asan.log`、`asan-p3-final.log`。 |
| 解碼 SHA-256 | **13／13**，原基準、P2 與本次 Release 的輸出完全相同。逐檔紀錄見 `audio-hashes.csv`。 |
| MSVC 靜態分析 | 變更的 8 個 C++ 翻譯單元用 `/analyze:only`，以 `14920b8` 對照。既有 `wWinMain` C28251 SAL 註釋警告仍在，無新增警告。見 `sast-*.log`。 |
| 一般防禦性審查 | 已檢查掃描錯誤歸屬、Windows 來源及目的地身分、暫存提交、Ctrl+Break、GUI 工作回收與標籤存檔互斥。沿用既有 CTest 安全組、P0～P2 與 ASan 驗證資料保全。 |
| 正式 Cloudflare Quick | **incomplete**。使用 Quick 預檢設定重跑既有兩個驗證器，皆結束代碼 1，主機缺 Windows 的 no-follow／nonblocking 檔案保護。正式漏洞挖掘與最終覆蓋度檢查未執行。見 `quick-preflight.log`。 |

初次以管線接收 CLI 文字結果時，緩衝使 Ctrl+Break 測試直到批次已完成才取得首筆輸出。修正為每筆結果刷新 stdout 後，新增回歸證明首筆成功、後續取消、結束代碼 130、原輸出雜湊保留且無暫存殘留。ASan 的新增 P3 測試也包含同一案例。

## 功能分類與涵蓋率

| 指標 | P2 基準 | P3 |
|---|---:|---:|
| 矩陣項目 | 67 | 67 |
| COMPLETE | 39 | 43 |
| PARTIAL | 5 | 3 |
| MISSING | 4 | 4 |
| UNVERIFIED | 8 | 6 |
| OUT OF SCOPE | 5 | 5 |
| EXTRA | 6 | 6 |
| SDK 功能涵蓋率 | 31／35（88.6%） | 31／35（88.6%） |
| SDK 功能充分驗收率 | 29／35（82.9%） | 29／35（82.9%） |
| 已實作功能驗收覆蓋率 | 45／58（77.6%） | 49／58（84.5%） |

U05、U06、U16、S02 提升為 COMPLETE。四項皆屬應用程式入口、操作或列舉，因此 35 項 SDK 能力的分子與分母維持原口徑。 [功能矩陣](feature-matrix.tsv) · [功能差異盤點](feature-gap-analysis.md)

## 剩餘範圍與版本識別

本次 GUI 未跑完所有封面及 Cuesheet 的跨文件操作排列。原生跨螢幕 DPI、螢幕閱讀器、跨安裝升級設定、Windows 10、8.3 別名、跨主機 SMB、壓縮後 APE 超過 2／4 GiB 均維持未驗證。stdin 與 CUE 轉 APL 維持延後。

本報告與實作由同一個本機 P3 提交交付。工作在 P3 停止，未執行 P4 稽核、P5 安裝驗收、推送或發布。可用下列指令取得新增本報告的完整提交識別碼。

```powershell
git log -1 --diff-filter=A --format=%H -- docs/p3-gui-cli-verification.md
```
