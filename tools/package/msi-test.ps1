# APE Studio MSI 安裝、升級、降版阻擋、故障回復、解除安裝測試（D:\tools\msi-packaging-rules.md 第 10 節）
#
# 必須在「以系統管理員身分執行」的 PowerShell 7 執行（perMachine 的靜默安裝需要提升權限）：
#   pwsh -File tools\package\msi-test.ps1
# 執行前不可安裝任何版本的 APE Studio。測試會真的安裝與解除安裝，結束時不留下 APE Studio。
# 詳細記錄（msiexec /l*v）與結果摘要寫到 dist\msi-test\。
#
# 涵蓋（靜默模式）：C 槽預設位置全新安裝、升級、降版阻擋、同版本跨語言阻擋、解除安裝；
# 升級故障回復；非系統 NTFS 磁碟自訂位置＋跨語言升級＋不安裝桌面捷徑；使用者設定保留。
# 安裝精靈畫面、取消、UAC、安裝後啟動等需要人工操作的項目見 docs\msi-acceptance.md。

param(
    [string] $Dist = "dist",
    [string] $Culture = "zh-TW",
    [string] $CustomRoot = "D:\APE Studio MSI Test"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root

$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $admin) { throw "請以系統管理員身分執行 PowerShell 7 再執行本腳本" }

$UpgradeCode = "{495997D4-69F9-4D12-9185-356104593308}"
# 0.1.1 起：舊版為正式發布的 0.1.0（dist\previous\0.1.0\，與備份 APE-Studio-0.1.0-dist.zip 相同），
# 新版為正式的 0.1.1（dist\ 最上層）。故障回復測試用 0.1.1 程式碼另外產生（-RollbackTest，不可發布）。
$msi010 = { param($c) (Resolve-Path "$Dist\previous\0.1.0\APE-Studio-0.1.0-win-x64-$c.msi").Path }
$msi011 = { param($c) (Resolve-Path "$Dist\APE-Studio-0.1.1-win-x64-$c.msi").Path }
$msiFail = (Resolve-Path "$Dist\upgrade-test\rollback\APE-Studio-0.1.1-win-x64-rollbacktest-zh-TW.msi").Path
# 各版本安裝後應有的檔案數（與該版本的 Portable ZIP 相同）
Add-Type -AssemblyName System.IO.Compression.FileSystem
function Get-ZipFileCount([string] $zip) {
    $archive = [IO.Compression.ZipFile]::OpenRead((Resolve-Path $zip).Path)
    try { @($archive.Entries | Where-Object { $_.Name -ne "" }).Count } finally { $archive.Dispose() }
}
$fileCounts = @{
    "0.1.0" = Get-ZipFileCount "$Dist\previous\0.1.0\APE-Studio-0.1.0-win-x64.zip"
    "0.1.1" = Get-ZipFileCount "$Dist\APE-Studio-0.1.1-win-x64.zip"
}

$logDir = Join-Path $root "$Dist\msi-test"
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$summary = Join-Path $logDir "result.txt"
"APE Studio MSI 測試 $(Get-Date -Format s)  Windows $([Environment]::OSVersion.Version)" | Set-Content $summary

$script:failures = 0
function Check([bool] $ok, [string] $what) {
    $line = "{0}  {1}" -f $(if ($ok) { "ok  " } else { "FAIL" }), $what
    Write-Host $line -ForegroundColor $(if ($ok) { "Gray" } else { "Red" })
    Add-Content $summary $line
    if (-not $ok) { $script:failures++ }
}

