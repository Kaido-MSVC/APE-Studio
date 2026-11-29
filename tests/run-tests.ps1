# APE Studio 階段 A 整合測試：CLI 主要流程與官方 MAC.exe 交叉驗證。
#
# 測試範圍（不做全排列）：
#   - 五種壓縮等級：各用 16-bit 立體聲 WAV 測一次來回
#   - 其他格式：8／24／32-bit 整數、5.1 聲道、32-bit 浮點、AIFF、W64、RF64 各一個代表檔，以 Normal 等級測
#   - 官方 MAC.exe 雙向交叉驗證、convert、verify（含損毀檔）、覆寫政策、批次與重複項目、參數錯誤
#   - 取消與暫存檔清理由 core_tests 測試
#
# 路徑一律以 -LiteralPath 處理（官方安裝路徑含空白與單引號）。
# 官方 MAC.exe 的資料夾只讀取，所有輸出都寫在 WorkDir。

param(
    [Parameter(Mandatory)] [string] $BinDir,
    [Parameter(Mandatory)] [string] $RefDir,
    [Parameter(Mandatory)] [string] $WorkDir,
    [string] $OfficialMac = ""
)

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $false
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$cli = Join-Path $BinDir "ape-studio-cli.exe"
$wavtool = Join-Path $RefDir "wavtool.exe"
$coreTests = Join-Path $RefDir "core_tests.exe"
$fallbackMac = Join-Path $RefDir "MAC.exe"

$script:failures = 0
function Check([bool] $condition, [string] $what) {
    if ($condition) { Write-Host "ok    $what" }
    else { Write-Host "FAIL  $what" -ForegroundColor Red; $script:failures++ }
}

# 一律指定 --lang zh-TW：部分檢查比對繁體中文的輸出文字，不受系統語言影響
function Invoke-Cli {
    $output = & $cli @args --lang zh-TW 2>&1 | ForEach-Object { "$_" }
    [pscustomobject]@{ Exit = $LASTEXITCODE; Text = ($output -join "`n") }
}

function Invoke-CliJson {
    $output = & $cli @args --lang zh-TW --json 2>$null
    [pscustomobject]@{ Exit = $LASTEXITCODE; Json = (($output -join "`n") | ConvertFrom-Json) }
}

function Same-File([string] $a, [string] $b) {
    (Get-FileHash -LiteralPath $a).Hash -eq (Get-FileHash -LiteralPath $b).Hash
}

function New-Audio([string] $path, [int] $seconds, [string[]] $options = @()) {
    & $wavtool gen $path $seconds @options
    if ($LASTEXITCODE -ne 0) { throw "wavtool 產生失敗：$path" }
}

# --- 交叉驗證工具 ---------------------------------------------------------
$mac = $null
$macLabel = $null
if ($OfficialMac -and (Test-Path -LiteralPath $OfficialMac)) {
    $version = (Get-Item -LiteralPath $OfficialMac).VersionInfo.FileVersion
    $signature = Get-AuthenticodeSignature -LiteralPath $OfficialMac
    Write-Host "官方 MAC.exe：$OfficialMac（版本 $version，簽章 $($signature.Status)）"
    if ($version -eq "13.50" -and $signature.Status -eq "Valid") {
        $mac = $OfficialMac
        $macLabel = "官方發布版 MAC.exe 13.50"
    } else {
        Write-Host "官方 MAC.exe 版本或簽章不符，改用備援版本" -ForegroundColor Yellow
    }
}
if (-not $mac) {
    $mac = $fallbackMac
    $macLabel = "備援：SDK 13.50 原始碼編出的 MAC.exe"
}
Write-Host "交叉驗證使用：$macLabel"

function Invoke-Mac {
    & $mac @args *> $null
    $LASTEXITCODE
}

# MAC.exe 的 -tagdump 以 UTF-16 寫到標準錯誤
function Invoke-MacTagDump([string] $file) {
    $saved = [Console]::OutputEncoding
    [Console]::OutputEncoding = [Text.Encoding]::Unicode
    try { ((& $mac $file -tagdump 2>&1 | ForEach-Object { "$_" }) -join "`n") }
    finally { [Console]::OutputEncoding = $saved }
}

# --- 工作資料夾（含中文、空白與單引號，順便測 Unicode 路徑） ---------------
$work = Join-Path $WorkDir "測試 'APE' 資料夾"
if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Path $work | Out-Null
$src = Join-Path $work "來源"
New-Item -ItemType Directory -Path $src | Out-Null

