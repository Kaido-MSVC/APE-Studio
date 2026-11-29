# APE Studio 0.1.1 安全修正的回歸測試（外部審查報告 run-1 的查證結果）
#
#   第 1 項  批次輸出與封面／CUE 匯出不得覆寫任何來源檔（含硬連結、大小寫、短檔名等別名）
#   第 4 項  CLI tag 批次收到 Ctrl+C／Ctrl+Break 後不再修改後續檔案，結束代碼 130
#   第 5 項  APL：SDK 會當成 APL 的檔名（例如 ".apl"）、內容含連結檔頭的檔案，以及 SDK 解碼後的路徑都要檢查
#   第 6 項  APL 與 3.98 以前的 APE 不寫入標籤
#   第 7 項  seek table 項目數少於音框數的 APE 不交給 SDK
#   第 2、3、8 項  由 gui_logic_tests 測試（含惡意 PNG）
#
# 惡意測試檔（第 5、7、8 項）一律在 WorkDir 內產生，不另外存放。
# -MaliciousOnly：只跑惡意測試檔（AddressSanitizer 建置使用）；-Asan 另外執行 sdk_seek_repro，
# 確認未經 ape-core 檢查時 SDK 本身確實越界讀取（重現），而 ape-core 會在交給 SDK 前拒絕（修正）。

param(
    [Parameter(Mandatory)] [string] $BinDir,
    [Parameter(Mandatory)] [string] $RefDir,
    [Parameter(Mandatory)] [string] $WorkDir,
    [switch] $MaliciousOnly,
    [switch] $Asan
)

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $false
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$cli = Join-Path $BinDir "ape-studio-cli.exe"
$wavtool = Join-Path $RefDir "wavtool.exe"
$ctrlbreak = Join-Path $RefDir "ctrlbreak.exe"
$guiLogic = Join-Path $RefDir "gui_logic_tests.exe"
$seekRepro = Join-Path $RefDir "sdk_seek_repro.exe"

$script:failures = 0
function Check([bool] $condition, [string] $what) {
    if ($condition) { Write-Host "ok    $what" }
    else { Write-Host "FAIL  $what" -ForegroundColor Red; $script:failures++ }
}

function Invoke-CliJson {
    $output = & $cli @args --lang en --json 2>$null
    $code = $LASTEXITCODE
    $json = try { ($output -join "`n") | ConvertFrom-Json } catch { $null }
    [pscustomobject]@{ Exit = $code; Json = $json }
}
function Hash([string] $p) { (Get-FileHash -LiteralPath $p).Hash }
function U16([int] $v) { [BitConverter]::GetBytes([uint16]$v) }
function U32([long] $v) { [BitConverter]::GetBytes([uint32]$v) }
function I32([int] $v) { [BitConverter]::GetBytes([int32]$v) }
function Ascii([string] $s) { [Text.Encoding]::ASCII.GetBytes($s) }
function Utf8([string] $s) { [Text.Encoding]::UTF8.GetBytes($s) }

$work = [IO.Path]::GetFullPath((Join-Path $WorkDir "安全測試 'APE'"))  # \\?\ 測試需要絕對路徑
if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Path $work | Out-Null
$evil = Join-Path $work "malicious"
New-Item -ItemType Directory -Path $evil | Out-Null

# 基本素材：30 秒（18 個音框）與 2 秒的 APE
& $wavtool gen (Join-Path $work "30s.wav") 30 | Out-Null
& $wavtool gen (Join-Path $work "2s.wav") 2 | Out-Null
$base30 = Join-Path $work "30s.ape"
$small = Join-Path $work "2s.ape"
Check ((Invoke-CliJson encode (Join-Path $work "30s.wav") -o $base30).Exit -eq 0) "準備：30 秒 APE"
Check ((Invoke-CliJson encode (Join-Path $work "2s.wav") -o $small).Exit -eq 0) "準備：2 秒 APE"

# =====================================================================================
# 惡意測試檔
# =====================================================================================

