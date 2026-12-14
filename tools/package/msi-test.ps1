# APE Studio 1.0.0 MSI 安裝、升級、維護、降版阻擋、故障回復、解除安裝測試
# （D:\tools\msi-packaging-rules.md 第 3、5、7、9 節）
#
# 必須在「以系統管理員身分執行」的 PowerShell 7 執行（perMachine 的靜默安裝需要提升權限）：
#   pwsh -File tools\package\msi-test.ps1
# 詳細記錄（msiexec /l*v）與結果摘要寫到 dist\msi-test\。測試結束時不留下 APE Studio。
#
# 動作記錄依舊版 MSI 的語言輸出（ja-JP 為「戻り値 3」），記錄掃描涵蓋英文、繁中、日文。
# 1.0.0 起只發布一個英文 MSI（ProductLanguage 1033）。0.1.0、0.1.1 各有 zh-TW（1028）、en-US（1033）、
# ja-JP（1041）三個 MSI，六個都必須能升級到 1.0.0（UpgradeCode 相同、IgnoreLanguage），降版一律被擋。
#
#   R  本機原有的安裝（若有）：實際升級到 1.0.0，沿用原位置，再解除安裝讓後續測試從乾淨狀態開始
#   A0 磁碟根目錄與 Windows 資料夾之下被拒絕
#   E  C 槽全新安裝 1.0.0 → 同版本再執行（維護模式）→ 刪檔後修復（/fa）→ 解除安裝
#   A  0.1.1 zh-TW → 1.0.0 升級 → 0.1.1 zh-TW 與 0.1.0 ja-JP 降版被擋 → 解除安裝
#   B  0.1.1 ja-JP → 故意失敗的 1.0.0 升級 → 回復為 0.1.1 ja-JP → 解除安裝
#   C  D 槽（NTFS）自訂位置 0.1.0 en-US、不選桌面捷徑 → 1.0.0 升級沿用位置與功能 → 0.1.1 en-US 降版被擋 → 解除安裝
#   H  其餘歷史 MSI（0.1.0 zh-TW、0.1.0 ja-JP、0.1.1 en-US、0.1.1 ja-JP）各自升級到 1.0.0 → 解除安裝
#   全程：只有一筆產品登錄、檔案與 1.0.0 發布資料夾逐檔相同、捷徑、安裝位置登錄、使用者設定保留、
#         記錄沒有 1926／存取被拒，「Return value 3」只出現在預期失敗的步驟。

param(
    [string] $Dist = "dist",
    [string] $CustomRoot = "D:\APE Studio MSI Test"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root

$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $admin) { throw "請以系統管理員身分執行 PowerShell 7 再執行本腳本" }

$UpgradeCode = "{495997D4-69F9-4D12-9185-356104593308}"
$NewVersion = "1.0.0"
$langCode = @{ "zh-TW" = "1028"; "en-US" = "1033"; "ja-JP" = "1041" }
$old = { param($v, $c) (Resolve-Path "$Dist\previous\$v\APE-Studio-$v-win-x64-$c.msi").Path }
$msiNew = (Resolve-Path "$Dist\APE-Studio-$NewVersion-win-x64.msi").Path
$msiFail = (Resolve-Path "$Dist\upgrade-test\rollback\APE-Studio-$NewVersion-win-x64-rollbacktest.msi").Path
$stage = (Resolve-Path "$Dist\stage\APE-Studio-$NewVersion-win-x64").Path

Add-Type -AssemblyName System.IO.Compression.FileSystem
function Get-ZipFileCount([string] $zip) {
    $archive = [IO.Compression.ZipFile]::OpenRead((Resolve-Path $zip).Path)
    try { @($archive.Entries | Where-Object { $_.Name -ne "" }).Count } finally { $archive.Dispose() }
}
$fileCounts = @{
    "0.1.0" = Get-ZipFileCount "$Dist\previous\0.1.0\APE-Studio-0.1.0-win-x64.zip"
    "0.1.1" = Get-ZipFileCount "$Dist\previous\0.1.1\APE-Studio-0.1.1-win-x64.zip"
    $NewVersion = Get-ZipFileCount "$Dist\APE-Studio-$NewVersion-win-x64.zip"
}
# 1.0.0 的發布資料夾（與 ZIP、MSI 相同）：相對路徑 → SHA-256
$stageHashes = @{}
foreach ($f in Get-ChildItem -LiteralPath $stage -Recurse -File) {
    $stageHashes[$f.FullName.Substring($stage.Length + 1)] = (Get-FileHash -LiteralPath $f.FullName).Hash
}

