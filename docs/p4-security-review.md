# APE Studio P4 安全審查

審查基準為 `55200c09e4a111582669d7faf35f687bf046873f`。沿用 P0～P3 的威脅模型，檢查 Windows x64 上以目前使用者權限執行的 GUI／CLI、共用音訊核心及實際連結的第三方元件。輸入包含使用者選取的本機檔案、直接 UNC、外部音訊與中繼資料。候選版維持 C++23、Monkey’s Audio SDK 13.61、Slint 1.19.1 與既有鎖定相依。P4 回歸及判定見 [發布前回歸驗收](p4-regression-verification.md)。

## 確認缺陷與修正

| 編號、分級 | 受影響行為 | 修正與驗收 |
|---|---|---|
| P4-01 高，已修正 | APE 描述區塊與 PCM 宣告在尺寸驗證前進入帶符號運算及型別轉換。無法表示的音訊結尾可能使標籤範圍判定失真。SDK 也接受由共用核心擋下的不完整 seek table。 | 在共用核心檢查 64 位元範圍，在 SDK 先驗 PCM 規格、音框與索引數，再計算資料長度。時間和位元率在轉為較窄欄位前先檢查範圍。延續較舊版本與 32 聲道、384 kHz 回歸，新增 2／4 GiB 與 64 位元算術邊界檢查，ASan 直接驗 SDK 的接受／拒絕結果。 [共用核心](../ape-core/src/core.cpp) · [範圍函式](../ape-core/src/internal.h) · [SDK 標頭](../third_party/MAC_SDK/Source/MACLib/APEHeader.cpp) · [測試](../tests/core_tests.cpp) |
| P4-02 高，已修正 | APE 快速驗證按描述區塊長度配置整段緩衝，且單次 Read 的成功狀態不能保證填滿指定長度。完整驗證 APL 時，也缺少對映像檔尾端標籤範圍的同等檢查。 | Quick 改以單一 16 KiB 緩衝串流計算相同 MD5，確認範圍與每次實際讀取量後才加入雜湊，持續檢查取消。APL 驗證同時檢查連結檔及映像檔的標籤範圍。驗 Quick／Full、損毀與截斷拒絕、合法 APL 及 13 個解碼雜湊。 [SDK 快速驗證](../third_party/MAC_SDK/Source/MACLib/MACLib.cpp) · [共用驗證入口](../ape-core/src/core.cpp) |
| P4-03 中，已修正 | AIFF／AIFF-C 的 COMM 延伸資料曾經整段配置，只使用前四個位元組來判斷壓縮類型。大型區塊會放大記憶體用量，且以窄整數保存區塊差值。 | 只讀實際需要的四個位元組，使用 64 位元位置跳過其他資料，保留原有容器內容與偶數補齊。既有 AIFF、AIFF-C、奇數長度、非零 SSND 偏移及截斷回歸。 [容器解析](../third_party/MAC_SDK/Source/MACLib/WAVInputSource.cpp) · [P2 回歸](../tests/p2-tests.ps1) |
| P4-04 中，已修正 | 核心與 SDK 逐位元組跳過 ID3v2 後的零填充，沒有搜尋上限，會延長前置檢查；SDK 的計數欄位也較窄。 | 兩端以 4 KiB 分段讀取，最多跳過 1 MiB 連續填充，再走原有描述區塊搜尋。超過上限的輸入無法交給 SDK 解碼。合法 ID3 資料與 APE 原有相容性回歸仍適用。 [共用核心](../ape-core/src/core.cpp) · [SDK 描述區塊](../third_party/MAC_SDK/Source/MACLib/APEHeader.cpp) |

分級針對程式實際可達的記憶體、資料保全及可用性影響。四項已有程式碼修正與對應回歸範圍。本次只在既有 13.61 整合版內修正解析及驗證，沒有升級 SDK 或相依版本。

## 其餘審查範圍

- **容器與中繼資料**。逐一核對有界的輸入區域、短讀、區塊補齊、格式及 PCM 子型。WAV、RF64、W64、AIFF、AIFF-C、SND／AU、CAF 由 P1／P2 往返及安全組複驗。APE／APL 另覆核映像路徑、區段、標籤尾端與 seek table。標籤交易保留未編輯的欄位並維持 APL／舊版的唯讀政策。
- **檔案與並行操作**。核對 `SourceSet` 的檔案身分、`OutputPlan` 的目的保留、改名提交、同目錄獨占暫存、標籤替換前的身分複查與失敗備份。標籤回復以不覆蓋意外出現的新檔為前提。既有硬連結、junction、同名碰撞、失敗回復與取消回歸仍有作用。能由其他程序同時重新指向父目錄的共用位置，仍有路徑型 Win32 呼叫間的競態視窗。
- **前端**。覆核 Win32 拖放媒介釋放、CLI 的 `--`、輸入掃描、停止旗標與工作回收。GUI 批次以快照與單執行緒 UI 更新配合背景作業，文件世代與操作票證阻擋舊封面和 Cuesheet 結果套用到新文件。檔名與中繼資料透過文字及 JSON API 顯示。前端開資料夾以 `ShellExecuteW` 直接傳入路徑，產品入口沒有組合 shell 指令字串。

## 工具與第三方元件

