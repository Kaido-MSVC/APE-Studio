# ape-studio-cli 使用說明

`ape-studio-cli.exe` 是 APE Studio 的命令列工具，與 GUI 共用 `ape-core` 和 Monkey's Audio SDK 13.61。CLI 以靜態 CRT 連結，不需要另外安裝 VC++ Runtime。

```
ape-studio-cli <子命令> [選項] <輸入...>
```

| 子命令 | 用途 |
|---|---|
| `encode` | 未壓縮音訊（WAV、RF64、AIFF、W64、SND、CAF）轉 APE |
| `decode` | APE 還原為原始容器格式（編碼時是 AIFF，解碼就還原成 AIFF） |
| `convert` | 重新壓縮 APE 或將 APL 音軌匯出為獨立 APE，保留來源檔的標籤 |
| `verify` | 驗證 APE 檔案完整性，不寫入任何檔案 |
| `info` | 顯示 APE 檔案資訊（含標籤摘要） |
| `tag` | 讀取、編輯、刪除 APEv2 標籤、封面與 Cuesheet |
| `help [子命令]` | 顯示說明 |
| `version [--json]` | 顯示版本 |

`tag` 子命令見下方「標籤」一節。

`decode`、`convert`、`verify`、`info` 都可直接指定 `.apl`（Monkey's Audio Image Link）檔，處理連結的區段。APL 交給 SDK 前會檢查 `Image File=` 的 UTF-8 編碼與路徑。原始值超過 259 位元組、組合後路徑超過 259 個字元、含 BMP 以外字元，或指向 UNC／裝置路徑時回報 `invalid_apl`。檢查涵蓋 SDK 視為 APL 的檔名及前 4096 位元組含連結檔頭的檔案。UNC 限制適用於 `Image File=`。直接指定的輸入路徑可以是 UNC。APL 只供讀取，寫入標籤會回報 `apl_read_only`。

APL 的有效音框範圍以 `Start Block` 為起點、`Finish Block` 為不含的終點。終點 `-1` 代表映像檔尾。空區段、反向區段與超過映像範圍的座標會回報 `invalid_input_file`。

```powershell
ape-studio-cli convert '.\track.apl' --level normal --output '.\track.ape'
```

即使壓縮等級與映像相同，`convert` 仍會產生獨立音軌，並原樣保留 APL 檔尾標籤。APL 與映像均受保護，不能作為輸出目標。部分音軌使用 SDK 產生的 WAV 檔頭，解碼為 `.wav`。涵蓋整個映像的連結會沿用映像的原始容器。部分音軌若超出 RIFF 的 32 位元長度上限，回報 `input_file_too_large`。

## 格式實測範圍

| 格式 | 狀態 |
|---|---|
| WAV | 8／16／24／32-bit 整數及 32-bit 浮點 PCM，含單聲道、立體聲、5.1、8 與 32 聲道代表。實測 8 至 384 kHz 的代表值、單音框及五個壓縮等級。WAVEFORMATEXTENSIBLE 驗證 20 個有效位元存於 24-bit 以及聲道遮罩的保全。 |
| AIFF | 大端序 8／16-bit PCM，含奇數樣本數、非零 `SSND` 偏移、補齊與尾端區塊。 |
| W64 | 8／16-bit PCM 與 WAVEFORMATEXTENSIBLE 32-bit 浮點代表，含 8 位元組邊界補齊及超過 4 GiB 的 PCM。 |
| RF64 | 16／24-bit PCM，含超過 4 GiB 的 PCM。解碼輸出 `.wav`，`info` 的 `container` 顯示 `rf64`。 |
| AIFF-C（.aifc） | `NONE` 16-bit、`sowt` 24-bit 整數及 `fl32` 32-bit 浮點代表。解碼副檔名為 `.aiff`。拒絕 `ulaw`。 |
| SND／AU（.snd、.au） | 大端序 8／16／24-bit 線性 PCM、32-bit 浮點代表。解碼副檔名為 `.snd`。拒絕 μ-law。 |
| CAF | `lpcm` 的 16-bit 小端序、24-bit 大端序整數及 32-bit 大端序浮點代表。已驗證具有明確長度或以 EOF 為界的 `data` 區塊。拒絕 `aac `。 |
| 歷史 APE | 實測 3.97、3.98、3.99 的 44.1 kHz／16-bit 立體聲。3.97 的 quick 回退 full，3.98／3.99 可使用 quick 與 full。 |