# --- 第 5 項：APL 預檢與 SDK 一致 -------------------------------------------------------
$aplDir = Join-Path $evil "APL"
New-Item -ItemType Directory -Path $aplDir | Out-Null
Copy-Item -LiteralPath $base30 -Destination (Join-Path $aplDir "image.ape")
Copy-Item -LiteralPath $base30 -Destination (Join-Path $aplDir "影像 檔.ape")
function New-Apl([string] $name, [byte[]] $image) {
    $p = Join-Path $aplDir $name
    $bytes = (Ascii "[Monkey's Audio Image Link File]`r`nImage File=") + $image + (Ascii "`r`nStart Block=0`r`nFinish Block=44100`r`n")
    [IO.File]::WriteAllBytes($p, [byte[]]$bytes)
    $p
}
$bs = [string][char]0x5C
$long = Ascii ("A" * 3000 + ".ape")
$cases = @(
    # 0.1.0：std::filesystem 認為 ".apl" 沒有副檔名而略過檢查，SDK 卻當成 APL 解析 → 堆疊緩衝區溢位（0xC0000409）
    @{ Name = ".apl"; Image = $long; What = "檔名為 .apl（SDK 視為 APL）＋ 3000 字元的 Image File=" },
    # 0.1.0：以原始位元組檢查「\\」開頭，SDK 把過長編碼 C1 9C 解成「\」→ 開啟 \\?\ 裝置路徑
    @{ Name = "過長編碼 裝置路徑.apl"; Image = ([byte[]](0xC1, 0x9C, 0xC1, 0x9C) + (Ascii "?${bs}") + (Utf8 (Join-Path $aplDir "image.ape"))); What = "Image File= 以過長編碼寫成 \\?\ 裝置路徑" },
    @{ Name = "過長編碼 UNC.apl"; Image = ([byte[]](0xC1, 0x9C, 0xC1, 0x9C) + (Ascii "192.0.2.1${bs}share${bs}image.ape")); What = "Image File= 以過長編碼寫成 UNC 路徑" },
    @{ Name = "NT 路徑.apl"; Image = (Ascii "${bs}??${bs}UNC${bs}192.0.2.1${bs}share${bs}image.ape"); What = "Image File= 為 \??\ NT 物件路徑" },
    @{ Name = "無效 UTF-8.apl"; Image = ([byte[]](0x41, 0xFF, 0x42) + (Ascii ".ape")); What = "Image File= 含無效 UTF-8" },
    @{ Name = "非 BMP 字元.apl"; Image = (Utf8 "😀.ape"); What = "Image File= 含 BMP 以外的字元（SDK 會改成 ?）" },
    # 內容含連結檔頭、但副檔名不是 .apl：同樣檢查（涵蓋依內容判斷的情況）
    @{ Name = "連結內容.ape"; Image = $long; What = "副檔名 .ape、內容是含超長路徑的 APL" }
)
foreach ($case in $cases) {
    $file = New-Apl $case.Name $case.Image
    foreach ($cmd in @(@("info"), @("verify"), @("tag", "show"))) {
        $r = Invoke-CliJson @cmd $file
        Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "invalid_apl") "第5項 $($case.What)：$($cmd -join ' ') 回報 invalid_apl（結束代碼 $($r.Exit)）"
    }
    $out = Join-Path $aplDir "$($case.Name).wav"
    $r = Invoke-CliJson decode $file -o $out
    Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "invalid_apl" -and -not (Test-Path -LiteralPath $out)) "第5項 $($case.What)：decode 拒絕，沒有輸出"
}
# 合法的 APL 照常使用：相對路徑、非 ASCII 檔名、以 \\?\ 指定 APL 本身（使用者直接選取的路徑不受限制）
$good = New-Apl "正常.apl" (Ascii "image.ape")
$r = Invoke-CliJson info $good
Check ($r.Exit -eq 0 -and $r.Json.results[0].info.total_blocks -eq 44100) "第5項：正常 APL 照常讀取"
$unicode = New-Apl "中文映像.apl" (Utf8 "影像 檔.ape")
Check ((Invoke-CliJson info $unicode).Exit -eq 0) "第5項：Image File= 為中文的檔名（有效 UTF-8）照常讀取"
$r = Invoke-CliJson info ("${bs}${bs}?${bs}" + $good)
Check ($r.Exit -eq 0 -and $r.Json.results[0].info.total_blocks -eq 44100) "第5項：以 \\?\ 指定 APL 本身照常讀取（只限制 Image File= 的值）"

