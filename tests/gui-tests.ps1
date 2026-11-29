# APE Studio GUI 自動測試（需要互動式桌面工作階段）
#   1. GUI 與 CLI 一致性：同一個輸入，兩邊的輸出檔逐位元組相同（encode、decode、convert），verify 結果一致
#   2. 渲染器備援（規格 9「渲染器備援測試」）：預檢失敗、啟動中途失敗、重新嘗試 Skia、版本變更、手動指定 femtovg
#   3. 透明效果在 femtovg 下的備援配色、介面語言
#
# GUI 以 --self-test 執行：走與使用者操作相同的佇列程式碼路徑（設定選項 → 加入檔案 → 開始），完成後寫出報告。
# 每次執行都以 APE_STUDIO_DATA_DIR 指定獨立的資料夾，不影響使用者的設定與渲染器紀錄。

param(
    [Parameter(Mandatory)] [string] $BinDir,
    [Parameter(Mandatory)] [string] $RefDir,
    [Parameter(Mandatory)] [string] $WorkDir
)

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $false
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$gui = Join-Path $BinDir "ape-studio.exe"
$cli = Join-Path $BinDir "ape-studio-cli.exe"
$wavtool = Join-Path $RefDir "wavtool.exe"

$script:failures = 0
function Check([bool] $condition, [string] $what) {
    if ($condition) { Write-Host "ok    $what" }
    else { Write-Host "FAIL  $what" -ForegroundColor Red; $script:failures++ }
}

function Same-File([string] $a, [string] $b) {
    (Test-Path -LiteralPath $a) -and (Test-Path -LiteralPath $b) -and
    ((Get-FileHash -LiteralPath $a).Hash -eq (Get-FileHash -LiteralPath $b).Hash)
}

$work = Join-Path $WorkDir "GUI 測試 'APE'"
if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Path $work | Out-Null

# 以 ProcessStartInfo.ArgumentList 傳參數，含空白、單引號、結尾反斜線的路徑都能正確傳遞
function Invoke-Gui([string[]] $arguments, [string] $dataDir, [hashtable] $environment = @{}, [int] $timeoutMs = 120000) {
    $report = Join-Path $dataDir "report.json"
    if (Test-Path -LiteralPath $report) { Remove-Item -LiteralPath $report }
    $psi = [System.Diagnostics.ProcessStartInfo]::new($gui)
    $psi.UseShellExecute = $false
    $psi.ArgumentList.Add("--self-test")
    $psi.ArgumentList.Add($report)
    foreach ($a in $arguments) { $psi.ArgumentList.Add($a) }
    $psi.Environment["APE_STUDIO_DATA_DIR"] = $dataDir
    $psi.Environment.Remove("APE_STUDIO_TEST_RENDER_FAIL") | Out-Null
    $psi.Environment.Remove("APE_GUI_KEEP_OPEN") | Out-Null
    foreach ($key in $environment.Keys) { $psi.Environment[$key] = $environment[$key] }
    $process = [System.Diagnostics.Process]::Start($psi)
    if (-not $process.WaitForExit($timeoutMs)) {
        $process.Kill()
        return [pscustomobject]@{ Exit = -1; Report = $null }
    }
    $json = if (Test-Path -LiteralPath $report) { Get-Content -LiteralPath $report -Raw | ConvertFrom-Json } else { $null }
    [pscustomobject]@{ Exit = $process.ExitCode; Report = $json }
}

function New-DataDir([string] $name) {
    $d = Join-Path $work "data-$name"
    New-Item -ItemType Directory -Force -Path $d | Out-Null
    $d
}

# --- 1. GUI 與 CLI 一致性 ---------------------------------------------------
$src = Join-Path $work "來源"
New-Item -ItemType Directory -Path $src | Out-Null
& $wavtool gen (Join-Path $src "立體聲 16bit.wav") 8
& $wavtool gen (Join-Path $src "浮點 32bit.wav") 4 --float
& $wavtool gen (Join-Path $src "5.1 聲道.wav") 4 --channels 6 --rate 48000
$inputs = Get-ChildItem -LiteralPath $src -File | ForEach-Object { $_.FullName }
$data = New-DataDir "consistency"

function Compare-Outputs([string] $guiDir, [string] $cliDir, [string] $what) {
    $guiFiles = @(Get-ChildItem -LiteralPath $guiDir -File | Sort-Object Name)
    $cliFiles = @(Get-ChildItem -LiteralPath $cliDir -File | Sort-Object Name)
    Check ($guiFiles.Count -eq $inputs.Count -and $cliFiles.Count -eq $inputs.Count) "$what：兩邊都輸出 $($inputs.Count) 個檔案"
    foreach ($f in $guiFiles) {
        Check (Same-File $f.FullName (Join-Path $cliDir $f.Name)) "$what：$($f.Name) GUI 與 CLI 逐位元組相同"
    }
}

