<#
    build.ps1

    Builds CreativeWaves.dll with the local Visual-Studio-free toolchain
    (MinGW-w64 + CMake + Ninja) that lives under ./toolchain.

    Usage:
        pwsh tools/build.ps1            # configure (if needed) + build
        pwsh tools/build.ps1 -Clean     # wipe the build dir first
        pwsh tools/build.ps1 -Bootstrap # (re)download the toolchain first

    The resulting DLL is written to ./build/CreativeWaves.dll.
#>
[CmdletBinding()]
param(
    [switch]$Clean,
    [switch]$Bootstrap
)

$ErrorActionPreference = 'Stop'

$Repo      = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$Toolchain = Join-Path $Repo 'toolchain'
$BuildDir  = Join-Path $Repo 'build'

$gpp      = Join-Path $Toolchain 'mingw64\bin\g++.exe'
$gcc      = Join-Path $Toolchain 'mingw64\bin\gcc.exe'
$windres  = Join-Path $Toolchain 'mingw64\bin\windres.exe'
$cmake    = Join-Path $Toolchain 'cmake\bin\cmake.exe'
$ninja    = Join-Path $Toolchain 'ninja\ninja.exe'

if ($Bootstrap -or -not (Test-Path $gpp)) {
    Write-Host "==> Bootstrapping toolchain..." -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot 'bootstrap-toolchain.ps1')
}

foreach ($exe in @($gpp, $gcc, $windres, $cmake, $ninja)) {
    if (-not (Test-Path $exe)) {
        throw "Toolchain component missing: $exe`nRun:  pwsh tools/build.ps1 -Bootstrap"
    }
}

if ($Clean -and (Test-Path $BuildDir)) {
    Write-Host "==> Cleaning $BuildDir" -ForegroundColor Cyan
    Remove-Item -Recurse -Force $BuildDir
}

# Make the MinGW bin dir visible so Ninja can find the compiler's sibling tools.
$env:PATH = (Join-Path $Toolchain 'mingw64\bin') + ';' + $env:PATH

# CMake parses these paths as strings, so backslashes become escape sequences.
# Hand it forward slashes (valid on Windows + safe in generated *.cmake files).
function ToCMakePath([string]$p) { return $p -replace '\\','/' }

Write-Host "==> Configuring (CMake + Ninja)..." -ForegroundColor Cyan
& $cmake -S (ToCMakePath $Repo) -B (ToCMakePath $BuildDir) -G Ninja `
    "-DCMAKE_MAKE_PROGRAM=$(ToCMakePath $ninja)" `
    "-DCMAKE_C_COMPILER=$(ToCMakePath $gcc)" `
    "-DCMAKE_CXX_COMPILER=$(ToCMakePath $gpp)" `
    "-DCMAKE_RC_COMPILER=$(ToCMakePath $windres)" `
    "-DCMAKE_BUILD_TYPE=Release"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)" }

Write-Host "==> Building..." -ForegroundColor Cyan
& $cmake --build $BuildDir --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }

$dll = Join-Path $BuildDir 'CreativeWaves.dll'
if (Test-Path $dll) {
    Write-Host ""
    Write-Host "==> Built: $dll" -ForegroundColor Green
    Get-Item $dll | Format-List Name, Length, LastWriteTime
} else {
    throw "Build reported success but $dll is missing."
}
