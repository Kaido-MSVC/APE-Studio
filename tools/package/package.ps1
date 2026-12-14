# APE Studio 發布封裝（規格第 11 節、D:\tools\msi-packaging-rules.md）
#
# 用法：pwsh -File tools\package\package.ps1 [-BuildDir out\build\release] [-Out dist]
# 需先以 build.cmd release 建置完成。產物：
#   <Out>\APE-Studio-<版本>-win-x64.zip            Portable ZIP
#   <Out>\APE-Studio-<版本>-win-x64.msi            MSI（單一英文安裝精靈，1.0.0 起；msi-packaging-rules 第 1、10 節）
#   <Out>\SHA256SUMS.txt                           只含上列公開發布的檔案
#   <Out>\stage\APE-Studio-<版本>-win-x64\        ZIP 與 MSI 共用的發布資料夾
#   <Out>\logs\                                   ICE 驗證輸出與檢查紀錄（不發布）

param(
    [string] $BuildDir = "out\build\release",
    [string] $Out = "dist",
    # 測試用：產生會在 InstallFinalize 前故意失敗的 MSI（檔名加 -rollbacktest），用於升級故障回復測試，不可發布
    [switch] $RollbackTest,
    # 只能與 -RollbackTest 一起使用：MSI 的版本（預設為 CMake 版本），讓測試 MSI 以升級方式安裝在舊版之上
    [string] $MsiVersion = ""
)
if ($MsiVersion -and -not $RollbackTest) { throw "-MsiVersion 只能用於 -RollbackTest" }

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root
$BuildDir = (Resolve-Path $BuildDir).Path
$bin = Join-Path $BuildDir "bin"
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$logs = Join-Path $Out "logs"
New-Item -ItemType Directory -Force -Path $logs | Out-Null
Get-ChildItem -LiteralPath $logs -File | Remove-Item

# --- 版本：CMake project()、EXE 版本資源、MSI ProductVersion、檔名必須一致 -------------
$version = [regex]::Match((Get-Content -Raw "CMakeLists.txt"), "project\(APEStudio\s+VERSION\s+(\d+\.\d+\.\d+)").Groups[1].Value
foreach ($exe in "ape-studio.exe", "ape-studio-cli.exe") {
    $info = (Get-Item (Join-Path $bin $exe)).VersionInfo
    if ($info.ProductVersion -ne $version -or $info.CompanyName -ne "Kaido-MSVC") {
        throw "$exe 的版本資源（$($info.ProductVersion)、$($info.CompanyName)）與 CMake 版本 $version 不符，請重新建置"
    }
}
if ($MsiVersion) { $version = $MsiVersion }
$name = "APE-Studio-$version-win-x64"
Write-Host "版本 $version$(if ($RollbackTest) { '（故障回復測試用，不可發布）' })"

# --- VC++ Runtime：依 dumpbin /dependents 的實測結果，只放需要的檔案（規格 11.2） -------------
$vs = "C:\Program Files\Microsoft Visual Studio\18\Community"
$crtDir = Get-ChildItem -Directory "$vs\VC\Redist\MSVC" | Where-Object Name -match "^\d+\.\d+\.\d+$" |
    Sort-Object { [version]$_.Name } | Select-Object -Last 1 | ForEach-Object { Join-Path $_.FullName "x64\Microsoft.VC145.CRT" }
$dumpbin = Get-ChildItem "$vs\VC\Tools\MSVC\14.52.*\bin\Hostx64\x64\dumpbin.exe" | Select-Object -First 1
$crtAvailable = Get-ChildItem -File $crtDir -Filter *.dll | ForEach-Object { $_.Name.ToLowerInvariant() }
$deps = foreach ($f in "ape-studio.exe", "slint_cpp.dll", "ape-studio-cli.exe") {
    $text = & $dumpbin.FullName /nologo /dependents (Join-Path $bin $f)
    $list = @($text | Where-Object { $_ -match "^\s+\S+\.dll\s*$" } | ForEach-Object { $_.Trim().ToLowerInvariant() })
    "$f`: $($list -join ', ')" | Add-Content (Join-Path $logs "dependents.txt")
    $list
}
$crtNeeded = @($deps | Sort-Object -Unique | Where-Object { $crtAvailable -contains $_ })
if ($crtNeeded.Count -eq 0) { throw "dumpbin 沒有找到 VC++ Runtime 相依，請確認建置結果" }
Write-Host "VC++ Runtime（$crtDir）：$($crtNeeded -join ', ')"

