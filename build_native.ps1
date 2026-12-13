# build_native.ps1 — Trình biên dịch Game++ v4.0 Native C++20 qua CMake (By NgNamm)
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$distDir = Join-Path $root "dist"
$buildDir = Join-Path $root "build\cmake-release"
if (!(Test-Path $distDir)) { New-Item -ItemType Directory -Path $distDir | Out-Null }

# Ưu tiên WinLibs 64-bit UCRT (chứa g++, cmake, ninja) nếu có
$wlBin = "C:\Users\nguye\AppData\Local\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin"
$pyDir = "$env:LOCALAPPDATA\Programs\Python\Python312"
if (Test-Path $pyDir) { $env:PATH = "$pyDir;$env:PATH" }
if (Test-Path "$wlBin\x86_64-w64-mingw32-g++.exe") {
    $env:PATH = "$wlBin;$env:PATH"
}

Write-Host "[1/4] Đóng tiến trình Game++ cũ nếu đang chạy..." -ForegroundColor Cyan
Get-Process -Name "Game++" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 300

Write-Host "[2/4] Cấu hình CMake (Release + Binary Hardening)..." -ForegroundColor Cyan
$cmakeArgs = @("-S", $root, "-B", $buildDir, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release")
if (Test-Path "$wlBin\x86_64-w64-mingw32-g++.exe") {
    $wlFwd = $wlBin -replace '\\', '/'
    $cmakeArgs += "-DCMAKE_CXX_COMPILER=$wlFwd/x86_64-w64-mingw32-g++.exe"
    $cmakeArgs += "-DCMAKE_RC_COMPILER=$wlFwd/windres.exe"
}
& cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)" }

Write-Host "[3/4] Biên dịch Game++.exe..." -ForegroundColor Cyan
& cmake --build $buildDir --config Release
if ($LASTEXITCODE -ne 0) { throw "CMake build failed ($LASTEXITCODE)" }

$builtExe = Join-Path $buildDir "out\Game++.exe"
$outExe = Join-Path $distDir "Game++.exe"
Copy-Item $builtExe $outExe -Force

Write-Host "[4/4] Chạy bộ kiểm thử bảo mật tự động (--self-test)..." -ForegroundColor Cyan
$p = Start-Process -FilePath $outExe -ArgumentList "--self-test" -PassThru -Wait
if ($p.ExitCode -ne 0) { throw "Self-test FAILED with code $($p.ExitCode)" }

$info = Get-Item $outExe
$kb = [math]::Round($info.Length / 1KB, 1)
Write-Host "✅ Biên dịch & kiểm thử thành công: $($info.FullName) ($kb KB)" -ForegroundColor Green