# --- 第 7 項：seek table 項目數少於音框數 ---------------------------------------------
$b = [IO.File]::ReadAllBytes($base30)
$descriptorBytes = [BitConverter]::ToUInt32($b, 8)
$seekBytes = [BitConverter]::ToUInt32($b, 16)
$frames = [BitConverter]::ToUInt32($b, $descriptorBytes + 12)
Check ($seekBytes / 4 -eq $frames -and $frames -ge 10) "第7項：準備：30 秒 APE 有 $frames 個音框、$($seekBytes / 4) 個 seek table 項目"
$seekShort = Join-Path $evil "seek table 2 項.ape"
$c = $b.Clone(); (U32 8).CopyTo($c, 16); [IO.File]::WriteAllBytes($seekShort, $c)
$framesBig = Join-Path $evil "音框數 2000.ape"
$c = $b.Clone(); (U32 2000).CopyTo($c, $descriptorBytes + 12); [IO.File]::WriteAllBytes($framesBig, $c)
# 舊版（3.97）格式：HAS_SEEK_ELEMENTS 旗標宣告 -1 個項目（SDK 以 int 保存並直接配置）與 0 個項目
function New-OldApe([string] $name, [int] $flags, [byte[]] $afterHeader) {
    $hdr = (Ascii "MAC ") + (U16 3970) + (U16 2000) + (U16 $flags) + (U16 2) + (U32 44100) + (U32 0) + (U32 0) + (U32 3) + (U32 1000)
    $p = Join-Path $evil $name
    [IO.File]::WriteAllBytes($p, [byte[]]($hdr + $afterHeader + [byte[]]::new(4000)))
    $p
}
$oldNegative = New-OldApe "舊版 seek 項目 -1.ape" (0x20 -bor 0x10) (I32 -1)
$oldZero = New-OldApe "舊版 seek 項目 0.ape" (0x20 -bor 0x10) (I32 0)
$seekApl = New-Apl "連結到損毀 seek table.apl" (Utf8 $seekShort)
foreach ($case in @(@($seekShort, "seek table 只有 2 項"), @($framesBig, "音框數改為 2000"), @($oldNegative, "舊版宣告 -1 個項目"), @($oldZero, "舊版宣告 0 個項目"), @($seekApl, "APL 連結到 seek table 不完整的映像檔"))) {
    $file = $case[0]; $what = $case[1]
    $r = Invoke-CliJson info $file
    Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "invalid_seek_table") "第7項 ${what}：info 回報 invalid_seek_table（結束代碼 $($r.Exit)）"
    $r = Invoke-CliJson verify $file
    Check ($r.Exit -eq 3 -and $r.Json.results[0].status -eq "invalid" -and $r.Json.results[0].error.id -eq "invalid_seek_table") "第7項 ${what}：verify 判定為損毀（結束代碼 3）"
    $out = "$file.wav"
    $r = Invoke-CliJson decode $file -o $out
    Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "invalid_seek_table" -and -not (Test-Path -LiteralPath $out)) "第7項 ${what}：decode 拒絕，沒有輸出"
    $out = "$file.converted.ape"
    $r = Invoke-CliJson convert $file -o $out --level fast
    Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "invalid_seek_table" -and -not (Test-Path -LiteralPath $out)) "第7項 ${what}：convert 拒絕，沒有輸出"
}
$before = Hash $seekShort
$r = Invoke-CliJson tag set $seekShort --field "Title=x"
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "invalid_seek_table" -and (Hash $seekShort) -eq $before) "第7項：seek table 不完整的檔案 tag set 拒絕，未修改"
Check ((Invoke-CliJson verify $base30).Exit -eq 0) "第7項：正常的 30 秒 APE verify 通過"

if ($Asan) {
    # 重現：直接呼叫 SDK（不經過 ape-core）時，ASan 回報 seek table 的 heap-buffer-overflow
    $text = (& $seekRepro $seekShort 2>&1 | ForEach-Object { "$_" }) -join "`n"
    Check ($LASTEXITCODE -ne 0 -and $text -match "heap-buffer-overflow") "第7項重現（ASan）：未經 ape-core 檢查時，SDK 讀取 seek table 越界（heap-buffer-overflow）"
    $text = (& $seekRepro $base30 2>&1 | ForEach-Object { "$_" }) -join "`n"
    Check ($LASTEXITCODE -eq 0 -and $text -notmatch "AddressSanitizer") "第7項（ASan）：正常檔案經 SDK 逐一讀取 seek table 沒有錯誤"
}

# --- 第 8 項（含惡意 PNG）與第 2、3 項：GUI 的資料處理 ----------------------------------
$text = (& $guiLogic (Join-Path $work "gui") $small 2>&1 | ForEach-Object { "$_" }) -join "`n"
$text -split "`n" | Where-Object { $_ -match "^(ok|FAIL)" } | ForEach-Object { Write-Host "      $_" }
Check ($LASTEXITCODE -eq 0 -and $text -notmatch "AddressSanitizer") "第2、3、8 項：gui_logic_tests 全部通過（含惡意 PNG）"