$std16 = Join-Path $src "立體聲 16bit.wav"
New-Audio $std16 10
$samples = [ordered]@{
    "8bit 單聲道.wav"   = @("--bits", "8", "--channels", "1")
    "24bit 96k.wav"     = @("--bits", "24", "--rate", "96000")
    "32bit 整數.wav"    = @("--bits", "32")
    "5.1 聲道.wav"      = @("--channels", "6", "--rate", "48000")
    "浮點 32bit.wav"    = @("--float")
    "AIFF 16bit.aiff"   = @("--aiff")
    "W64 16bit.w64"     = @("--w64")
    "RF64 16bit.wav"    = @("--rf64")   # RF64 慣例使用 .wav 副檔名
}
foreach ($name in $samples.Keys) { New-Audio (Join-Path $src $name) 5 $samples[$name] }

# --- core_tests：JSON、平行數、取消 --------------------------------------
$cancelInput = Join-Path $work "取消用 60 秒.wav"
New-Audio $cancelInput 60
$coreDir = Join-Path $work "core"
New-Item -ItemType Directory -Path $coreDir | Out-Null
& $coreTests $coreDir $cancelInput
Check ($LASTEXITCODE -eq 0) "core_tests 全部通過"

# --- 五種壓縮等級（16-bit 立體聲） ----------------------------------------
$levelsDir = Join-Path $work "等級"
foreach ($level in "fast", "normal", "high", "extra-high", "insane") {
    $ape = Join-Path $levelsDir "$level.ape"
    $back = Join-Path $levelsDir "$level.wav"
    $r = Invoke-Cli encode $std16 -o $ape --level $level
    Check ($r.Exit -eq 0) "encode --level $level"
    $info = Invoke-CliJson info $ape
    Check ($info.Json.results[0].info.compression_level -eq $level) "info 顯示壓縮等級 $level"
    $r = Invoke-Cli decode $ape -o $back
    Check ($r.Exit -eq 0 -and (Same-File $std16 $back)) "$level 解碼後與原檔逐位元組相同"
}

# --- 其他格式代表檔（Normal） ---------------------------------------------
$formatsDir = Join-Path $work "格式"
foreach ($name in $samples.Keys) {
    $in = Join-Path $src $name
    $r = Invoke-CliJson encode $in -o "$formatsDir\"
    Check ($r.Exit -eq 0) "encode $name"
    $ape = $r.Json.results[0].output
    $info = (Invoke-CliJson info $ape).Json.results[0].info
    Write-Host "      $($info.container) $($info.bits_per_sample)bit $($info.channels)ch float=$($info.floating_point) 比例=$([math]::Round($info.compression_ratio * 100, 1))%"
    $r = Invoke-CliJson decode $ape -o "$formatsDir\解碼\"
    $decoded = $r.Json.results[0].output
    Check ($r.Exit -eq 0 -and [IO.Path]::GetExtension($decoded) -eq [IO.Path]::GetExtension($in)) "$name 還原為原始容器（$([IO.Path]::GetExtension($decoded))）"
    Check (Same-File $in $decoded) "$name 解碼後與原檔逐位元組相同"
}
$floatInfo = (Invoke-CliJson info (Join-Path $formatsDir "浮點 32bit.ape")).Json.results[0].info
Check ($floatInfo.floating_point -eq $true -and $floatInfo.bits_per_sample -eq 32) "浮點檔 info 顯示浮點 32-bit"
$sixInfo = (Invoke-CliJson info (Join-Path $formatsDir "5.1 聲道.ape")).Json.results[0].info
Check ($sixInfo.channels -eq 6) "5.1 聲道檔 info 顯示 6 聲道"
foreach ($pair in @(@("W64 16bit.ape", "w64"), @("RF64 16bit.ape", "rf64"), @("AIFF 16bit.ape", "aiff"))) {
    $c = (Invoke-CliJson info (Join-Path $formatsDir $pair[0])).Json.results[0].info.container
    Check ($c -eq $pair[1]) "$($pair[0]) info 顯示原始容器 $($pair[1])"
}