以上容器往返以全檔 SHA-256 比對。容器標頭、尾端區塊和 PCM 一併核對。常見的資料截斷、空音訊、33 聲道、64-bit 浮點 WAV 和不支援的音訊格式會回報失敗。標準 RIFF 與 AIFF 的容器長度欄位為 32 位元。超過該範圍的音訊使用 RF64 或 W64。壓縮後的 APE 本身超過 4 GiB 仍待驗證。 [P2 驗收紀錄](p2-format-compatibility-verification.md)

## 語言

文字輸出與錯誤訊息預設跟隨 Windows 顯示語言（繁體中文、日文，其他語言為英文），可用全域選項 `--lang <語言>` 指定（`en`、`zh-TW`、`ja`、`system`）。可放在子命令前後，須放在 `--` 之前。翻譯表與 GUI 共用。JSON 輸出的 `id`、`status` 等欄位一律為英文，只有 `message` 會翻譯；JSON 另有 `language` 欄位標示實際使用的語言。

## 輸入

- 可以指定多個檔案或資料夾。
- 資料夾列舉以副檔名篩選。`encode` 為 `.wav .wave .rf64 .aif .aiff .aifc .w64 .snd .au .caf`。讀取、驗證、解碼、轉檔及匯出標籤接受 `.ape .mac .apl`。批次修改標籤收 `.ape .mac`，直接指定 APL 時回報唯讀。加 `-r` 包含子資料夾，輸出使用自訂資料夾時會保留相對層級。無法列舉的子資料夾依各自路徑回報失敗，仍繼續處理其他可讀目錄。遞迴掃描不進入子資料夾的重新解析點，例如 junction 或資料夾符號連結。
- CLI 明確指定音訊，以及 GUI 直接加入檔案時，`encode` 由 SDK 依檔頭辨識。讀取已壓縮音訊時，SDK 以 `.ape`、`.mac` 或 `.apl` 判斷讀取入口。
- 同一個檔案重複指定時只處理一次。
- Windows 可用 `\\?\` 字首指定絕對長路徑。系統啟用 `LongPathsEnabled` 時可用一般路徑寫法。APL 內的映像路徑仍受前述長度與字元限制。

## 選項

| 選項 | 適用 | 說明 |
|---|---|---|
| `-o`, `--output <路徑>` | encode、decode、convert | 只有一個輸入檔時可指定輸出檔名；其他情況視為輸出資料夾（不存在時自動建立）。路徑以 `\` 結尾也視為資料夾。省略時輸出到輸入檔旁。`convert` 必須指定。 |
| `--overwrite <政策>` | encode、decode、convert | `fail`（預設，輸出檔已存在就失敗）、`overwrite`、`skip`、`rename`（改名為「檔名 (1).ext」） |
| `-l`, `--level <等級>` | encode、convert | `fast`、`normal`（預設）、`high`、`extra-high`、`insane` |
| `--no-import-tags` | encode | 不把來源檔的 ID3v2／LIST INFO 轉成 APEv2 標籤（預設會轉換，見「encode 的標籤轉換」） |
| `--mode <模式>` | verify | `full`（預設，完整解碼）、`quick`（比對檔案內的 MD5；3.98 以前的舊檔與 APL 會自動改用 full） |
| `-j`, `--jobs <數量>` | 除 info 外 | 同時處理的檔案數，預設自動，也可指定 1～256 |
| `-t`, `--threads <數量>` | 除 info 外 | 每個檔案使用的 SDK 執行緒數，預設 1，上限 32 |
| `-r`, `--recursive` | 全部 | 輸入資料夾時包含子資料夾 |
| `--json` | 全部 | 以 JSON 輸出結果 |

選項值可寫成 `--level high` 或 `--level=high`。開關選項直接寫成 `--json` 或 `--recursive`。`--` 之後的參數一律視為輸入路徑。路徑若以連字號開頭，可用 `--`、`.\` 路徑字首，或在有值的選項使用等號。

```powershell
ape-studio-cli encode '.\演出音訊' --recursive --level extra-high --output 'D:\APE' --overwrite rename
ape-studio-cli verify --mode quick --json -- '--lang=演出.MAC' '.\找不到.ape'
$LASTEXITCODE    # 第一筆若驗證成功，第二筆仍會使整批傳回 1
ape-studio-cli tag set --field='Title=序曲' --json -- '--lang=演出.MAC'
```

每檔 SDK 執行緒數以 32 及本機邏輯處理器數的較小值為上限。再依剩餘容量調整平行工作數，至少保留一個工作。JSON 回報實際派工用的 `jobs` 與 `threads_per_job`。

輸出檔一律先寫入目的資料夾下獨占的暫存目錄，完成後才改名為正式檔名；失敗或取消時刪除暫存檔。輸出檔與輸入檔是同一個檔案時一律拒絕（`output_same_as_input`），即使指定了 `overwrite`。批次開始前會先收集所有來源檔的實際身分（磁碟區序號與檔案索引），輸出指到同一批次的**任何一個**來源檔時也一律拒絕（`output_is_source`）；硬連結、8.3 短檔名、大小寫不同、junction／符號連結、`\\?\` 字首等別名都視為同一個檔案。APL 連結的映像檔也算來源。

## 標籤（tag）

```
ape-studio-cli tag <動作> [選項] <APE 或 APL 檔...>
```

| 動作 | 說明 |
|---|---|
| `show` | 顯示標籤。只有 ID3v1、沒有 APE 標籤時，顯示由 ID3v1 轉換的欄位（`source` 為 `id3v1`） |
| `set` | 新增、修改或刪除欄位，所有變更一次寫入 |
| `clear` | 清除全部 APE 標籤欄位 |
| `export-cover` | 匯出封面圖片（接受一個檔案或一個資料夾） |
| `export-cue` | 把 `Cuesheet` 欄位匯出為 `.cue`，一律 UTF-8 含 BOM（接受一個檔案或一個資料夾） |

`set` 的選項（可重複指定）：

| 選項 | 說明 |
|---|---|
| `--field <名稱>=<值>` | 設定文字欄位，取代既有值；同一名稱指定多次即為多值欄位；值為空字串等於刪除 |
| `--remove <名稱>` | 刪除欄位（欄位不存在時略過） |
| `--cover <圖片>` | 設定 `Cover Art (front)`（SDK 標準欄位） |
| `--cover-back <圖片>` | 設定 `Cover Art (back)`（業界慣例，SDK 未定義） |
| `--cover-field <名稱>=<圖片>` | 以其他名稱設定封面 |
| `--cuesheet <檔案.cue>` | 匯入 `.cue` 存為 `Cuesheet` 欄位 |
| `--cue-encoding <編碼>` | `auto`（預設）、`utf8`、`ansi`、`cp<字碼頁>`（例如 `cp932`、`cp950`） |
| `--keep-id3v1` | 保留 ID3v1（`set`、`clear` 都可用） |

`export-cover`、`export-cue` 的選項：`-o <路徑>`（檔案或資料夾，預設在 APE 檔旁，檔名為 `<檔名>.cover-front.jpg`、`<檔名>.cue`）、`--overwrite <政策>`、`--field <名稱>`（`export-cover` 要匯出的欄位，預設 `Cover Art (front)`）。

規則：

- 欄位名稱：ASCII 可列印字元、2～255 字元，不可使用 `ID3`、`TAG`、`OggS`、`MP+`。名稱不分大小寫。
- 封面依檔案內容判斷格式，只接受 JPEG、PNG、GIF、BMP、WebP，上限 64 MB。欄位內容為「副檔名 + NUL + 圖片資料」。
- CUE 自動判斷編碼：有 UTF-8 BOM 或內容是有效 UTF-8 時為 UTF-8；有 UTF-16 BOM 時依 BOM；否則使用系統 ANSI 字碼頁。實際使用的編碼會顯示在輸出中（JSON 的 `cue_encoding`）。
- 可讀取 APEv1，文字依 Windows 系統 ANSI 字碼頁解碼。音訊容器具備可驗證的音訊尾端時，編輯後寫為 APEv2，保留未編輯的文字與旗標。早於 3.98 的 APE 音訊維持標籤唯讀（`tag_legacy_format`）。
- 標籤修改透過同磁碟區暫存提交，音訊資料維持原樣。寫入前會檢查唯讀屬性（`file_read_only`）與檔案是否被其他程式開啟（`file_in_use`）。
- 存檔後欄位順序依 SDK 規則排列（Monkey's Audio SDK 存檔時依欄位大小重新排序），與官方 MAC.exe 相同；GUI 標籤頁的顯示順序不受影響。
- 只有 3.98 以後的 APE 檔可以寫入標籤：APL 依規格只能讀取（`apl_read_only`）；3.98 以前的 APE 沒有描述區塊，無法確認音訊資料的結尾位置，交給 SDK 寫入可能截到音訊，因此一律拒絕（`tag_legacy_format`）。兩者都可以 `show` 與匯出。
- `export-cover`、`export-cue` 的輸出不得指到同一批次來源的 APE／APL 或其映像檔（含別名），否則回報 `output_is_source`。匯出與轉檔都在執行前檢查批次目的地。多個工作指定同一目的地時，涉及的工作會回報 `output_conflict`；原有的覆寫、略過及編號改名政策仍適用於各自獨立的目的地，編號不會占用同一批次其他工作的目標。
- 儲存標籤時會先在同磁碟區建立暫存副本，驗證並完成寫入後才取代來源。多個硬連結共用的檔案會回報 `tag_multiple_links`，以保留連結關係。若回復失敗，`tag_recovery_failed` 會指出保留的備份或暫存位置。若標籤已儲存但無法清除備份，會回報 `tag_backup_retained`。
- **預設移除 ID3v1**：原檔有 ID3v1 時，其欄位會併入 APEv2，ID3v1 本身被移除，輸出會明確提示（JSON 的 `id3v1_removed` 為 `true`）。加 `--keep-id3v1` 則原樣保留在檔尾。
- 標籤結構損毀時，`show` 回報 `corrupt`；`set` 拒絕寫入（`corrupt_tag`），可先用 `clear` 清除。標籤宣告的大小超出檔案或與音訊資料重疊時，所有寫入、decode、convert 都拒絕處理（`tag_overlaps_audio`），verify 判定為損毀。**標籤損毀時拒絕處理，救援模式列入後續版本。** 原因與 SDK 問題見 [`sdk-issues.md`](sdk-issues.md)。
- `convert` 會原樣保留 APE 標籤與 ID3v1；`decode` 不把 APE 標籤寫入輸出檔；`encode` 的標籤見下一節。

### encode 的標籤轉換

`encode` 預設把來源 WAV（含 RF64）／AIFF 內的中繼資料轉成 APEv2 標籤（規格 5.5.5），加 `--no-import-tags` 關閉。無論是否轉換，來源檔的所有區塊（`LIST`、`id3 ` 等）都照樣存在 APE 內，`decode` 仍逐位元組還原。

- 有 ID3v2（`id3 `／`ID3 ` 區塊，v2.3／v2.4）時以 ID3v2 為準；沒有、損毀或沒有可轉換的欄位時才用 WAV 的 LIST INFO。
- ID3v2 對應：`TIT2`→Title、`TPE1`→Artist、`TPE2`→Album Artist、`TALB`→Album、`TRCK`→Track、`TDRC`／`TYER`／`TORY`→Year（依此順序取第一個）、`TCON`→Genre、`TPUB`→Publisher、`TSRC`→ISRC、`COMM`（沒有說明的）→Comment、`TXXX`→同名自訂欄位、`APIC` 類型 3→Cover Art (front)、類型 4→Cover Art (back)。
- LIST INFO 對應：`INAM`→Title、`IART`→Artist、`IPRD`→Album、`ITRK`／`IPRT`→Track、`ICRD`→Year、`IGNR`→Genre、`ICMT`→Comment、`ICOP`→Copyright。編碼依 CUE 的規則判斷（有效 UTF-8 視為 UTF-8，否則用系統 ANSI 字碼頁）。
- 略過的項目（其他 APIC 類型、有說明的 COMM、沒有對應的 frame、損毀的 frame 等）列在報告中：文字輸出為「注意：」行，JSON 為 `tag_import.notes`。中繼資料損毀不影響音訊編碼。
- W64、SND、CAF 不轉換。

```json
"tag_import": { "source": "id3v2", "field_count": 18, "notes": ["沒有對應 APEv2 欄位的 ID3v2 frame 未轉換：UFID, TSOP, TSO2"] }
```

`source` 為 `id3v2` 或 `riff_info`，沒有轉換任何欄位時為 `null`；加 `--no-import-tags` 或 encode 未成功時，`tag_import` 本身為 `null`。

`tag set`／`clear` 的 JSON 結果：

```json
{ "input": "a.ape", "status": "ok", "error": null, "field_count": 5, "id3v1_present": true, "id3v1_removed": true }
```

`tag show` 的 JSON 結果中，`tag` 物件包含 `has_ape_tag`、`ape_tag_version`、`has_id3v1`、`tag_bytes`、`corrupt` 與 `fields`；每個欄位有 `name`、`type`（`text`、`binary`、`external`、`reserved`）、`read_only`、`source`，文字欄位有 `values` 陣列，二進位欄位有 `size`（封面另有 `image_extension`）。`info` 的結果另有 `tag_summary`。

範例：

```bat
ape-studio-cli tag set "01.ape" --field "Title=序曲" --field "Artist=甲" --field "Artist=乙" --cover cover.jpg
ape-studio-cli tag set "D:\APE" -r --field "Album=精選" --keep-id3v1
ape-studio-cli tag set "image.ape" --cuesheet "image.cue" --cue-encoding cp932
ape-studio-cli tag export-cue "image.ape" -o "D:\還原\"
ape-studio-cli tag show "01.ape" --json
```

## 結束代碼

| 代碼 | 意義 |
|---|---|
| 0 | 全部成功（含依政策略過的項目） |
| 1 | 至少一個項目失敗（找不到檔案、格式不支援、輸出檔已存在等） |
| 2 | 參數錯誤 |
| 3 | 驗證未通過（檔案損毀或檢查碼不符），且沒有其他失敗 |
| 130 | 使用者按 Ctrl+C 取消 |

批次部分失敗時，其餘項目繼續處理。文字模式把成功、略過、取消及批次摘要寫到 stdout，把個別失敗與診斷寫到 stderr。單筆互動式作業的即時進度使用 stderr。

## 取消

按 Ctrl+C 或 Ctrl+Break 時，進行中的工作會在 SDK 下一次檢查取消旗標時停止，刪除暫存檔，尚未開始的項目標記為已取消，有取消的項目時結束代碼為 130。`info`、`tag` 在檔案之間檢查取消，保留已完成的結果。直接關閉主控台或強制結束程序可能使清理來不及完成。

## JSON 輸出

加 `--json` 時，結果以 UTF-8 JSON 輸出到標準輸出，處理完後一次輸出。參數錯誤（結束代碼 2）或轉檔及標籤命令未能建立可處理的工作時，診斷以文字寫到 stderr。

`encode`／`decode`／`convert`／`verify`：

```json
{
  "tool": "ape-studio-cli",
  "version": "0.1.1",
  "sdk_version": "13.61",
  "command": "encode",
  "jobs": 4,
  "threads_per_job": 1,
  "level": "normal",
  "results": [
    {
      "input": "D:\\音樂\\a.wav",
      "output": "D:\\音樂\\a.ape",
      "status": "ok",
      "error": null,
      "elapsed_ms": 812
    }
  ],
  "summary": { "total": 1, "ok": 1, "skipped": 0, "failed": 0, "invalid": 0, "cancelled": 0 },
  "exit_code": 0
}
```

- `status`：`ok`、`skipped`、`failed`、`invalid`（驗證未通過）、`cancelled`。
- `error`：`{ "code": 數字, "id": "穩定識別字", "message": "說明" }`。腳本請以 `id` 判斷，`message` 文字可能調整。
- `tag_import` 只在 encode 出現（見「encode 的標籤轉換」）。
- `level` 只在 encode、convert 出現；`output` 不在 verify 出現；`mode`（實際使用的 `quick`／`full`）只在 verify 出現。
- `skipped` 時 `error` 說明略過原因（例如 `output_exists`、`already_target_format`）。

`info`：

```json
{
  "command": "info",
  "results": [
    {
      "input": "a.ape",
      "status": "ok",
      "error": null,
      "info": {
        "format_version": "3.99",
        "format_version_raw": 3990,
        "program_version": "13.50",
        "program_version_raw": 13500,
        "compression_level": "normal",
        "compression_level_raw": 2000,
        "container": "wav",
        "sample_rate": 44100,
        "bits_per_sample": 16,
        "floating_point": false,
        "channels": 2,
        "total_blocks": 441000,
        "length_ms": 10000,
        "average_bitrate_kbps": 998,
        "original_bytes": 1764044,
        "ape_bytes": 1247716,
        "compression_ratio": 0.7073,
        "quick_verify_supported": true
      }
    }
  ],
  "exit_code": 0
}
```

格式版本（APE 檔案格式）與編碼程式版本（編出此檔的 Monkey's Audio 版本）是兩個欄位；舊檔沒有編碼程式版本時 `program_version` 為空字串、`program_version_raw` 為 0。

### 錯誤識別字

| id | 代碼 | 說明 |
|---|---|---|
| `io_read` | 1000 | 讀取檔案失敗 |
| `io_write` | 1001 | 寫入檔案失敗 |
| `invalid_input_file` | 1002 | 無效的輸入檔（例如不是 APE） |
| `invalid_output_file` | 1003 | 無法建立輸出檔 |
| `unsupported_bit_depth` | 1005 | 不支援的位元深度 |
| `unsupported_sample_rate` | 1006 | 不支援的取樣率 |
| `unsupported_channel_count` | 1007 | 不支援的聲道數 |
| `invalid_checksum` | 1009 | 檢查碼不符 |
| `decompressing_frame` | 1010 | 解壓縮音框失敗 |
| `unsupported_file_type` | 1013 | 不支援的檔案類型 |
| `unsupported_file_version` | 1014 | 不支援的檔案版本 |
| `cancelled` | 4000 | 已取消 |
| `already_target_format` | 4001 | convert：已是目標格式版本與等級 |
| `output_exists` | 9001 | 輸出檔已存在 |
| `output_same_as_input` | 9002 | 輸出檔與輸入檔相同 |
| `output_directory` | 9003 | 無法建立或使用輸出資料夾 |
| `commit_output` | 9004 | 暫存檔改名為正式檔名失敗 |
| `input_not_found` | 9005 | 找不到輸入檔 |
| `file_read_only` | 9006 | 檔案為唯讀 |
| `invalid_apl` | 9007 | APL 連結檔格式不正確或含不允許的路徑 |
| `corrupt_tag` | 9008 | 標籤結構損毀 |
| `tag_overlaps_audio` | 9009 | 標籤大小異常（超出檔案或與音訊重疊） |
| `read_only_field` | 9010 | 欄位為唯讀 |
| `invalid_field_name` | 9011 | 欄位名稱不正確 |
| `not_ape_file` | 9012 | 不是 APE 或 APL 檔 |
| `invalid_image` | 9013 | 不支援的圖片格式 |
| `field_not_found` | 9014 | 找不到欄位（匯出時） |
| `cue_decode` | 9015 | 無法以指定編碼讀取 CUE 檔 |
| `tag_write` | 9016 | 寫入標籤失敗 |
| `output_is_source` | 9017 | 輸出路徑指到同一批次的某個來源檔（含別名），未覆寫 |
| `apl_read_only` | 9018 | APL 連結檔只能讀取，無法寫入標籤 |
| `tag_legacy_format` | 9019 | 3.98 以前的 APE 無法確認音訊結尾，不寫入標籤 |
| `invalid_seek_table` | 9020 | seek table 項目數少於音框數（檔案損毀；verify 判定為 invalid） |
| `file_in_use` | 1015 | 檔案被其他程式開啟 |

完整清單見 `ape-core/src/core.cpp` 的 `kErrors`。

## 範例

```bat
rem 單檔編碼（Normal），來源的 ID3v2／LIST INFO 轉成 APEv2 標籤
ape-studio-cli encode "專輯\01.wav"

rem 編碼但不轉換標籤
ape-studio-cli encode "專輯\01.wav" --no-import-tags

rem 整個資料夾（含子資料夾）以 Extra High 編碼到另一個資料夾，保留資料夾結構
ape-studio-cli encode "D:\CD 備份" -r -o "D:\APE" --level extra-high

rem 解碼，輸出檔已存在時自動改名
ape-studio-cli decode "D:\APE" -r -o "D:\還原" --overwrite rename

rem 把既有 APE 重新壓縮為 Insane
ape-studio-cli convert "D:\APE" -r -o "D:\APE Insane" --level insane

rem 快速驗證並取得 JSON 結果
ape-studio-cli verify "D:\APE" -r --mode quick --json > verify.json
if %errorlevel%==3 echo 有檔案驗證未通過

rem 查看資訊
ape-studio-cli info "專輯\01.ape" --json
```
