# 檢查翻譯表是否完整：GUI（.slint 的 @tr）、CLI 與 ape-core（tr、trf、N_、say）用到的每個原文，
# 都必須出現在 lang/<語言>/LC_MESSAGES/ape-studio.po，且有非空的翻譯。
# 用法：pwsh -File check-translations.ps1 -Root <專案根目錄> [-WritePot <輸出.pot>]

param(
    [Parameter(Mandatory)] [string] $Root,
    [string] $WritePot = ""
)

$ErrorActionPreference = "Stop"
$languages = @("zh_TW", "ja")

# 原文以原始碼中的跳脫形式比對（.po 也使用相同的 C 跳脫）
$string = '"((?:[^"\\]|\\.)*)"'
$patterns = @{
    "*.cpp"   = @("(?<![\w.:>])(?:trf?|N_)\(\s*$string", "\bsay\(\s*std(?:out|err)\s*,\s*$string")
    "*.slint" = @("@tr\(\s*$string")
}
$folders = @("ape-core/src", "ape-cli/src", "ape-gui/src", "ape-gui/ui")

$ids = [System.Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
foreach ($folder in $folders) {
    foreach ($kind in $patterns.Keys) {
        foreach ($file in Get-ChildItem -LiteralPath (Join-Path $Root $folder) -Filter $kind -File) {
            $text = [IO.File]::ReadAllText($file.FullName)
            foreach ($pattern in $patterns[$kind]) {
                foreach ($m in [regex]::Matches($text, $pattern)) { [void]$ids.Add($m.Groups[1].Value) }
            }
        }
    }
}

function Read-Po([string] $path) {
    $map = @{}
    $id = $null; $str = $null; $field = $null
    foreach ($line in [IO.File]::ReadAllLines($path)) {
        if ($line -match '^msgid "(.*)"$') {
            if ($null -ne $id -and $id -ne "") { $map[$id] = $str }
            $id = $Matches[1]; $str = ""; $field = "id"
        } elseif ($line -match '^msgstr "(.*)"$') {
            $str = $Matches[1]; $field = "str"
        } elseif ($line -match '^"(.*)"$') {
            if ($field -eq "id") { $id += $Matches[1] } elseif ($field -eq "str") { $str += $Matches[1] }
        }
    }
    if ($null -ne $id -and $id -ne "") { $map[$id] = $str }
    $map
}

if ($WritePot) {
    $lines = @('msgid ""', 'msgstr ""', '"Content-Type: text/plain; charset=UTF-8\n"', '')
    foreach ($id in $ids) { $lines += "msgid `"$id`""; $lines += 'msgstr ""'; $lines += '' }
    [IO.File]::WriteAllLines($WritePot, $lines, [Text.UTF8Encoding]::new($false))
}

$failed = 0
foreach ($lang in $languages) {
    $po = Read-Po (Join-Path $Root "lang/$lang/LC_MESSAGES/ape-studio.po")
    $missing = @($ids | Where-Object { -not $po.ContainsKey($_) -or $po[$_] -eq "" })
    $unused = @($po.Keys | Where-Object { -not $ids.Contains($_) })
    Write-Host "[$lang] 原文 $($ids.Count) 筆，缺少翻譯 $($missing.Count) 筆，未使用 $($unused.Count) 筆"
    foreach ($m in $missing) { Write-Host "  缺少：$m" }
    foreach ($u in $unused) { Write-Host "  未使用：$u" }
    $failed += $missing.Count
}
if ($failed -gt 0) { exit 1 }
Write-Host "翻譯表完整"
exit 0