# --- 官方 MAC.exe 交叉驗證 --------------------------------------------------
$crossDir = Join-Path $work "交叉驗證"
New-Item -ItemType Directory -Path $crossDir | Out-Null
$ours = Join-Path $levelsDir "normal.ape"
$crossCases = @(
    @{ Name = "16-bit 立體聲"; Wav = $std16 },
    @{ Name = "浮點 32bit"; Wav = (Join-Path $src "浮點 32bit.wav") },
    @{ Name = "W64"; Wav = (Join-Path $src "W64 16bit.w64") },
    @{ Name = "RF64"; Wav = (Join-Path $src "RF64 16bit.wav") }
)
foreach ($case in $crossCases) {
    $tag = $case.Name
    $oursApe = Join-Path $crossDir "ours $tag.ape"
    $officialApe = Join-Path $crossDir "official $tag.ape"
    Invoke-Cli encode $case.Wav -o $oursApe | Out-Null

    Check ((Invoke-Mac $case.Wav $officialApe -c2000) -eq 0) "[$tag] $macLabel 編碼"
    $ext = [IO.Path]::GetExtension($case.Wav)
    $back = Join-Path $crossDir "official→ours $tag$ext"
    $r = Invoke-Cli decode $officialApe -o $back
    Check ($r.Exit -eq 0 -and (Same-File $case.Wav $back)) "[$tag] 官方工具編碼、APE Studio 解碼，與原檔相同"

    $back2 = Join-Path $crossDir "ours→official $tag$ext"
    Check ((Invoke-Mac $oursApe $back2 -d) -eq 0 -and (Same-File $case.Wav $back2)) "[$tag] APE Studio 編碼、官方工具解碼，與原檔相同"
    Check ((Invoke-Mac $oursApe -v) -eq 0) "[$tag] 官方工具驗證 APE Studio 的輸出"
    Check (Same-File $oursApe $officialApe) "[$tag] 兩者以 Normal 編出的 APE 檔逐位元組相同"
}

# --- convert ----------------------------------------------------------------
$convDir = Join-Path $work "轉換"
$insane = Join-Path $convDir "normal→insane.ape"
$r = Invoke-CliJson convert $ours -o $insane --level insane
Check ($r.Exit -eq 0 -and $r.Json.results[0].status -eq "ok") "convert normal → insane"
Check ((Invoke-CliJson info $insane).Json.results[0].info.compression_level -eq "insane") "convert 後等級為 insane"
$back = Join-Path $convDir "insane.wav"
Invoke-Cli decode $insane -o $back | Out-Null
Check (Same-File $std16 $back) "convert 後解碼與原檔相同"
$r = Invoke-CliJson convert $ours -o (Join-Path $convDir "same.ape") --level normal
Check ($r.Exit -eq 0 -and $r.Json.results[0].status -eq "skipped" -and $r.Json.results[0].error.id -eq "already_target_format") "convert 到相同等級時略過"
$r = Invoke-Cli convert $ours
Check ($r.Exit -eq 2) "convert 未指定 -o 時回報參數錯誤"

# --- verify -----------------------------------------------------------------
$r = Invoke-CliJson verify $ours --mode quick
Check ($r.Exit -eq 0 -and $r.Json.results[0].mode -eq "quick") "verify --mode quick 通過"
$r = Invoke-CliJson verify $ours
Check ($r.Exit -eq 0 -and $r.Json.results[0].mode -eq "full") "verify（預設 full）通過"
$bad = Join-Path $work "損毀.ape"
Copy-Item -LiteralPath $ours -Destination $bad
& $wavtool corrupt $bad 200000 64
foreach ($mode in "quick", "full") {
    $r = Invoke-CliJson verify $bad --mode $mode
    Check ($r.Exit -eq 3 -and $r.Json.results[0].status -eq "invalid") "損毀檔 verify --mode $mode 回報 invalid（結束代碼 3）"
}
$r = Invoke-CliJson info (Join-Path $src "立體聲 16bit.wav")
Check ($r.Exit -eq 1 -and $r.Json.results[0].status -eq "failed") "info 非 APE 檔時回報失敗"

# --- 覆寫政策 -------------------------------------------------------------
$conflictDir = Join-Path $work "衝突"
$target = Join-Path $conflictDir "out.ape"
Invoke-Cli encode $std16 -o $target | Out-Null
$before = (Get-Item -LiteralPath $target).LastWriteTimeUtc
$r = Invoke-CliJson encode $std16 -o $target
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "output_exists") "預設政策：輸出已存在時失敗"
Check ((Get-Item -LiteralPath $target).LastWriteTimeUtc -eq $before) "預設政策：既有檔案未被修改"
$r = Invoke-CliJson encode $std16 -o $target --overwrite skip
Check ($r.Exit -eq 0 -and $r.Json.results[0].status -eq "skipped") "--overwrite skip 略過"
$r = Invoke-CliJson encode $std16 -o $target --overwrite rename
Check ($r.Exit -eq 0 -and $r.Json.results[0].output -like "*out (1).ape") "--overwrite rename 改名為 out (1).ape"
$r = Invoke-CliJson encode $std16 -o $target --overwrite overwrite --level fast
Check ($r.Exit -eq 0 -and (Invoke-CliJson info $target).Json.results[0].info.compression_level -eq "fast") "--overwrite overwrite 覆寫"
$temps = Get-ChildItem -LiteralPath $work -Recurse -Force -Filter "*.apestudio-*"
Check ($temps.Count -eq 0) "沒有殘留暫存檔"

