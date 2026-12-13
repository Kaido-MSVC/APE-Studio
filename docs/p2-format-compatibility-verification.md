# APE Studio P2 格式與相容性驗收

**PASS／GO（本機 P2 開發）**。報告對應的 P2 提交可用 `git log -1 --format=%H -- docs/p2-format-compatibility-verification.md` 查得。

2026-12-14 以 `a2543c6` 為開發基準，開始時 Git 工作目錄乾淨。基準的 P0、P1 均為 PASS／GO。驗收環境為 Windows 11 x64 組建 26200、NTFS、MSVC 14.52、C++23、CMake 4.5.1、Ninja 1.13.2、Monkey’s Audio SDK 13.61、Slint 1.19.1，沿用現有 Release、ASan 建置快取。 [P0 驗收](p0-data-preservation-verification.md) · [P1 驗收](p1-core-feature-verification.md)

## 格式驗收矩陣

下表的正樣本使用逐檔資料比對，完整容器 SHA-256 涵蓋 PCM、檔頭、補齊、標籤或容器尾端資料。音訊資訊另核對實際音框數、聲道、取樣率、位元深度與整數／浮點類型。驗收組合依容器規格、已支援子型及既有回歸選取。 [P1 測試](../tests/p1-tests.ps1) · [P2 測試](../tests/p2-tests.ps1)

