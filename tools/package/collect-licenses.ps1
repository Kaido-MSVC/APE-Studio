# 收集發布用的授權文件（規格第 11 節、D:\licenses\README.md）：
#   <Out>\THIRD_PARTY_NOTICES.txt
#   <Out>\licenses\...（原廠授權檔原樣複製；SPDX 條文取自 D:\licenses，不修改）
#
# Rust 相依套件以 release 建置實際用的 Cargo 參數（features、target）執行 cargo tree，
# 只列入連結進 slint_cpp.dll 的套件（排除 build-dependencies 與 proc-macro）。
#
# 用法：pwsh -File tools\package\collect-licenses.ps1 -BuildDir out\build\release -Out <資料夾>

param(
    [Parameter(Mandatory)] [string] $BuildDir,
    [Parameter(Mandatory)] [string] $Out,
    [string] $LicenseLibrary = "D:\licenses",
    # 隨程式散布的 VC++ Runtime DLL：來源資料夾（Microsoft.VC145.CRT）與以 ; 分隔的檔名
    [string] $CrtDir = "",
    [string] $CrtNames = ""
)
$CrtDlls = @($CrtNames -split ";" | Where-Object { $_ } | ForEach-Object { Join-Path $CrtDir $_ })

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$BuildDir = (Resolve-Path $BuildDir).Path
$slintSrc = Join-Path $BuildDir "_deps\slint-src"
$licDir = Join-Path $Out "licenses"
if (Test-Path -LiteralPath $licDir) { Remove-Item -LiteralPath $licDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $licDir | Out-Null

function Copy-License([string] $source, [string] $relative) {
    $target = Join-Path $licDir $relative
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) | Out-Null
    Copy-Item -LiteralPath $source -Destination $target
    "licenses/" + ($relative -replace "\\", "/")
}

# --- 版本資訊 ---------------------------------------------------------------
$appVersion = ([regex]::Match((Get-Content -Raw (Join-Path $root "CMakeLists.txt")), "VERSION\s+(\d+\.\d+\.\d+)")).Groups[1].Value
$versionH = Get-Content -Raw (Join-Path $root "third_party\MAC_SDK\Shared\Version.h")
$macVersion = "{0}.{1}" -f [regex]::Match($versionH, "APE_VERSION_MAJOR\s+(\d+)").Groups[1].Value,
                           [regex]::Match($versionH, "APE_VERSION_REVISION\s+(\d+)").Groups[1].Value
$slintVersion = ([regex]::Match((Get-Content -Raw (Join-Path $slintSrc "api\cpp\Cargo.toml")), '(?m)^version\s*=\s*"([^"]+)"')).Groups[1].Value
if (-not $slintVersion) { $slintVersion = "1.19.1" }

# --- Rust 相依套件 ----------------------------------------------------------
$ninja = Get-Content -Raw (Join-Path $BuildDir "build.ninja")
$m = [regex]::Match($ninja, "--no-default-features --features=([^ ]+) --package slint-cpp")
if (-not $m.Success) { throw "build.ninja 找不到 slint-cpp 的 cargo 參數" }
$features = $m.Groups[1].Value
$tree = & cargo tree --manifest-path (Join-Path $slintSrc "api\cpp\Cargo.toml") -p slint-cpp --no-default-features `
    --features $features --target x86_64-pc-windows-msvc -e "normal,no-proc-macro" --prefix none `
    --format "{p}|{l}" --locked --offline
$crates = @{}
foreach ($line in $tree) {
    $line = $line -replace " \(\*\)$", ""
    if ($line -notmatch "^(\S+) v(\S+)(?: \((.+)\))?\|(.*)$") { continue }
    $key = "$($Matches[1])@$($Matches[2])"
    if (-not $crates.ContainsKey($key)) {
        $crates[$key] = [pscustomobject]@{ Name = $Matches[1]; Version = $Matches[2]; Path = $Matches[3]; License = $Matches[4].Trim() }
    }
}

$registry = Get-ChildItem -Directory -Path (Join-Path ($env:CARGO_HOME ?? "$env:USERPROFILE\.cargo") "registry\src") | Select-Object -First 1
$preferred = @("MIT", "Apache-2.0", "BSD-3-Clause", "BSD-2-Clause", "ISC", "Zlib", "0BSD", "Unlicense", "CC0-1.0", "BSL-1.0")
$slintChoice = "LicenseRef-Slint-Royalty-free-2.0"

