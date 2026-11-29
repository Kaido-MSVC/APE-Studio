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

function Invoke-Cli {
    $output = & $cli @args 2>&1 | ForEach-Object { "$_" }
    [pscustomobject]@{ Exit = $LASTEXITCODE; Text = ($output -join "`n") }
}

function Invoke-CliJson {
    $output = & $cli @args --json 2>$null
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

# --- 參數錯誤與其他子命令 ---------------------------------------------------
Check ((Invoke-Cli encode $std16 --level ultra).Exit -eq 2) "未知壓縮等級回報參數錯誤"
Check ((Invoke-Cli encode).Exit -eq 2) "沒有輸入檔回報參數錯誤"
Check ((Invoke-Cli bogus).Exit -eq 2) "未知子命令回報參數錯誤"
Check ((Invoke-Cli help encode).Exit -eq 0) "help encode"
$v = Invoke-CliJson version
Check ($v.Exit -eq 0 -and $v.Json.sdk_version -eq "13.50") "version --json"

Write-Host ""
Write-Host "交叉驗證工具：$macLabel"
if ($script:failures -eq 0) { Write-Host "全部通過"; exit 0 }
Write-Host "$($script:failures) 項失敗" -ForegroundColor Red
exit 1
