param(
    [Parameter(Mandatory)] [string] $BinDir,
    [Parameter(Mandatory)] [string] $RefDir,
    [Parameter(Mandatory)] [string] $WorkDir,
    [ValidateSet('0', '1')] [string] $GuiEnabled = '0'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$cli = Join-Path $BinDir 'ape-studio-cli.exe'
$gui = Join-Path $BinDir 'ape-studio.exe'
$wavtool = Join-Path $RefDir 'wavtool.exe'
$root = Join-Path ([IO.Path]::GetFullPath($WorkDir)) ('P0-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root -Force | Out-Null

function Check([bool] $Condition, [string] $Title) {
    if (!$Condition) { throw "FAIL  $Title" }
    Write-Host "ok    $Title"
}

function Invoke-Cli([string[]] $Arguments) {
    $raw = & $cli @Arguments --lang en --json
    $status = $LASTEXITCODE
    @{ Exit = $status; Json = ($raw -join "`n") | ConvertFrom-Json }
}

function Invoke-EncodeGui([int] $Jobs, [string] $Output, [string[]] $Inputs, [string] $Policy) {
    $data = Join-Path $root ('gui-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $data | Out-Null
    Set-Content -LiteralPath (Join-Path $data 'settings.ini') -Value "jobs=$Jobs`nthreads=1" -Encoding ascii
    $report = Join-Path $data 'report.json'
    $start = [Diagnostics.ProcessStartInfo]::new($gui)
    $start.UseShellExecute = $false
    $start.Environment['APE_STUDIO_DATA_DIR'] = $data
    $start.Environment.Remove('APE_GUI_KEEP_OPEN') | Out-Null
    $start.Environment.Remove('APE_STUDIO_TEST_RENDER_FAIL') | Out-Null
    foreach ($value in @('--self-test', $report, '--self-test-batch', 'encode', '--overwrite', $Policy,
                         '--output-dir', $Output, '--renderer=femtovg') + $Inputs) {
        $start.ArgumentList.Add($value)
    }
    $process = [Diagnostics.Process]::Start($start)
    try {
        if (!$process.WaitForExit(45000)) {
            $process.Kill()
            $process.WaitForExit()
            throw 'GUI test timed out'
        }
        if ($process.ExitCode) { throw "GUI exit $($process.ExitCode)" }
    } finally { $process.Dispose() }
    Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
}

function Hash([string] $Path) { (Get-FileHash -LiteralPath $Path).Hash }

$left = Join-Path $root 'left'
$right = Join-Path $root 'right'
$out = Join-Path $root 'out'
New-Item -ItemType Directory -Path $left, $right, $out | Out-Null
$a = Join-Path $left 'Track.wav'
$b = Join-Path $right 'track.wav'
& $wavtool gen $a 1
Check ($LASTEXITCODE -eq 0) 'fixture A'
& $wavtool gen $b 2
Check ($LASTEXITCODE -eq 0) 'fixture B'
$aHash = Hash $a
$bHash = Hash $b
$existing = Join-Path $out 'track.ape'
Set-Content -LiteralPath $existing -Value 'previous output' -Encoding ascii
$existingHash = Hash $existing

foreach ($jobs in @(1, 2)) {
    $r = Invoke-Cli @('encode','--jobs',"$jobs",'--overwrite','overwrite','-o',$out,$a,$b)
    Check ($r.Exit -eq 1 -and @($r.Json.results | Where-Object {$_.error.id -eq 'output_conflict'}).Count -eq 2 `
        -and (Hash $existing) -eq $existingHash) "CLI jobs=$jobs blocks all case-alias outputs before writing"
    if ($GuiEnabled -eq '1') {
        $g = Invoke-EncodeGui $jobs $out @($a,$b) 'overwrite'
        Check (@($g.queue | Where-Object error_id -eq 'output_conflict').Count -eq 2 `
            -and (Hash $existing) -eq $existingHash) "GUI jobs=$jobs blocks the same conflicts"
    }
}

$different = Join-Path $right 'track (1).wav'
Copy-Item -LiteralPath $b -Destination $different
$r = Invoke-Cli @('encode','--jobs','2','--overwrite','rename','-o',$out,$a,$different)
Check ($r.Exit -eq 0 -and (Hash $existing) -eq $existingHash -and
    (Test-Path -LiteralPath (Join-Path $out 'track (2).ape')) -and
    (Test-Path -LiteralPath (Join-Path $out 'track (1).ape'))) 'numbered rename respects another job reservation'

$aliasA = Join-Path $out 'Track (1).ape'
$aliasB = Join-Path $out 'track (2).ape'
Remove-Item -LiteralPath $aliasB
New-Item -ItemType HardLink -Path $aliasB -Target $aliasA | Out-Null
$aliasHash = Hash $aliasA
$second = Join-Path $left 'track (2).wav'
Copy-Item -LiteralPath $a -Destination $second
$r = Invoke-Cli @('encode','--overwrite','overwrite','-o',$out,$different,$second)
Check ($r.Exit -eq 1 -and @($r.Json.results | Where-Object {$_.error.id -eq 'output_conflict'}).Count -eq 2 `
    -and (Hash $aliasA) -eq $aliasHash -and (Hash $aliasB) -eq $aliasHash) 'distinct output names sharing one file are rejected'

$r = Invoke-Cli @('encode','--overwrite','overwrite','-o',$a,$a)
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -in @('output_same_as_input','output_is_source') `
    -and (Hash $a) -eq $aHash) 'overwrite cannot target its source or source set'

$r = Invoke-Cli @('encode','--overwrite','overwrite','-o',$existing,$a)
Check ($r.Exit -eq 0 -and (Hash $existing) -ne $existingHash) 'a single explicit overwrite remains valid'
$before = Join-Path $root 'before.wav'
$after = Join-Path $root 'after.wav'
Check ((Invoke-Cli @('decode','-o',$before,$existing)).Exit -eq 0) 'decode before tag update'
Check ((Invoke-Cli @('tag','set',$existing,'--field','Title=P0')).Exit -eq 0) 'transactional tag write'
Check ((Invoke-Cli @('decode','-o',$after,$existing)).Exit -eq 0 -and (Hash $before) -eq (Hash $after) `
    -and (Hash $after) -eq $aHash) 'PCM and restored container remain byte-identical'

$tagHash = Hash $existing
$handle = [IO.File]::Open($existing, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
try { $r = Invoke-Cli @('tag','set',$existing,'--field','Title=Locked') }
finally { $handle.Dispose() }
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq 'file_in_use' -and (Hash $existing) -eq $tagHash) 'OS file lock rejects edit'

$acl = Get-Acl -LiteralPath $existing
$restricted = Get-Acl -LiteralPath $existing
$sid = [Security.Principal.WindowsIdentity]::GetCurrent().User
$deny = [Security.AccessControl.FileSystemAccessRule]::new($sid, 'WriteData', 'Deny')
$restricted.AddAccessRule($deny)
Set-Acl -LiteralPath $existing -AclObject $restricted
try { $r = Invoke-Cli @('tag','set',$existing,'--field','Title=Denied') }
finally { Set-Acl -LiteralPath $existing -AclObject $acl }
Check ($r.Exit -eq 1 -and $r.Json.results[0].error.id -eq 'permission_denied' -and (Hash $existing) -eq $tagHash) 'NTFS write denial preserves original'

$tagged = Join-Path $root 'export-input'
$taggedLeft = Join-Path $tagged 'left'
$taggedRight = Join-Path $tagged 'right'
New-Item -ItemType Directory -Path $taggedLeft, $taggedRight -Force | Out-Null
$cueApe = Join-Path $taggedLeft 'album.ape'
Copy-Item -LiteralPath $existing -Destination $cueApe
Check ((Invoke-Cli @('tag','set',$cueApe,'--field','Cuesheet=TITLE "P0"')).Exit -eq 0) 'CUE export fixture'
Copy-Item -LiteralPath $cueApe -Destination (Join-Path $taggedRight 'ALBUM.ape')
$cueOutput = Join-Path $out 'album.cue'
Set-Content -LiteralPath $cueOutput -Value 'previous CUE' -Encoding ascii
$cueHash = Hash $cueOutput
$r = Invoke-Cli @('tag','export-cue',$tagged,'--recursive','--overwrite','overwrite','-o',$out)
Check ($r.Exit -eq 1 -and @($r.Json.results | Where-Object {$_.error.id -eq 'output_conflict'}).Count -eq 2 `
    -and (Hash $cueOutput) -eq $cueHash) 'recursive tag export preserves a conflicting previous result'

Check ((Hash $a) -eq $aHash -and (Hash $b) -eq $bHash -and
    @(Get-ChildItem -LiteralPath $root -Recurse -Force -Filter '.apestudio-*.tmp').Count -eq 0) 'normal completion and failures leave no staging directory'
& (Join-Path $RefDir 'p0_tag_tests.exe') $existing (Join-Path $root 'recovery')
Check ($LASTEXITCODE -eq 0) 'controlled staged write, recovery and recovery failure'

# 強制結束獨立測試程序。原檔及舊輸出必須保持不變，處理中的副本留在暫存目錄。
$interrupted = Join-Path $root 'interrupted'
New-Item -ItemType Directory -Path $interrupted | Out-Null
$longWav = Join-Path $interrupted 'long.wav'
$oldOutput = Join-Path $interrupted 'output.ape'
Set-Content -LiteralPath $oldOutput -Value 'previous result' -Encoding ascii
$oldHash = Hash $oldOutput
& $wavtool gen $longWav 60
Check ($LASTEXITCODE -eq 0) 'interruption fixture'
$longHash = Hash $longWav
$start = [Diagnostics.ProcessStartInfo]::new($cli)
$start.UseShellExecute = $false
foreach ($value in @('encode','--level','insane','--overwrite','overwrite','-o',$oldOutput,$longWav)) {
    $start.ArgumentList.Add($value)
}
$encoding = [Diagnostics.Process]::Start($start)
$interruptedWhileStaging = $false
try {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (!$encoding.HasExited -and $timer.ElapsedMilliseconds -lt 15000) {
        if (Get-ChildItem -LiteralPath $interrupted -Directory -Force -Filter '.apestudio-*.tmp') {
            try { $encoding.Kill(); $interruptedWhileStaging = $true } catch [InvalidOperationException] {}
            break
        }
        Start-Sleep -Milliseconds 5
    }
} finally {
    if (!$encoding.HasExited) { $encoding.Kill() }
    $encoding.WaitForExit()
    $encoding.Dispose()
}
Check ($interruptedWhileStaging -and (Hash $oldOutput) -eq $oldHash -and (Hash $longWav) -eq $longHash `
    -and @(Get-ChildItem -LiteralPath $interrupted -Directory -Force -Filter '.apestudio-*.tmp').Count -eq 1) 'forced termination leaves only staging data and preserves source and previous output'