if (-not $MaliciousOnly) {
# =====================================================================================
# 一般回歸
# =====================================================================================

# --- 第 1 項：輸出不得覆寫任何來源 --------------------------------------------------------
$srcDir = Join-Path $work "第1項\src"
$outDir = Join-Path $work "第1項\out"
New-Item -ItemType Directory -Path $srcDir, $outDir | Out-Null
$a = Join-Path $srcDir "a.ape"; Copy-Item -LiteralPath $base30 -Destination $a
$bApe = Join-Path $srcDir "b.ape"; Copy-Item -LiteralPath $small -Destination $bApe
# 1a：另一個來源就在輸出位置（0.1.0：第一個工作以 overwrite 取代它，原內容遺失）
$second = Join-Path $outDir "a.ape"; Copy-Item -LiteralPath $small -Destination $second
$h = Hash $second
$r = Invoke-CliJson convert $a $second -o $outDir --overwrite overwrite --level fast --jobs 1
$first = $r.Json.results | Where-Object { $_.input -eq $a }
Check ($r.Exit -eq 1 -and $first.status -eq "failed" -and $first.error.id -eq "output_is_source" -and (Hash $second) -eq $h) "第1項：批次中輸出指到另一個來源時拒絕（即使 --overwrite overwrite），該來源未變"
# 1b：輸出是另一個來源的硬連結
Remove-Item -LiteralPath $second
New-Item -ItemType HardLink -Path $second -Target $bApe | Out-Null
$h = Hash $bApe
$r = Invoke-CliJson convert $a $bApe -o $outDir --overwrite overwrite --level fast --jobs 1
$first = $r.Json.results | Where-Object { $_.input -eq $a }
Check ($first.status -eq "failed" -and $first.error.id -eq "output_is_source" -and (Hash $bApe) -eq $h -and (Hash $second) -eq $h) "第1項：輸出是另一個來源的硬連結時拒絕"
Remove-Item -LiteralPath $second
# 1c：輸出資料夾經由 junction 指回來源資料夾、輸入以大寫拼寫
$junction = Join-Path $work "第1項\junction"
cmd /c mklink /J "$junction" "$srcDir" | Out-Null
$h = Hash $a
$r = Invoke-CliJson convert $a.ToUpperInvariant() -o "$junction\" --overwrite overwrite --level fast
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -in @("output_same_as_input", "output_is_source") -and (Hash $a) -eq $h) "第1項：輸出經由 junction 指回來源（大小寫不同）時拒絕（$($r.Json.results[0].error.id)）"
# 1d：封面與 CUE 匯出（0.1.0：export-cover -o <來源> --overwrite overwrite 把 APE 換成圖片）
$coverApe = Join-Path $srcDir "cover.ape"; Copy-Item -LiteralPath $small -Destination $coverApe
$png = Join-Path $work "第1項\p.png"
[IO.File]::WriteAllBytes($png, [byte[]](0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A) + [byte[]](1..50))
$cue = Join-Path $work "第1項\x.cue"; [IO.File]::WriteAllText($cue, "TITLE `"x`"`r`n")
Invoke-CliJson tag set $coverApe --cover $png --cuesheet $cue | Out-Null
$h = Hash $coverApe
$r = Invoke-CliJson tag export-cover $coverApe -o $coverApe --overwrite overwrite
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "output_is_source" -and (Hash $coverApe) -eq $h) "第1項：export-cover 指到來源本身時拒絕，APE 未變"
$r = Invoke-CliJson tag export-cue $coverApe -o $coverApe.ToUpperInvariant() --overwrite overwrite
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "output_is_source" -and (Hash $coverApe) -eq $h) "第1項：export-cue 指到來源（大小寫不同）時拒絕"
$r = Invoke-CliJson tag export-cover $coverApe -o (Join-Path $outDir "cover.png")
Check ($r.Exit -eq 0) "第1項：匯出到其他位置照常寫入"

# --- 第 4 項：CLI tag 批次的 Ctrl+C -------------------------------------------------------
$batch = Join-Path $work "第4項"
New-Item -ItemType Directory -Path $batch | Out-Null
$count = 400
1..$count | ForEach-Object { Copy-Item -LiteralPath $small -Destination (Join-Path $batch ("{0:D3}.ape" -f $_)) }
$original = Hash $small
# 讀到第一行輸出後送出 CTRL_BREAK_EVENT（與 Ctrl+C 由同一個主控台處理常式處理）
$lines = & $ctrlbreak 1 $cli tag set $batch --field "Title=x" --lang en 2>&1 | ForEach-Object { "$_" }
$code = $LASTEXITCODE
$done = @($lines | Where-Object { $_ -match "^\[\d+/$count\] Done " })
$cancelled = @($lines | Where-Object { $_ -match "^\[\d+/$count\] Cancelled " })
Check ($code -eq 130) "第4項：Ctrl+Break 後結束代碼 130（實際 $code）"
Check ($cancelled.Count -ge 1 -and $done.Count + $cancelled.Count -eq $count) "第4項：已處理 $($done.Count) 個、取消 $($cancelled.Count) 個，合計 $count"
$untouched = @($cancelled | ForEach-Object { ($_ -replace "^\[\d+/\d+\] Cancelled\s+", "").Trim() } | Where-Object { (Hash $_) -eq $original })
Check ($untouched.Count -eq $cancelled.Count) "第4項：取消的 $($cancelled.Count) 個檔案全部未被修改"
$written = @($done | Select-Object -First 3 | ForEach-Object { ($_ -replace "^\[\d+/\d+\] Done\s+", "" -replace "\s+\(\d+ fields\)$", "").Trim() })
Check ($written.Count -ge 1 -and @($written | Where-Object { (Invoke-CliJson tag show $_).Json.results[0].tag.fields[0].values[0] -eq "x" }).Count -eq $written.Count) "第4項：取消前完成的檔案保留寫入結果"

# --- 第 6 項：APL 與舊版 APE 不寫入標籤 ---------------------------------------------------
$tagDir = Join-Path $work "第6項"
New-Item -ItemType Directory -Path $tagDir | Out-Null
Copy-Item -LiteralPath $base30 -Destination (Join-Path $tagDir "image.ape")
$apl = Join-Path $tagDir "連結.apl"
[IO.File]::WriteAllText($apl, "[Monkey's Audio Image Link File]`r`nImage File=image.ape`r`nStart Block=0`r`nFinish Block=44100`r`n")
$h = Hash $apl
foreach ($action in @(@("set", "--field", "Title=x"), @("clear"))) {
    $r = Invoke-CliJson tag @action $apl
    Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "apl_read_only" -and (Hash $apl) -eq $h) "第6項：APL tag $($action[0]) 回報 apl_read_only，檔案未變"
}
Check ((Invoke-CliJson tag show $apl).Exit -eq 0) "第6項：APL 的 tag show 照常"
# 舊版（3.97）格式＋落在音訊範圍內的假標籤 footer（0.1.0：SDK 依 footer 截掉 1532 位元組）
$legacy = Join-Path $tagDir "舊版 3.97.ape"
$hdr = (Ascii "MAC ") + (U16 3970) + (U16 2000) + (U16 0x20) + (U16 2) + (U32 44100) + (U32 0) + (U32 0) + (U32 1) + (U32 1000)
$framesData = [byte[]]::new(4000); (New-Object Random 1).NextBytes($framesData)
$footer = (Ascii "APETAGEX") + (U32 2000) + (U32 1532) + (U32 0) + (U32 0) + [byte[]]::new(8)
[IO.File]::WriteAllBytes($legacy, [byte[]]($hdr + (U32 36) + $framesData + $footer))
Check ((Invoke-CliJson info $legacy).Exit -eq 0) "第6項：準備：SDK 可開啟的 3.97 格式檔"
$h = Hash $legacy
foreach ($action in @(@("set", "--field", "Title=x"), @("clear"))) {
    $r = Invoke-CliJson tag @action $legacy
    Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq "tag_legacy_format" -and (Hash $legacy) -eq $h) "第6項：3.97 格式 tag $($action[0]) 回報 tag_legacy_format，未截斷"
}
$fresh = Join-Path $tagDir "新版.ape"; Copy-Item -LiteralPath $small -Destination $fresh
Check ((Invoke-CliJson tag set $fresh --field "Title=x").Exit -eq 0) "第6項：3.98 以後的 APE 照常寫入標籤"
}

Write-Host ""
if ($script:failures -eq 0) { Write-Host "全部通過"; exit 0 }
Write-Host "$($script:failures) 項失敗" -ForegroundColor Red
exit 1