| 格式或邊界 | 音訊或操作樣本 | 證據與限制 |
|---|---|---|
| APE 3.97 | 真實 44.1 kHz／16-bit 立體聲 | 沿用 P1 正樣本，quick 回退 full；CLI 與 GUI 完整 PCM 符合 FFmpeg 參考雜湊。 |
| APE 3.98 | 原廠 v3.98 編碼器產生，格式 3980，44.1 kHz／16-bit／立體聲、1,024 音框 | quick 與 full 驗證均通過，解碼 WAV 符合原始輸入的完整 SHA-256。 |
| APE 3.99 與較新編碼器 | 歷史 3.99 樣本及 13.50／13.61 | 歷史 3.99 的 quick、full 及完整 PCM 通過。既有整合測試與數位簽章有效的原廠 13.50 雙向驗證，13.61 核對完整雜湊。 |
| WAV／WAVE | P1 的 8／16／24／32-bit 整數與 32-bit 浮點，加驗 8 kHz／8-bit／單音框、單聲道至 32 聲道代表 | 單音框含 RIFF 對齊與後續 JUNK，五級壓縮都以全檔雜湊及 quick／full 驗證。33 聲道、空音訊、64-bit 浮點 WAV 與截斷 WAV 回報失敗。 |
| WAVEFORMATEXTENSIBLE | 8 聲道／192 kHz／20 個有效位元存於 24-bit，32 聲道／384 kHz／32-bit | 完整 WAV 保留聲道遮罩、有效位元與 PCM。聲道數及取樣率各有代表，未測所有交叉組合。 |
| AIFF | P1 的 16-bit 加驗 8-bit 大端序有號 PCM、奇數音框、非零 `SSND offset`，含前後 ANNO | 容器全檔相同，偏移資料與對齊位元組留在容器，音框數只計 PCM。 |
| AIFF-C | P1 的 `NONE` 16-bit，加驗 `sowt` 24-bit 小端序與 `fl32` 32-bit 浮點 | 整數、浮點標示、檔頭與尾端資料通過；沿用 P1 的 `ulaw` 拒絕。 |
| SND／AU | P1 的 16-bit，加驗 8／24-bit 大端序整數及 32-bit 浮點 | 保留註解與完整 PCM；截斷 AU 及 μ-law 拒絕。 |
| CAF | P1 的 16-bit 小端序（有長度／EOF），加驗 24-bit 大端序與 32-bit 大端序浮點 | 音框數、非零編輯計數及尾端 free 區塊正確。實測拒絕不完整音框及 AAC。 |
| W64 | 16-bit 基準、8-bit 五音框與補齊、WAVEFORMATEXTENSIBLE 32-bit 浮點 | 容器和浮點資訊一致，拒絕未支援的 Extensible GUID。另驗大於 4 GiB 的完整往返。 |
| RF64 | 16／24-bit，含 `ds64`、小檔與大於 4 GiB | 64 位元長度及 PCM 音框數和全檔雜湊相符。標準 RIFF 超過其容器長度時拒絕。 |
| APE 標籤 | P1 的 APEv1／CP950 到 APEv2；P2 的中日文、重音及補充平面 Unicode，另含任意二進位及唯讀旗標 | APEv2 文字可更新，保留未編輯資料。唯讀欄位拒絕修改，編輯後音訊與容器全檔相同。 |
| APL | P1 部分與完整映像；P2 驗第一及最後一音框、`Finish Block=-1`、空／反向／超界區段 | 有效區段 PCM 及 WAV 檔頭精確，無效區段未提交輸出，來源映像雜湊維持一致。 |
| Windows 路徑 | 中文、補充平面字元、方括號、單引號、超過 260 字元 | CLI 驗 `\\?\` 與一般寫法。GUI 佇列實際解碼長路徑。Windows 當時啟用 `LongPathsEnabled`。 |
| 直接 UNC 與別名 | 本機 `\\localhost\D$\...` 直接輸入、長路徑的有／無字首別名 | 直接 UNC 解碼全檔相同。UNC 與長路徑別名指回來源時拒絕覆寫。測試磁碟區未取得 8.3 別名。 |
| 檔案與目錄錯誤 | 截斷 APE、不支援檔案、缺檔、重複缺檔與有效檔混合 | 截斷 APE 驗證拒絕、解碼未提交；重複缺檔只歸屬該筆，合法工作仍成功。 |
| GUI／CLI 批次 | 混合大小寫 `.ape`、`.mac`、`.apl`、巢狀同名以及自訂輸出 | 兩端處理相同的工作集合，保留相對目錄與結果雜湊。手動高執行緒以邏輯處理器數為上限。 |

### 3.98 樣本來源

以 Internet Archive 的 2004-04-19 原廠發行檔存檔取得 v3.98 命令列編碼器。存檔內容的 SHA-1 Base32 與檔案索引的 `OBNRS5CNWY4NSQ5VFOHUH3KCHTGBYJ47` 相符，安裝檔 SHA-256 為 `7C33D4671BF4B4587D7D083D0CBF7FF5B8DD3BD85E8144157E55945C34C70595`。以 portable innoextract 1.9 解包領出命令列工具，編碼命令為 `MAC.exe reference.wav reference.ape -c2000`。專案僅收自行產生的音訊測試向量。 [原廠發行檔歷史存檔](https://web.archive.org/web/20040419221045/http://www.monkeysaudio.com/files/MAC_398a1_F.exe) · [innoextract](https://constexpr.org/innoextract/) · [3980 測試向量](../tests/fixtures/legacy-3980.ape)

參考 WAV 使用自製的 1,024 個有號 16-bit 小端序立體聲音框。以從 0 起的音框索引 `i` 產生左右聲道，分別為 `((i * 91 + 7) % 2048 - 1024) * 11` 與 `((i * 43 + 15) % 2048 - 1024) * 7`，填入標準 44 位元組 PCM WAV 檔頭。來源 WAV 全檔 SHA-256 為 `1A92CF8B551FE72108D1A8DB5815FF03DF6A576EDF66E050D14ED066921B60FB`，3980 APE 為 `905C098F1F631C3EEEB1145BD3CCE31CC743EF22FF12B51BDE52134F3C2DEFF4`。

### 超過 4 GiB 的驗收

RF64 與 W64 各以 4,294,971,392 位元組的 48 kHz／16-bit／立體聲 PCM 驗證。使用 NTFS 疏鬆輸入，頭尾寫入已知非零 PCM，輸出資料夾啟用 NTFS 壓縮。兩個輸入各配置 131,072 位元組，APE 各配置 77,824 位元組。逐檔串流計算完整容器 SHA-256，核對解碼、原樣本、64 位元容器長度和音框數，並確認 quick 通過。正樣本在 P2 候選建置完成，最終建置另驗傳統 RIFF 的拒絕界線。測畢清理大型輸入和輸出。 [EBU RF64 規格](https://tech.ebu.ch/docs/tech/tech3306v1_1.pdf)

| 格式 | P2 完整容器 SHA-256 |
|---|---|
| RF64 | `988D15D7620ACDB102C21F5EF26B9642B41B9F9DAC98EBA934247D7E496936DA` |
| W64 | `4E4FE7EC381E2326E316FB7B11118ABDB305CD2AB04EDD19901CF6D8277208D9` |

## 實作修正

- SDK 音訊來源依未對齊的實際長度計算 WAV、AIFF、W64 音框，將補齊和 AIFF 的 `SSND` 偏移留在原始容器。WAV／W64 查驗 Extensible PCM 子型、取樣及區塊界線；SND、CAF 的宣告資料範圍或 PCM 對齊異常時回報錯誤。SDK 仍透過 `CompressFileW2`／`DecompressFileW2` 編解碼。 [WAVInputSource.cpp](../third_party/MAC_SDK/Source/MACLib/WAVInputSource.cpp)
- APL 區段先解析完整的整數欄位，再用 SDK 所讀取的映像音框數核對有效範圍。保留終點 `-1` 的檔尾語意，以及 P0 的來源身分與輸出規劃。 [APELink.cpp](../third_party/MAC_SDK/Source/MACLib/APELink.cpp) · [MACLib.cpp](../third_party/MAC_SDK/Source/MACLib/MACLib.cpp)
- GUI、CLI 增加 Windows 長路徑 manifest。佇列的 APE 輸入副檔名以 SDK 的判斷為準，CLI 去重時將缺檔錯誤留在該筆輸入。兩端依處理器數限制工作與執行緒。 [Windows 長路徑文件](https://learn.microsoft.com/en-us/windows/win32/fileio/maximum-file-path-limitation) · [CLI 輸入](cli.md#輸入)
- P2 整合重驗發現 Windows 在暫存檔已刪除、但目錄尚未變空時，有機會回報錯誤 145。標籤交易遇此狀態時只重試該暫存目錄，最多額外等待 100 毫秒。資料提交、備份身分與真正清理失敗的回報維持原契約。新增受控的延時關檔回歸。 [標籤交易](../ape-core/src/tag.cpp#L442) · [資料保全測試](../tests/p0_tag_tests.cpp)

## 統計口徑與涵蓋率

| 分類 | P1 基準 | P2 |
|---|---:|---:|
| COMPLETE | 36 | 39 |
| PARTIAL | 6 | 5 |
| MISSING | 4 | 4 |
| UNVERIFIED | 10 | 8 |
| OUT OF SCOPE | 5 | 5 |
| EXTRA | 6 | 6 |
| **合計** | **67** | **67** |

| 指標 | P1 基準 | P2 |
|---|---:|---:|
| SDK 功能涵蓋率 | 31／35（88.6%） | **31／35（88.6%）** |
| SDK 功能充分驗收率 | 27／35（77.1%） | **29／35（82.9%）** |
| 已實作功能驗收覆蓋率 | 42／58（72.4%） | **45／58（77.6%）** |

A24、U11、U15 具充分驗收證據，其中 A24 與 U11 計入原有 SDK 分母。A25 保留壓縮後 APE 大檔的未驗證狀態，U16 保留子資料夾權限情境的未驗證狀態。分母依原功能矩陣計算，包含四個尚未實作的 SDK 項目。 [功能矩陣](feature-matrix.tsv)

## 回歸、靜態分析與審查

| 驗收 | 狀態 | 本機證據（`out/p2-validation/`） |
|---|---|---|
| Windows x64 Release | GUI、CLI、SDK 與測試工具建置成功。 | `build-release-final.log` |
| Release CTest | **7／7** 通過，128.88 秒，含既有六組及新增的 P2。 | `ctest-release-final.log`、`release-LastTest.log` |
| ASan | 既有 CLI／核心 ASan preset 建置成功，**6／6** 通過，277.33 秒，含新增的 P2。 | `build-asan-final.log`、`ctest-asan-final.log`、`asan-LastTest.log` |
| P0 與 P1 | Release 與 ASan 各重驗原有專屬回歸，P0 輸出保全、失敗回復與新增的延時關檔測試，以及 P1 六項功能皆通過。 | CTest 的 `p0_data_preservation`、`p1_core_features` |
| 13 個解碼 SHA-256 | **13／13**，最終 Release 整合測試產物逐一符合原基準與 P1 雜湊。 | `audio-hashes.csv` |
| 大檔 | RF64／W64 正樣本的完整 SHA-256 一致，最終 CTest 的傳統 RIFF 上限拒絕通過。 | `large-compat-final.log`、`release-LastTest.log` |
| MSVC 靜態分析 | 以 `/analyze:only` 比對七個修改的翻譯單元及基準。未新增警告。既有 C6287 一筆與 W64 C6239 兩筆維持原狀。 | `sast-summary.log`、`sast-final-summary.log`、`sast-*.cpp.log` |
| 台灣繁體中文用語 | 變更的文件與 P2 腳本通過 `zhtw-guard check --strictness default`。 | `zhtw-check.log` |
| 相依掃描 | `cargo audit` 0.22.2 使用本機 RustSec 資料庫，基準工作區的一筆 `curve25519-dalek` 通報及十筆停止維護提示維持原狀。既有 Windows 依賴圖顯示該通報套件未參與候選建置。 | `cargo-audit.json`、[相依更新紀錄](dependency-update-2026-12-13.md#授權與安全性) |
| 正式 Cloudflare Quick | Full Audit Mode 配置為 **quick**，狀態 **incomplete**。兩個驗證器均回傳 1，缺少 Windows no-follow／nonblocking 檔案保護，於預檢停止。漏洞挖掘與最終覆蓋度檢查均未執行。 | `quick-preflight.log`、本機 `security-audit-skill/APE-Studio/run-3/run-metadata.json` |

一般防禦性審查聚焦容器長度、PCM 對齊、APL 數值與映像邊界、Windows 來源別名、暫存和標籤交易。依目前證據，審查範圍內沒有尚待處理的放行阻礙。正式 Quick 的預檢限制獨立保留。

首輪 Release 與 ASan 的整合測試出現標籤結果斷言失敗。診斷重跑確認標籤已提交，暫存目錄清理曾收到 Windows 錯誤 145；最終建置包含限時清理重試與延時關檔回歸，兩組完整 CTest 均已通過。

## 重跑方式

```powershell
pwsh -NoProfile -File tests/p1-tests.ps1 -FetchLegacy
ctest --test-dir out/build/release --output-on-failure
ctest --test-dir out/build/asan --output-on-failure
pwsh -NoProfile -File tests/p2-tests.ps1 -BinDir out/build/release/bin -WorkDir out/p2-validation/large-work -Large
```

請在 MSVC x64 開發環境執行 ASan 測試。Release GUI 測試會短暫開啟應用視窗。大檔往返需可啟用 NTFS 疏鬆檔及壓縮的磁碟區。直接 UNC 代表使用本機可存取的管理共用資料夾。

## 未驗證項目與後續

- 壓縮後 APE 本身跨 2／4 GiB、高熵大檔與完整容器組合的全排列尚待驗證。3.97、3.98、3.99 與 13.50／13.61 為本階段的歷史及跨版代表。
- 無 8.3 別名的磁碟區無法執行該案例。跨主機 SMB、Windows 10、受限子資料夾與原生選擇器的人工互動保留給後續驗收。P2 的直接 UNC 證據來自本機 SMB。
- stdin、CUE 轉 APL、通用二進位標籤的公開編輯介面維持延後。GUI 改版、MSI 與正式發布留在後續階段。