# --- 發布資料夾 ---------------------------------------------------------------
$stage = Join-Path $Out "stage\$name"
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
New-Item -ItemType Directory -Force -Path (Join-Path $stage "docs") | Out-Null
foreach ($f in "ape-studio.exe", "ape-studio-cli.exe", "slint_cpp.dll") { Copy-Item (Join-Path $bin $f) $stage }
foreach ($f in $crtNeeded) { Copy-Item (Join-Path $crtDir $f) $stage }
Copy-Item "LICENSE", "README.md", "CHANGELOG.md" $stage
Copy-Item "docs\cli.md" (Join-Path $stage "docs")
& pwsh -NoProfile -File (Join-Path $PSScriptRoot "collect-licenses.ps1") -BuildDir $BuildDir -Out $stage `
    -CrtDir $crtDir -CrtNames ($crtNeeded -join ";")
if ($LASTEXITCODE -ne 0) { throw "授權文件收集失敗" }

# --- Portable ZIP -------------------------------------------------------------
# 故障回復測試用的建置不產生 ZIP：避免出現與正式版同名、內容卻不同的檔案
$zip = Join-Path $Out "$name.zip"
if (-not $RollbackTest) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip }
    [IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, [IO.Compression.CompressionLevel]::Optimal, $true)
    Write-Host "ZIP：$zip"
}

# --- MSI ----------------------------------------------------------------------
# ProductCode：由版本產生的固定 GUID（UUID v5），新版本自動不同。
function New-NameGuid([guid] $namespace, [string] $text) {
    $ns = $namespace.ToByteArray()
    [Array]::Reverse($ns, 0, 4); [Array]::Reverse($ns, 4, 2); [Array]::Reverse($ns, 6, 2)
    $hash = [Security.Cryptography.SHA1]::HashData([byte[]]($ns + [Text.Encoding]::UTF8.GetBytes($text)))
    $b = $hash[0..15]
    $b[6] = ($b[6] -band 0x0F) -bor 0x50
    $b[8] = ($b[8] -band 0x3F) -bor 0x80
    [Array]::Reverse($b, 0, 4); [Array]::Reverse($b, 4, 2); [Array]::Reverse($b, 6, 2)
    ([guid]::new([byte[]]$b)).ToString().ToUpperInvariant()
}
$productCode = New-NameGuid "B1A0B9C0-8DD1-4116-9E10-9BA308180FCD" "APE Studio/x64/$version"
Write-Host "ProductCode $productCode"

# 1.0.0 起只產生英文 MSI。0.1.x 曾發布 zh-TW（1028）、en-US（1033）、ja-JP（1041）三種 MSI，
# 因此 MajorUpgrade 仍維持 IgnoreLanguage，讓三種語言的舊版都能升級與被阻擋降版。
$msis = foreach ($culture in @("en-US")) {
    $msi = Join-Path $Out $(if ($RollbackTest) { "$name-rollbacktest.msi" } else { "$name.msi" })
    $testDefine = if ($RollbackTest) { @("-d", "RollbackTest=1") } else { @() }
    & wix build "installer\Package.wxs" -loc "installer\Package.$culture.wxl" -culture $culture @testDefine `
        -ext WixToolset.UI.wixext -arch x64 -nologo `
        -d "ProductVersion=$version" -d "ProductCode=$productCode" -d "StageDir=$stage" `
        -d "IconFile=$root\ape-gui\res\app.ico" -d "LicenseRtf=$root\installer\License.rtf" `
        -intermediateFolder (Join-Path $Out "obj\$culture") -pdb (Join-Path $Out "obj\$culture\$([IO.Path]::GetFileNameWithoutExtension($msi)).wixpdb") `
        -o $msi | Out-Host
    # ICE 驗證：警告與錯誤都保存；錯誤會使 wix 回傳非 0
    $ice = & wix msi validate -nologo $msi 2>&1 | ForEach-Object { "$_" }
    $iceText = @($ice | Where-Object { $_ })
    $(if ($iceText.Count -eq 0) { "wix msi validate：沒有 ICE 錯誤或警告（$(Get-Date -Format s)）" } else { $iceText }) |
        Set-Content (Join-Path $logs "ice-$culture.txt")
    Write-Host "MSI：$msi（ICE 訊息 $(@($ice | Where-Object { $_ }).Count) 行）"
    # Upgrade 資料表的 Language 必須為空，0.1.x 三種語言的舊版才能升級與阻擋降版（MajorUpgrade IgnoreLanguage）
    # 在子程序查詢：Windows Installer 的 COM 物件會讓資料庫保持開啟，之後 7-Zip 無法讀取 MSI
    $query = '$i = New-Object -ComObject WindowsInstaller.Installer; ' +
             '$db = $i.GetType().InvokeMember("OpenDatabase", "InvokeMethod", $null, $i, @($args[0], 0)); ' +
             '$v = $db.OpenView("SELECT ``ActionProperty``, ``Language`` FROM ``Upgrade``"); $v.Execute(); ' +
             'while ($r = $v.Fetch()) { "$($r.StringData(1))=$($r.StringData(2))" }'
    $upgradeRows = & pwsh -NoProfile -Command "& { $query }" ([string]$msi)
    $limited = @($upgradeRows | Where-Object { $_ -notmatch "=$" })
    if (@($upgradeRows).Count -eq 0 -or $limited.Count -gt 0) {
        throw "$msi 的 Upgrade 資料表限定了語言（$($upgradeRows -join '; ')），跨語言升級會失效"
    }
    # 識別資訊：UpgradeCode 必須與 0.1.x 相同、ProductLanguage 為 1033、ProductVersion 與檔名一致
    $propQuery = '$i = New-Object -ComObject WindowsInstaller.Installer; ' +
                 '$db = $i.GetType().InvokeMember("OpenDatabase", "InvokeMethod", $null, $i, @($args[0], 0)); ' +
                 '$v = $db.OpenView("SELECT ``Property``, ``Value`` FROM ``Property``"); $v.Execute(); ' +
                 'while ($r = $v.Fetch()) { $n = $r.StringData(1); if ($n -in "ProductCode","ProductVersion","UpgradeCode","ProductLanguage","Manufacturer","ProductName") { "$n=$($r.StringData(2))" } }; ' +
                 '$si = $db.GetType().InvokeMember("SummaryInformation", "GetProperty", $null, $db, @(0)); ' +
                 '"Template=$($si.GetType().InvokeMember("Property", "GetProperty", $null, $si, @(7)))"; ' +
                 '"PackageCode=$($si.GetType().InvokeMember("Property", "GetProperty", $null, $si, @(9)))"; ' +
                 '$u = $db.OpenView("SELECT ``UpgradeCode``, ``VersionMin``, ``VersionMax``, ``Attributes``, ``ActionProperty`` FROM ``Upgrade``"); $u.Execute(); ' +
                 'while ($r = $u.Fetch()) { "Upgrade=$($r.StringData(1)) min=$($r.StringData(2)) max=$($r.StringData(3)) attr=$($r.IntegerData(4)) $($r.StringData(5))" }'
    $props = @(& pwsh -NoProfile -Command "& { $propQuery }" ([string]$msi))
    $props | Set-Content (Join-Path $logs "msi-identity-$culture.txt")
    $expect = @("UpgradeCode={495997D4-69F9-4D12-9185-356104593308}", "ProductLanguage=1033", "ProductVersion=$version",
                "ProductCode={$productCode}", "Template=x64;1033")
    $bad = @($expect | Where-Object { $props -notcontains $_ })
    if ($bad.Count -gt 0) { throw "$msi 的識別資訊不符：$($bad -join '; ')（實際 $($props -join '; ')）" }
    $msi
}

