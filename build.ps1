# Build amd-smi.exe with MSVC.
#
# Override paths if your setup differs:
#   .\build.ps1 -AdlxSdk D:\adlx-sdk -HipRoot "D:\AMD\ROCm\7.2"
#
# The ADLX SDK is expected as a sibling directory `adlx-sdk` (clone of
# https://github.com/GPUOpen-LibrariesAndSDKs/ADLX) unless -AdlxSdk is given.
param(
    [string]$AdlxSdk,
    [string]$HipRoot
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$out  = Join-Path $root "build"

if (-not $AdlxSdk) { $AdlxSdk = Join-Path (Split-Path -Parent $root) "adlx-sdk" }
if (-not $HipRoot) {
    $candidates = Get-ChildItem "C:\Program Files\AMD\ROCm" -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending
    if ($candidates) { $HipRoot = $candidates[0].FullName }
    else { Write-Error "ROCm not found. Pass -HipRoot <path>."; exit 1 }
}
if (-not (Test-Path $AdlxSdk)) { Write-Error "ADLX SDK not found at $AdlxSdk"; exit 1 }
if (-not (Test-Path $HipRoot)) { Write-Error "HIP root not found at $HipRoot"; exit 1 }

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

New-Item -ItemType Directory -Force -Path $out | Out-Null
Get-ChildItem "$out\*.obj" -ErrorAction SilentlyContinue | ForEach-Object { Remove-Item -Force $_.FullName }

$hipLib = Join-Path $HipRoot "lib\amdhip64.lib"

Write-Host "[1/2] Compiling..."
Push-Location $out
try {
    $compile = @("/nologo","/EHsc","/O2","/utf-8","/std:c++17","/D__HIP_PLATFORM_AMD__","/D_UNICODE","/DUNICODE",
        "-I$AdlxSdk", "-I$HipRoot\include",
        "$root\src\main.cpp", "$root\src\gpudata.cpp",
        "$AdlxSdk\SDK\ADLXHelper\Windows\Cpp\ADLXHelper.cpp",
        "$AdlxSdk\SDK\Platform\Windows\WinAPIs.cpp", "/c")
    & $cl $compile
    if ($LASTEXITCODE -ne 0) { Write-Error "Compile failed"; exit 1 }

    Write-Host "[2/2] Linking..."
    & $cl /nologo main.obj gpudata.obj ADLXHelper.obj WinAPIs.obj /Fe:"$root\amd-smi.exe" /link /SUBSYSTEM:CONSOLE advapi32.lib shell32.lib $hipLib
    if ($LASTEXITCODE -ne 0) { Write-Error "Link failed"; exit 1 }
}
finally { Pop-Location }

Write-Host "Done: $root\amd-smi.exe"