# Build amd-smi.exe with MSVC.
#
# No HIP SDK needed: the HIP runtime (amdhip64_7.dll) ships with the AMD
# driver in System32 and is loaded at runtime, so the exe has no HIP import.
#
# Output layout (versioned):
#   dist\v<version>\amd-smi.exe            portable exe
#   dist\v<version>\amd-smi-windows-setup-<version>.exe   NSIS installer (if makensis on PATH)
#
# Override paths if your setup differs:
#   .\build.ps1 -AdlxSdk D:\adlx-sdk -Version 1.1.0
#   .\build.ps1 -Test          # build + run the logic unit tests, then exit
#
# The ADLX SDK is expected as a sibling directory `adlx-sdk` (clone of
# https://github.com/GPUOpen-LibrariesAndSDKs/ADLX) unless -AdlxSdk is given.
param(
    [string]$AdlxSdk,
    [string]$Version = "1.1.0",
    [switch]$Test
)

$ErrorActionPreference = "Stop"
$root  = $PSScriptRoot
$obj   = Join-Path $root "build"
$dist  = Join-Path $root "dist\v$Version"

if (-not $AdlxSdk) { $AdlxSdk = Join-Path (Split-Path -Parent $root) "adlx-sdk" }
if (-not (Test-Path $AdlxSdk)) { Write-Error "ADLX SDK not found at $AdlxSdk"; exit 1 }

# locate MSVC (highest version number wins)
$msvc = Get-ChildItem "C:\Program Files*\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*" -Directory -ErrorAction SilentlyContinue |
    Where-Object { Test-Path (Join-Path $_.FullName "bin\Hostx64\x64\cl.exe") } |
    Sort-Object { try { [version]$_.Name } catch { [version]"0.0" } } -Descending |
    Select-Object -First 1
if (-not $msvc) { Write-Error "No MSVC found. Install Visual Studio Build Tools."; exit 1 }
$winsdk = "C:\Program Files (x86)\Windows Kits\10"
$winver = (Get-ChildItem (Join-Path $winsdk "Include") -Directory | Sort-Object Name -Descending | Select-Object -First 1).Name
$cl = Join-Path $msvc "bin\Hostx64\x64\cl.exe"

$env:INCLUDE = @((Join-Path $msvc "include"),
    (Join-Path $winsdk "Include\$winver\ucrt"),
    (Join-Path $winsdk "Include\$winver\um"),
    (Join-Path $winsdk "Include\$winver\shared"),
    (Join-Path $winsdk "Include\$winver\winrt")) -join ";"
$env:LIB = @((Join-Path $msvc "lib\x64"),
    (Join-Path $winsdk "Lib\$winver\ucrt\x64"),
    (Join-Path $winsdk "Lib\$winver\um\x64")) -join ";"

New-Item -ItemType Directory -Force -Path $obj  | Out-Null
New-Item -ItemType Directory -Force -Path $dist | Out-Null
Get-ChildItem "$obj\*.obj" -ErrorAction SilentlyContinue | ForEach-Object { Remove-Item -Force $_.FullName }

if ($Test) {
    Write-Host "[test] Building logic unit tests..."
    Push-Location $obj
    & $cl /nologo /EHsc /O2 /utf-8 /std:c++17 "$root\tests\test_logic.cpp" /Fe:"$obj\test_logic.exe"
    $rc = $LASTEXITCODE
    Pop-Location
    if ($rc -ne 0) { Write-Error "Test compile failed"; exit 1 }
    Write-Host "[test] Running..."
    & "$obj\test_logic.exe"
    exit $LASTEXITCODE
}

Write-Host "[1/3] Compiling..."
Push-Location $obj
try {
    $compile = @("/nologo","/EHsc","/O2","/utf-8","/std:c++17","/D_UNICODE","/DUNICODE",
        "-I$AdlxSdk",
        "$root\src\main.cpp", "$root\src\gpudata.cpp", "$root\src\hipdyn.cpp",
        "$AdlxSdk\SDK\ADLXHelper\Windows\Cpp\ADLXHelper.cpp",
        "$AdlxSdk\SDK\Platform\Windows\WinAPIs.cpp", "/c")
    & $cl $compile
    if ($LASTEXITCODE -ne 0) { Write-Error "Compile failed"; exit 1 }

    Write-Host "[2/3] Linking..."
    & $cl /nologo main.obj gpudata.obj hipdyn.obj ADLXHelper.obj WinAPIs.obj /Fe:"$dist\amd-smi.exe" /link /SUBSYSTEM:CONSOLE advapi32.lib shell32.lib
    if ($LASTEXITCODE -ne 0) { Write-Error "Link failed"; exit 1 }
}
finally { Pop-Location }

# [3/3] NSIS installer, if makensis is available
$makensis = Get-Command makensis -ErrorAction SilentlyContinue
if (-not $makensis) {
    foreach ($p in "C:\Program Files (x86)\NSIS\makensis.exe", "C:\Program Files\NSIS\makensis.exe") {
        if (Test-Path $p) { $makensis = $p; break }
    }
}
if ($makensis) {
    Write-Host "[3/3] Building NSIS installer..."
    Push-Location $root
    try {
        # installer.nsi writes straight to dist\v<Version>\
        & $makensis "/DVERSION=$Version" installer.nsi 2>&1 | Out-Null
        if (-not (Test-Path "$dist\amd-smi-windows-setup-$Version.exe")) {
            Write-Warning "makensis ran but produced no installer"
        }
    }
    finally { Pop-Location }
} else {
    Write-Warning "[3/3] makensis not found - skipping installer (exe only)"
}

Write-Host "Done:"
Write-Host "  $dist\amd-smi.exe"
if (Test-Path "$dist\amd-smi-windows-setup-$Version.exe") {
    Write-Host "  $dist\amd-smi-windows-setup-$Version.exe"
}