# SPDX 運算式中選用的授權：OR 選優先順序最高者（Slint 一律選 Royalty-free 2.0），AND 全部列入
function Select-License([string] $expr) {
    $expr = $expr -replace "\s*/\s*", " OR "
    $parts = @()
    foreach ($andPart in ($expr -split "\s+AND\s+")) {
        $choices = @(($andPart -replace "[()]", "") -split "\s+OR\s+" | ForEach-Object { $_.Trim() } | Where-Object { $_ })
        if ($choices -contains $slintChoice) { $parts += $slintChoice; continue }
        $pick = $preferred | Where-Object { $choices -contains $_ } | Select-Object -First 1
        $parts += $(if ($pick) { $pick } else { $choices[0] })
    }
    $parts -join " AND "
}

$used = [Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
$rustEntries = foreach ($c in ($crates.Values | Sort-Object Name, Version)) {
    $chosen = Select-License $c.License
    foreach ($id in ($chosen -split " AND ")) { [void]$used.Add($id) }
    $dir = if ($c.Path) { $c.Path } else { Join-Path $registry.FullName "$($c.Name)-$($c.Version)" }
    $files = @()
    if ($c.Path -and $c.Path.StartsWith($slintSrc, [StringComparison]::OrdinalIgnoreCase) -and $chosen -eq $slintChoice) {
        $files = @("licenses/slint/LICENSE.md", "licenses/slint/$slintChoice.md")  # Slint 本身的 crate
    } elseif (Test-Path -LiteralPath $dir) {
        $found = Get-ChildItem -LiteralPath $dir -File | Where-Object { $_.Name -match "^(LICEN[SC]E|COPYING|COPYRIGHT|NOTICE|UNLICENSE|AUTHORS)" }
        foreach ($f in $found) { $files += Copy-License $f.FullName "rust\$($c.Name)-$($c.Version)\$($f.Name)" }
    }
    # 套件沒有附授權檔時，以 Cargo.toml 的 authors 作為著作權人（授權條文見 licenses/spdx/）
    $authors = ""
    $toml = Join-Path $dir "Cargo.toml"
    if ($files.Count -eq 0 -and (Test-Path -LiteralPath $toml)) {
        $am = [regex]::Match((Get-Content -Raw -LiteralPath $toml), '(?ms)^authors\s*=\s*\[(.*?)\]')
        if ($am.Success) { $authors = (([regex]::Matches($am.Groups[1].Value, '"([^"]*)"') | ForEach-Object { $_.Groups[1].Value }) -join ", ") }
    }
    [pscustomobject]@{ Crate = $c; Chosen = $chosen; Files = $files; Authors = $authors }
}

# --- 原廠授權檔 ---------------------------------------------------------------
$macLicense = Copy-License (Join-Path $root "third_party\MAC_SDK\License.txt") "monkeys-audio\License.txt"
$slintLicense = Copy-License (Join-Path $slintSrc "LICENSE.md") "slint\LICENSE.md"
$slintRf = Copy-License (Join-Path $slintSrc "LICENSES\$slintChoice.md") "slint\$slintChoice.md"

$skiaRoot = Join-Path (Get-ChildItem -Directory -Path $registry.FullName -Filter "skia-bindings-*" |
    Where-Object { $crates.ContainsKey("skia-bindings@" + ($_.Name -replace "^skia-bindings-", "")) } | Select-Object -First 1).FullName "skia"
$skiaVersion = ($crates.Values | Where-Object Name -eq "skia-bindings").Version
$skiaLicense = Copy-License (Join-Path $skiaRoot "LICENSE") "skia\LICENSE"
# Skia 預建檔（rust-skia，特徵 d3d、gl、jpegd、jpege、pdf）可能含的第三方程式庫；保守列入
$skiaThirdParty = [ordered]@{
    "zlib"             = @{ Files = @("LICENSE"); License = "Zlib"; Use = "PDF output, PNG" }
    "libpng"           = @{ Files = @("LICENSE"); License = "libpng-2.0"; Use = "PNG codec" }
    "libjpeg-turbo"    = @{ Files = @("LICENSE.md"); License = "IJG AND BSD-3-Clause AND Zlib"; Use = "JPEG codec" }
    "wuffs"            = @{ Files = @("LICENSE", "LICENSE-APACHE", "LICENSE-MIT"); License = "Apache-2.0 OR MIT"; Use = "GIF codec" }
    "expat"            = @{ Files = @("expat\COPYING"); License = "MIT"; Use = "XML (XMP metadata)" }
    "d3d12allocator"   = @{ Files = @("LICENSE.txt", "NOTICES.txt"); License = "MIT"; Use = "Direct3D 12 backend" }
}
$skiaEntries = foreach ($name in $skiaThirdParty.Keys) {
    $info = $skiaThirdParty[$name]
    $files = foreach ($f in $info.Files) {
        $src = Join-Path $skiaRoot "third_party\externals\$name\$f"
        if (Test-Path -LiteralPath $src) { Copy-License $src "skia\third_party\$name\$(Split-Path -Leaf $f)" }
    }
    [pscustomobject]@{ Name = $name; License = $info.License; Use = $info.Use; Files = @($files) }
}

# WiX UI（只在 MSI 內；安裝精靈的對話方塊與點陣圖）
$wixVersion = (& wix --version).Trim()
$wixLicense = Copy-License (Join-Path $LicenseLibrary "MS-RL.txt") "wix\MS-RL.txt"

# SPDX 條文（Rust 套件選用的授權）
$spdxFiles = @{}
foreach ($id in $used) {
    if ($id -eq $slintChoice) { continue }
    $src = Join-Path $LicenseLibrary "$id.txt"
    if (-not (Test-Path -LiteralPath $src)) { throw "D:\licenses 缺少 $id.txt，請先依 D:\licenses\README.md 補齊" }
    $spdxFiles[$id] = Copy-License $src "spdx\$id.txt"
}

# --- THIRD_PARTY_NOTICES.txt ---------------------------------------------------
$crt = foreach ($dll in $CrtDlls) {
    $item = Get-Item -LiteralPath $dll
    [pscustomobject]@{ Name = $item.Name; Version = $item.VersionInfo.FileVersion; Source = ($item.DirectoryName -replace "^.*\\(VC\\Redist\\)", '$1') }
}
$sb = [Text.StringBuilder]::new()
function Add([string] $text = "") { [void]$sb.AppendLine($text) }
$rule = "=" * 78
Add "APE Studio $appVersion - Third-party notices"
Add "APE Studio $appVersion 第三方元件授權聲明"
Add $rule
Add ""
Add "APE Studio's own source code is licensed under the MIT License (see LICENSE)."
Add "The third-party components below are NOT covered by that MIT License; each one"
Add "remains under its own license. Full license texts are in the licenses/ folder."
Add ""
Add "APE Studio 自有程式碼採用 MIT 授權（見 LICENSE）。以下第三方元件不屬於本專案的"
Add "MIT 授權範圍，各自適用其原始授權；完整條文在 licenses/ 資料夾。"
Add ""
Add $rule
Add "1. Monkey's Audio SDK $macVersion"
Add $rule
Add "Copyright 2000-2027 Matthew T. Ashland. All rights reserved."
Add "License: BSD-3-Clause (Monkey's Audio License Agreement)"
Add "Source: https://www.monkeysaudio.com/ (MAC_1361_SDK.zip, unmodified source files)"
Add "Used in: ape-studio.exe, ape-studio-cli.exe (statically linked)"
Add "License text: $macLicense"
Add ""
Add $rule
Add "2. Slint $slintVersion"
Add $rule
Add "Copyright SixtyFPS GmbH and Slint contributors."
Add "Slint is available under GPL-3.0-only OR LicenseRef-Slint-Royalty-free-2.0 OR"
Add "LicenseRef-Slint-Software-3.0. APE Studio uses Slint under the"
Add "Slint Royalty-free Desktop, Mobile, and Web Applications License, version 2.0."
Add "Attribution: the AboutSlint widget is shown on the About page (section 2(a))."
Add ""
Add "License assessment for this release: slint_cpp.dll is the Slint C++ runtime"
Add "library. Slint's own documentation instructs C++ applications on Windows to place"
Add "slint_cpp.dll next to the executable; APE Studio ships it only as part of the"
Add "APE Studio desktop application (section 1), never on its own. APE Studio does not"
Add "make Slint's APIs available to third parties (section 3): it has no plugin,"
Add "scripting, SDK or other interface built on Slint, and the DLL is not documented"
Add "or supported for use by other programs. APE Studio therefore relies on the"
Add "Royalty-free License 2.0."
Add ""
Add "Confirmation from the Slint project: the question was asked publicly in Slint's"
Add "official GitHub Discussions (#15247). On 2026-11-30 Slint maintainer ogoffart"
Add "answered, in the accepted answer, that shipping slint_cpp.dll"
Add "is fine and is the normal way to distribute an application, and is not"
Add "considered in itself as exposing the APIs:"
Add "  https://github.com/slint-ui/slint/discussions/15247#discussioncomment-20034635"
Add "Source: https://github.com/slint-ui/slint (tag v$slintVersion, unmodified)"
Add "Used in: slint_cpp.dll"
Add "License texts: $slintLicense, $slintRf"
Add ""
Add $rule
Add "3. Skia (via rust-skia skia-bindings $skiaVersion, prebuilt binaries)"
Add $rule
Add "Copyright (c) 2011 Google Inc. All rights reserved."
Add "License: BSD-3-Clause"
Add "Source: https://skia.org/ ; https://github.com/rust-skia/rust-skia"
Add "Used in: slint_cpp.dll (Skia renderer)"
Add "License text: $skiaLicense"
Add ""
Add "Libraries that the Skia binaries may contain (features d3d, gl, jpegd, jpege, pdf)."
Add "Listed conservatively; license files are copied unmodified from the Skia source"
Add "tree shipped with skia-bindings ${skiaVersion}:"
foreach ($e in $skiaEntries) {
    Add ("  - {0,-15} {1,-32} {2}" -f $e.Name, $e.License, $e.Use)
    foreach ($f in $e.Files) { Add "      $f" }
}
Add ""
Add $rule
Add "4. Rust crates linked into slint_cpp.dll ($($rustEntries.Count) crates)"
Add $rule
Add "Determined with: cargo tree -p slint-cpp --features $features"
Add "  --target x86_64-pc-windows-msvc -e normal,no-proc-macro (Slint's Cargo.lock)."
Add "Where a crate offers a choice (OR), the license used is shown after '->'."
Add "License files shipped by each crate are copied unmodified to licenses/rust/;"
Add "the standard license texts are in licenses/spdx/."
Add ""
foreach ($e in $rustEntries) {
    $c = $e.Crate
    $source = if ($c.Path) { "Slint source tree" } else { "crates.io" }
    Add ("{0} {1}  [{2}]" -f $c.Name, $c.Version, $source)
    Add ("    {0}  ->  {1}" -f $c.License, $e.Chosen)
    foreach ($f in $e.Files) { Add "    $f" }
    if ($e.Files.Count -eq 0) {
        $who = if ($e.Authors) { $e.Authors } else { "the $($c.Name) authors" }
        Add "    Copyright (c) $who. No license file in the package; see licenses/spdx/."
    }
}
Add ""
Add "Standard license texts (licenses/spdx/):"
foreach ($id in $spdxFiles.Keys | Sort-Object) { Add "  $id  $($spdxFiles[$id])" }
Add ""
Add $rule
Add "5. Microsoft Visual C++ Runtime (app-local, ape-studio.exe only)"
Add $rule
foreach ($f in $crt) { Add ("  {0,-28} {1,-16} {2}" -f $f.Name, $f.Version, $f.Source) }
Add ""
Add "Copyright (c) Microsoft Corporation. These files are redistributed unmodified as"
Add "Distributable Code under the Microsoft Visual Studio Community 2026 license terms."
Add "Basis: ""Distributable Code for Microsoft Visual Studio 2026"" - the folder entry"
Add "[VisualStudioFolder]\VC\redist (files within the folder and its subfolders, except"
Add "debug_nonredist, may be distributed unmodified with your program)."
Add "  https://learn.microsoft.com/visualstudio/releases/2026/redistribution"
Add "  (page date 2025-11-11; referenced by Licenses\1033\Redist.txt of Visual Studio)"
Add "Only the files the program needs (dumpbin /dependents) are included. No files from"
Add "debug_nonredist are included. The VC_redist installer is not used."
Add ""
Add "Defensive notice: Microsoft does not explicitly describe how open-source projects"
Add "distributing a free Portable ZIP or MSI should present these terms to end users."
Add "APE Studio follows the published terms on a best-effort basis and does not claim"
Add "Microsoft's endorsement or guarantee of full compliance. These files remain the"
Add "property of Microsoft and are not covered by APE Studio's MIT License."
Add "UCRT (api-ms-win-crt-*.dll) is part of Windows 10 and later and is not shipped."
Add ""
Add $rule
Add "6. WiX Toolset $wixVersion (MSI installer only)"
Add $rule
Add "The MSI installer is built with WiX Toolset and uses the standard WixUI dialogs"
Add "(WixToolset.UI.wixext). WiX Toolset is licensed under the Microsoft Reciprocal"
Add "License (MS-RL). Source: https://github.com/wixtoolset/wix"
Add "License text: $wixLicense"
Add ""
[IO.File]::WriteAllText((Join-Path $Out "THIRD_PARTY_NOTICES.txt"), $sb.ToString().Replace("`n", "`r`n").Replace("`r`r`n", "`r`n"), [Text.UTF8Encoding]::new($false))
Write-Host "Rust 套件 $($rustEntries.Count) 個；授權檔 $((Get-ChildItem -Recurse -File $licDir).Count) 個"
