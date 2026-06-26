# Builds CreativeWaves.dll with MinGW-w64 (GCC) - no Visual Studio needed.
# Installs the MSYS2 toolchain + libcurl on first run, then compiles and links
# a fully static, self-contained x64 DLL.
#
#   Usage:   powershell -ExecutionPolicy Bypass -File .\build.ps1
#
# Requirements: MSYS2 installed at C:\msys64 (override with -Msys).

[CmdletBinding()]
param(
    [string]$Msys   = 'C:\msys64',
    [string]$Target = 'CreativeWaves.dll'
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $MyInvocation.MyCommand.Definition
Set-Location $Root

$Mingw = Join-Path $Msys 'mingw64'
$Bin   = Join-Path $Mingw 'bin'
$Bash  = Join-Path $Msys  'usr\bin\bash.exe'

function Tool([string]$name) { Join-Path $Bin $name }

# --- 0. sanity --------------------------------------------------------------
if (-not (Test-Path $Bash)) {
    throw "MSYS2 not found at '$Msys'. Install from https://www.msys2.org/ or pass -Msys <path>."
}
if (-not (Test-Path (Join-Path $Root 'assets\trigger.mp4'))) {
    throw "Missing assets\trigger.mp4. Put your video there first (it gets embedded via video.rc)."
}

# --- 1. ensure toolchain + curl + pkg-config --------------------------------
$needed  = 'g++.exe','gcc.exe','windres.exe'
$missing = $needed | Where-Object { -not (Test-Path (Tool $_)) }
$havePkg = (Test-Path (Tool 'pkg-config.exe')) -or (Test-Path (Tool 'pkgconf.exe'))
if ($missing -or -not $havePkg) {
    Write-Host '==> Installing MinGW toolchain + libcurl (one-time, downloads a few hundred MB)...' -ForegroundColor Cyan
    & $Bash -lc 'pacman -Sy --noconfirm && pacman -S --needed --noconfirm mingw-w64-x86_64-gcc mingw-w64-x86_64-curl mingw-w64-x86_64-pkgconf'
    if ($LASTEXITCODE -ne 0) { throw 'pacman install failed.' }
}

$env:PATH = "$Bin;$env:PATH"
$gpp     = Tool 'g++.exe'
$gcc     = Tool 'gcc.exe'
$windres = Tool 'windres.exe'
$pkg     = if (Test-Path (Tool 'pkg-config.exe')) { Tool 'pkg-config.exe' } else { Tool 'pkgconf.exe' }

# --- 2. resolve static libcurl dependencies via pkg-config ------------------
# Keep only the -l tokens; rely on the mingw64 default lib dir so we do not pass
# MSYS-style -L/mingw64/lib paths that the native compiler cannot resolve.
$curlRaw = (& $pkg --static --libs libcurl) 2>$null
if ($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace($curlRaw)) {
    Write-Warning 'pkg-config could not describe libcurl; falling back to plain -lcurl.'
    $curlLibs = @('-lcurl')
} else {
    $curlLibs = ($curlRaw -split '\s+') | Where-Object { $_ -like '-l*' }
}

# --- 3. compile -------------------------------------------------------------
$build = Join-Path $Root 'build'
New-Item -ItemType Directory -Force -Path $build | Out-Null

$cxxflags = '-std=c++20','-m64','-O2','-DNDEBUG','-DUNICODE','-D_UNICODE','-D_WINDLL',
            '-D_CRT_SECURE_NO_WARNINGS','-DWIN32_LEAN_AND_MEAN','-DCURL_STATICLIB',
            '-Wno-unknown-pragmas','-I.','-Iinclude'
$cflags   = '-m64','-O2','-DNDEBUG'

$cxxSrc = 'src/main.cpp','src/netkot/auth.cpp','src/netkot/curlik.cpp','src/netkot/micro.cpp'
$cSrc   = 'ext/minhook/buffer.c','ext/minhook/hook.c','ext/minhook/trampoline.c',
          'ext/minhook/hde/hde32.c','ext/minhook/hde/hde64.c'

$objs = New-Object System.Collections.Generic.List[string]
function Obj([string]$src) {
    $flat = $src -replace '[\\/]','_'
    Join-Path $build ([System.IO.Path]::ChangeExtension($flat, 'o'))
}

foreach ($s in $cxxSrc) {
    $o = Obj $s
    Write-Host "CXX  $s"
    & $gpp $cxxflags '-c' $s '-o' $o
    if ($LASTEXITCODE) { throw "compile failed: $s" }
    $objs.Add($o)
}
foreach ($s in $cSrc) {
    $o = Obj $s
    Write-Host "CC   $s"
    & $gcc $cflags '-c' $s '-o' $o
    if ($LASTEXITCODE) { throw "compile failed: $s" }
    $objs.Add($o)
}

# resource (embeds assets/trigger.mp4)
$res = Join-Path $build 'video.res.o'
Write-Host 'RC   video.rc'
& $windres '-O' 'coff' '-I.' '-Iinclude' 'video.rc' $res
if ($LASTEXITCODE) { throw 'windres failed on video.rc' }
$objs.Add($res)

# --- 4. link (static, self-contained DLL) -----------------------------------
$syslibs = '-lmfplat','-lole32','-loleaut32','-lversion','-lcrypt32',
           '-ld3d11','-ldxgi','-ld3dcompiler',
           '-lws2_32','-liphlpapi','-lsecur32','-lnormaliz','-lwldap32',
           '-lwinmm','-lgdi32','-luser32','-lkernel32','-lshell32'
$ldflags = '-shared','-static','-static-libgcc','-static-libstdc++','-Wl,--enable-stdcall-fixup'

$out = Join-Path $Root $Target
Write-Host "LINK $Target"
& $gpp $ldflags '-o' $out $objs.ToArray() $curlLibs $syslibs
if ($LASTEXITCODE) { throw 'link failed' }

Write-Host ''
Write-Host "Built $out" -ForegroundColor Green
Get-Item $out | Select-Object Name, @{n='SizeKB';e={[int]($_.Length/1KB)}}, LastWriteTime
