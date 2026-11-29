# 產生 GUI 標籤頁人工驗收用的測試檔（不屬於 CTest）。
#
# 用法：pwsh -File tests\make-gui-acceptance.ps1 [-BuildDir out\build\release] [-Out out\gui-acceptance]
#
# 產生的檔案：
#   舊版 3.97.ape       3.97 格式（沒有描述區塊）＋APEv2 標籤：應顯示「只能檢視」，儲存與加欄位停用
#                       （音訊部分是合成的資料，只用來檢查標籤頁，不能播放或驗證）
#   APL\連結.apl        合法的 APL（連到同資料夾的 image.ape 前 10 秒）＋APEv2 標籤：應顯示「只能檢視」
#   長欄位與排序.ape     很長的名稱與值（含繁中、日文、Markdown 字元）、標準與自訂欄位以亂序寫入：
#                       檢查「…」截斷、tooltip 全文、顯示順序；剛開啟時「儲存」應為停用（未變更）
#   封面 大圖.ape       1200×800 PNG 封面（需要縮圖）：以 APE_STUDIO_TEST_COVER_SCALER_FAIL=1 啟動時顯示預設圖
#   封面 小圖.ape       200×200 PNG 封面（不需縮圖）：即使設定上述環境變數仍正常預覽

param(
    [string] $BuildDir = "out\build\release",
    [string] $Out = "out\gui-acceptance"
)

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$cli = Join-Path $BuildDir "bin\ape-studio-cli.exe"
$wavtool = Join-Path $BuildDir "reference\wavtool.exe"
if (Test-Path -LiteralPath $Out) { Remove-Item -LiteralPath $Out -Recurse -Force }
New-Item -ItemType Directory -Path $Out, (Join-Path $Out "APL") | Out-Null
$Out = (Resolve-Path $Out).Path

function U16([int] $v) { [BitConverter]::GetBytes([uint16]$v) }
function U32([long] $v) { [BitConverter]::GetBytes([uint32]$v) }
function Ascii([string] $s) { [Text.Encoding]::ASCII.GetBytes($s) }

# APEv2 標籤（標頭＋欄位＋footer），欄位為 UTF-8 文字
function New-ApeTag([System.Collections.Specialized.OrderedDictionary] $fields) {
    $body = [Collections.Generic.List[byte]]::new()
    foreach ($name in $fields.Keys) {
        $value = [Text.Encoding]::UTF8.GetBytes([string]$fields[$name])
        $body.AddRange([byte[]]((U32 $value.Length) + (U32 0) + (Ascii $name) + [byte[]](0) + $value))
    }
    $size = $body.Count + 32
    # 旗標：0x80000000 有標頭、0x20000000 這是標頭
    $header = (Ascii "APETAGEX") + (U32 2000) + (U32 $size) + (U32 $fields.Count) + (U32 2684354560) + [byte[]]::new(8)
    $footer = (Ascii "APETAGEX") + (U32 2000) + (U32 $size) + (U32 $fields.Count) + (U32 2147483648) + [byte[]]::new(8)
    [byte[]]($header + $body.ToArray() + $footer)
}

