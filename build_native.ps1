# build_native.ps1 — Trình biên dịch Game++ v4.0.0 Native C++20 Standalone (By NgNamm)
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$cppDir = Join-Path $root "cpp"
$distDir = Join-Path $root "dist"
if (!(Test-Path $distDir)) { New-Item -ItemType Directory -Path $distDir | Out-Null }

# Tự động tìm trình biên dịch 64-bit MinGW-w64 (WinLibs UCRT hoặc PATH)
$wlBin = "C:\Users\nguye\AppData\Local\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin"
if (Test-Path "$wlBin\x86_64-w64-mingw32-g++.exe") {
    $env:PATH = "$wlBin;$env:PATH"
}

Write-Host "[1/3] Đóng tiến trình Game++ cũ nếu đang chạy..." -ForegroundColor Cyan
Get-Process -Name "Game++" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 300

Write-Host "[2/3] Nhúng biểu tượng & thông tin phiên bản (windres)..." -ForegroundColor Cyan
Push-Location $cppDir
try {
    & windres.exe app_icon.rc -O coff -o app_icon.res
    if ($LASTEXITCODE -ne 0) { throw "windres failed with code $LASTEXITCODE" }

    Write-Host "[3/3] Biên dịch lõi C++20 tối ưu hóa kích thước & tốc độ (-O2 -s -static)..." -ForegroundColor Cyan
    $outExe = Join-Path $distDir "Game++.exe"
    & x86_64-w64-mingw32-g++.exe -std=c++20 -O2 -s -mwindows -municode `
        -static -static-libgcc -static-libstdc++ `
        -I"$cppDir" main.cpp app_icon.res -o "$outExe" `
        -lgdi32 -lgdiplus -luser32 -lshell32 -lole32 -loleaut32 -luuid `
        -ldwmapi -lshlwapi -lpdh -lwinhttp -ladvapi32 -lcomdlg32 -lversion -lpsapi
    if ($LASTEXITCODE -ne 0) { throw "g++ build failed with code $LASTEXITCODE" }
} finally {
    Pop-Location
}

$info = Get-Item (Join-Path $distDir "Game++.exe")
$mb = [math]::Round($info.Length / 1MB, 2)
Write-Host "✅ Biên dịch thành công: $($info.FullName) ($mb MB)" -ForegroundColor Green