# --- 批次與重複項目 ---------------------------------------------------------
$batchDir = Join-Path $work "批次"
$r = Invoke-CliJson encode $src $std16 -o $batchDir --jobs 3
$expected = (Get-ChildItem -LiteralPath $src -File).Count
Check ($r.Exit -eq 0 -and $r.Json.summary.total -eq $expected -and $r.Json.summary.ok -eq $expected) "資料夾批次編碼 $expected 個檔案（重複指定的檔案只處理一次）"
Check ($r.Json.jobs -ge 1 -and $r.Json.jobs -le 3) "平行工作數不超過 --jobs"
$r = Invoke-CliJson verify $batchDir --jobs 2 --threads 2
Check ($r.Exit -eq 0 -and $r.Json.summary.ok -eq $expected) "資料夾批次驗證"
$r = Invoke-CliJson encode (Join-Path $src "不存在.wav") $std16 -o (Join-Path $work "部分失敗")
Check ($r.Exit -eq 1 -and $r.Json.summary.failed -eq 1 -and $r.Json.summary.ok -eq 1) "部分失敗時其他檔案照常處理，結束代碼 1"

# --- 標籤（階段 B） ---------------------------------------------------------
$tagDir = Join-Path $work "標籤"
New-Item -ItemType Directory -Path $tagDir | Out-Null
function Copy-Ape([string] $name) {
    $p = Join-Path $tagDir $name
    Copy-Item -LiteralPath $ours -Destination $p
    $p
}
function Set-Bytes([string] $path, [long] $offset, [byte[]] $bytes) {
    $fs = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::ReadWrite)
    try { $fs.Seek($offset, [IO.SeekOrigin]::Begin) | Out-Null; $fs.Write($bytes, 0, $bytes.Length) } finally { $fs.Dispose() }
}
function Add-Bytes([string] $path, [byte[]] $bytes) {
    $fs = [IO.File]::Open($path, [IO.FileMode]::Append, [IO.FileAccess]::Write)
    try { $fs.Write($bytes, 0, $bytes.Length) } finally { $fs.Dispose() }
}
function Get-Field($json, [string] $name) { $json.results[0].tag.fields | Where-Object { $_.name -eq $name } }
function Get-TailText([string] $path, [int] $count) {
    $b = [IO.File]::ReadAllBytes($path); [Text.Encoding]::ASCII.GetString($b, $b.Length - $count, 3)
}

# 基本讀寫、Unicode、多值、刪除
$t1 = Copy-Ape "基本.ape"
$unicode = "測試 日本語 한국어 Ünïcödé"
$r = Invoke-CliJson tag set $t1 --field "Title=$unicode" --field "Artist=甲" --field "Artist=乙" --field "Custom Field=自訂" --field "Year=2026"
Check ($r.Exit -eq 0 -and $r.Json.results[0].field_count -eq 4 -and $r.Json.results[0].id3v1_present -eq $false) "tag set 寫入 4 個欄位"
$s = Invoke-CliJson tag show $t1
Check ((Get-Field $s.Json "Title").values[0] -eq $unicode) "Unicode 欄位值讀回一致"
$artist = (Get-Field $s.Json "Artist").values
Check ($artist.Count -eq 2 -and $artist[0] -eq "甲" -and $artist[1] -eq "乙") "多值欄位讀回 2 個值"
Check ((Get-Field $s.Json "Custom Field").values[0] -eq "自訂") "自訂欄位"
Check ($s.Json.results[0].tag.ape_tag_version -eq "2.0") "寫入 APEv2.0"
$r = Invoke-CliJson tag set $t1 --remove Year --field "Title=新標題"
$s = Invoke-CliJson tag show $t1
Check ($r.Exit -eq 0 -and -not (Get-Field $s.Json "Year") -and (Get-Field $s.Json "Title").values[0] -eq "新標題") "--remove 刪除欄位、--field 取代既有值"
Check ((Invoke-CliJson verify $t1).Exit -eq 0) "寫入標籤後音訊驗證通過"
$info = Invoke-CliJson info $t1
Check ($info.Json.results[0].tag_summary.field_count -eq 3) "info 顯示標籤摘要"
Check ((Invoke-Cli tag set $t1 --field "ID3=x").Exit -eq 1) "保留欄位名稱 ID3 被拒絕"
Check ((Invoke-Cli tag set $t1 --field "中文名=x").Exit -eq 1) "非 ASCII 欄位名稱被拒絕"
Check ((Invoke-Cli tag set (Join-Path $src "立體聲 16bit.wav") --field "Title=x").Exit -eq 1) "拒絕在 WAV 上寫入 APE 標籤"