# --- 核對 MSI 內的檔案與發布資料夾相同（SHA-256） -------------------------------------------
# 以 7-Zip 只讀解開 MSI 與其內嵌的 cabinet（檔名為 File 資料表的鍵值），回傳所有檔案的 SHA-256
function Get-MsiFileHashes([string] $msi) {
    $work = Join-Path $Out "obj\verify-$([IO.Path]::GetFileNameWithoutExtension($msi))"
    if (Test-Path $work) { Remove-Item $work -Recurse -Force }
    New-Item -ItemType Directory -Force -Path "$work\cab" | Out-Null
    & "C:\Program Files\7-Zip\7z.exe" x -y -bso0 -bsp0 "-o$work" $msi | Out-Host
    # 7-Zip 直接把內嵌 cabinet 的檔案解到最上層；若改成另外的 .cab 串流，再解一次
    $cabs = @(Get-ChildItem -LiteralPath $work -File -Filter *.cab)
    foreach ($cab in $cabs) { & "C:\Program Files\7-Zip\7z.exe" x -y -bso0 -bsp0 "-o$work\cab" $cab.FullName | Out-Host }
    $source = if ($cabs.Count -gt 0) { "$work\cab" } else { $work }
    $list = [Collections.Generic.List[string]]::new()
    foreach ($f in Get-ChildItem -LiteralPath $source -File | Where-Object { $_.Name -notmatch "^[\[!]" }) {
        $list.Add((Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash)
    }
    return , $list
}
# 主要執行檔與共用檔逐一比對；整個發布資料夾的檔案數也要與 MSI 相同
$stageFiles = @(Get-ChildItem -LiteralPath $stage -Recurse -File)
$checkFiles = @("ape-studio.exe", "ape-studio-cli.exe", "slint_cpp.dll") + $crtNeeded + @("THIRD_PARTY_NOTICES.txt", "LICENSE")
$report = @()
foreach ($msi in $msis) {
    $inMsi = Get-MsiFileHashes $msi
    if ($inMsi.Count -ne $stageFiles.Count) { throw "$msi 有 $($inMsi.Count) 個檔案，發布資料夾有 $($stageFiles.Count) 個" }
    foreach ($f in $checkFiles) {
        $expected = (Get-FileHash -LiteralPath (Join-Path $stage $f) -Algorithm SHA256).Hash
        $same = $inMsi.Contains($expected)
        $report += "{0}  {1}  {2}  {3}" -f $(if ($same) { "ok  " } else { "FAIL" }), [IO.Path]::GetFileName($msi), $expected.ToLowerInvariant(), $f
        if (-not $same) { throw "$msi 內的 $f 與發布資料夾不同" }
    }
    $missing = @($stageFiles | Where-Object { -not $inMsi.Contains((Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash) })
    if ($missing.Count -gt 0) { throw "$msi 缺少 $($missing.Count) 個發布資料夾的檔案，例如 $($missing[0].FullName)" }
    $report += "ok    $([IO.Path]::GetFileName($msi))  全部 $($stageFiles.Count) 個檔案的 SHA-256 都在 MSI 內"
}
$report | Set-Content (Join-Path $logs "msi-vs-zip-sha256.txt")
Write-Host "MSI 與 ZIP 內容一致：$($stageFiles.Count) 個檔案 × $($msis.Count) 個 MSI，主要檔案 $($checkFiles.Count) 個逐一比對"

# --- SHA256SUMS.txt：只含公開發布的檔案 --------------------------------------------
if ($RollbackTest) { return }
$sums = foreach ($f in @($zip) + $msis) {
    "{0} *{1}" -f (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash.ToLowerInvariant(), [IO.Path]::GetFileName($f)
}
[IO.File]::WriteAllLines((Join-Path $Out "SHA256SUMS.txt"), $sums, [Text.UTF8Encoding]::new($false))
Get-Content (Join-Path $Out "SHA256SUMS.txt")