# encode（High）
$guiEnc = Join-Path $work "GUI encode"; $cliEnc = Join-Path $work "CLI encode"
$r = Invoke-Gui (@("--self-test-batch", "encode", "--level", "high", "--output-dir", $guiEnc) + $inputs) $data
Check ($r.Exit -eq 0 -and $r.Report -and @($r.Report.queue | Where-Object status -eq "ok").Count -eq $inputs.Count) "GUI encode 完成（$($inputs.Count) 個 ok）"
& $cli encode @inputs -o "$cliEnc\" --level high --lang en *> $null
Check ($LASTEXITCODE -eq 0) "CLI encode 完成"
Compare-Outputs $guiEnc $cliEnc "encode"

# decode
$guiDec = Join-Path $work "GUI decode"; $cliDec = Join-Path $work "CLI decode"
$apes = Get-ChildItem -LiteralPath $cliEnc -File | ForEach-Object { $_.FullName }
$r = Invoke-Gui (@("--self-test-batch", "decode", "--output-dir", $guiDec) + $apes) $data
Check ($r.Exit -eq 0 -and @($r.Report.queue | Where-Object status -eq "ok").Count -eq $apes.Count) "GUI decode 完成"
& $cli decode @apes -o "$cliDec\" --lang en *> $null
Compare-Outputs $guiDec $cliDec "decode"
foreach ($wav in $inputs) {
    Check (Same-File $wav (Join-Path $guiDec ([IO.Path]::GetFileName($wav)))) "decode：$([IO.Path]::GetFileName($wav)) 與原檔相同"
}

# convert（Insane）
$guiConv = Join-Path $work "GUI convert"; $cliConv = Join-Path $work "CLI convert"
$r = Invoke-Gui (@("--self-test-batch", "convert", "--level", "insane", "--output-dir", $guiConv) + $apes) $data
Check ($r.Exit -eq 0 -and @($r.Report.queue | Where-Object status -eq "ok").Count -eq $apes.Count) "GUI convert 完成"
& $cli convert @apes -o "$cliConv\" --level insane --lang en *> $null
Compare-Outputs $guiConv $cliConv "convert"

# verify：同一批檔案，GUI 與 CLI 的結果一致；損毀檔兩邊都判定為 invalid
$bad = Join-Path $work "損毀.ape"
Copy-Item -LiteralPath $apes[0] -Destination $bad
& $wavtool corrupt $bad 100000 64
$r = Invoke-Gui (@("--self-test-batch", "verify", "--verify-mode", "full") + $apes + @($bad)) $data
$statuses = @{}; foreach ($q in $r.Report.queue) { $statuses[[IO.Path]::GetFileName($q.input)] = $q.status }
$cliVerify = & $cli verify @apes $bad --json --lang en | ConvertFrom-Json
$same = $true
foreach ($c in $cliVerify.results) { if ($statuses[[IO.Path]::GetFileName($c.input)] -ne $c.status) { $same = $false } }
Check ($same -and $statuses["損毀.ape"] -eq "invalid") "verify：GUI 與 CLI 的結果一致，損毀檔判定為 invalid"

# 覆寫政策：預設 fail，輸出已存在時 GUI 回報 output_exists
$r = Invoke-Gui (@("--self-test-batch", "encode", "--level", "high", "--output-dir", $guiEnc) + $inputs) $data
Check (@($r.Report.queue | Where-Object error_id -eq "output_exists").Count -eq $inputs.Count) "GUI 預設不覆寫既有輸出檔（output_exists）"

# 標籤轉換設定（規格 5.5.5）：預設轉換；設定頁關閉後與 CLI --no-import-tags 相同
$tagged = Join-Path $work "含 LIST INFO.wav"
& $wavtool gen $tagged 3
$listInfo = Join-Path $work "list.bin"
$name = [Text.Encoding]::UTF8.GetBytes("GUI 標題") + [byte[]]0
[IO.File]::WriteAllBytes($listInfo, [byte[]]([Text.Encoding]::ASCII.GetBytes("INFOINAM") + [BitConverter]::GetBytes([uint32]$name.Length) + $name + $(if ($name.Length % 2) { [byte[]]0 } else { @() })))
& $wavtool append-chunk $tagged "LIST" $listInfo
foreach ($case in @(@("轉換", "1", @()), @("不轉換", "0", @("--no-import-tags")))) {
    $d = New-DataDir "import-$($case[1])"
    Set-Content -LiteralPath (Join-Path $d "settings.ini") -Value "import_tags=$($case[1])" -Encoding utf8NoBOM
    $guiOut = Join-Path $work "GUI 標籤$($case[0])"; $cliOut = Join-Path $work "CLI 標籤$($case[0])"
    $r = Invoke-Gui @("--self-test-batch", "encode", "--output-dir", $guiOut, $tagged) $d
    & $cli encode $tagged -o "$cliOut\" @($case[2]) --lang en *> $null
    $name = "含 LIST INFO.ape"
    Check ($r.Exit -eq 0 -and (Same-File (Join-Path $guiOut $name) (Join-Path $cliOut $name))) "標籤$($case[0])：GUI 與 CLI 輸出逐位元組相同"
}
$withTags = (Get-Item -LiteralPath (Join-Path $work "GUI 標籤轉換\含 LIST INFO.ape")).Length
$withoutTags = (Get-Item -LiteralPath (Join-Path $work "GUI 標籤不轉換\含 LIST INFO.ape")).Length
Check ($withTags -gt $withoutTags) "設定關閉標籤轉換時，GUI 輸出不含 APE 標籤"