# 官方 MAC.exe 交叉驗證：官方讀取 APE Studio 寫的標籤；APE Studio 讀取官方寫的標籤
$dump = Invoke-MacTagDump $t1
Check ($dump -match "APE Tag v2\.00" -and $dump -match "Custom Field: 自訂" -and $dump -match "Title: 新標題") "[$macLabel] -tagdump 讀得到 APE Studio 寫入的標籤（含 Unicode）"
$t2 = Copy-Ape "官方寫入.ape"
& $mac $t2 -t "Artist=Official|Album=CrossCheck" *> $null
$s = Invoke-CliJson tag show $t2
Check ((Get-Field $s.Json "Artist").values[0] -eq "Official" -and (Get-Field $s.Json "Album").values[0] -eq "CrossCheck") "APE Studio 讀得到 $macLabel 寫入的標籤"

# 封面
$png = Join-Path $tagDir "封面.png"
[IO.File]::WriteAllBytes($png, [byte[]](0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A) + [byte[]](1..200))
$jpg = Join-Path $tagDir "back.jpg"
[IO.File]::WriteAllBytes($jpg, [byte[]](0xFF, 0xD8, 0xFF, 0xE0) + [byte[]](1..100))
$r = Invoke-CliJson tag set $t1 --cover $png --cover-back $jpg
$s = Invoke-CliJson tag show $t1
Check ($r.Exit -eq 0 -and (Get-Field $s.Json "Cover Art (front)").image_extension -eq ".png" -and (Get-Field $s.Json "Cover Art (back)").image_extension -eq ".jpg") "設定 front／back 封面"
$r = Invoke-CliJson tag export-cover $t1 -o "$tagDir\匯出\"
$exported = $r.Json.results[0].output
Check ($r.Exit -eq 0 -and $exported -like "*基本.cover-front.png" -and (Same-File $png $exported)) "匯出 front 封面與原圖相同"
$r = Invoke-CliJson tag export-cover $t1 --field "Cover Art (back)" -o "$tagDir\匯出\"
Check ($r.Exit -eq 0 -and (Same-File $jpg $r.Json.results[0].output)) "匯出 back 封面與原圖相同"
Check ((Invoke-CliJson tag export-cover $t1 -o "$tagDir\匯出\").Exit -eq 1) "匯出檔已存在時預設失敗"
$fake = Join-Path $tagDir "不是圖片.png"
[IO.File]::WriteAllText($fake, "not an image")
Check ((Invoke-Cli tag set $t1 --cover $fake).Exit -eq 1) "非圖片內容的封面被拒絕"
$dump = Invoke-MacTagDump $t1
Check ($dump -match "Cover Art \(front\): binary value") "[$macLabel] 讀得到封面二進位欄位"

# Cuesheet：UTF-8、UTF-8 BOM、UTF-16LE、指定字碼頁；匯出 UTF-8 含 BOM
$cueText = "PERFORMER `"演出者`"`r`nTITLE `"專輯 アルバム`"`r`nFILE `"a.wav`" WAVE`r`n  TRACK 01 AUDIO`r`n    INDEX 01 00:00:00`r`n"
$cueUtf8 = Join-Path $tagDir "utf8.cue"
[IO.File]::WriteAllBytes($cueUtf8, [Text.Encoding]::UTF8.GetBytes($cueText))
$cueBom = Join-Path $tagDir "utf8bom.cue"
[IO.File]::WriteAllBytes($cueBom, [byte[]](0xEF, 0xBB, 0xBF) + [Text.Encoding]::UTF8.GetBytes($cueText))
$cue16 = Join-Path $tagDir "utf16.cue"
[IO.File]::WriteAllBytes($cue16, [byte[]](0xFF, 0xFE) + [Text.Encoding]::Unicode.GetBytes($cueText))
foreach ($case in @(@($cueUtf8, "utf8"), @($cueBom, "utf8"), @($cue16, "utf16le"))) {
    $r = Invoke-CliJson tag set $t1 --cuesheet $case[0]
    $s = Invoke-CliJson tag show $t1
    Check ($r.Exit -eq 0 -and $r.Json.cue_encoding -eq $case[1] -and (Get-Field $s.Json "Cuesheet").values[0] -eq $cueText) "匯入 $([IO.Path]::GetFileName($case[0]))（判定為 $($case[1])）"
}
# Big5：「測試」= B4 FA B8 D5，非有效 UTF-8；以 --cue-encoding cp950 指定
$cueBig5 = Join-Path $tagDir "big5.cue"
[IO.File]::WriteAllBytes($cueBig5, [Text.Encoding]::ASCII.GetBytes("TITLE `"") + [byte[]](0xB4, 0xFA, 0xB8, 0xD5) + [Text.Encoding]::ASCII.GetBytes("`"`r`n"))
$r = Invoke-CliJson tag set $t1 --cuesheet $cueBig5 --cue-encoding cp950
$s = Invoke-CliJson tag show $t1
Check ($r.Exit -eq 0 -and $r.Json.cue_encoding -eq "cp950" -and (Get-Field $s.Json "Cuesheet").values[0] -eq "TITLE `"測試`"`r`n") "--cue-encoding cp950 匯入 Big5"
$r = Invoke-CliJson tag set $t1 --cuesheet $cueBig5
Check ($r.Exit -eq 0 -and $r.Json.cue_encoding -like "ansi(cp*)") "非 UTF-8 且無 BOM 時自動改用系統 ANSI 字碼頁（$($r.Json.cue_encoding)）"
Check ((Invoke-Cli tag set $t1 --cuesheet $cueBig5 --cue-encoding utf8).Exit -eq 1) "指定 utf8 但內容不是 UTF-8 時回報錯誤"
Invoke-Cli tag set $t1 --cuesheet $cueUtf8 | Out-Null
$r = Invoke-CliJson tag export-cue $t1 -o (Join-Path $tagDir "匯出.cue")
$bytes = [IO.File]::ReadAllBytes($r.Json.results[0].output)
Check ($r.Exit -eq 0 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF -and [Text.Encoding]::UTF8.GetString($bytes, 3, $bytes.Length - 3) -eq $cueText) "匯出 .cue 為 UTF-8 含 BOM，內容一致"

# convert 保留標籤
$conv = Join-Path $tagDir "轉換後.ape"
Invoke-Cli convert $t1 -o $conv --level high | Out-Null
$s = Invoke-CliJson tag show $conv
Check ((Get-Field $s.Json "Title").values[0] -eq "新標題" -and (Get-Field $s.Json "Cover Art (front)")) "convert 後保留標籤與封面"

# ID3v1：預設移除並提示；--keep-id3v1 保留
function New-Id3([string] $title) {
    $b = [byte[]]::new(128)
    [Text.Encoding]::ASCII.GetBytes("TAG").CopyTo($b, 0)
    [Text.Encoding]::ASCII.GetBytes($title).CopyTo($b, 3)
    $b[127] = 255
    $b
}
$t3 = Copy-Ape "id3v1.ape"
Add-Bytes $t3 (New-Id3 "Old ID3 Title")
$s = Invoke-CliJson tag show $t3
$title = Get-Field $s.Json "Title"
Check ($s.Json.results[0].tag.has_id3v1 -and $title.values[0] -eq "Old ID3 Title" -and $title.source -eq "id3v1" -and -not (Get-Field $s.Json "Genre")) "只有 ID3v1 時讀出其欄位（略過 Genre=Undefined）"
$r = Invoke-CliJson tag set $t3 --field "Artist=New"
$s = Invoke-CliJson tag show $t3
Check ($r.Json.results[0].id3v1_present -and $r.Json.results[0].id3v1_removed -and -not $s.Json.results[0].tag.has_id3v1) "預設移除 ID3v1，JSON id3v1_removed = true"
Check ((Get-Field $s.Json "Title").values[0] -eq "Old ID3 Title") "ID3v1 的欄位併入 APEv2"
$text = (Invoke-Cli tag set $t3 --field "Album=x").Text
Check ($text -notmatch "已移除 ID3v1") "已無 ID3v1 時不再提示"
$t4 = Copy-Ape "keep-id3v1.ape"
Add-Bytes $t4 (New-Id3 "Keep Me")
$r = (Invoke-Cli tag set $t4 --field "Artist=New")
Check ($r.Text -match "已移除 ID3v1") "文字輸出明確提示已移除 ID3v1"
$t5 = Copy-Ape "keep2.ape"
Add-Bytes $t5 (New-Id3 "Keep Me")
$r = Invoke-CliJson tag set $t5 --field "Artist=New" --keep-id3v1
$s = Invoke-CliJson tag show $t5
Check ($r.Json.results[0].id3v1_present -and -not $r.Json.results[0].id3v1_removed -and $s.Json.results[0].tag.has_id3v1 -and $s.Json.results[0].tag.has_ape_tag) "--keep-id3v1 保留 ID3v1"
Check ((Get-TailText $t5 128) -eq "TAG") "--keep-id3v1 後 ID3v1 位於檔尾"
$r = Invoke-CliJson tag clear $t1
$s = Invoke-CliJson tag show $t1
Check ($r.Exit -eq 0 -and -not $s.Json.results[0].tag.has_ape_tag -and (Invoke-CliJson verify $t1).Exit -eq 0) "tag clear 清除全部欄位，音訊驗證通過"

# 唯讀屬性與檔案鎖定
$ro = Copy-Ape "唯讀.ape"
(Get-Item -LiteralPath $ro).IsReadOnly = $true
$before = (Get-FileHash -LiteralPath $ro).Hash
$r = Invoke-CliJson tag set $ro --field "Title=x"
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "file_read_only" -and (Get-FileHash -LiteralPath $ro).Hash -eq $before) "唯讀檔回報 file_read_only，未修改"
(Get-Item -LiteralPath $ro).IsReadOnly = $false
$locked = Copy-Ape "鎖定.ape"
$lock = [IO.File]::Open($locked, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
try {
    $r = Invoke-CliJson tag set $locked --field "Title=x"
    Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "file_in_use") "被其他程式開啟的檔案回報 file_in_use"
} finally { $lock.Dispose() }

# --- 安全測試：惡意 APL 與損毀標籤（不得當掉或卡住） -------------------------
$aplDir = Join-Path $work "APL"
New-Item -ItemType Directory -Path $aplDir | Out-Null
Copy-Item -LiteralPath $ours -Destination (Join-Path $aplDir "image.ape")
function New-Apl([string] $name, [string] $image) {
    $p = Join-Path $aplDir $name
    [IO.File]::WriteAllText($p, "[Monkey's Audio Image Link File]`r`nImage File=$image`r`nStart Block=0`r`nFinish Block=220500`r`n")
    $p
}
$good = New-Apl "正常.apl" "image.ape"
$r = Invoke-CliJson info $good
Check ($r.Exit -eq 0 -and $r.Json.results[0].info.total_blocks -eq 220500 -and $r.Json.results[0].info.length_ms -eq 5000) "正常 APL：info 顯示連結範圍（5 秒）"
$r = Invoke-CliJson verify $good
Check ($r.Exit -eq 0 -and $r.Json.results[0].mode -eq "full") "正常 APL：verify 以 full 模式通過"
$r = Invoke-CliJson decode $good -o (Join-Path $aplDir "正常.wav")
Check ($r.Exit -eq 0 -and (Get-Item -LiteralPath (Join-Path $aplDir "正常.wav")).Length -gt 800000) "正常 APL：decode 輸出前 5 秒"
$evil = New-Apl "超長.apl" ("A" * 3000 + ".ape")
foreach ($cmd in "info", "verify") {
    $r = Invoke-CliJson $cmd $evil
    Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "invalid_apl") "Image File 超長的 APL：$cmd 安全回報 invalid_apl"
}
$r = Invoke-CliJson decode $evil -o (Join-Path $aplDir "evil.wav")
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "invalid_apl" -and -not (Test-Path -LiteralPath (Join-Path $aplDir "evil.wav"))) "Image File 超長的 APL：decode 安全回報 invalid_apl"
$unc = New-Apl "UNC.apl" "\\192.0.2.1\share\image.ape"
$r = Invoke-CliJson info $unc
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "invalid_apl") "Image File 為 UNC 的 APL 被拒絕"
$unc2 = New-Apl "UNC2.apl" "//192.0.2.1/share/image.ape"
Check ((Invoke-CliJson info $unc2).Json.results[0].error.id -eq "invalid_apl") "Image File 為 //server 形式的 APL 被拒絕"

