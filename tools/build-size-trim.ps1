# 容量量測用的裁減建置（規格第 3 節）：只量容量，不發布、不做完整功能測試。
# 用法：pwsh -File tools\build-size-trim.ps1
# 需先完成 release 建置：沿用其 Slint 原始碼（同一份 Cargo.lock）與已下載的 Skia 預建檔。

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$vcvars = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat"

# Skia 預建檔的特徵組合與 release 相同（裁減的是 Slint 功能，不影響 Skia），以 file:// 指定避免重新下載
$cache = Get-ChildItem -Path (Join-Path $root "out\build\release\cargo") -Recurse -Directory -Filter ".cache" |
    Where-Object { $_.FullName -match "skia-bindings" } | Select-Object -First 1
if (-not $cache) { throw "找不到 release 建置的 Skia 預建檔，請先執行 build.cmd release" }
$env:SKIA_BINARIES_URL = "file://" + ($cache.FullName -replace "\\", "/") + "/skia-binaries-{key}.tar.gz"
Write-Host "SKIA_BINARIES_URL=$env:SKIA_BINARIES_URL"

Push-Location $root
try {
    foreach ($preset in "size-trim1", "size-trim2") {
        cmd /c "call `"$vcvars`" x64 -vcvars_ver=14.52 >nul && cmake --preset $preset && cmake --build --preset $preset --target ape-gui"
        if ($LASTEXITCODE -ne 0) { throw "$preset 建置失敗" }
    }
} finally {
    Pop-Location
}
