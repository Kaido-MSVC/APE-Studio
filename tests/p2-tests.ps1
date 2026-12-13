# P2 相容性回歸。-Large 另驗 >4 GiB 的 W64、RF64，使用 NTFS 壓縮及疏鬆檔案。
param(
    [Parameter(Mandatory)] [string] $BinDir,
    [Parameter(Mandatory)] [string] $WorkDir,
    [int] $GuiEnabled = 0,
    [switch] $Large
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$cli = (Resolve-Path -LiteralPath (Join-Path $BinDir 'ape-studio-cli.exe')).Path
$gui = Join-Path $BinDir 'ape-studio.exe'
$work = (New-Item -ItemType Directory -Force -Path (Join-Path $WorkDir 'p2-format')).FullName

function Test-Result([bool] $condition, [string] $message) {
    if (-not $condition) { throw "FAIL  $message" }
    Write-Host "ok    $message"
}
function Invoke-P2Cli {
    $r = & $cli @args --json --lang en | ConvertFrom-Json
    if (-not $r -or $r.exit_code -ne $LASTEXITCODE) { throw "CLI 未傳回有效結果：$args" }
    $r.results
}
function Hash([string] $path) {
    $stream = [IO.File]::OpenRead($path)
    try { [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($stream)) }
    finally { $stream.Dispose() }
}
function Sha([byte[]] $data) { [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($data)) }
function Ascii([string] $text) { [Text.Encoding]::ASCII.GetBytes($text) }
function Le16([uint16] $value) { [BitConverter]::GetBytes($value) }
function Le32([uint32] $value) { [BitConverter]::GetBytes($value) }
function Le64([uint64] $value) { [BitConverter]::GetBytes($value) }
function Be16([uint16] $value) { [byte[]] @([byte]($value -shr 8), [byte]($value -band 255)) }
function Be32([uint32] $value) { (Be16 ($value -shr 16)) + (Be16 ($value -band 65535)) }
function Be64([uint32] $value) { (Be32 0) + (Be32 $value) }
function Guid-Bytes([string] $id) { ([guid] $id).ToByteArray() }
function Bytes([string] $path, [byte[]] $data) { [IO.File]::WriteAllBytes($path, $data) }
function Pcm([int] $length) {
    for ($i = 0; $i -lt $length; $i++) { [byte] (($i * 37 + 3) -band 255) }
}
function Float-Pcm([bool] $bigEndian) {
    foreach ($value in @([single]0, [single]0.125, [single](-0.5), [single]0.875, [single](-0.25), [single]0.375)) {
        $bytes = [BitConverter]::GetBytes($value)
        if ($bigEndian) { [Array]::Reverse($bytes) }
        $bytes
    }
}
function Chunk([string] $id, [byte[]] $body, [bool] $bigEndian) {
    $length = if ($bigEndian) { Be32 $body.Length } else { Le32 $body.Length }
    (Ascii $id) + $length + $body + [byte[]]::new($body.Length % 2)
}
function Format([uint32] $rate, [uint16] $channels, [uint16] $bits, [uint16] $type = 1) {
    $align = [uint16] ($channels * $bits / 8)
    (Le16 $type) + (Le16 $channels) + (Le32 $rate) + (Le32 ($align * $rate)) + (Le16 $align) + (Le16 $bits)
}
function Wave([byte[]] $format, [byte[]] $pcm, [byte[]] $tail = @()) {
    $body = (Ascii 'WAVE') + (Chunk 'fmt ' $format $false) + (Chunk 'data' $pcm $false) + $tail
    (Ascii 'RIFF') + (Le32 $body.Length) + $body
}
function Aiff([string] $subtype, [int] $bits, [int] $blocks, [byte[]] $pcm, [byte[]] $offsetBytes) {
    $rate44100 = [byte[]] (0x40, 0x0e, 0xac, 0x44, 0, 0, 0, 0, 0, 0)
    $chunks = [byte[]] @()
    $type = 'AIFF'
    $comm = (Be16 1) + (Be32 $blocks) + (Be16 $bits) + $rate44100
    if ($subtype) {
        $type = 'AIFC'
        $chunks = Chunk 'FVER' (Be32 0xA2805140L) $true
        $comm += (Ascii $subtype) + [byte[]] (3, 80, 67, 77)
    }
    $sound = (Be32 $offsetBytes.Length) + (Be32 0) + $offsetBytes + $pcm
    $body = (Ascii $type) + $chunks + (Chunk 'COMM' $comm $true) + (Chunk 'ANNO' (Ascii 'odd') $true) +
        (Chunk 'SSND' $sound $true) + (Chunk 'ANNO' (Ascii 'tail') $true)
    (Ascii 'FORM') + (Be32 $body.Length) + $body
}
function Au([int] $encoding, [byte[]] $pcm) {
    (Ascii '.snd') + (Be32 32) + (Be32 $pcm.Length) + (Be32 $encoding) + (Be32 22050) +
        (Be32 1) + (Ascii 'P2 data!') + $pcm
}
function Caf([int] $flags, [int] $bits, [byte[]] $pcm) {
    $rate48000 = [byte[]] (0x40, 0xe7, 0x70, 0, 0, 0, 0, 0)
    (Ascii 'caff') + (Be16 1) + (Be16 0) + (Ascii 'desc') + (Be64 32) + $rate48000 +
        (Ascii 'lpcm') + (Be32 $flags) + (Be32 ($bits / 8)) + (Be32 1) + (Be32 1) + (Be32 $bits) +
        (Ascii 'data') + (Be64 (4 + $pcm.Length)) + (Be32 7) + $pcm +
        (Ascii 'free') + (Be64 4) + (Ascii 'tail')
}
function W64Header([uint64] $pcmBytes, [byte[]] $fmt) {
    $pad = (8 - $pcmBytes % 8) % 8
    $fmtPad = (8 - $fmt.Length % 8) % 8
    (Guid-Bytes '66666972-912e-11cf-a5d6-28db04c10000') + (Le64 (88 + $fmt.Length + $fmtPad + $pcmBytes + $pad)) +
        (Guid-Bytes '65766177-acf3-11d3-8cd1-00c04f8edb8a') +
        (Guid-Bytes '20746d66-acf3-11d3-8cd1-00c04f8edb8a') + (Le64 (24 + $fmt.Length)) + $fmt + [byte[]]::new($fmtPad) +
        (Guid-Bytes '61746164-acf3-11d3-8cd1-00c04f8edb8a') + (Le64 (24 + $pcmBytes))
}
function Rf64Header([uint64] $pcmBytes, [byte[]] $fmt) {
    $blocks = [uint64] ($pcmBytes / [BitConverter]::ToUInt16($fmt, 12))
    (Ascii 'RF64') + (Le32 ([uint32]::MaxValue)) + (Ascii 'WAVEds64') + (Le32 28) + (Le64 (72 + $pcmBytes)) +
        (Le64 $pcmBytes) + (Le64 $blocks) + (Le32 0) + (Chunk 'fmt ' $fmt $false) +
        (Ascii 'data') + (Le32 ([uint32]::MaxValue))
}

function Round-Trip([string] $name, [byte[]] $file, [int] $bits, [int] $channels, [int] $rate,
    [int] $blocks, [string] $container, [bool] $float = $false, [string] $level = 'normal') {
    $inputFile = Join-Path $work $name
    $ape = "$inputFile.ape"
    $output = "$inputFile.restored"
    Bytes $inputFile $file
    Test-Result ((Invoke-P2Cli encode $inputFile --output $ape --level $level --overwrite overwrite).status -eq 'ok') "$name 編碼 ($level)"
    $info = (Invoke-P2Cli info $ape).info
    Test-Result ($info.container -eq $container -and $info.sample_rate -eq $rate -and $info.bits_per_sample -eq $bits -and
        $info.channels -eq $channels -and $info.total_blocks -eq $blocks -and $info.floating_point -eq $float -and
        $info.compression_level -eq $level) "$name 容器、音訊資訊與壓縮等級"
    foreach ($mode in 'quick', 'full') {
        $r = Invoke-P2Cli verify $ape --mode $mode
        Test-Result ($r.status -eq 'ok' -and $r.mode -eq $mode) "$name $mode 驗證"
    }
    Test-Result ((Invoke-P2Cli decode $ape --output $output --overwrite overwrite).status -eq 'ok' -and
        (Hash $output) -eq (Sha $file) -and (Hash $inputFile) -eq (Sha $file)) "$name PCM、標頭與尾端原樣還原"
}

if ($Large) {
    # NTFS 壓縮讓解碼結果的長零段只占少量配置空間，輸入用 sparse 避免寫入 4 GiB 零資料。
    $largeDir = (New-Item -ItemType Directory -Force -Path (Join-Path $work 'large')).FullName
    & compact.exe /C /I $largeDir | Out-Null
    if ($LASTEXITCODE -or -not ((Get-Item -LiteralPath $largeDir).Attributes -band [IO.FileAttributes]::Compressed)) {
        throw '大型測試資料夾未啟用 NTFS 壓縮'
    }
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class P2Allocation {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern uint GetCompressedFileSize(string path, out uint upper);
    public static ulong GetSize(string path) {
        uint lower = GetCompressedFileSize(path, out uint upper);
        if (lower == uint.MaxValue && Marshal.GetLastWin32Error() != 0)
            throw new System.ComponentModel.Win32Exception();
        return ((ulong)upper << 32) | lower;
    }
}
'@
    $inputFile = Join-Path $work 'large-input.wav'
    $ape = Join-Path $largeDir 'large.ape'
    $output = Join-Path $largeDir 'restored.wav'
    foreach ($kind in 'rf64', 'w64') {
        try {
            $pcmSize = 4GB + 4096L
            $fmt = Format 48000 2 16
            [byte[]] $header = if ($kind -eq 'rf64') { Rf64Header $pcmSize $fmt } else { W64Header $pcmSize $fmt }
            Bytes $inputFile $header
            & fsutil.exe sparse setflag $inputFile | Out-Null
            if ($LASTEXITCODE -or -not ((Get-Item -LiteralPath $inputFile).Attributes -band [IO.FileAttributes]::SparseFile)) {
                throw '大型測試輸入無法設為疏鬆檔案'
            }
            $stream = [IO.File]::OpenWrite($inputFile)
            try {
                $stream.SetLength($header.Length + $pcmSize)
                $stream.Position = $header.Length
                $stream.Write([byte[]](Pcm 32))
                $stream.Position = $stream.Length - 32
                $stream.Write([byte[]](Pcm 32))
            } finally { $stream.Dispose() }
            Test-Result ([P2Allocation]::GetSize($inputFile) -lt 8MB) "$kind 大型輸入配置空間低於 8 MiB"
            $expected = Hash $inputFile
            Test-Result ((Invoke-P2Cli encode $inputFile --output $ape --level fast --threads 2).status -eq 'ok') "$kind >4 GiB 編碼"
            $info = (Invoke-P2Cli info $ape).info
            Test-Result ($info.container -eq $kind -and $info.total_blocks -eq ($pcmSize / 4) -and
                $info.original_bytes -eq ($header.Length + $pcmSize)) "$kind >4 GiB 標頭與樣本數"
            Test-Result ((Invoke-P2Cli verify $ape --mode quick).status -eq 'ok') "$kind >4 GiB quick 驗證"
            Test-Result ((Invoke-P2Cli decode $ape --output $output --threads 2).status -eq 'ok' -and
                (Hash $output) -eq $expected -and (Hash $inputFile) -eq $expected) "$kind >4 GiB 完整容器 SHA-256 $expected"
            Write-Host "$kind 配置位元組：輸入=$([P2Allocation]::GetSize($inputFile))、APE=$([P2Allocation]::GetSize($ape))、輸出=$([P2Allocation]::GetSize($output))"
        } finally {
            foreach ($file in $inputFile, $ape, $output) {
                if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
            }
        }
    }
    return
}

# 疏鬆檔案只配置檔頭，拒絕測試無須實體寫入超過 4 GiB 的資料。
$overflowRiff = Join-Path $work 'oversize-riff.wav'
$overflowApe = "$overflowRiff.ape"
try {
    $riff = (Ascii 'RIFF') + (Le32 ([uint32]::MaxValue)) + (Ascii 'WAVE') +
        (Chunk 'fmt ' (Format 48000 2 16) $false) + (Ascii 'data') + (Le32 ([uint32]::MaxValue))
    Bytes $overflowRiff $riff
    & fsutil.exe sparse setflag $overflowRiff | Out-Null
    if ($LASTEXITCODE -eq 0 -and ((Get-Item -LiteralPath $overflowRiff).Attributes -band [IO.FileAttributes]::SparseFile)) {
        $stream = [IO.File]::OpenWrite($overflowRiff)
        try { $stream.SetLength(4GB + 4096L) }
        finally { $stream.Dispose() }
        $r = Invoke-P2Cli encode $overflowRiff --output $overflowApe
        Test-Result ($r.error.id -eq 'input_file_too_large' -and -not (Test-Path -LiteralPath $overflowApe)) '傳統 RIFF 超過 32 位元容器上限時拒絕輸出'
    } else {
        Write-Host 'SKIP  測試磁碟區無法建立疏鬆檔案'
    }
} finally {
    foreach ($file in $overflowRiff, $overflowApe) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
}

$historical = Join-Path $PSScriptRoot 'fixtures/legacy-3980.ape'
Test-Result ((Hash $historical) -eq '905C098F1F631C3EEEB1145BD3CCE31CC743EF22FF12B51BDE52134F3C2DEFF4') '真實 3.98 編碼樣本身分'
$historicInfo = (Invoke-P2Cli info $historical).info
Test-Result ($historicInfo.format_version_raw -eq 3980 -and $historicInfo.total_blocks -eq 1024 -and
    $historicInfo.sample_rate -eq 44100 -and $historicInfo.bits_per_sample -eq 16 -and
    $historicInfo.channels -eq 2 -and $historicInfo.quick_verify_supported) '3.98 專屬格式版本與音訊參數'
foreach ($mode in 'quick', 'full') {
    $r = Invoke-P2Cli verify $historical --mode $mode
    Test-Result ($r.status -eq 'ok' -and $r.mode -eq $mode) "3.98 $mode 驗證"
}
$historicBack = Join-Path $work 'legacy-3980.wav'
Test-Result ((Invoke-P2Cli decode $historical --output $historicBack --overwrite overwrite).status -eq 'ok' -and
    (Hash $historicBack) -eq '1A92CF8B551FE72108D1A8DB5815FF03DF6A576EDF66E050D14ED066921B60FB') '3.98 解碼與已知原始 WAV 逐位元組相同'
$prior399 = Join-Path $PSScriptRoot '../out/p1-fixtures/luckynight.ape'
$verified399 = Invoke-P2Cli verify $prior399 --mode full
Test-Result ($verified399.status -eq 'ok' -and $verified399.mode -eq 'full') '3.99 完整驗證，PCM 與 quick 由 P1 回歸涵蓋'

$paddedWave = Wave (Format 8000 1 8) ([byte[]](137)) (Chunk 'JUNK' (Ascii 'odd') $false)
foreach ($level in 'fast', 'normal', 'high', 'extra-high', 'insane') {
    Round-Trip "one-$level.wav" $paddedWave 8 1 8000 1 'wav' $false $level
}
$layout = (Format 192000 8 24 65534) + (Le16 22) + (Le16 20) + (Le32 0x63F) +
    (Guid-Bytes '00000001-0000-0010-8000-00aa00389b71')
[byte[]] $pcm20 = Pcm 240
for ($i = 0; $i -lt $pcm20.Length; $i += 3) { $pcm20[$i] = $pcm20[$i] -band 0xF0 }
Round-Trip 'layout-8ch.wav' (Wave $layout $pcm20) 24 8 192000 10 'wav'
$layout32 = (Format 384000 32 32 65534) + (Le16 22) + (Le16 32) + (Le32 0) +
    (Guid-Bytes '00000001-0000-0010-8000-00aa00389b71')
Round-Trip 'layout-32ch.wav' (Wave $layout32 (Pcm 2048)) 32 32 384000 16 'wav'
$offset = [byte[]] (9, 8, 7, 6)
Round-Trip 'offset-odd.aiff' (Aiff '' 8 5 (Pcm 5) $offset) 8 1 44100 5 'aiff'
Round-Trip 'sowt.aifc' (Aiff 'sowt' 24 4 (Pcm 12) @()) 24 1 44100 4 'aiff'
Round-Trip 'float.aifc' (Aiff 'fl32' 32 6 (Float-Pcm $true) @()) 32 1 44100 6 'aiff' $true
Round-Trip 'pcm8.au' (Au 2 (Pcm 9)) 8 1 22050 9 'snd'
Round-Trip 'pcm24.snd' (Au 4 (Pcm 18)) 24 1 22050 6 'snd'
Round-Trip 'float.au' (Au 6 (Float-Pcm $true)) 32 1 22050 6 'snd' $true
Round-Trip 'pcm24.caf' (Caf 0 24 (Pcm 15)) 24 1 48000 5 'caf'
Round-Trip 'float.caf' (Caf 1 32 (Float-Pcm $true)) 32 1 48000 6 'caf' $true
Round-Trip 'padded.w64' ((W64Header 5 (Format 48000 1 8)) + (Pcm 5) + [byte[]] (0, 0, 0)) 8 1 48000 5 'w64'
$w64Layout = (Format 48000 2 32 65534) + (Le16 22) + (Le16 32) + (Le32 3)
$w64Float = $w64Layout + (Guid-Bytes '00000003-0000-0010-8000-00aa00389b71')
Round-Trip 'extensible-float.w64' ((W64Header 24 $w64Float) + (Float-Pcm $false)) 32 2 48000 3 'w64' $true
Round-Trip 'rf64.wav' ((Rf64Header 24 (Format 48000 2 24)) + (Pcm 24)) 24 2 48000 4 'rf64'

$w64Unsupported = $w64Layout + (Guid-Bytes '00000006-0000-0010-8000-00aa00389b71')
$badCases = @(
    @{ Name = 'empty.wav'; Data = (Wave (Format 44100 1 16) @()) },
    @{ Name = 'truncated.wav'; Data = (Wave (Format 44100 1 16) (Pcm 24))[0..59] },
    @{ Name = 'truncated.au'; Data = (Au 3 (Pcm 24))[0..49] },
    @{ Name = 'partial.caf'; Data = Caf 0 16 (Pcm 9) },
    @{ Name = 'float64.wav'; Data = Wave (Format 44100 1 64 3) (Pcm 48) },
    @{ Name = 'unsupported.w64'; Data = (W64Header 24 $w64Unsupported) + (Pcm 24) },
    @{ Name = 'channels33.wav'; Data = Wave (Format 44100 33 16) (Pcm 132) },
    @{ Name = 'unrecognized.bin'; Data = Ascii 'Not an audio container.' }
)
foreach ($case in $badCases) {
    $inputFile = Join-Path $work $case.Name
    $out = "$inputFile.ape"
    Bytes $inputFile $case.Data
    $result = Invoke-P2Cli encode $inputFile --output $out
    Test-Result ($result.status -eq 'failed' -and $result.error.id -and
        -not (Test-Path -LiteralPath $out) -and (Hash $inputFile) -eq (Sha $case.Data)) "$($case.Name) 回報失敗並保留輸入"
}
$image = Join-Path $work 'layout-8ch.wav.ape'
$broken = Join-Path $work 'incomplete.ape'
$imageBytes = [IO.File]::ReadAllBytes($image)
Bytes $broken $imageBytes[0..($imageBytes.Length - 24)]
$r = Invoke-P2Cli verify $broken --mode full
Test-Result ($r.status -in 'invalid', 'failed') '截斷 APE 完整驗證拒絕'
$r = Invoke-P2Cli decode $broken --output "$broken.wav"
Test-Result ($r.status -eq 'failed' -and -not (Test-Path -LiteralPath "$broken.wav")) '截斷 APE 解碼無提交'

function TagField([string] $name, [byte[]] $value, [int] $flags) {
    (Le32 $value.Length) + (Le32 $flags) + (Ascii $name) + [byte]0 + $value
}
$tagged = Join-Path $work 'unicode-tag.ape'
$binary = TagField 'Raw P2' ([byte[]](0, 1, 2, 128, 255)) 2
$tagData = $binary + (TagField 'Protected' (Ascii 'original') 1)
$tagFooter = (Ascii 'APETAGEX') + (Le32 2000) + (Le32 ($tagData.Length + 32)) + (Le32 2) + [byte[]]::new(12)
Bytes $tagged ($imageBytes + $tagData + $tagFooter)
$before = Hash $tagged
Test-Result ((Invoke-P2Cli tag set $tagged --field 'Protected=changed').error.id -eq 'read_only_field' -and
    (Hash $tagged) -eq $before) 'APEv2 唯讀欄位拒寫'
$title = '繁體中文／日本語／Café／🎵'
Test-Result ((Invoke-P2Cli tag set $tagged --field "Title=$title").status -eq 'ok') 'APEv2 Unicode 文字儲存'
$fields = (Invoke-P2Cli tag show $tagged).tag.fields
Test-Result (($fields | Where-Object name -eq 'Title').values[0] -ceq $title -and
    ($fields | Where-Object name -eq 'Protected').read_only -and
    [Convert]::ToHexString([IO.File]::ReadAllBytes($tagged)).Contains([Convert]::ToHexString($binary))) 'APEv2 Unicode、未編輯二進位及唯讀旗標'
$tagBack = "$tagged.wav"
Test-Result ((Invoke-P2Cli decode $tagged --output $tagBack --overwrite overwrite).status -eq 'ok' -and
    (Hash $tagBack) -eq (Hash (Join-Path $work 'layout-8ch.wav'))) 'Unicode 標籤編輯保留容器與 PCM'

$linkSource = Join-Path $work 'range.wav'
$rangePcm = [byte[]] (Pcm 20)
Bytes $linkSource (Wave (Format 44100 1 16) $rangePcm)
$rangeImage = Join-Path $work 'image.ape'
Test-Result ((Invoke-P2Cli encode $linkSource --output $rangeImage --overwrite overwrite).status -eq 'ok') 'APL 區段映像'
$rangeHash = Hash $rangeImage
foreach ($case in @(@{ Name='first'; Start=0; End=1; Pcm=$rangePcm[0..1] },
                    @{ Name='last'; Start=9; End=-1; Pcm=$rangePcm[18..19] },
                    @{ Name='zero'; Start=10; End=10 },
                    @{ Name='past'; Start=0; End=11 },
                    @{ Name='reverse'; Start=8; End=5 })) {
    $link = Join-Path $work "$($case.Name).apl"
    $text = @("[Monkey's Audio Image Link File]", 'Image File=image.ape', "Start Block=$($case.Start)",
        "Finish Block=$($case.End)", '') -join [Environment]::NewLine
    [IO.File]::WriteAllText($link, $text)
    $dest = "$link.wav"
    $result = Invoke-P2Cli decode $link --output $dest --overwrite overwrite
    if ($case.Pcm) {
        Test-Result ($result.status -eq 'ok' -and (Hash $dest) -eq (Sha (Wave (Format 44100 1 16) $case.Pcm))) "$($case.Name) APL 區段逐位元組相同"
    } else {
        Test-Result ($result.status -eq 'failed' -and -not (Test-Path -LiteralPath $dest)) "$($case.Name) APL 無效區段拒絕"
    }
}
Test-Result ((Hash $rangeImage) -eq $rangeHash) 'APL 區段驗證的映像 SHA-256 維持一致'

$driveRoot = [IO.Path]::GetPathRoot($rangeImage)
$unc = '\\localhost\' + $driveRoot[0] + '$\' + $rangeImage.Substring($driveRoot.Length)
if (Test-Path -LiteralPath $unc) {
    $uncBack = Join-Path $work 'unc.wav'
    Test-Result ((Invoke-P2Cli decode $unc --output $uncBack --overwrite overwrite).status -eq 'ok' -and
        (Hash $uncBack) -eq (Hash $linkSource)) '直接 UNC 輸入與本機 WAV 一致'
    Test-Result ((Invoke-P2Cli convert $unc --output $rangeImage --overwrite overwrite).error.id -in
        'output_same_as_input', 'output_is_source' -and (Hash $rangeImage) -eq $rangeHash) 'UNC 別名拒絕覆寫來源'
} else {
    Write-Host 'SKIP  本機管理共用資料夾無法用目前帳戶存取'
}

$fso = New-Object -ComObject Scripting.FileSystemObject
$short = $fso.GetFile($rangeImage).ShortPath
if ($short -and $short -ne $rangeImage -and (Test-Path -LiteralPath $short)) {
    Test-Result ((Invoke-P2Cli convert $short --output $rangeImage --overwrite overwrite).error.id -in
        'output_same_as_input', 'output_is_source' -and (Hash $rangeImage) -eq $rangeHash) '8.3 別名拒絕覆寫來源'
} else {
    Write-Host 'SKIP  測試檔未配置 8.3 別名'
}

$longDir = Join-Path $work (('a' * 89) + '\' + ('b' * 92) + '\' + ('c' * 92))
$null = [IO.Directory]::CreateDirectory($longDir)
$longPlain = Join-Path $longDir "[聲音]'🎵.wav"
$longInput = '\\?\' + $longPlain
Bytes $longInput $paddedWave
Test-Result ($longPlain.Length -gt 260) 'Windows 實際路徑超過 260 字元'
$enableLongPaths = Get-ItemPropertyValue 'HKLM:/SYSTEM/CurrentControlSet/Control/FileSystem' LongPathsEnabled -ErrorAction SilentlyContinue
$testPaths = @($longInput)
if ($enableLongPaths -eq 1) { $testPaths += $longPlain }
else { Write-Host 'SKIP  未啟用 Windows 無字首長路徑政策' }
foreach ($path in $testPaths) {
    $ape = "$path.ape"
    $back = "$path.back.wav"
    Test-Result ((Invoke-P2Cli encode $path --output $ape --overwrite overwrite).status -eq 'ok') "長路徑及 Unicode 編碼：$path"
    Test-Result ((Invoke-P2Cli decode $ape --output $back --overwrite overwrite).status -eq 'ok' -and
        (Hash ('\\?\' + "$longPlain.back.wav")) -eq (Sha $paddedWave)) '長路徑容器來回相同'
    $before = Hash $ape
    $denied = Invoke-P2Cli convert $ape --output ('\\?\' + "$longPlain.ape") --overwrite overwrite
    Test-Result ($denied.error.id -in 'output_same_as_input', 'output_is_source' -and (Hash $ape) -eq $before) '長路徑來源別名拒絕覆寫'
}

$scan = Join-Path $work 'scan'
$nested = Join-Path $scan 'sub'
$scanOut = Join-Path $work 'scan-out'
$null = [IO.Directory]::CreateDirectory($nested)
Copy-Item -LiteralPath $rangeImage -Destination (Join-Path $scan 'Track.APE') -Force
Copy-Item -LiteralPath $rangeImage -Destination (Join-Path $nested 'Track.MAC') -Force
[IO.File]::WriteAllText((Join-Path $nested 'one.APL'), (@("[Monkey's Audio Image Link File]", 'Image File=Track.MAC',
    'Start Block=0', 'Finish Block=1', '') -join [Environment]::NewLine))
$rows = @(Invoke-P2Cli decode $scan --recursive --output ($scanOut + '\') --overwrite overwrite)
Test-Result ($rows.Count -eq 3 -and @($rows | Where-Object status -eq ok).Count -eq 3 -and
    (Hash (Join-Path $scanOut 'Track.wav')) -eq (Hash (Join-Path $scanOut 'sub/Track.wav')) -and
    (Hash (Join-Path $scanOut 'sub/one.wav')) -eq (Sha (Wave (Format 44100 1 16) $rangePcm[0..1]))) '混合 APE／MAC／APL 遞迴掃描與巢狀輸出'
$missing = Join-Path $scan 'missing.ape'
$rows = @(Invoke-P2Cli verify $missing $rangeImage $missing --mode quick)
Test-Result ($rows.Count -eq 2 -and $rows[0].error.id -eq 'input_not_found' -and $rows[1].status -eq 'ok') '重複缺檔的錯誤歸屬'
$plan = & $cli verify $scan --recursive --jobs 32 --threads 32 --mode quick --json --lang en | ConvertFrom-Json
Test-Result ($plan.exit_code -eq 0 -and $plan.jobs * $plan.threads_per_job -le [Environment]::ProcessorCount) '並行工作及每檔執行緒上限'

if ($GuiEnabled) {
    $guiOut = Join-Path $work 'gui-out'
    $guiData = (New-Item -ItemType Directory -Force -Path (Join-Path $work 'gui-settings')).FullName
    $report = Join-Path $guiData 'report.json'
    if (Test-Path -LiteralPath $report) { Remove-Item -LiteralPath $report }
    $run = [Diagnostics.ProcessStartInfo]::new($gui)
    $run.UseShellExecute = $false
    $run.Environment['APE_STUDIO_DATA_DIR'] = $guiData
    $null = $run.Environment.Remove('APE_GUI_KEEP_OPEN')
    $null = $run.Environment.Remove('APE_STUDIO_TEST_RENDER_FAIL')
    foreach ($arg in '--self-test', $report, '--self-test-batch', 'decode', '--output-dir', $guiOut, '--overwrite', 'overwrite', $scan, "$longInput.ape") {
        $run.ArgumentList.Add($arg)
    }
    $process = [Diagnostics.Process]::Start($run)
    try {
        if (-not $process.WaitForExit(30000)) { $process.Kill(); throw 'GUI 相容性回歸逾時' }
        Test-Result ($process.ExitCode -eq 0 -and (Test-Path -LiteralPath $report)) 'GUI 佇列相容性測試完成'
    } finally { $process.Dispose() }
    $rows = @((Get-Content -LiteralPath $report -Raw | ConvertFrom-Json).queue)
    Test-Result ($rows.Count -eq 4 -and @($rows | Where-Object status -eq ok).Count -eq 4 -and
        (Hash (Join-Path $guiOut 'sub/one.wav')) -eq (Hash (Join-Path $scanOut 'sub/one.wav')) -and
        (Hash (Join-Path $guiOut "[聲音]'🎵.wav.wav")) -eq (Sha $paddedWave)) 'GUI 與 CLI 遞迴目錄及 Unicode 長路徑對等'
}