# 損毀標籤 1：欄位大小異常（第一個欄位的大小改成 0x7FFFFFF0）
$bad1 = Copy-Ape "欄位大小異常.ape"
Invoke-Cli tag set $bad1 --field "Title=Victim" --field "Artist=X" | Out-Null
$tagBytes = (Invoke-CliJson tag show $bad1).Json.results[0].tag.tag_bytes
$size = (Get-Item -LiteralPath $bad1).Length
Set-Bytes $bad1 ($size - $tagBytes) ([BitConverter]::GetBytes([int]0x7FFFFFF0))
$before = (Get-FileHash -LiteralPath $bad1).Hash
$r = Invoke-CliJson tag show $bad1
Check ($r.Exit -eq 0 -and $r.Json.results[0].tag.corrupt -eq $true) "欄位大小異常：tag show 回報 corrupt，不當掉"
$r = Invoke-CliJson tag set $bad1 --field "Title=x"
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "corrupt_tag" -and (Get-FileHash -LiteralPath $bad1).Hash -eq $before) "欄位大小異常：tag set 拒絕寫入，檔案未修改"
Check ((Invoke-CliJson verify $bad1).Exit -eq 0 -and (Invoke-CliJson info $bad1).Exit -eq 0) "欄位大小異常：verify、info 正常"
$r = Invoke-CliJson tag clear $bad1
Check ($r.Exit -eq 0 -and -not (Invoke-CliJson tag show $bad1).Json.results[0].tag.has_ape_tag -and (Invoke-CliJson verify $bad1).Exit -eq 0) "欄位大小異常：tag clear 可清除，音訊完整"