function New-Png([string] $path, [int] $width, [int] $height) {
    Add-Type -AssemblyName System.Drawing
    $bmp = [System.Drawing.Bitmap]::new($width, $height)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.Clear([System.Drawing.Color]::FromArgb(40, 90, 160))
    $g.FillEllipse([System.Drawing.Brushes]::Gold, [int]($width * 0.2), [int]($height * 0.2), [int]($width * 0.6), [int]($height * 0.6))
    $g.Dispose()
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

# --- 舊版 3.97 -------------------------------------------------------------------
$hdr = (Ascii "MAC ") + (U16 3970) + (U16 2000) + (U16 0x20) + (U16 2) + (U32 44100) + (U32 0) + (U32 0) + (U32 1) + (U32 1000)
$frames = [byte[]]::new(4000); (New-Object Random 1).NextBytes($frames)
$legacy = Join-Path $Out "舊版 3.97.ape"
$tag = New-ApeTag ([ordered]@{ "Title" = "舊版格式的標題"; "Artist" = "Legacy Artist"; "Year" = "2004" })
[IO.File]::WriteAllBytes($legacy, [byte[]]($hdr + (U32 36) + $frames + $tag))

# --- APL --------------------------------------------------------------------------
& $wavtool gen (Join-Path $Out "APL\image.wav") 20 | Out-Null
& $cli encode (Join-Path $Out "APL\image.wav") -o (Join-Path $Out "APL\image.ape") --lang en | Out-Null
Remove-Item -LiteralPath (Join-Path $Out "APL\image.wav")
$apl = Join-Path $Out "APL\連結.apl"
$link = Ascii "[Monkey's Audio Image Link File]`r`nImage File=image.ape`r`nStart Block=0`r`nFinish Block=441000`r`n"
$tag = New-ApeTag ([ordered]@{ "Title" = "第 1 首（APL）"; "Artist" = "APL Artist"; "Track" = "1" })
[IO.File]::WriteAllBytes($apl, [byte[]]($link + $tag))

# --- 長欄位與排序、封面 --------------------------------------------------------------
& $wavtool gen (Join-Path $Out "base.wav") 3 | Out-Null
foreach ($name in "長欄位與排序.ape", "封面 大圖.ape", "封面 小圖.ape") {
    & $cli encode (Join-Path $Out "base.wav") -o (Join-Path $Out $name) --no-import-tags --lang en | Out-Null
}
Remove-Item -LiteralPath (Join-Path $Out "base.wav")
$long = Join-Path $Out "長欄位與排序.ape"
& $cli tag set $long `
    --field "Zeta Custom=最後的自訂欄位" `
    --field "Genre=Classical" `
    --field "A Very Long Custom Field Name That Will Not Fit=值" `
    --field "Comment=這是一段很長很長的繁體中文說明文字，用來確認欄位寬度不夠時會以省略號截斷，滑鼠停在上面時以 tooltip 顯示完整內容。" `
    --field "Title=日本語のとても長いタイトル：交響曲第9番 ニ短調 作品125「合唱付き」 第4楽章 Presto – Allegro assai" `
    --field 'Album=Markdown 字元應原樣顯示：*bold* _italic_ [link](https://example.com) `code`' `
    --field "Year=1824" `
    --field "Artist=Wiener Philharmoniker, Christian Thielemann, Annette Dasch, Mihoko Fujimura, Piotr Beczała, Georg Zeppenfeld" `
    --field "Album Artist=Wiener Philharmoniker" `
    --field "Track=4" `
    --field "Catalog=ABC-123" --lang en | Out-Null
$big = Join-Path $Out "cover-1200x800.png"; New-Png $big 1200 800
$small = Join-Path $Out "cover-200x200.png"; New-Png $small 200 200
& $cli tag set (Join-Path $Out "封面 大圖.ape") --cover $big --field "Title=大圖封面" --lang en | Out-Null
& $cli tag set (Join-Path $Out "封面 小圖.ape") --cover $small --field "Title=小圖封面" --lang en | Out-Null

# --- 確認 ------------------------------------------------------------------------------
$PSNativeCommandUseErrorActionPreference = $false
foreach ($f in $legacy, $apl) {
    $r = & $cli tag show $f --json --lang en | ConvertFrom-Json
    $w = & $cli tag set $f --field "Title=x" --json --lang en 2>$null | ConvertFrom-Json
    "{0}：讀取 {1} 個欄位；寫入測試回報 {2}" -f (Split-Path $f -Leaf), $r.results[0].tag.fields.Count, $w.results[0].error.id
}
$r = & $cli tag show $long --json --lang en | ConvertFrom-Json
"長欄位與排序.ape：$($r.results[0].tag.fields.Count) 個欄位，檔案中的順序：$(($r.results[0].tag.fields | ForEach-Object { $_.name }) -join '、')"
"輸出：$Out"