$logDir = Join-Path $root "$Dist\msi-test"
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
Get-ChildItem -LiteralPath $logDir -File | Remove-Item
$summary = Join-Path $logDir "result.txt"
"APE Studio $NewVersion MSI 測試 $(Get-Date -Format s)  Windows $([Environment]::OSVersion.Version)" | Set-Content $summary
"MSI：$msiNew  SHA-256 $((Get-FileHash -LiteralPath $msiNew).Hash.ToLowerInvariant())" | Add-Content $summary

$script:failures = 0
function Check([bool] $ok, [string] $what) {
    $line = "{0}  {1}" -f $(if ($ok) { "ok  " } else { "FAIL" }), $what
    Write-Host $line -ForegroundColor $(if ($ok) { "Gray" } else { "Red" })
    Add-Content $summary $line
    if (-not $ok) { $script:failures++ }
}

$script:step = 0
$script:logResults = [Collections.Generic.List[object]]::new()
function Invoke-Msi([string] $what, [string[]] $arguments, [bool] $expectFailure = $false) {
    $script:step++
    $log = Join-Path $logDir ("{0:D2}-{1}.log" -f $script:step, ($what -replace "[^\w.-]", "_"))
    $p = Start-Process msiexec.exe -ArgumentList ($arguments + @("/qn", "/norestart", "/l*v", "`"$log`"")) -Wait -PassThru
    $text = Get-Content -Raw -LiteralPath $log
    $problems = @("Error 1926", "Error 2911", "Error 1321", "Access is denied", "拒絕存取", "アクセスが拒否") | Where-Object { $text -match [regex]::Escape($_) }
    $rv3 = ([regex]::Matches($text, "(Return value 3|傳回值 ?3|戻り値 ?3)")).Count
    $script:logResults.Add([pscustomobject]@{ Log = [IO.Path]::GetFileName($log); Exit = $p.ExitCode; ReturnValue3 = $rv3; ExpectFailure = $expectFailure })
    [pscustomobject]@{ Exit = $p.ExitCode; Log = $log; Text = $text; Problems = $problems }
}

function Get-Products {
    $installer = New-Object -ComObject WindowsInstaller.Installer
    @($installer.RelatedProducts($UpgradeCode) | ForEach-Object {
        [pscustomobject]@{ Code = $_; Version = $installer.ProductInfo($_, "VersionString"); Language = $installer.ProductInfo($_, "Language") }
    })
}
function Get-InstallFolder {
    (Get-ItemProperty -Path "HKLM:\Software\Kaido-MSVC\APE Studio" -Name InstallFolder -ErrorAction SilentlyContinue).InstallFolder
}
function Test-Installed([string] $folder, [string] $version, [string] $language, [string] $what, $desktop = $true) {
    $p = @(Get-Products)
    Check ($p.Count -eq 1 -and $p[0].Version -eq $version -and $p[0].Language -eq $language) `
        "$what：只有一筆產品登錄，版本 $version、語言 $language（實際 $(($p | ForEach-Object { "$($_.Version)/$($_.Language)" }) -join ', ')）"
    $exe = Join-Path $folder "ape-studio.exe"
    Check ((Test-Path -LiteralPath $exe) -and (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -eq $version) "$what：$exe 存在，版本 $version"
    $files = @(Get-ChildItem -Recurse -File -LiteralPath $folder)
    Check ($files.Count -eq $fileCounts[$version]) "$what：安裝資料夾有 $($files.Count) 個檔案（$version 的 ZIP 為 $($fileCounts[$version])）"
    if ($version -eq $NewVersion) {
        $base = $folder.TrimEnd("\")
        $diff = @($files | Where-Object { $stageHashes[$_.FullName.Substring($base.Length + 1)] -ne (Get-FileHash -LiteralPath $_.FullName).Hash })
        Check ($diff.Count -eq 0) "$what：每個檔案的 SHA-256 與 $NewVersion 發布資料夾（ZIP）相同$(if ($diff) { '，不同：' + $diff[0].FullName })"
    }
    Check ((Get-InstallFolder) -eq ($folder.TrimEnd("\") + "\")) "$what：登錄的安裝位置為 $folder"
    Check (Test-Path -LiteralPath $startMenu) "$what：開始功能表捷徑存在"
    if ($null -ne $desktop) {
        Check ((Test-Path -LiteralPath $desktopLnk) -eq $desktop) "$what：桌面捷徑$(if ($desktop) { '存在' } else { '不存在（未選取）' })"
    }
}
function Test-Removed([string] $folder, [string] $what) {
    Check (@(Get-Products).Count -eq 0) "$what：沒有殘留的產品登錄"
    Check (-not (Test-Path -LiteralPath $folder)) "$what：安裝資料夾已移除（$folder）"
    Check (-not (Test-Path -LiteralPath $startMenu) -and -not (Test-Path -LiteralPath $desktopLnk)) "$what：捷徑已移除"
    Check ($null -eq (Get-InstallFolder)) "$what：安裝位置登錄已移除"
    Check (Test-Path -LiteralPath $marker) "$what：使用者設定資料夾保留（%APPDATA%\APE Studio）"
}
function Assert-Success($r, [string] $what) {
    Check ($r.Exit -eq 0 -and $r.Problems.Count -eq 0) "$what：msiexec 結束代碼 $($r.Exit)$(if ($r.Problems) { '，記錄含 ' + ($r.Problems -join '、') })"
}
function Assert-Downgrade([string] $v, [string] $c, [string] $folder, [string] $what, $desktop = $true) {
    $r = Invoke-Msi "$what downgrade $v $c" @("/i", "`"$(& $old $v $c)`"") $true
    Check ($r.Exit -eq 1603 -and $r.Text -match "WIX_DOWNGRADE_DETECTED") "$what $v $c 降版被阻擋（結束代碼 $($r.Exit)，預期 1603，WIX_DOWNGRADE_DETECTED）"
    Test-Installed $folder $NewVersion "1033" "$what 降版失敗後" $desktop
}
function Uninstall-All([string] $folder, [string] $what) {
    $r = Invoke-Msi "$what uninstall" @("/x", (Get-Products)[0].Code)
    Assert-Success $r "$what 解除安裝"
    Test-Removed $folder $what
}

$pf = Join-Path $env:ProgramFiles "APE Studio"
$startMenu = Join-Path $env:ProgramData "Microsoft\Windows\Start Menu\Programs\APE Studio.lnk"
$desktopLnk = Join-Path $env:PUBLIC "Desktop\APE Studio.lnk"

# 使用者設定：放一個標記檔，確認安裝、升級、解除安裝都不會動到
$userData = Join-Path $env:APPDATA "APE Studio"
$createdUserData = -not (Test-Path -LiteralPath $userData)
New-Item -ItemType Directory -Force -Path $userData | Out-Null
$marker = Join-Path $userData "msi-test-marker.txt"
"MSI 測試標記，可刪除" | Set-Content $marker

# --- R. 本機原有的安裝：實際升級 ------------------------------------------------------
$existing = @(Get-Products)
if ($existing.Count -gt 1) { throw "已有 $($existing.Count) 筆 APE Studio 產品登錄，請先處理" }
if ($existing.Count -eq 1) {
    $e = $existing[0]
    $folder = Get-InstallFolder
    $hadDesktop = Test-Path -LiteralPath $desktopLnk
    Add-Content $summary "本機原有安裝：$($e.Version)／語言 $($e.Language)／$folder／桌面捷徑 $hadDesktop"
    if (Get-Process ape-studio -ErrorAction SilentlyContinue) { throw "請先關閉 APE Studio 再測試" }
    if ([version]$e.Version -gt [version]$NewVersion) { throw "已安裝 $($e.Version)，請先解除安裝再測試" }
    if ($e.Version -eq $NewVersion) {
        # 已裝好同版本（例如手動升級過）：先檢查後解除安裝，測試結束時以相同位置與捷徑選擇裝回（Z）
        Test-Installed $folder.TrimEnd("\") $NewVersion "1033" "R0 本機原有 $NewVersion" $hadDesktop
        $restore = @{ Folder = $folder; Desktop = $hadDesktop }
    } else {
        $r = Invoke-Msi "R1 upgrade existing $($e.Version) $($e.Language)" @("/i", "`"$msiNew`"")
        Assert-Success $r "R1 本機原有 $($e.Version)（語言 $($e.Language)）實際升級到 $NewVersion"
        Test-Installed $folder.TrimEnd("\") $NewVersion "1033" "R1 沿用原位置與功能" $hadDesktop
    }
    Uninstall-All $folder.TrimEnd("\") "R2"
}

# --- A0. 安裝位置檢查：磁碟根目錄與 Windows 資料夾被拒絕，不變更任何東西 ----------------------
$rootDir = $CustomRoot.Substring(0, 3)
foreach ($bad in @($rootDir, (Join-Path $env:windir "APE Studio Test\"))) {
    $r = Invoke-Msi "A0 reject $bad" @("/i", "`"$msiNew`"", "INSTALLFOLDER=`"$bad`"") $true
    Check ($r.Exit -eq 1603 -and $r.Text -match "RejectInstallFolder" -and @(Get-Products).Count -eq 0 -and
           -not (Test-Path -LiteralPath (Join-Path $bad "ape-studio.exe"))) "A0 拒絕安裝到 $bad（結束代碼 $($r.Exit)，沒有安裝任何東西）"
}

# --- E. 全新安裝、同版本維護、修復 ------------------------------------------------------
$r = Invoke-Msi "E1 fresh install $NewVersion" @("/i", "`"$msiNew`"")
Assert-Success $r "E1 C 槽全新安裝 $NewVersion"
Test-Installed $pf $NewVersion "1033" "E1"
$r = Invoke-Msi "E2 same version again" @("/i", "`"$msiNew`"")
Assert-Success $r "E2 同版本再執行同一個 MSI（維護模式）"
Test-Installed $pf $NewVersion "1033" "E2"
Remove-Item -LiteralPath (Join-Path $pf "README.md"), (Join-Path $pf "docs\cli.md")
$r = Invoke-Msi "E3 repair" @("/fa", "`"$msiNew`"")
Assert-Success $r "E3 刪除 README.md、docs\cli.md 後修復（/fa）"
Test-Installed $pf $NewVersion "1033" "E3 修復後"
Uninstall-All $pf "E4"

# --- A. 0.1.1 zh-TW → 1.0.0、降版阻擋 ---------------------------------------------------------
$r = Invoke-Msi "A1 install 0.1.1 zh-TW" @("/i", "`"$(& $old '0.1.1' 'zh-TW')`"")
Assert-Success $r "A1 C 槽安裝 0.1.1 zh-TW"
Test-Installed $pf "0.1.1" "1028" "A1"
$r = Invoke-Msi "A2 upgrade $NewVersion" @("/i", "`"$msiNew`"")
Assert-Success $r "A2 0.1.1 zh-TW 升級到 $NewVersion（英文 MSI）"
Test-Installed $pf $NewVersion "1033" "A2"
Assert-Downgrade "0.1.1" "zh-TW" $pf "A3"
Assert-Downgrade "0.1.0" "ja-JP" $pf "A4"
Uninstall-All $pf "A5"

# --- B. 升級故障回復 -------------------------------------------------------------
$r = Invoke-Msi "B1 install 0.1.1 ja-JP" @("/i", "`"$(& $old '0.1.1' 'ja-JP')`"")
Assert-Success $r "B1 安裝 0.1.1 ja-JP"
$before = (Get-FileHash -LiteralPath (Join-Path $pf "ape-studio.exe")).Hash
$r = Invoke-Msi "B2 failing upgrade" @("/i", "`"$msiFail`"") $true
Check ($r.Exit -eq 1603 -and $r.Text -match "RollbackTestFail") "B2 升級在 InstallFinalize 前故意失敗（結束代碼 $($r.Exit)，預期 1603）"
Test-Installed $pf "0.1.1" "1041" "B2 回復後"
Check ((Get-FileHash -LiteralPath (Join-Path $pf "ape-studio.exe")).Hash -eq $before) "B2 回復後 ape-studio.exe 與升級前相同"
$r = Invoke-Msi "B3 uninstall" @("/x", (Get-Products)[0].Code)
Assert-Success $r "B3 解除安裝"
Test-Removed $pf "B3"

# --- C. 非系統 NTFS 磁碟自訂位置、不安裝桌面捷徑 ----------------------------------------------
$drive = Get-Volume -DriveLetter $CustomRoot.Substring(0, 1) -ErrorAction SilentlyContinue
if ($drive -and $drive.FileSystem -eq "NTFS" -and $drive.DriveType -eq "Fixed" -and $CustomRoot.Substring(0, 1) -ne $env:SystemDrive.Substring(0, 1)) {
    $custom = Join-Path $CustomRoot "APE Studio"
    $r = Invoke-Msi "C1 install 0.1.0 en-US custom" @("/i", "`"$(& $old '0.1.0' 'en-US')`"", "INSTALLFOLDER=`"$custom\`"", "ADDLOCAL=Main,StartMenu")
    Assert-Success $r "C1 自訂位置安裝 0.1.0 en-US（$custom，不選桌面捷徑）"
    Test-Installed $custom "0.1.0" "1033" "C1" $false
    $r = Invoke-Msi "C2 upgrade $NewVersion" @("/i", "`"$msiNew`"")
    Assert-Success $r "C2 升級到 $NewVersion"
    Test-Installed $custom $NewVersion "1033" "C2 沿用自訂位置與功能選擇" $false
    Check (-not (Test-Path -LiteralPath $pf)) "C2 沒有另外安裝到 Program Files"
    Assert-Downgrade "0.1.1" "en-US" $custom "C3" $false
    Uninstall-All $custom "C4"
    if ((Test-Path -LiteralPath $CustomRoot) -and @(Get-ChildItem -LiteralPath $CustomRoot -Force).Count -eq 0) { Remove-Item -LiteralPath $CustomRoot }
} else {
    Check $false "C 組略過：$CustomRoot 不在非系統的 NTFS 固定磁碟（請用 -CustomRoot 指定）"
}

# --- H. 其餘歷史 MSI 各自升級 ---------------------------------------------------------------
foreach ($h in @(@("0.1.0", "zh-TW"), @("0.1.0", "ja-JP"), @("0.1.1", "en-US"), @("0.1.1", "ja-JP"))) {
    $v, $c = $h
    $r = Invoke-Msi "H install $v $c" @("/i", "`"$(& $old $v $c)`"")
    Assert-Success $r "H 安裝 $v $c"
    Test-Installed $pf $v $langCode[$c] "H $v $c"
    $r = Invoke-Msi "H upgrade $v $c to $NewVersion" @("/i", "`"$msiNew`"")
    Assert-Success $r "H $v $c 升級到 $NewVersion"
    Test-Installed $pf $NewVersion "1033" "H $v $c → $NewVersion"
    Uninstall-All $pf "H $v $c"
}

# --- Z. 測試前已裝好 1.0.0：以原本的位置與捷徑選擇裝回 ------------------------------------------
if ($restore) {
    $features = if ($restore.Desktop) { "Main,StartMenu,Desktop" } else { "Main,StartMenu" }
    $r = Invoke-Msi "Z reinstall $NewVersion" @("/i", "`"$msiNew`"", "INSTALLFOLDER=`"$($restore.Folder)`"", "ADDLOCAL=$features")
    Assert-Success $r "Z 以原本的位置（$($restore.Folder)）裝回 $NewVersion"
    Test-Installed $restore.Folder.TrimEnd("\") $NewVersion "1033" "Z" $restore.Desktop
}

# --- 記錄掃描：失敗的動作只能出現在預期失敗的步驟 --------------------------------------------
foreach ($l in $script:logResults) {
    Check (($l.ReturnValue3 -gt 0) -eq $l.ExpectFailure) "記錄 $($l.Log)：Return value 3 出現 $($l.ReturnValue3) 次（$(if ($l.ExpectFailure) { '預期失敗' } else { '預期成功' })）"
}

# 清理：只刪除本腳本建立的標記檔（與本腳本建立的空資料夾）
Remove-Item -LiteralPath $marker
if ($createdUserData -and @(Get-ChildItem -LiteralPath $userData -Force).Count -eq 0) { Remove-Item -LiteralPath $userData }

Add-Content $summary ""
Add-Content $summary $(if ($script:failures -eq 0) { "全部通過" } else { "$($script:failures) 項失敗" })
Write-Host ""
Write-Host "結果：$summary"
if ($script:failures -gt 0) { exit 1 }