# 損毀標籤 2：footer 宣告的大小超出檔案（SDK Remove 會無限迴圈）
$bad2 = Copy-Ape "標籤超出檔案.ape"
Invoke-Cli tag set $bad2 --field "Title=Victim" | Out-Null
$size = (Get-Item -LiteralPath $bad2).Length
Set-Bytes $bad2 ($size - 32 + 12) ([BitConverter]::GetBytes([int]200000000))
$before = (Get-FileHash -LiteralPath $bad2).Hash
$r = Invoke-CliJson tag show $bad2
Check ($r.Exit -eq 0 -and $r.Json.results[0].tag.corrupt -eq $true) "標籤超出檔案：tag show 回報 corrupt"
foreach ($action in @(@("set", "--field", "Title=x"), @("clear"))) {
    $r = Invoke-CliJson tag @action $bad2
    Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "tag_overlaps_audio" -and (Get-FileHash -LiteralPath $bad2).Hash -eq $before) "標籤超出檔案：tag $($action[0]) 拒絕寫入，檔案未修改"
}
$r = Invoke-CliJson convert $bad2 -o (Join-Path $tagDir "bad2-conv.ape") --level fast
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "tag_overlaps_audio") "標籤超出檔案：convert 拒絕處理"
$r = Invoke-CliJson verify $bad2
Check ($r.Exit -eq 3 -and $r.Json.results[0].error.id -eq "tag_overlaps_audio") "標籤超出檔案：verify 判定為損毀（結束代碼 3）"
Check ((Invoke-CliJson info $bad2).Exit -eq 0) "標籤超出檔案：info 正常"

