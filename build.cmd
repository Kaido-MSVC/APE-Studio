@echo off
rem 用法：build.cmd [preset]   預設 release；可用 debug、release-cli
setlocal
set "PRESET=%~1"
if "%PRESET%"=="" set "PRESET=release"

call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x64 -vcvars_ver=14.52 >nul || exit /b 1

cmake --preset %PRESET% || exit /b 1
cmake --build --preset %PRESET% || exit /b 1