$step = 0
function Invoke-Msi([string] $what, [string[]] $arguments) {
    $script:step++
    $log = Join-Path $logDir ("{0:D2}-{1}.log" -f $script:step, ($what -replace "[^\w.-]", "_"))
    $p = Start-Process msiexec.exe -ArgumentList ($arguments + @("/qn", "/norestart", "/l*v", "`"$log`"")) -Wait -PassThru
    $text = Get-Content -Raw -LiteralPath $log
    $problems = @("Error 1926", "Access is denied", "拒絕存取") | Where-Object { $text -match [regex]::Escape($_) }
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
function Test-Installed([string] $folder, [string] $version, [string] $what, [bool] $desktop = $true) {
    $p = @(Get-Products)
    Check ($p.Count -eq 1 -and $p[0].Version -eq $version) "$what：只有一筆產品登錄，版本 $version（實際 $(($p | ForEach-Object { "$($_.Version)/$($_.Language)" }) -join ', ')）"
    $exe = Join-Path $folder "ape-studio.exe"
    Check ((Test-Path -LiteralPath $exe) -and (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -eq $version.Substring(0, 5)) "$what：$exe 存在"
    $expected = $fileCounts[$version]
    Check (@(Get-ChildItem -Recurse -File -LiteralPath $folder).Count -eq $expected) "$what：安裝資料夾有 $expected 個檔案（與 $version 的 ZIP 相同）"
    Check ((Get-InstallFolder) -eq ($folder.TrimEnd("\") + "\")) "$what：登錄的安裝位置為 $folder"
    Check (Test-Path -LiteralPath $startMenu) "$what：開始功能表捷徑存在"
    Check ((Test-Path -LiteralPath $desktopLnk) -eq $desktop) "$what：桌面捷徑$(if ($desktop) { '存在' } else { '不存在（未選取）' })"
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

$pf = Join-Path $env:ProgramFiles "APE Studio"
$startMenu = Join-Path $env:ProgramData "Microsoft\Windows\Start Menu\Programs\APE Studio.lnk"
$desktopLnk = Join-Path $env:PUBLIC "Desktop\APE Studio.lnk"
if (@(Get-Products).Count -gt 0) { throw "已安裝 APE Studio，請先解除安裝再測試" }

# 使用者設定：放一個標記檔，確認安裝、升級、解除安裝都不會動到
$userData = Join-Path $env:APPDATA "APE Studio"
$createdUserData = -not (Test-Path -LiteralPath $userData)
New-Item -ItemType Directory -Force -Path $userData | Out-Null
$marker = Join-Path $userData "msi-test-marker.txt"
"MSI 測試標記，可刪除" | Set-Content $marker

$other = if ($Culture -eq "en-US") { "ja-JP" } else { "en-US" }

# --- A0. 安裝位置檢查：磁碟根目錄與 Windows 資料夾被拒絕，不變更任何東西 ----------------------
$rootDir = $CustomRoot.Substring(0, 3)
foreach ($bad in @($rootDir, (Join-Path $env:windir "APE Studio Test\"))) {
    $r = Invoke-Msi "A0 reject $bad" @("/i", "`"$(& $msi010 $Culture)`"", "INSTALLFOLDER=`"$bad`"")
    Check ($r.Exit -eq 1603 -and $r.Text -match "RejectInstallFolder" -and @(Get-Products).Count -eq 0 -and
           -not (Test-Path -LiteralPath (Join-Path $bad "ape-studio.exe"))) "A0 拒絕安裝到 $bad（結束代碼 $($r.Exit)，沒有安裝任何東西）"
}

# --- A. C 槽預設位置 ---------------------------------------------------------
$r = Invoke-Msi "A1 install 0.1.0 $Culture" @("/i", "`"$(& $msi010 $Culture)`"")
Assert-Success $r "A1 C 槽全新安裝 0.1.0（$Culture）"
Test-Installed $pf "0.1.0" "A1"

$r = Invoke-Msi "A2 upgrade 0.1.1 $Culture" @("/i", "`"$(& $msi011 $Culture)`"")
Assert-Success $r "A2 升級到 0.1.1"
Test-Installed $pf "0.1.1" "A2"

$r = Invoke-Msi "A3 downgrade 0.1.0 $Culture" @("/i", "`"$(& $msi010 $Culture)`"")
Check ($r.Exit -eq 1603) "A3 降版 0.1.0 被阻擋（結束代碼 $($r.Exit)，預期 1603）"
Check ($r.Text -match "WIX_DOWNGRADE_DETECTED") "A3 記錄顯示偵測到較新版本（WIX_DOWNGRADE_DETECTED）"
Test-Installed $pf "0.1.1" "A3 降版失敗後"

$r = Invoke-Msi "A4 same version $other" @("/i", "`"$(& $msi011 $other)`"")
Check ($r.Exit -eq 1638) "A4 同版本其他語言（$other）被 Windows Installer 阻擋（結束代碼 $($r.Exit)，預期 1638）"
Test-Installed $pf "0.1.1" "A4 之後"

$code = (Get-Products)[0].Code
$r = Invoke-Msi "A5 uninstall" @("/x", $code)
Assert-Success $r "A5 解除安裝"
Test-Removed $pf "A5"

# --- B. 升級故障回復 -------------------------------------------------------------
$r = Invoke-Msi "B1 install 0.1.0 $Culture" @("/i", "`"$(& $msi010 $Culture)`"")
Assert-Success $r "B1 安裝 0.1.0"
$before = (Get-FileHash -LiteralPath (Join-Path $pf "ape-studio.exe")).Hash
$r = Invoke-Msi "B2 failing upgrade" @("/i", "`"$msiFail`"")
Check ($r.Exit -eq 1603 -and $r.Text -match "RollbackTestFail") "B2 升級在 InstallFinalize 前故意失敗（結束代碼 $($r.Exit)，預期 1603）"
Test-Installed $pf "0.1.0" "B2 回復後"
Check ((Get-FileHash -LiteralPath (Join-Path $pf "ape-studio.exe")).Hash -eq $before) "B2 回復後 ape-studio.exe 與升級前相同"
$r = Invoke-Msi "B3 uninstall" @("/x", (Get-Products)[0].Code)
Assert-Success $r "B3 解除安裝"
Test-Removed $pf "B3"

# --- C. 非系統 NTFS 磁碟自訂位置、跨語言升級、不安裝桌面捷徑 --------------------------
$drive = Get-Volume -DriveLetter $CustomRoot.Substring(0, 1) -ErrorAction SilentlyContinue
if ($drive -and $drive.FileSystem -eq "NTFS" -and $drive.DriveType -eq "Fixed" -and $CustomRoot.Substring(0, 1) -ne $env:SystemDrive.Substring(0, 1)) {
    $custom = Join-Path $CustomRoot "APE Studio"
    $r = Invoke-Msi "C1 install 0.1.0 $other custom" @("/i", "`"$(& $msi010 $other)`"", "INSTALLFOLDER=`"$custom\`"", "ADDLOCAL=Main,StartMenu")
    Assert-Success $r "C1 自訂位置全新安裝 0.1.0（$other，$custom，不選桌面捷徑）"
    Test-Installed $custom "0.1.0" "C1" $false
    $r = Invoke-Msi "C2 upgrade 0.1.1 $Culture" @("/i", "`"$(& $msi011 $Culture)`"")
    Assert-Success $r "C2 以 $Culture 升級到 0.1.1（跨語言）"
    Test-Installed $custom "0.1.1" "C2 沿用自訂位置與功能選擇" $false
    Check (-not (Test-Path -LiteralPath $pf)) "C2 沒有另外安裝到 Program Files"
    $r = Invoke-Msi "C2b downgrade 0.1.0 $other" @("/i", "`"$(& $msi010 $other)`"")
    Check ($r.Exit -eq 1603 -and $r.Text -match "WIX_DOWNGRADE_DETECTED") "C2b 跨語言降版（$other 0.1.0）被阻擋（結束代碼 $($r.Exit)，預期 1603）"
    Test-Installed $custom "0.1.1" "C2b 降版失敗後" $false
    $r = Invoke-Msi "C3 uninstall" @("/x", (Get-Products)[0].Code)
    Assert-Success $r "C3 解除安裝"
    Test-Removed $custom "C3"
    if ((Test-Path -LiteralPath $CustomRoot) -and @(Get-ChildItem -LiteralPath $CustomRoot -Force).Count -eq 0) { Remove-Item -LiteralPath $CustomRoot }
} else {
    Check $false "C 組略過：$CustomRoot 不在非系統的 NTFS 固定磁碟（請用 -CustomRoot 指定）"
}

# 清理：只刪除本腳本建立的標記檔（與本腳本建立的空資料夾）
Remove-Item -LiteralPath $marker
if ($createdUserData -and @(Get-ChildItem -LiteralPath $userData -Force).Count -eq 0) { Remove-Item -LiteralPath $userData }

Add-Content $summary ""
Add-Content $summary $(if ($script:failures -eq 0) { "全部通過" } else { "$($script:failures) 項失敗" })
Write-Host ""
Write-Host "結果：$summary"
if ($script:failures -gt 0) { exit 1 }