# 損毀標籤 3：footer 宣告的大小落在音訊範圍內（照做會截掉音訊）
$bad3 = Copy-Ape "標籤蓋到音訊.ape"
Invoke-Cli tag set $bad3 --field "Title=Victim" | Out-Null
$size = (Get-Item -LiteralPath $bad3).Length
Set-Bytes $bad3 ($size - 32 + 12) ([BitConverter]::GetBytes([int]100000))
$before = (Get-FileHash -LiteralPath $bad3).Hash
$r = Invoke-CliJson tag set $bad3 --field "Title=x"
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "tag_overlaps_audio" -and (Get-FileHash -LiteralPath $bad3).Hash -eq $before) "標籤蓋到音訊：tag set 拒絕寫入，檔案未修改"
$r = Invoke-CliJson decode $bad3 -o (Join-Path $tagDir "bad3.wav")
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "tag_overlaps_audio") "標籤蓋到音訊：decode 拒絕處理"
$r = Invoke-CliJson verify $bad3 --mode quick
Check ($r.Exit -eq 3 -and $r.Json.results[0].error.id -eq "tag_overlaps_audio") "標籤蓋到音訊：verify 判定為損毀（結束代碼 3）"

# --- 參數錯誤與其他子命令 ---------------------------------------------------
Check ((Invoke-Cli encode $std16 --level ultra).Exit -eq 2) "未知壓縮等級回報參數錯誤"
Check ((Invoke-Cli encode).Exit -eq 2) "沒有輸入檔回報參數錯誤"
Check ((Invoke-Cli bogus).Exit -eq 2) "未知子命令回報參數錯誤"
Check ((Invoke-Cli help encode).Exit -eq 0) "help encode"
$v = Invoke-CliJson version
Check ($v.Exit -eq 0 -and $v.Json.sdk_version -eq "13.50") "version --json"

# --- 多語系（與 GUI 共用翻譯表） ---------------------------------------------
foreach ($case in @(@("en", "Usage: ape-studio-cli"), @("zh-TW", "用法：ape-studio-cli"), @("ja", "使い方：ape-studio-cli"))) {
    $text = (& $cli help --lang $case[0] 2>&1 | ForEach-Object { "$_" }) -join "`n"
    Check ($text -match [regex]::Escape($case[1])) "--lang $($case[0]) 的說明文字"
}
$r = & $cli info (Join-Path $src "不存在.ape") --lang ja --json | ConvertFrom-Json
Check ($r.language -eq "ja" -and $r.results[0].error.id -eq "input_not_found" -and $r.results[0].error.message -match "入力ファイルが見つかりません") "JSON 訊息依語言翻譯，id 維持英文"
& $cli help --lang xx *> $null
Check ($LASTEXITCODE -eq 2) "未知語言回報參數錯誤"

Write-Host ""
Write-Host "交叉驗證工具：$macLabel"
if ($script:failures -eq 0) { Write-Host "全部通過"; exit 0 }
Write-Host "$($script:failures) 項失敗" -ForegroundColor Red
exit 1
