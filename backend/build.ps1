$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildDir = Join-Path $scriptDir "build"
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

$gpp = "C:\msys64\ucrt64\bin\g++.exe"
if (-not (Test-Path $gpp)) {
    throw "MSYS2 UCRT64 g++.exe not found at $gpp"
}

$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH

$sources = @(
    (Join-Path $scriptDir "src\config.cpp"),
    (Join-Path $scriptDir "src\security.cpp"),
    (Join-Path $scriptDir "src\http_server.cpp"),
    (Join-Path $scriptDir "database\database.cpp"),
    (Join-Path $scriptDir "services\auth_service.cpp"),
    (Join-Path $scriptDir "services\milk_service.cpp"),
    (Join-Path $scriptDir "services\order_service.cpp"),
    (Join-Path $scriptDir "services\report_service.cpp"),
    (Join-Path $scriptDir "controllers\auth_controller.cpp"),
    (Join-Path $scriptDir "controllers\atm_controller.cpp"),
    (Join-Path $scriptDir "controllers\customer_controller.cpp"),
    (Join-Path $scriptDir "controllers\admin_controller.cpp"),
    (Join-Path $scriptDir "src\main.cpp")
)

$outExe = Join-Path $buildDir "milk_atm_server.exe"

Write-Host "Compiling Smart Milk ATM C++ Backend..."
& $gpp -std=c++17 -O2 -Wall -Wextra `
    -I (Join-Path $scriptDir "include") `
    -I (Join-Path $scriptDir "models") `
    -I (Join-Path $scriptDir "database") `
    -I (Join-Path $scriptDir "services") `
    -I (Join-Path $scriptDir "controllers") `
    @sources `
    -o $outExe `
    -lmariadb -lcrypto -lws2_32

if ($LASTEXITCODE -ne 0) {
    throw "Compilation failed with exit code $LASTEXITCODE"
}

Write-Host "Build succeeded: $outExe"
