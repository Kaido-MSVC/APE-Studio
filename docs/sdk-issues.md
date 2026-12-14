# Monkey's Audio SDK 已知問題與 ape-core 對策

適用版本：Monkey's Audio SDK 13.50（`third_party/MAC_SDK`，與官方安裝檔內附的 `MAC_1350_SDK` 逐檔相同）。

第 1～3 項於 2026-11-29 實作階段 B 時，依 SDK 原始碼發現並以測試檔重現；第 4、5 項於 2026-11-30 查證外部安全審查報告（0.1.1）時確認。SDK 檔案保持官方原樣不修改，對策全部在 ape-core 實作。整合測試 `tests/run-tests.ps1` 的「安全測試」一節涵蓋第 1～3 項；`tests/security-tests.ps1` 涵蓋第 4、5 項與第 1、2 項在 0.1.1 補強的部分，並可在 AddressSanitizer 建置（`asan` preset）下執行。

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
- `Image File=` 的值以 `\\` 或 `//`（含混用斜線）開頭時拒絕，涵蓋 UNC、`\\?\`、`\\.\` 裝置路徑；0.1.1 起也拒絕 `\??\` NT 物件路徑。限制只針對 APL 內的這個值，一般輸入路徑仍支援 UNC。
- 0.1.1 起，「哪些檔案要檢查」與「檢查哪個路徑」都改為與 SDK 完全一致，見第 4 項。

**測試**：`超長.apl`（info、verify、decode）、`UNC.apl`、`UNC2.apl`；0.1.1 另見第 4 項。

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
- ~~3.98 以前沒有描述區塊的舊檔，改以欄位結構是否能完整解析作為判斷依據~~（0.1.0）。**0.1.1 起**：3.98 以前的舊檔無法可靠取得音訊結尾，欄位結構完整也不能證明截斷位置在音訊之後（實測：3.97 格式檔尾放一個宣告 1532 位元組、內容合法的空標籤，0.1.0 的 `tag set` 照樣截掉 1532 位元組的音框資料），因此標籤寫入一律拒絕（`tag_legacy_format`），不交給 SDK。APL 依規格只能讀取（`apl_read_only`）。音訊結尾改由 ape-core 自行解析描述區塊計算（與 SDK `APE_INFO_FILE_INFO` 相同的公式），不再開啟 SDK 解碼器。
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

## 4. APL 的判定規則與路徑解碼和一般慣例不同（使預檢與 SDK 行為不一致）

這一項本身不是 SDK 的記憶體錯誤，而是 SDK 的兩個規則與 `std::filesystem`／Windows API 不同，使 0.1.0 的預檢（第 1 項的對策）可以被略過或檢查到錯誤的路徑。2026-11-30 依外部審查報告查證，兩者都以 0.1.0 的 CLI 實際重現。

**位置**：`Source/MACLib/MACLib.cpp`，`CreateIAPEDecompress`；`Source/Shared/CharacterHelper.cpp`，`CAPECharacterHelper::GetUTFNFromUTF8`

**原因**：

1. **副檔名**：SDK 從整個路徑字串的結尾往前找第一個 `.`，再以 `towlower` 逐字與 `.apl`、`.mac`、`.ape` 比對到字串結尾。`std::filesystem::path::extension()` 對檔名 `.apl`（點開頭）回傳空字串，SDK 卻把它當成 APL。
2. **UTF-8 解碼**：SDK 只看前導位元組決定長度，不檢查延續位元組、不拒絕過長編碼，無法以 16 位元表示的字碼改成 `?`。例如過長編碼 `C1 9C` 會被解成 `\`；`MultiByteToWideChar` 則把它換成 U+FFFD。

**重現條件與影響**（0.1.0 實測）：

- 檔名為 `.apl`、`Image File=` 為 3000 個字元：0.1.0 認為不是 APL 而略過檢查，SDK 照樣解析 → 第 1 項的堆疊緩衝區溢位，程式以 `0xC0000409`（STATUS_STACK_BUFFER_OVERRUN）結束。
- `Image File=` 以 `C1 9C C1 9C ? \ C:\…\image.ape` 寫成過長編碼的 `\\?\` 裝置路徑：0.1.0 以原始位元組檢查開頭兩個斜線，沒有攔下；SDK 解碼成 `\\?\C:\…\image.ape` 並開啟成功（`info` 結束代碼 0）。同樣手法可寫出 UNC 路徑，繞過「APL 不得連到網路位置」的限制。

**ape-core 對策**（`ape::sdk_file_kind`、`ape::sdk_utf8_to_wide`、`inspect_apl`，`ape-core/src/core.cpp`）：

- `sdk_file_kind` 逐字移植 SDK 的副檔名規則；`is_apl_path` 與標籤功能判斷 APE 檔都改用它。
- 檔名規則為 APL，**或**前 4096 位元組含 `[Monkey's Audio Image Link File]` 的檔案都做 APL 檢查（涵蓋依內容判斷的情況）。
- `Image File=` 先以嚴格規則檢查：必須是有效 UTF-8（拒絕過長編碼、代理字元），且只含 BMP 字元（SDK 會把其他字元改成 `?`）。通過檢查的字串，SDK 的解碼結果與標準解碼相同。
- 之後一律以 `sdk_utf8_to_wide`（逐位元移植 SDK 的解碼）的結果做 UNC／裝置路徑、長度、是否接上 APL 資料夾等判斷，組合出的路徑就是 SDK 實際開啟的映像檔（`apl_image_path`）；該路徑也加入批次的來源檔集合，並做第 5 項的 seek table 檢查。

**測試**：`tests/security-tests.ps1` 第 5 項（檔名 `.apl`、過長編碼的裝置路徑與 UNC、`\??\`、無效 UTF-8、BMP 以外的字元、副檔名 `.ape` 但內容是 APL；合法的中文的檔名與以 `\\?\` 指定 APL 本身照常可用）；`core_tests` 的 `test_sdk_rules`。

**SDK 更新時如何確認是否修好**：比對新版 `CreateIAPEDecompress` 的副檔名判斷與 `GetUTFNFromUTF8`；只要兩者仍與 Windows 慣例不同，就保留 ape-core 的移植版本，並讓 `sdk_file_kind`／`sdk_utf8_to_wide` 跟著新版同步。

---

## 5. seek table 的配置長度與索引上限不一致（堆積越界讀取）

P4 在專案使用的 SDK 13.61 中增加建立解碼器前的索引數量檢查。共用核心的前置檢查與既有錯誤識別碼仍保留。現在的 ASan 回歸確認缺少索引的檔案會由 SDK 直接拒絕，有效索引仍可讀取。以下保留早期 SDK 與應用程式的歷史紀錄。 [P4 安全審查](p4-security-review.md)

**位置**：`Source/MACLib/APEHeader.cpp`，`CAPEHeader::AnalyzeCurrent`／`AnalyzeOld`／`Convert32BitSeekTable`；`Source/MACLib/APEInfo.cpp`，`CAPEInfo::GetInfo` 的 `APE_INFO_SEEK_BYTE`（以及 Old 解碼器的 `APE_INFO_SEEK_BIT`）

**原因**：

```cpp
// APEHeader.cpp：配置的項目數來自 seek table 的位元組數（3.98 以後）或檔頭欄位（舊版）
pInfo->nSeekTableElements = static_cast<int>(pInfo->spAPEDescriptor->nSeekTableBytes / 4);
pInfo->spSeekByteTable64.AllocateArray(nSeekTableElements);

// APEInfo.cpp：索引上限卻是音框數
if ((nFrame < 0) || (static_cast<uint32>(nFrame) >= m_APEFileInfo.nTotalFrames))
    nResult = 0;
else if (m_APEFileInfo.spSeekByteTable64 != APE_NULL)
    nResult = m_APEFileInfo.spSeekByteTable64[nFrame] + m_APEFileInfo.nJunkHeaderBytes;
```

SDK 只檢查 `nSeekTableElements` 不超過檔案大小的四分之一，沒有檢查它不少於 `nTotalFrames`。舊版格式的 `nSeekTableElements` 由檔案的 32 位元欄位讀入 `int`，負值也不會被擋下。

**重現條件**：把 3.98 以後 APE 檔描述區塊的 `nSeekTableBytes`（第 16 位元組）改小（測試把 18 項改成 2 項），或把檔頭的 `nTotalFrames` 改大（測試改成 2000）。之後解碼、驗證或轉檔：`CAPEDecompress::ScheduleFrameDecode` 對每個音框呼叫 `GetInfo(APE_INFO_SEEK_BYTE, nFrameIndex)`。

**影響**：讀取 seek table 陣列之後的堆積記憶體，以讀到的值作為檔案位移。Release 建置通常不會當掉（實測 0.1.0 回報 `input_file_too_small`），但屬於記憶體安全錯誤。以 ASan 建置直接呼叫 SDK（`tests/tools/sdk_seek_repro.cpp`）的實測結果：

```
ERROR: AddressSanitizer: heap-buffer-overflow ... READ of size 8
  #0 APE::CAPEInfo::GetInfo ... MACLib\APEInfo.cpp:327
  #1 APE::CAPEDecompress::GetInfo ... MACLib\APEDecompress.cpp:493
... is located 0 bytes after 16-byte region
allocated by thread T0 here:
  #1 APE::CSmartPtr<__int64>::AllocateArray ... Shared\SmartPtr.h:56
  #2 APE::CAPEHeader::Convert32BitSeekTable ... MACLib\APEHeader.cpp:118
```

**ape-core 對策**（`ape::check_seek_table`、`detail::read_ape_header`，`ape-core/src/core.cpp`）：

- 不經過 SDK，依 `FindDescriptor`（略過 ID3v2 與其後的 0 填充、往後掃描最多 1 MB 的 `MAC `／`MACF`）、`AnalyzeCurrent`、`AnalyzeOld`（含 `HAS_PEAK_LEVEL`、`HAS_SEEK_ELEMENTS` 旗標）讀出相同位置的 `nTotalFrames` 與 SDK 會配置的項目數。
- 項目數為負或少於音框數時回報 `invalid_seek_table`，不呼叫 SDK。`info`、`decode`、`convert`、`tag` 回報失敗，`verify` 判定為損毀（結束代碼 3）。APL 檢查的是它連結的映像檔。
- 所有開啟 SDK 解碼器的入口（`read_info`、decode／convert 前的檢查、`verify_file`）都先經過 `check_sdk_input`。

**測試**：`tests/security-tests.ps1` 第 7 項（seek table 只有 2 項、音框數改為 2000、舊版宣告 -1 與 0 個項目、APL 連結到損毀的映像檔）；ASan 建置另以 `sdk_seek_repro` 確認未經 ape-core 時 SDK 確實越界（重現），正常檔案沒有錯誤。

**SDK 更新時如何確認是否修好**：

1. 檢查新版 `AnalyzeCurrent`／`AnalyzeOld` 是否要求 `nSeekTableElements >= nTotalFrames`，或 `APE_INFO_SEEK_BYTE` 是否改以 `nSeekTableElements` 為上限。
2. 以 `asan` preset 建置，執行 `sdk_seek_repro "seek table 2 項.ape"`（由 `security-tests.ps1` 產生）：
   - 未修好：ASan 回報 heap-buffer-overflow。
   - 已修好：SDK 開檔失敗或正常結束，ASan 沒有報告。

---

## 回報

以上問題尚未回報給 Monkey's Audio 作者。是否回報由專案維護者決定；回報時可附上本文件的重現條件，測試檔可由 `tests/run-tests.ps1` 的步驟產生。
