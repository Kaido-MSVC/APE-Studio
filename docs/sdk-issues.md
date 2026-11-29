# Monkey's Audio SDK 已知問題與 ape-core 對策

適用版本：Monkey's Audio SDK 13.50（`third_party/MAC_SDK`，與官方安裝檔內附的 `MAC_1350_SDK` 逐檔相同）。

以下問題於 2026-11-29 實作階段 B 時，依 SDK 原始碼發現並以測試檔重現。SDK 檔案保持官方原樣不修改，對策全部在 ape-core 實作。整合測試 `tests/run-tests.ps1` 的「安全測試」一節涵蓋全部三項。

SDK 更新時，依各項「確認是否修好」的步驟檢查；確認修好後，ape-core 的對策仍可保留（成本低，且可防範舊版行為），但須更新本文件的狀態。

---

## 1. APL 的 `Image File=` 未檢查長度（堆疊緩衝區溢位）

**位置**：`Source/MACLib/APELink.cpp`，`CAPELink::ParseData`

**原因**：

```cpp
char cImageFile[MAX_PATH + 1] = { 0 }; int nIndex = 0;
const char * pImageCharacter = &pImageFile[strlen(APE_LINK_IMAGE_FILE_TAG)];
while ((*pImageCharacter != 0) && (*pImageCharacter != '\r') && (*pImageCharacter != '\n'))
    cImageFile[nIndex++] = *pImageCharacter++;
```

迴圈只在遇到 NUL、CR、LF 時停止，沒有檢查 `nIndex`。建構式最多讀入 APL 檔前 4096 位元組，因此 `Image File=` 一行最多可寫入約 4000 位元組到 261 位元組的堆疊陣列。後續把路徑組合到 `str_utfn[MAX_PATH]` 的 `wcscpy_s` 在超長時也會觸發 invalid parameter handler，使程式中止。

**重現條件**：`.apl` 檔內容同時含 `[Monkey's Audio Image Link File]`、`Image File=`、`Start Block=`、`Finish Block=`，且 `Image File=` 之後同一行超過 261 位元組（測試使用 3000 個 `A`）。以 `CreateIAPEDecompress` 開啟該 `.apl`（info、verify、decode 都會）。另外，`.apl` 檔路徑或組合後的映像檔路徑超過 259 個字元也會使 `wcscpy_s` 中止程式。

**影響**：開啟不可信的 `.apl` 檔即可造成堆疊溢位，可能當掉或執行任意程式碼。另有相關風險：`Image File=` 可指向 UNC 路徑，SDK 會直接開啟，使不可信的 APL 讓程式連線到網路位置（可能洩漏 NTLM 憑證）。

**ape-core 對策**（`ape::validate_apl`，`ape-core/src/core.cpp`；規格 5.5.3）：