| 工具或項目 | 實際結果 |
|---|---|
| MSVC `/analyze:only` | 32 個第一方及可達 SDK 翻譯單元的基準分析完成，變更範圍在候選版重驗。既有 C28251、C6287、C6240、C6239 保留。過程中新出現的 C6262 以同樣大小的固定堆積緩衝處理。 |
| Cppcheck 2.14.0 | 以 Windows x64 一般檢查深度掃描 7 個 ape-core 翻譯單元。回報 SDK `CSmartPtr` 可能對含虛擬函式的型別使用 `memset`。追查標籤路徑後，清零配置用於 `char` 欄位，`IAPEIO` 透過指標指派持有，該警告的執行條件未在本版標籤路徑成立。 |
| clang-tidy 23.1.4 | 範圍為批次掃描、ID3v2 及標籤匯入。原始編譯資料庫的 C++ 模式與 clang 不相容，以等效 C++23 以上模式重試，3 個翻譯單元分析完成，無診斷。記錄見本機 `clang-tidy-final.log`。 |
| ASan | 最終 Windows x64 CLI／共用核心套件執行完整 CTest。增加 SDK 層對索引結構的邊界驗收，原本故意觸發既知錯誤的判定已改為 SDK 正常拒絕。 |
| 正式 Cloudflare Quick | **incomplete**。使用 Quick 預檢重跑兩個既有驗證器，皆回傳 1，Windows 缺少 no-follow／nonblocking 檔案保護。正式漏洞挖掘與最終覆蓋度查核均未執行。專案規則將正式 Quick 列為選用。 |
| Monkey’s Audio SDK 13.61 | 查對原廠版本、授權與本專案實際可達的原生解析路徑。保留版本隨附的 BSD-3-Clause 聲明與程式碼，並以本次靜態及動態證據評估所審查的路徑。 [版本歷史](https://www.monkeysaudio.com/versionhistory.html) · [SDK 授權](https://www.monkeysaudio.com/license.html) |
| Rust 鎖定相依 | cargo-audit 0.22.2 使用 RustSec 更新後的 `2aa72f01d9f4cb3f1a61fc63604a78a6c08caee1`。離線掃描讀到 1 筆漏洞通報與 10 筆停止維護提示。`curve25519-dalek` 與入口 `spake2` 均未出現在相符功能旗標下的 Windows `slint-cpp` 或 `slint-compiler` normal/build 圖。`chrono`、`paste`、`pin-utils` 出現在至少一個建置圖，列為追蹤項目。 [RustSec 通報](https://rustsec.org/advisories/RUSTSEC-2026-0620.html) |
| 授權與通知 | 按本機授權庫及微軟元件規則，核對專案 MIT、SDK 原始條文、Slint Royalty-free 2.0、AboutSlint、已採納的維護者回覆與既有通知收集流程。MSVC 依原廠的 Distributable Code／REDIST 範圍，實際隨附檔案核對列入 P5。 [第三方元件與授權](../dependencies.md) · [Slint 維護者回覆](https://github.com/slint-ui/slint/discussions/15247#discussioncomment-20034635) · [微軟再散布範圍](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files?view=msvc-180) |

**P4 PASS／GO。** 最終候選的 Release、ASan、資料保全及靜態分析均達到 P4 門檻。剩餘條件依下表管理。

本機工具原始紀錄位於 `out/p4-validation/`。RustSec 的登錄撤回狀態網路查詢曾逾時，採用目前已更新的通報資料庫離線核對漏洞及維護狀態，撤回狀態未完成線上驗證。Skia 的原生元件、Windows 內建 WIC 及 SDK 內嵌 C/C++ 的覆蓋以實際入口與測試為準。

## 剩餘風險與發布判定範圍

| 項目 | 分類 | 證據與限制 |
|---|---|---|
| 壓縮後的 APE 跨 2／4 GiB | DEFERRED | 已重驗 64 位元算術、既有容器與本機樣本。P2 跨 4 GiB 是 RF64／W64 的 PCM，這次沒有製造 2／4 GiB APE。矩陣 A25 維持 UNVERIFIED。 |
| Windows 8.3 別名 | NON-BLOCKING | D: 新建測試名稱沒有可用的獨立短別名。復驗長路徑、同檔身分、硬連結與 junction 的保護，保留 8.3 實測缺口。 |
| 跨主機 SMB 與換路徑競態 | NON-BLOCKING | 既有本機 UNC、檔案身分、合法覆寫和交易回復仍具代表證據。缺跨主機 Windows／NAS 操作，以及共同寫入者在提交當時改指父路徑的驗證。 |
| 多螢幕 DPI 與螢幕閱讀器 | NON-BLOCKING | 本機只有一部螢幕。本機 Slint 放大測試及 UIA 鍵盤操作仍只涵蓋這些條件，跨螢幕 DPI、實際螢幕閱讀器及安裝升級設定各自保留未驗證。 |
| GUI 封面與 Cuesheet 跨檔操作 | NON-BLOCKING | 既有文件世代、票證及 WIC 資源測試，另有共用標籤及 CLI 的內容核對。跨文件 GUI 匯入、匯出的全組合維持未驗證。 |
| Windows 10 與封裝交付 | RELEASE BLOCKER（相應宣稱與正式交付） | 現行產品規格為 Windows 11 x64。若後續發布說明要承諾 Windows 10，須有相應 Windows 10 驗收。正式 ZIP／MSI、授權文件隨附及升級鏈須經 P5 驗收。 |
| stdin、CUE 產生 APL | DEFERRED | 維持凍結前決定。 |
| 其他應用程式介面、外部轉碼與播放器 | OUT OF SCOPE | 維持產品規格所列邊界。 |

P4 本機 Git 提交可用 `git log -1 --diff-filter=A --format=%H -- docs/p4-security-review.md` 取得。此報告對應同一提交的最終候選，不改寫 P0～P3 的歷史紀錄。