# --- 2. 渲染器備援 -----------------------------------------------------------
$rd = New-DataDir "renderer"
$r = Invoke-Gui @() $rd
Check ($r.Exit -eq 0 -and $r.Report.renderer -eq "skia" -and $r.Report.renderer_reason -eq "none") "一般啟動選用 Skia"
Check (-not (Test-Path -LiteralPath (Join-Path $rd "render-start.flag"))) "正常啟動後刪除啟動標記"

$r = Invoke-Gui @() $rd @{ APE_STUDIO_TEST_RENDER_FAIL = "preflight" }
Check ($r.Report.renderer -eq "femtovg" -and $r.Report.renderer_reason -eq "preflight_failed") "D3D12 預檢失敗時自動改用 femtovg"
Check ($r.Report.material -eq "glass-no-blur" -and $r.Report.transparency_reason -eq 3 -or $r.Report.transparency_reason -eq 1) "femtovg 下毛玻璃改用不模糊的半透明配色（或系統已關閉透明）"

$r = Invoke-Gui @() $rd @{ APE_STUDIO_TEST_RENDER_FAIL = "startup" } 20000
Check ($r.Exit -eq 3 -and (Test-Path -LiteralPath (Join-Path $rd "render-start.flag"))) "模擬 Skia 啟動中途失敗：程序結束，啟動標記留下"
$r = Invoke-Gui @() $rd
Check ($r.Report.renderer -eq "femtovg" -and $r.Report.renderer_reason -eq "previous_start_failed" -and $r.Report.fallback_record) "下次啟動自動改用 femtovg（設定頁顯示「上次啟動失敗」）"
$r = Invoke-Gui @() $rd
Check ($r.Report.renderer -eq "femtovg" -and $r.Report.renderer_reason -eq "previous_start_failed") "失敗紀錄在同一版本持續有效"
$r = Invoke-Gui @("--self-test-action", "retry-skia") $rd
Check ($r.Report.retry_requested -and -not $r.Report.fallback_record) "「重新嘗試 Skia」清除失敗紀錄"
$r = Invoke-Gui @() $rd
Check ($r.Report.renderer -eq "skia" -and $r.Report.renderer_reason -eq "none") "重新嘗試後下次啟動恢復 Skia"

Set-Content -LiteralPath (Join-Path $rd "renderer-fallback.txt") -Value "0.0.0`nprevious_start_failed" -NoNewline
$r = Invoke-Gui @() $rd
Check ($r.Report.renderer -eq "skia" -and -not (Test-Path -LiteralPath (Join-Path $rd "renderer-fallback.txt"))) "程式版本變更後清除舊的失敗紀錄並使用 Skia"

$r = Invoke-Gui @("--renderer=femtovg") $rd
Check ($r.Report.renderer -eq "femtovg" -and $r.Report.renderer_reason -eq "forced") "--renderer=femtovg 生效"
foreach ($case in @(@("mica", @("mica", "opaque")), @("off", @("opaque")))) {
    $r = Invoke-Gui @("--renderer=femtovg", "--transparency", $case[0]) $rd
    Check ($r.Exit -eq 0 -and $case[1] -contains $r.Report.material) "femtovg + 透明效果 $($case[0])：$($r.Report.material)"
}

# --- 3. 語言與主題 -----------------------------------------------------------
foreach ($lang in "en", "zh_TW", "ja") {
    $r = Invoke-Gui @("--lang", $lang, "--theme", "dark") $rd
    Check ($r.Report.language -eq $lang -and $r.Report.dark) "介面語言 $lang、深色主題"
}

Write-Host ""
if ($script:failures -eq 0) { Write-Host "全部通過"; exit 0 }
Write-Host "$($script:failures) 項失敗" -ForegroundColor Red
exit 1
