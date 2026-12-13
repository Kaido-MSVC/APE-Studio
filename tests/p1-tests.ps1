# P1 正樣本與一般拒絕案例。歷史檔快取須先以 -FetchLegacy 準備。
[CmdletBinding(DefaultParameterSetName = 'Test')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Test')] [string] $BinDir,
    [Parameter(Mandatory, ParameterSetName = 'Test')] [string] $WorkDir,
    [Parameter(ParameterSetName = 'Test')] [int] $GuiEnabled = 0,
    [Parameter(Mandatory, ParameterSetName = 'Fetch')] [switch] $FetchLegacy,
    [string] $LegacyDir = (Join-Path $PSScriptRoot '../out/p1-fixtures')
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$legacy = @(
    @{
        Name = 'sh3.ape'; Url = 'https://samples.ffmpeg.org/monkeyaudio/sh3.ape'
        FileHash = '9B8E89B81A87001648D58DC9EF440A5B9B8C214A4DF07BD22776DA1FF6E32004'
        PcmHash = '57CB3908BB26E91F372C1F0E8F10E68A699F90107D486546CEEF9FF695FC2A7B'
        Version = 3970; Blocks = 690843; Mode = 'full'
    },
    @{
        Name = 'luckynight.ape'; Url = 'https://samples.ffmpeg.org/A-codecs/lossless/luckynight.ape'
        FileHash = '6A7B79A6D530E9847C18119D627BD43C8D27DCEFB3EC7EC979B9B6306E34AC15'
        PcmHash = 'F678C00511D6952504F00468ABA1AC323693D896EA868DF701D42C9DDDA8EC1B'
        Version = 3990; Blocks = 2667168; Mode = 'quick'
    }
)

function Check([bool] $condition, [string] $message) {
    if (-not $condition) { throw "FAIL  $message" }
    Write-Host "ok    $message"
}

if ($FetchLegacy) {
    $null = New-Item -ItemType Directory -Force -Path $LegacyDir
    foreach ($sample in $legacy) {
        $target = Join-Path $LegacyDir $sample.Name
        if (Test-Path -LiteralPath $target) {
            Check ((Get-FileHash -LiteralPath $target).Hash -eq $sample.FileHash) "$($sample.Name) SHA-256"
            continue
        }
        $temp = Join-Path $LegacyDir ("download-" + [guid]::NewGuid())
        try {
            Invoke-WebRequest $sample.Url -OutFile $temp -TimeoutSec 60
            Check ((Get-FileHash -LiteralPath $temp).Hash -eq $sample.FileHash) "$($sample.Name) SHA-256"
            Move-Item -LiteralPath $temp -Destination $target
        } finally {
            if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
        }
    }
    return
}

$cli = Join-Path $BinDir 'ape-studio-cli.exe'
$gui = Join-Path $BinDir 'ape-studio.exe'
$work = Join-Path $WorkDir 'p1-core'
$work = (New-Item -ItemType Directory -Force -Path $work).FullName

function Invoke-P1Cli {
    $json = & $cli @args --json --lang en | ConvertFrom-Json
    if (-not $json -or $json.exit_code -ne $LASTEXITCODE -or @($json.results).Count -ne 1) {
        throw "CLI 未傳回單筆有效結果：$args"
    }
    $json.results[0]
}
function Gui([string[]] $arguments, [string] $dataDir) {
    $null = New-Item -ItemType Directory -Force -Path $dataDir
    $report = Join-Path $dataDir 'report.json'
    if (Test-Path -LiteralPath $report) { Remove-Item -LiteralPath $report }
    $start = [Diagnostics.ProcessStartInfo]::new($gui)
    $start.UseShellExecute = $false
    $start.Environment['APE_STUDIO_DATA_DIR'] = $dataDir
    $null = $start.Environment.Remove('APE_GUI_KEEP_OPEN')
    $null = $start.Environment.Remove('APE_STUDIO_TEST_RENDER_FAIL')
    foreach ($argument in (@('--self-test', $report, '--lang', 'en', '--self-test-batch') + $arguments)) {
        $start.ArgumentList.Add($argument)
    }
    $process = [Diagnostics.Process]::Start($start)
    try {
        if (-not $process.WaitForExit(30000)) {
            $process.Kill()
            throw "GUI P1 測試逾時：$arguments"
        }
        if ($process.ExitCode -ne 0) { throw "GUI 結束碼 $($process.ExitCode)：$arguments" }
        (Get-Content -LiteralPath $report -Raw | ConvertFrom-Json).queue
    } finally { $process.Dispose() }
}
function Hash([string] $path) { (Get-FileHash -LiteralPath $path).Hash }
function Sha([byte[]] $data) { [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($data)) }
function Ascii([string] $s) { [Text.Encoding]::ASCII.GetBytes($s) }
function Le16([uint16] $n) { [BitConverter]::GetBytes($n) }
function Le32([uint32] $n) { [BitConverter]::GetBytes($n) }
function Be16([uint16] $n) { [byte[]] @([byte]($n -shr 8), [byte]($n -band 255)) }
function Be32([uint32] $n) { (Be16 ($n -shr 16)) + (Be16 ($n -band 65535)) }
function Be64([uint32] $n) { (Be32 0) + (Be32 $n) }
function Write-Bytes([string] $path, [byte[]] $bytes) { [IO.File]::WriteAllBytes($path, $bytes) }
function Wave([byte[]] $pcm, [switch] $FloatPcm) {
    $tag = if ($FloatPcm) { 3 } else { 1 }
    $blockBytes = if ($FloatPcm) { 4 } else { 2 }
    (Ascii 'RIFF') + (Le32 (36 + $pcm.Length)) + (Ascii 'WAVEfmt ') + (Le32 16) +
        (Le16 $tag) + (Le16 1) + (Le32 44100) + (Le32 (44100 * $blockBytes)) + (Le16 $blockBytes) + (Le16 (8 * $blockBytes)) +
        (Ascii 'data') + (Le32 $pcm.Length) + $pcm
}
function Read-WavePcm([string] $path) {
    $bytes = [IO.File]::ReadAllBytes($path)
    if ([Text.Encoding]::ASCII.GetString($bytes, 0, 4) -ne 'RIFF' -or
        [Text.Encoding]::ASCII.GetString($bytes, 8, 4) -ne 'WAVE') { throw "不是 RIFF/WAVE：$path" }
    for ($i = 12; $i + 8 -le $bytes.Length;) {
        $n = [BitConverter]::ToUInt32($bytes, $i + 4)
        if ($i + 8 + [long]$n -gt $bytes.Length) { throw "WAV 區塊超過檔案範圍：$path" }
        if ([Text.Encoding]::ASCII.GetString($bytes, $i, 4) -eq 'data') { return $bytes[($i+8)..($i+7+$n)] }
        $i += 8 + [long]$n + ($n % 2)
    }
    throw "WAV 缺少 data 區塊：$path"
}
function TagField([string] $name, [byte[]] $value, [uint32] $flags = 0) {
    (Le32 $value.Length) + (Le32 $flags) + (Ascii $name) + [byte]0 + $value
}
function TagBytes([int] $version, [int] $count, [byte[]] $fields) {
    $fields + (Ascii 'APETAGEX') + (Le32 $version) + (Le32 ($fields.Length + 32)) +
        (Le32 $count) + [byte[]]::new(12)
}
function NamedField($tag, [string] $name) { $tag.fields | Where-Object name -eq $name }

# A18/A21/A22：同一個已知 PCM 序列，加上各容器的非 PCM 資料。
$samples = @(417, 7123, 30898, 195, 1734, 29176, 261, 7832, 15504, 2739, 15416, 24135)
[byte[]] $pcmLe = foreach ($n in $samples) { Le16 $n }
[byte[]] $pcmBe = foreach ($n in $samples) { Be16 $n }
[byte[]] $metadata = Ascii 'P1 audio'
$sndHeader = (Ascii '.snd') + (Be32 32) + (Be32 $pcmBe.Length)
$sndTail = (Be32 44100) + (Be32 1) + $metadata + $pcmBe
$aifcComm = (Be16 1) + (Be32 $samples.Count) + (Be16 16) +
    [byte[]] (0x40, 0x0e, 0xac, 0x44, 0, 0, 0, 0, 0, 0)
$aifcBody = (Ascii 'AIFCFVER') + (Be32 4) + (Be32 0xA2805140L) +
    (Ascii 'COMM') + (Be32 28) + $aifcComm + (Ascii 'NONE') + [byte]4 + (Ascii 'None') + [byte]0 +
    (Ascii 'ANNO') + (Be32 $metadata.Length) + $metadata +
    (Ascii 'SSND') + (Be32 (8 + $pcmBe.Length)) + (Be64 0) + $pcmBe
$cafHead = (Ascii 'caff') + (Be16 1) + (Be16 0) + (Ascii 'desc') + (Be64 32) +
    [byte[]] (0x40, 0xe5, 0x88, 0x80, 0, 0, 0, 0)
$cafTail = (Be32 2) + (Be32 2) + (Be32 1) + (Be32 1) + (Be32 16) +
    (Ascii 'free') + (Be64 $metadata.Length) + $metadata + (Ascii 'data')
$cafPcm = (Be32 2) + $pcmLe
$cafTerminating = (Ascii 'free') + (Be64 $metadata.Length) + $metadata
$formats = @(
    @{ Input = 'aifc.aifc'; Output = 'aifc.aiff'; Container = 'aiff'; Data = (Ascii 'FORM') + (Be32 $aifcBody.Length) + $aifcBody },
    @{ Input = 'au.au'; Output = 'au.snd'; Container = 'snd'; Data = $sndHeader + (Be32 3) + $sndTail },
    @{ Input = 'snd.snd'; Output = 'snd.snd'; Container = 'snd'; Data = $sndHeader + (Be32 3) + $sndTail },
    @{ Input = 'caf.caf'; Output = 'caf.caf'; Container = 'caf'
       Data = $cafHead + (Ascii 'lpcm') + $cafTail + (Be64 $cafPcm.Length) + $cafPcm + $cafTerminating },
    @{ Input = 'caf-eof.caf'; Output = 'caf-eof.caf'; Container = 'caf'
       Data = $cafHead + (Ascii 'lpcm') + $cafTail + (Be32 ([uint32]::MaxValue)) + (Be32 ([uint32]::MaxValue)) + $cafPcm }
)
$inputs = Join-Path $work 'input'
$encoded = Join-Path $work 'encoded'
$decoded = Join-Path $work 'decoded'
$null = New-Item -ItemType Directory -Force -Path $inputs, $encoded, $decoded
foreach ($entry in $formats) {
    $name = $entry.Input
    $inputFile = Join-Path $inputs $name
    $apeFile = Join-Path $encoded ([IO.Path]::ChangeExtension($name, '.ape'))
    $restored = Join-Path $decoded $entry.Output
    Write-Bytes $inputFile $entry.Data
    Check ((Invoke-P1Cli encode $inputFile --output $apeFile --overwrite overwrite).status -eq 'ok') "$name 編碼"
    $entry.ApeHash = Hash $apeFile
    $info = (Invoke-P1Cli info $apeFile).info
    Check ($info.container -eq $entry.Container -and $info.sample_rate -eq 44100 -and
        $info.channels -eq 1 -and $info.bits_per_sample -eq 16 -and $info.total_blocks -eq $samples.Count) "$name 音訊參數與容器"
    Check ((Invoke-P1Cli verify $apeFile --mode full).status -eq 'ok') "$name 完整驗證"
    $result = Invoke-P1Cli decode $apeFile --output "$decoded\" --overwrite overwrite
    Check ($result.status -eq 'ok' -and $result.output -eq $restored -and (Hash $restored) -eq (Sha $entry.Data)) "$name PCM、容器與附加資料逐位元組一致"
}

$unsupported = @(
    @{ Name = 'unsupported.au'; Data = $sndHeader + (Be32 1) + $sndTail },
    @{ Name = 'unsupported.caf'; Data = $cafHead + (Ascii 'aac ') + $cafTail + (Be64 $cafPcm.Length) + $cafPcm }
)
$aifcUnsupported = [byte[]] $formats[0].Data.Clone()
[Array]::Copy([byte[]](Ascii 'ulaw'), 0, $aifcUnsupported, 50, 4)  # COMM 壓縮類型
$unsupported += @{ Name = 'unsupported.aifc'; Data = $aifcUnsupported }
foreach ($entry in $unsupported) {
    $path = Join-Path $work $entry.Name
    $before = Sha $entry.Data
    Write-Bytes $path $entry.Data
    $target = Join-Path $work ($entry.Name + '.ape')
    Check ((Invoke-P1Cli encode $path --output $target).status -eq 'failed' -and
        -not (Test-Path -LiteralPath $target) -and (Hash $path) -eq $before) "$($entry.Name) 安全拒絕"
}

# A10/T02：真實舊版檔、獨立 PCM SHA-256、快速驗證分支、舊音訊容器的唯讀政策。
foreach ($entry in $legacy) {
    $source = Join-Path $LegacyDir $entry.Name
    if (-not (Test-Path -LiteralPath $source)) { throw '缺少歷史樣本，請先執行 tests/p1-tests.ps1 -FetchLegacy' }
    $path = Join-Path $work $entry.Name
    Check ((Hash $source) -eq $entry.FileHash) "$($entry.Name) 樣本身分"
    Copy-Item -LiteralPath $source -Destination $path -Force
    $info = (Invoke-P1Cli info $path).info
    Check ($info.format_version_raw -eq $entry.Version -and $info.sample_rate -eq 44100 -and
        $info.channels -eq 2 -and $info.bits_per_sample -eq 16 -and $info.total_blocks -eq $entry.Blocks -and
        $info.quick_verify_supported -eq ($entry.Mode -eq 'quick')) "$($entry.Name) 歷史格式與音訊參數"
    $verified = Invoke-P1Cli verify $path --mode quick
    Check ($verified.status -eq 'ok' -and $verified.mode -eq $entry.Mode) "$($entry.Name) 驗證使用 $($entry.Mode)"
    $wav = Join-Path $work ($entry.Name + '.wav')
    Check ((Invoke-P1Cli decode $path --output $wav --overwrite overwrite).status -eq 'ok' -and
        (Sha (Read-WavePcm $wav)) -eq $entry.PcmHash) "$($entry.Name) 全長 PCM 與 FFmpeg SHA-256 相同"
}
$old = Join-Path $work 'sh3.ape'
$tag = (Invoke-P1Cli tag show $old).tag
Check ($tag.ape_tag_version -eq '1.0' -and (NamedField $tag 'Title').values[0].Trim() -eq 'Concret') '3.97 真實 APEv1 欄位'
Check ((Invoke-P1Cli tag set $old --field 'Title=P1').error.id -eq 'tag_legacy_format' -and
    (Hash $old) -eq $legacy[0].FileHash) '3.97 拒寫，來源 SHA-256 不變'

# T02：現代 APE 封裝的 APEv1，可依 P0 交易流程更新成 APEv2。
$wave = Join-Path $inputs 'image.wav'
Write-Bytes $wave (Wave $pcmLe)
$modern = Join-Path $encoded 'legacy-tag.ape'
Check ((Invoke-P1Cli encode $wave --output $modern --overwrite overwrite).status -eq 'ok') '建立 APEv1 遷移用音訊'
$ansi = [Text.CodePagesEncodingProvider]::Instance.GetEncoding(0)
$character = @('測', '日', 'é', 'Ж', 'α', 'ก', 'ש', 'ع', 'ı', 'ą', 'ā', '✓') |
    Where-Object { $ansi.GetString($ansi.GetBytes($_)) -ceq $_ } | Select-Object -First 1
Check ($null -ne $character) "可用的 Windows ANSI 測試字元（CP$($ansi.CodePage)）"
[byte[]] $v1 = (TagField 'Artist' ($ansi.GetBytes("P1 $character")) 1) + (TagField 'Title' (Ascii 'Before'))
Write-Bytes $modern ([IO.File]::ReadAllBytes($modern) + (TagBytes 1000 2 $v1))
$tag = (Invoke-P1Cli tag show $modern).tag
Check ($tag.ape_tag_version -eq '1.0' -and (NamedField $tag 'Artist').values[0] -ceq "P1 $character") 'APEv1 ANSI 正樣本'
Check ((Invoke-P1Cli tag set $modern --field 'Title=After').status -eq 'ok') 'APEv1 交易儲存'
$tag = (Invoke-P1Cli tag show $modern).tag
$artist = NamedField $tag 'Artist'
Check ($tag.ape_tag_version -eq '2.0' -and $artist.values[0] -ceq "P1 $character" -and $artist.read_only -and
    (NamedField $tag 'Title').values[0] -eq 'After') 'APEv2 保留未編輯 ANSI 文字與唯讀旗標'
$restored = Join-Path $decoded 'legacy-tag.wav'
Check ((Invoke-P1Cli decode $modern --output $restored --overwrite overwrite).status -eq 'ok' -and
    (Hash $restored) -eq (Hash $wave)) '標籤遷移後的音訊逐位元組一致'

# L04：同級轉檔、非零起點、連結標籤來源、WAV 與大端序 SND 映像。
$image = Join-Path $encoded 'image.ape'
Check ((Invoke-P1Cli encode $wave --output $image --overwrite overwrite).status -eq 'ok') '建立 WAV 映像'
$floatWave = Join-Path $inputs 'float.wav'
$floatImage = Join-Path $encoded 'float.ape'
[byte[]] $floatPcm = foreach ($n in $samples) { [BitConverter]::GetBytes([single]($n / 32768.0)) }
Write-Bytes $floatWave (Wave $floatPcm -FloatPcm)
Check ((Invoke-P1Cli encode $floatWave --output $floatImage --overwrite overwrite).status -eq 'ok') '建立浮點 WAV 映像'
$crlf = [Environment]::NewLine
$aplResults = @()
foreach ($imagePath in @($image, (Join-Path $encoded 'snd.ape'), $floatImage)) {
    $stem = [IO.Path]::GetFileNameWithoutExtension($imagePath)
    Check ((Invoke-P1Cli tag set $imagePath --field 'Title=Image title').status -eq 'ok') "$stem 映像標籤"
    $link = Join-Path $encoded ($stem + '.apl')
    [byte[]] $linkText = Ascii (@("[Monkey's Audio Image Link File]", "Image File=$stem.ape",
            'Start Block=3', 'Finish Block=10', '') -join $crlf)
    [byte[]] $trackTag = TagBytes 2000 2 ((TagField 'Title' ([Text.Encoding]::UTF8.GetBytes('APL 音軌'))) +
        (TagField 'Test Binary' ([byte[]] (0, 1, 2, 255)) 2))
    Write-Bytes $link ($linkText + $trackTag)
    $imageHash = Hash $imagePath
    $out = Join-Path $decoded ($stem + '-track.ape')
    $result = Invoke-P1Cli convert $link --output $out --level normal --overwrite overwrite
    Check ($result.status -eq 'ok') "$stem APL 同級轉檔"
    $outBytes = [IO.File]::ReadAllBytes($out)
    Check ((Sha ($outBytes[($outBytes.Length-$trackTag.Length)..($outBytes.Length-1)])) -eq (Sha $trackTag)) "$stem APL 原始文字與二進位標籤"
    $info = (Invoke-P1Cli info $out).info
    Check ($info.container -eq 'wav' -and $info.total_blocks -eq 7 -and $info.compression_level -eq 'normal') "$stem APL 輸出格式、長度與壓縮等級"
    [byte[]] $expectedWave = if ($imagePath -eq $floatImage) { Wave $floatPcm[12..39] -FloatPcm } else { Wave $pcmLe[6..19] }
    $expected = Sha $expectedWave
    $linkInfo = (Invoke-P1Cli info $link).info
    Check ($linkInfo.container -eq 'wav' -and $linkInfo.original_bytes -eq $expectedWave.Length -and
        $linkInfo.floating_point -eq ($imagePath -eq $floatImage)) "$stem APL 資訊反映實際區段"
    $fromApe = Join-Path $decoded ($stem + '-track.wav')
    $fromLink = Join-Path $decoded ($stem + '.wav')
    Check ((Invoke-P1Cli decode $out --output $fromApe --overwrite overwrite).status -eq 'ok' -and
        (Hash $fromApe) -eq $expected) "$stem APL 轉檔後的片段 PCM 與 WAV 檔頭"
    Check ((Invoke-P1Cli decode $link --output "$decoded\" --overwrite overwrite).status -eq 'ok' -and
        (Hash $fromLink) -eq $expected) "$stem 直接解碼 APL 行為一致"
    $verified = Invoke-P1Cli verify $link --mode quick
    Check ($verified.status -eq 'ok' -and $verified.mode -eq 'full') "$stem APL quick 回退 full"
    Check ((Invoke-P1Cli convert $link --output $imagePath --overwrite overwrite).error.id -eq 'output_is_source' -and
        (Hash $imagePath) -eq $imageHash -and (Hash $link) -eq (Sha ($linkText + $trackTag))) "$stem 保護映像與 APL 來源"
    $aplResults += @{ Link = $link; Image = $imagePath; ImageHash = $imageHash; ApeHash = Hash $out }
}

# APL 涵蓋整個 CAF 時保留原始容器與尾端區塊，無 APL 標籤時映像標籤不會進入輸出。
$wholeImage = Join-Path $encoded 'caf.ape'
$wholeLink = Join-Path $encoded 'whole.apl'
$wholeApe = Join-Path $decoded 'whole.ape'
$wholeCaf = Join-Path $decoded 'whole.caf'
Check ((Invoke-P1Cli tag set $wholeImage --field 'Title=Image only').status -eq 'ok') '加入完整 CAF 映像的標籤'
$wholeText = Ascii (@("[Monkey's Audio Image Link File]", 'Image File=caf.ape', 'Start Block=0',
                      "Finish Block=$($samples.Count)", '') -join $crlf)
Write-Bytes $wholeLink $wholeText
$wholeImageHash = Hash $wholeImage
Check ((Invoke-P1Cli convert $wholeLink --output $wholeApe --level normal --overwrite overwrite).status -eq 'ok' -and
    -not (Invoke-P1Cli tag show $wholeApe).tag.has_ape_tag) '完整 APL 轉檔不帶入映像標籤'
Check ((Invoke-P1Cli decode $wholeApe --output $wholeCaf --overwrite overwrite).status -eq 'ok' -and
    (Hash $wholeCaf) -eq (Hash (Join-Path $inputs 'caf.caf'))) '完整 APL 轉檔保留 CAF 容器及尾端區塊'
Check ((Invoke-P1Cli decode $wholeLink --output $wholeCaf --overwrite overwrite).status -eq 'ok' -and
    (Hash $wholeCaf) -eq (Hash (Join-Path $inputs 'caf.caf')) -and (Hash $wholeLink) -eq (Sha $wholeText) -and
    (Hash $wholeImage) -eq $wholeImageHash) '完整 APL 直接解碼逐位元組一致，來源保持原樣'

if ($GuiEnabled) {
    $guiData = Join-Path $work 'gui-settings'
    $guiOut = Join-Path $work 'gui-output'
    $containerInputs = @($formats | ForEach-Object { Join-Path $inputs $_.Input })
    $rows = @(Gui (@('encode', '--output-dir', $guiOut, '--overwrite', 'overwrite') + $containerInputs) $guiData)
    Check ($rows.Count -eq $formats.Count -and @($rows | Where-Object status -ne 'ok').Count -eq 0) 'GUI 容器批次編碼'
    foreach ($row in $rows) {
        $peer = $formats | Where-Object Input -eq ([IO.Path]::GetFileName($row.input))
        Check ((Hash $row.output) -eq $peer.ApeHash) "$($row.input) GUI 與 CLI 編碼結果一致"
    }
    foreach ($entry in $aplResults) {
        $row = Gui @('convert', '--output-dir', $guiOut, '--overwrite', 'overwrite', $entry.Link) $guiData
        Check ($row.status -eq 'ok' -and (Hash $row.output) -eq $entry.ApeHash) 'GUI 與 CLI 的 APL 轉檔結果一致'
        $linkHash = Hash $entry.Link
        $row = Gui @('convert', '--output-dir', $encoded, '--overwrite', 'overwrite', $entry.Link) $guiData
        Check ($row.error_id -eq 'output_is_source' -and (Hash $entry.Image) -eq $entry.ImageHash -and
            (Hash $entry.Link) -eq $linkHash) 'GUI 拒絕覆寫 APL 映像'
    }
    $row = Gui @('convert', '--output-dir', $guiOut, '--overwrite', 'overwrite', $wholeLink) $guiData
    Check ($row.status -eq 'ok' -and (Hash $row.output) -eq (Hash $wholeApe)) 'GUI 與 CLI 的完整 APL 轉檔結果一致'
    $row = Gui @('decode', '--output-dir', $guiOut, '--overwrite', 'overwrite', $old) $guiData
    Check ($row.status -eq 'ok' -and (Sha (Read-WavePcm $row.output)) -eq $legacy[0].PcmHash) 'GUI 解碼 3.97 的全長 PCM 與 CLI 一致'
}
