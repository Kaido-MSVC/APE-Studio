# APE Studio P1 SDK 核心功能驗收

**PASS／GO（本機 P1 開發）**。六項必要能力、Release、P0 資料保全、13 項解碼雜湊、靜態分析與 ASan 均達到本階段條件。

- 開發基準為 `8cf6b3e`，開始時 Git 工作目錄乾淨。P0 判定為 PASS／GO。 [P0 驗收紀錄](p0-data-preservation-verification.md)
- 實作提交可用 `git log -1 --format=%H -- ape-core/src/core.cpp` 查得。
- 2026-12-14 於 Windows 11 x64 組建 26200、NTFS 環境驗收，使用 MSVC 工具集 14.52、C++23、CMake 4.5.1、Ninja 1.13.2、Slint 1.19.1 和 Monkey’s Audio SDK 13.61。建置沿用本機 Release 與 ASan 快取。

## 功能、API 與證據

Context7 可查到 Slint 的 C++ 介接說明。Monkey’s Audio SDK 的 API 以官方 SDK 13.61 隨附的標頭及實作核對。容器測試依格式規格建立。 [Monkey’s Audio 開發者文件](https://www.monkeysaudio.com/developers.html) · [Slint 翻譯文件](https://docs.slint.dev/docs/slint/guide/development/translations/) · [Apple CAF 規格](https://developer.apple.com/library/archive/documentation/MusicAudio/Reference/CAFSpec/CAF_spec/CAF_spec.html)

| 矩陣 | 共用實作與 SDK API | 驗收證據 |
|---|---|---|
| A10 歷史 APE | [資訊與驗證](../ape-core/src/core.cpp#L392) 使用 `CreateIAPEDecompress`、`IAPEInfo::GetInfo`、`VerifyFileW2`，解碼走 `DecompressFileW2`。 | 真實 3.97、3.99，皆為 44.1 kHz／16-bit／立體聲。3.97 的 quick 回退 full，3.99 的 quick 通過。CLI 解碼的全長 PCM 均符合 FFmpeg 的 SHA-256，GUI 另驗 3.97 全長 PCM。 |
| A18 AIFF-C | [共用編碼](../ape-core/src/core.cpp#L445) 及解碼使用 `CompressFileW2`／`DecompressFileW2`，SDK 讀取 `COMM` 壓縮類型。 | `NONE` 的 16-bit 大端序 PCM、`ANNO` 與完整容器逐位元組相同。解碼預設 `.aiff`，實測拒絕 `ulaw`。 |
| A21 SND／AU | 相同檔案 API，SDK 的 `CSNDInputSource` 辨識 `.snd` 標記及線性 PCM 編碼代號。 | `.au`、`.snd` 均以編碼代號 3 的 16-bit 大端序 PCM 驗證。保留註解與完整容器，預設輸出 `.snd`。實測拒絕 μ-law。 |
| A22 CAF | [SDK CAF 讀取](../third_party/MAC_SDK/Source/MACLib/WAVInputSource.cpp#L1667) 將 `data` 的四位元組編輯計數留在容器標頭，樣本數以實際音訊資料計算。明確長度受檔案界線約束，`-1` 依 EOF 判定。 | 16-bit 小端序 LPCM、非零編輯計數、已知長度與 EOF，核對取樣數、PCM、前後 `free` 區塊和全檔雜湊。實測拒絕 `aac `。舊邏輯產生的 CAF APE 另做解碼，全檔 SHA-256 維持一致。 |
| T02 APEv1 | [標籤讀取與儲存](../ape-core/src/tag.cpp#L373) 使用 SDK `CreateIAPETagFromIO`／`CreateIAPETagFromFilename`、`SetFieldBinary`、`Save`。P0 暫存交易內將既有 ANSI 值轉為 UTF-8 並保留欄位旗標。 | 3.97 的真實 APEv1 可讀，嘗試儲存回報 `tag_legacy_format` 且原檔 SHA-256 維持一致。具可驗證音訊尾端的 APE 以 CP950 正樣本驗證遷移至 APEv2、未編輯欄位與唯讀旗標、完整容器及 PCM。 |
| L04 APL 轉檔 | [共用入口](../ape-core/src/core.cpp#L511) 使用 `ConvertFileW2` 及原有 P0 暫存輸出。SDK [轉檔及解碼流程](../third_party/MAC_SDK/Source/MACLib/MACLib.cpp#L749) 保留區段 WAV 格式，並從 APL 讀取檔尾標籤。[WAV 檔頭](../third_party/MAC_SDK/Source/MACLib/APEDecompress.cpp#L414) 保留浮點格式。[完整映像的容器尾端](../third_party/MAC_SDK/Source/MACLib/APEInfo.cpp#L383) 依映像檔自身的標籤長度讀取。 | WAV、SND 與浮點 WAV 映像的非零起點、半開區段 `[3, 10)`、同級轉檔、直接解碼、WAV 檔頭與 PCM 全檔比對。核對 APL 文字及二進位標籤的原始位元組。完整 CAF 連結保留原容器和尾端區塊，輸出採 APL 標籤。GUI 與 CLI 均阻止轉檔覆寫映像，核對來源雜湊。 |

兩端沿用相同的佇列派工、輸出規劃與核心呼叫。GUI 在解碼／轉檔頁標示 APL 音軌用途，CLI 說明列出直接指定 `.apl` 的方式。Windows 檔案選擇器已有 APL 篩選入口。SDK 相容性修正限於上述四個 MACLib 原始檔，保留 13.61 API 與版本。 [CLI 使用說明](cli.md)

## 矩陣統計

| 分類 | P0 基準 | P1 |
|---|---:|---:|
| COMPLETE | 30 | 36 |
| PARTIAL | 6 | 6 |
| MISSING | 4 | 4 |
| UNVERIFIED | 16 | 10 |
| OUT OF SCOPE | 5 | 5 |
| EXTRA | 6 | 6 |
| **合計** | **67** | **67** |

| 指標 | P0 基準 | P1 |
|---|---:|---:|
| SDK 功能涵蓋率 | 31／35（88.6%） | **31／35（88.6%）** |
| SDK 功能充分驗收率 | 21／35（60.0%） | **27／35（77.1%）** |
| 已實作功能驗收覆蓋率 | 36／58（62.1%） | **42／58（72.4%）** |

六個 P1 項目都已有應用入口，本階段將它們由 UNVERIFIED 調整為 COMPLETE。SDK 分母沿用矩陣中標示納入的 35 項，包括四個 MISSING。驗收分子按證據欄的「充足」計算，已實作功能的分子包含六個有充分證據的 EXTRA。 [逐項功能矩陣](feature-matrix.tsv)

## 建置、回歸與安全審查

| 驗收項目 | 實際結果 | 本機證據（`out/p1-validation/`） |
|---|---|---|
| Windows x64 Release | GUI、CLI、核心及測試工具建置成功。 | `build-release-final.log` |
| Release CTest | **6／6**，113.21 秒。既有 integration、GUI、security、P0、translations 與新增 P1 皆通過。 | `ctest-release-final.log`、`release-LastTest.log` |
| P0 資料保全 | 以現行 Release 重驗 CLI／GUI 批次輸出衝突、來源身分、標籤交易、失敗回復與暫存清理。P1 另核對 APL 映像與連結檔的 SHA-256。 | `release-LastTest.log` |
| 解碼一致性 | **13／13** 以 P1 Release 的新輸出比對 P0 與其前一基準的 SHA-256，全部相同。 | `audio-hashes.csv` |
| 既有 CAF APE | 修正 CAF 編碼前產生的既有 APE 可解碼，原始 CAF 與復原 CAF 的 SHA-256 相同。 | `caf-previous-layout-decode.json`、`caf-previous-layout-hashes.csv` |
| AddressSanitizer | 既有 ASan preset 建置成功。CLI 與核心的 **5／5** CTest 全部通過，251.53 秒，含 integration、security、P0、P1 及 translations。GUI 的執行驗證採用 Release。 | `build-asan-final.log`、`ctest-asan-final.log`、`asan-LastTest.log` |
| MSVC 靜態分析 | `/analyze:only` 執行 7 個翻譯單元，並與 `8cf6b3e` 相同單元比對。未新增警告。原有 `tag.cpp` C6287 一筆及 SDK W64 C6239 兩筆維持相同。 | `sast-summary.log`、`sast-candidate-*.log`、`sast-baseline-*.log` |
| 繁體中文用語 | P1 文件與測試腳本通過 `zhtw-guard check --strictness default`。 | `zhtw-check.log` |
| 相依掃描 | `cargo audit` 0.22.2 以現有 RustSec 資料庫掃描 Slint 鎖定檔，仍有一筆 `curve25519-dalek` 工作區通報和十筆停止維護提示。既有 Windows 依賴圖顯示該通報套件未進入建置，鎖定檔與建置相依保持一致。 | `cargo-audit.json`、原始 Windows 依賴圖見[相依更新紀錄](dependency-update-2026-12-13.md#授權與安全性) |
| 正式 Cloudflare 稽核 | Full Audit Mode 配置為 **quick**，狀態 **incomplete**。兩個 Windows 檔案驗證器均於預檢回傳 1，指出缺少 no-follow／nonblocking 保護。正式流程在預檢停止，漏洞挖掘及最終覆蓋度檢查均未執行。 | `quick-preflight.log`、本機 `security-audit-skill/APE-Studio/run-2/run-metadata.json` |

一般防禦性審查檢查 CAF 區塊長度、PCM 對齊、APL 路徑與來源保護、映像及連結標籤範圍、標籤交易、暫存提交及讀取失敗回報。範圍內未確認其他會阻擋 P1 的安全問題。MSVC 的既有 W64 警告與本階段改動的 CAF 區塊分支無關，保留為後續相容性檢查的已知事項。正式 Quick 暫停不影響本地規則要求的防禦性檢查。

## 重跑方式與樣本

```powershell
pwsh -NoProfile -File tests/p1-tests.ps1 -FetchLegacy
ctest --test-dir out/build/release --output-on-failure
ctest --test-dir out/build/asan --output-on-failure
```

請在 MSVC x64 開發環境執行 ASan 測試以取得執行期 DLL 搜尋路徑。Release 的 GUI 測試會短暫開啟視窗，以應用內建的自我測試走正常佇列。測試由腳本自建其音訊、容器與標籤資料。兩個歷史樣本從 FFmpeg 樣本庫取得，只存於本機且須符合固定的 SHA-256。全長 PCM 參考由 FFmpeg 9.1 獨立解碼為 `s16le`，雜湊及樣本來源已寫入測試，重跑時可直接比對。 [P1 測試腳本](../tests/p1-tests.ps1) · [3.97 樣本來源](https://samples.ffmpeg.org/monkeyaudio/) · [3.99 樣本來源](https://samples.ffmpeg.org/A-codecs/lossless/)

## 延後項目與剩餘範圍

- A11 的 WAV stdin 是選用項目，待輸入成本、取消與 EOF 契約明確後再評估。A12–A14、T09、L03 與原有延後項目保留現行分類。
- 歷史格式證據涵蓋 3.97 與 3.99。3.98 的專屬正樣本及更早格式的全長相容性仍待驗證。CAF／AU／AIFF-C 以表中代表子型為限。先前由 SDK 將 CAF 編輯計數算入 PCM 所產生的 APE，完整 CAF 仍可無失真還原，其舊有音訊框數會維持原值。
- 部分 APL 音軌使用 RIFF WAV 檔頭，過長區段會回報錯誤。在本階段使用代表範圍案例驗證 PCM 與保全，4 GiB 實體檔案、其他高聲道組合、Windows 版本矩陣與原生拖放等屬後續驗收。
- P2、GUI 視覺改善、MSI 及正式發布作業維持路線圖的後續階段。