- 任何 `.apl` 檔在 info、verify、decode、convert 交給 SDK 前，依 SDK 相同的規則（前 4096 位元組、第一個 NUL 為結尾、`strstr` 尋找 `Image File=`、行尾為 CR／LF）自行解析。
- `Image File=` 一行超過 259 位元組、`.apl` 檔路徑超過 259 個字元、組合後的映像檔路徑超過 259 個字元時，回報 `invalid_apl`，不呼叫 SDK。
- `Image File=` 的值以 `\\` 或 `//`（含混用斜線）開頭時拒絕，涵蓋 UNC、`\\?\`、`\\.\` 裝置路徑。限制只針對 APL 內的這個值，一般輸入路徑仍支援 UNC。

**測試**：`超長.apl`（info、verify、decode）、`UNC.apl`、`UNC2.apl`。

**SDK 更新時如何確認是否修好**：

1. 檢查新版 `CAPELink::ParseData` 的複製迴圈是否加上 `nIndex < MAX_PATH` 之類的界限，以及 `wcscpy_s` 前是否先檢查長度。
2. 暫時在測試用分支中略過 `validate_apl`（例如讓它直接回傳 `std::nullopt`），以 Debug 建置執行 `ape-studio-cli info 超長.apl`：
   - 未修好：程式中止（`/GS` 偵測到堆疊損毀，或 invalid parameter handler）。
   - 已修好：SDK 回報錯誤（例如 `invalid_input_file`）而程式正常結束。
3. 確認 SDK 是否新增對 UNC 路徑的限制；若沒有，保留 ape-core 的 UNC 檢查。

---

## 2. `CAPETag::Remove` 依 footer 宣告的大小截斷檔案（可能截到音訊）

**位置**：`Source/MACLib/APETag.cpp`，`CAPETag::Remove`（`CAPETag::Save` 一開始會呼叫 `Remove(false)`）

**原因**：

```cpp
if (APETagFooter.GetIsValid(true))
{
    m_spIO->Seek(-APETagFooter.GetTotalTagBytes(), SeekFileEnd);
    if (m_spIO->SetEOF() != 0) ...
```

`GetIsValid` 只檢查識別字、版本、欄位數不超過 65,536、欄位總大小不超過 256 MB，沒有檢查 footer 宣告的大小是否與音訊資料重疊。`Remove` 直接把檔案截到「檔尾 − 宣告大小」的位置。

**重現條件**：APE 檔尾有 APE 標籤，把 footer 的 size 欄位（footer 起算第 12 位元組，32-bit 小端序）改成大於實際標籤、但小於檔案大小的值（測試使用 100,000）。之後執行任何會寫入標籤的操作（`Save`、`Remove`），例如官方 `MAC.exe <檔案> -t "Title=x"`，或未加防護時的 `ape-studio-cli tag set`。

**影響**：音訊資料被截斷，造成**永久性資料遺失**。檔案損毀或 footer 被意外改寫時，使用者只是修改標籤，就會失去音訊。

另外，宣告大小錯誤的檔案交給 `ConvertFileW2`（會依標籤大小複製尾端資料）或 `DecompressFileW2`（依標籤大小定位 WAV 結尾資料）時，會輸出錯誤的標籤或尾端資料；完整驗證（`VerifyFileW2`）會回報不相干的錯誤（實測為 `APE_ERROR_INPUT_FILE_TOO_SMALL`）。

**ape-core 對策**（`ape::check_tag_region` 與 `analyze_layout`，`ape-core/src/tag.cpp`；規格 5.5.2）：

- 寫入標籤前，依 `Remove` 的迴圈規則（先 ID3v1、再 APE footer，允許標頭旗標，重複直到沒有標籤）自行模擬截斷位置。
- 對 3.98 以上的 APE 檔，以 APE 描述區塊計算音訊資料結尾（junk header + descriptor + header + seek table + header data + frame data + terminating data），截斷位置早於音訊結尾時回報 `tag_overlaps_audio`，不呼叫 SDK。
- 同一檢查套用到 decode、convert（拒絕處理）與 verify（判定為損毀，結束代碼 3）。
- 3.98 以前沒有描述區塊的舊檔，改以欄位結構是否能完整解析作為判斷依據（結構損毀時 `tag set` 拒絕寫入）。
- 寫入前把原標籤區保留在記憶體，`Save` 失敗時寫回。

**測試**：`標籤蓋到音訊.ape`（tag set、decode、verify，確認檔案雜湊未改變）。

**SDK 更新時如何確認是否修好**：

1. 檢查新版 `Remove` 是否在截斷前比對音訊資料結尾，或限制宣告大小不得超過 APE 檔頭算出的範圍。
2. 以官方新版 `MAC.exe` 對測試檔 `標籤蓋到音訊.ape`（可由 `run-tests.ps1` 的步驟產生）執行 `-t "Title=x"`，再以 `MAC.exe -v` 驗證：
   - 未修好：檔案變小，驗證失敗。
   - 已修好：拒絕寫入或只移除實際的標籤，驗證通過。

---

## 3. footer 宣告的大小超出檔案時，`Remove` 無限迴圈

**位置**：`Source/MACLib/APETag.cpp`，`CAPETag::Remove`

**原因**：`Remove` 以 `while (bID3Removed || bAPETagRemoved)` 重複移除標籤。footer 宣告的大小超出檔案時，`Seek(-GetTotalTagBytes(), SeekFileEnd)` 失敗，檔案位置停在讀完 footer 之後（檔尾），`SetEOF()` 在檔尾成功（檔案大小不變），`bAPETagRemoved` 仍設為 `true`。下一輪讀到同一個 footer，條件永遠成立。

**重現條件**：APE 檔尾有 APE 標籤，把 footer 的 size 欄位改成大於檔案大小、但仍通過 `GetIsValid`（不超過 256 MB + 32）的值（測試使用 200,000,000）。之後執行任何寫入標籤的操作。

**影響**：程式卡住並持續佔用 CPU，無法回應；GUI 會凍結，批次工作永遠不會結束。

**ape-core 對策**：同第 2 項的 `analyze_layout`，模擬時發現宣告大小超出目前剩餘的檔案範圍即標記 `overlaps`，`tag set`、`tag clear`、decode、convert 拒絕處理（`tag_overlaps_audio`），verify 判定為損毀。讀取標籤（`tag show`）在這種情況下不交給 SDK 解析，直接回報 `corrupt`。整合測試另設 CTest 逾時 600 秒，萬一對策失效，測試會失敗而不是無限等待。

**測試**：`標籤超出檔案.ape`（tag show、set、clear、convert、verify，確認檔案雜湊未改變）。

**SDK 更新時如何確認是否修好**：

1. 檢查新版 `Remove` 是否在 `Seek` 失敗時中止迴圈並回傳錯誤。
2. 以官方新版 `MAC.exe` 對測試檔 `標籤超出檔案.ape` 執行 `-t "Title=x"`，並設逾時（例如 PowerShell `Start-Process -PassThru` 後 `WaitForExit(10000)`）：
   - 未修好：逾時仍未結束。
   - 已修好：數秒內結束並回報錯誤。

---

## 回報

以上問題尚未回報給 Monkey's Audio 作者。是否回報由專案維護者決定；回報時可附上本文件的重現條件，測試檔可由 `tests/run-tests.ps1` 的步驟產生。
