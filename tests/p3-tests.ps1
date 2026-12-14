# P3 的 CLI 契約、GUI／CLI 共用篩選及代表性壓縮結果。
param(
    [Parameter(Mandatory)] [string] $BinDir,
    [Parameter(Mandatory)] [string] $RefDir,
    [Parameter(Mandatory)] [string] $WorkDir,
    [int] $GuiEnabled = 0
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$cli = Join-Path $BinDir 'ape-studio-cli.exe'
$gui = Join-Path $BinDir 'ape-studio.exe'
$work = (New-Item -ItemType Directory -Path (Join-Path $WorkDir "p3-$PID")).FullName
$stdout = Join-Path $work 'stdout.txt'
$stderr = Join-Path $work 'stderr.txt'

function Check([bool] $condition, [string] $message) {
    if (-not $condition) { throw "FAIL  $message" }
    Write-Host "ok    $message"
}

function Invoke-CliTest([string[]] $arguments) {
    & $cli --lang en @arguments > $stdout 2> $stderr
    [pscustomobject]@{
        Exit = $LASTEXITCODE
        Stdout = (Get-Content -LiteralPath $stdout -Raw)
        Stderr = (Get-Content -LiteralPath $stderr -Raw)
    }
}

function Invoke-GuiTest([string[]] $arguments) {
    $report = Join-Path $work ('gui-' + [guid]::NewGuid() + '.json')
    $start = [Diagnostics.ProcessStartInfo]::new($gui)
    $start.UseShellExecute = $false
    $start.Environment['APE_STUDIO_DATA_DIR'] = Join-Path $work 'settings'
    $null = $start.Environment.Remove('APE_GUI_KEEP_OPEN')
    foreach ($argument in @('--self-test', $report) + $arguments) { $start.ArgumentList.Add($argument) }
    $process = [Diagnostics.Process]::Start($start)
    try {
        if (-not $process.WaitForExit(25000)) {
            $process.Kill()
            throw 'GUI 自我測試逾時'
        }
        if ($process.ExitCode -ne 0) { throw "GUI 結束碼 $($process.ExitCode)" }
        (Get-Content -LiteralPath $report -Raw | ConvertFrom-Json).queue
    } finally { $process.Dispose() }
}

function Test-Hash([string] $a, [string] $b) {
    (Get-FileHash -LiteralPath $a).Hash -eq (Get-FileHash -LiteralPath $b).Hash
}

Push-Location -LiteralPath $work
try {
    & (Join-Path $RefDir 'wavtool.exe') gen "$work\測試 [音軌].WAVE" 1
    Check ($LASTEXITCODE -eq 0) '建立代表性測試 WAV'
    Copy-Item -LiteralPath '測試 [音軌].WAVE' -Destination '明確指定.pcm'
    foreach ($invalid in @(
        ,@('verify', '--json=false', '不存在.ape')
        ,@('encode', '--no-import-tags=yes', '不存在.wav')
        ,@('encode', '--output', '-l', '測試 [音軌].WAVE')
        ,@('encode', '--output=', '測試 [音軌].WAVE')
        ,@('verify', '--output', '禁止.ape', '不存在.ape')
        ,@('tag', 'show', '--keep-id3v1', '不存在.ape')
        ,@('tag', 'set', '--field', '--', '不存在.ape')
    )) {
        $result = Invoke-CliTest $invalid
        Check ($result.Exit -eq 2 -and -not $result.Stdout -and $result.Stderr) "參數拒絕及 stderr：$invalid"
    }
    Check (-not (Test-Path -LiteralPath '禁止.ape')) '不相容選項不產生輸出'

    $levels = @('fast', 'normal', 'high', 'extra-high', 'insane')
    $cliFolder = (New-Item -ItemType Directory 'cli').FullName
    foreach ($level in $levels) {
        $output = Join-Path $cliFolder "$level.ape"
        $result = Invoke-CliTest @('encode', "--level=$level", '--output', $output, '--json', '測試 [音軌].WAVE')
        Check ($result.Exit -eq 0 -and -not $result.Stderr -and ($result.Stdout | ConvertFrom-Json).level -eq $level) "CLI 壓縮等級 $level"
        if ($GuiEnabled) {
            $guiFolder = (New-Item -ItemType Directory "gui-$level").FullName
            $queue = Invoke-GuiTest @('--self-test-batch','encode','--level',$level,'--output-dir',$guiFolder,"$work\測試 [音軌].WAVE")
            Check ($queue.status -eq 'ok' -and (Test-Hash $output $queue.output)) "GUI／CLI $level 的 APE SHA-256 相同"
        }
    }

    Copy-Item -LiteralPath "$cliFolder\normal.ape" -Destination '--lang=測試.mac'
    $result = Invoke-CliTest @('info','--json','--','--lang=測試.mac')
    Check ($result.Exit -eq 0 -and ($result.Stdout | ConvertFrom-Json).results.input -eq '--lang=測試.mac') '全域選項尊重 --，保留以 --lang= 開頭的檔名'
    $result = Invoke-CliTest @('tag','set','--field=Title=測試','--json','--','--lang=測試.mac')
    Check ($result.Exit -eq 0 -and ($result.Stdout | ConvertFrom-Json).results.status -eq 'ok') 'tag 同時支援等號選項值與 --'
    $result = Invoke-CliTest @('verify','--mode=quick','--json','不存在.ape',"$cliFolder\normal.ape")
    $json = $result.Stdout | ConvertFrom-Json
    Check ($result.Exit -eq 1 -and $json.exit_code -eq 1 -and $json.summary.ok -eq 1 -and
        $json.summary.failed -eq 1 -and -not $result.Stderr) 'JSON 可辨識部分成功及個別失敗'
    $result = Invoke-CliTest @('verify','--mode=full','不存在.ape',"$cliFolder\normal.ape")
    Check ($result.Exit -eq 1 -and $result.Stdout.Contains('normal.ape') -and $result.Stderr.Contains('不存在.ape')) '文字模式分流成功、摘要及錯誤'

    & (Join-Path $RefDir 'wavtool.exe') gen "$work\等待取消.wav" 10 --rate 96000 --channels 6 --bits 24
    Check ($LASTEXITCODE -eq 0) '建立執行中取消的音訊工作'
    $cancelDir = (New-Item -ItemType Directory 'cancel').FullName
    $prior = Join-Path $cancelDir '等待取消.ape'
    [IO.File]::WriteAllText($prior, 'P3 existing output')
    $before = (Get-FileHash -LiteralPath $prior).Hash
    $cancelArgs = @('--lang','en','encode','-j','1','-t','1','-l','insane','-o',$cancelDir,
        '--overwrite','overwrite',"$work\測試 [音軌].WAVE","$work\等待取消.wav")
    $lines = & (Join-Path $RefDir 'ctrlbreak.exe') 1 $cli @cancelArgs 2>&1
    Check ($LASTEXITCODE -eq 130 -and ($lines -match 'done 1.*cancelled 1') -and
        (Test-Path -LiteralPath "$cancelDir\測試 [音軌].ape") -and (Get-FileHash -LiteralPath $prior).Hash -eq $before -and
        -not (Get-ChildItem -LiteralPath $cancelDir -Directory -Force -Filter '.apestudio-*.tmp')) '收到首筆管線結果後用 Ctrl+Break 取消，保留已完成的工作與既有輸出'

    $result = Invoke-CliTest @('encode','--json','明確指定.pcm')
    Check ($result.Exit -eq 0 -and ($result.Stdout | ConvertFrom-Json).results.status -eq 'ok') 'CLI 明確指定的來源由 SDK 依檔頭辨識'
    if ($GuiEnabled) {
        $guiFolder = (New-Item -ItemType Directory 'explicit').FullName
        $queue = Invoke-GuiTest @('--self-test-batch','encode','--output-dir',$guiFolder,"$work\明確指定.pcm")
        Check ($queue.status -eq 'ok' -and (Test-Hash "$work\明確指定.ape" $queue.output)) 'GUI 明確指定與 CLI 使用相同 SDK 檔頭辨識'
    }

    $scan = (New-Item -ItemType Directory 'scan').FullName
    $blocked = (New-Item -ItemType Directory "$scan\受限").FullName
    $sibling = (New-Item -ItemType Directory "$scan\可讀").FullName
    Copy-Item -LiteralPath "$cliFolder\normal.ape" -Destination "$sibling\音軌.MAC"
    Copy-Item -LiteralPath "$cliFolder\normal.ape" -Destination "$blocked\音軌.ape"
    Copy-Item -LiteralPath "$cliFolder\normal.ape" -Destination "$sibling\略過.txt"
    $sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
    & icacls $blocked /deny "*${sid}:(RD)" | Out-Null
    Check ($LASTEXITCODE -eq 0) '建立僅限測試子資料夾的 NTFS 列舉拒絕'
    try {
        $result = Invoke-CliTest @('verify','--recursive','--json',$scan)
        $json = $result.Stdout | ConvertFrom-Json
        Check ($result.Exit -eq 1 -and $json.summary.ok -eq 1 -and $json.summary.failed -eq 1 -and
            ($json.results | Where-Object status -eq 'failed').input -eq $blocked) 'CLI 回報受限子資料夾並驗完可讀的同層子資料夾'
        if ($GuiEnabled) {
            $queue = Invoke-GuiTest @('--self-test-batch','verify',$scan)
            Check (@($queue | Where-Object status -eq 'ok').Count -eq 1 -and
                ($queue | Where-Object error_id -eq 'input_not_found').input -eq $blocked) 'GUI 回報同一個受限子資料夾並驗完同一個 .MAC'
        }
    } finally {
        & icacls $blocked /remove:d "*$sid" | Out-Null
        Check ($LASTEXITCODE -eq 0) '還原測試子資料夾的 ACL'
    }
} finally { Pop-Location }
