# amd-smi-windows

**English** | [简体中文](README.zh-CN.md)

An `amd-smi`-style GPU management CLI for **Windows**, with a TUI that mimics
`nvidia-smi`. AMD's official `amd-smi` is Linux-only; this is a from-scratch
Windows port built on the building blocks AMD exposes on Windows:
**ADLX** (telemetry), **HIP Runtime** (device info) and **PDH performance
counters** (per-process VRAM).

![amd-smi running on RX 9070 XT](screenshot.gif)

## Features

- **nvidia-smi classic 78-column TUI** — strict grid layout, pipes always aligned
- **Full telemetry via ADLX 2.0**: GPU utilization %, temperature, hotspot temp,
  VRAM temp, fan duty, board power + power cap, GPU/VRAM clocks, VRAM usage
- **Per-process GPU memory via PDH**: dedicated + shared VRAM per PID, from the
  WDDM `GPU Process Memory` counters, filtered to the AMD adapter by LUID
- **HIP Runtime**: device name, PCIe BDF address
- **JSON output** (`--json`): all metrics + per-process memory, script-friendly
- **Responsive layout**: the 78-column table shrinks gracefully on narrow
  consoles by dropping columns in order of expendability (`-width N` to force)
- **Sampling controls**: `-l SEC` (seconds), `-i MS` (millisecond interval),
  `-n N` (iteration count)
- Live mode (`-l 1`), CSV query mode (`--query-gpu=...`), GPU list (`-L`)

## Requirements

- Windows 10/11 x64 with an **AMD GPU** and a recent Adrenalin driver

That's it. No ROCm / HIP SDK installation needed. The driver ships both
runtime DLLs the tool uses (`amdadlx64.dll` for telemetry, `amdhip64_7.dll`
for device info) in `System32`; amd-smi loads them at runtime, so a plain RX
card with only the driver installed works out of the box.

## Install

Download `amd-smi-windows-setup-<version>.exe` from
[Releases](../../releases) and run it. The NSIS wizard installs into
`C:\Program Files\AMD\ROCm\<version>\bin` when ROCm is present (so it sits
next to the HIP runtime), otherwise into `%LOCALAPPDATA%\Programs\amd-smi`:

```
C:\Program Files\AMD\ROCm\<version>\bin\amd-smi.exe
```

What the installer does:

1. auto-detects `C:\Program Files\AMD\ROCm\<version>` (registry hint first,
   then probes known versions 7.2 → 6.2, then a directory scan; highest wins)
2. copies `amd-smi.exe` (+ `README.md` / `LICENSE`) into the target `bin\` folder
3. adds the folder to your **user PATH**, so `amd-smi` works in any new terminal
4. registers an entry under *Settings → Apps → Installed apps* for clean removal

The installer UI follows your Windows display language automatically:
English, 简体中文, 繁體中文, 日本語, 한국어, Deutsch, Français, Español, Русский
(unknown languages fall back to English). The uninstaller reuses the language
picked at install time.

Want it somewhere else? Pick any folder in the wizard, or install silently to
a custom path:

```powershell
.\amd-smi-windows-setup-1.2.0.exe /S /D=C:\tools\amd-smi
```

Uninstall via *Installed apps*, or run `uninstall-amd-smi.exe` from the
install folder — it removes the files, the PATH entry and the registry keys,
and leaves ROCm's own files untouched.

**Upgrading**: run the new installer over an existing install. When the new
version goes to a different folder than the previous one, a page lists the
previous installation and asks to confirm its removal (files, uninstaller and
PATH entry) before installing. Same-folder upgrades simply overwrite in place.

## Usage

```
amd-smi                    # the table + process list
amd-smi -l 1               # refresh every second (Ctrl+C to quit)
amd-smi -i 500 -n 10       # sample every 500 ms, 10 times
amd-smi --json             # JSON output (metrics + processes)
amd-smi --no-process       # hide the process table
amd-smi -L                 # list GPUs with IDs
amd-smi -v                 # tool / driver / HIP versions
amd-smi -width 60          # force a 60-column layout
amd-smi --query-gpu=index,name,utilization.gpu,temperature.gpu,memory.used
```

`--query-gpu` fields: `index, name, utilization.gpu, temperature.gpu,
temperature.memory, power.draw, clocks.current.graphics,
clocks.current.memory, memory.used, memory.total, fan.speed`

## Project layout

```
amd-smi-windows\
├── src\
│   ├── main.cpp          TUI, CLI parsing, JSON/CSV output
│   ├── gpudata.cpp/.h    ADLX + PDH data collection
│   ├── hipdyn.cpp/.h     runtime-loaded HIP runtime (no SDK needed)
│   ├── layout.h          pure presentation logic (shared with tests)
├── tests\
│   └── test_logic.cpp    unit tests for layout.h (no Windows SDK needed)
├── tools\
│   └── gen_gif.py        re-render screenshot.gif from live amd-smi output
├── CMakeLists.txt        CMake build (MSVC or MinGW, native or cross)
├── build.ps1             MSVC build script
├── fetch-adlx-sdk.sh     one-time ADLX SDK fetch for CMake builds
├── installer.nsi         NSIS installer script
├── dist\                 build output, versioned (git-ignored)
│   └── v1.2.0\
│       ├── amd-smi.exe
│       └── amd-smi-windows-setup-1.2.0.exe
├── screenshot.gif        README demo (animated, from tools/gen_gif.py)
├── README.md             English (this file)
├── README.zh-CN.md       简体中文
└── LICENSE               MIT
```

## Build from source

No HIP SDK or ROCm needed — the HIP runtime is loaded from the
driver-shipped `amdhip64_7.dll` at runtime. The
[ADLX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/ADLX) is not vendored
(AMD's license covers your object code, not the SDK itself).

### Option A: build.ps1 (Windows, MSVC)

Requires **MSVC** (Visual Studio Build Tools / Windows SDK). Clone the ADLX
SDK next to this repo:

```
parent\
├── amd-smi-windows\     <- this repo
└── adlx-sdk\            <- git clone https://github.com/GPUOpen-LibrariesAndSDKs/ADLX
```

Then:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

Output lands in `dist\v<version>\`:

```
dist\v1.2.0\amd-smi.exe                          portable, no installer
dist\v1.2.0\amd-smi-windows-setup-1.2.0.exe      NSIS installer (if makensis found)
```

The script auto-detects the highest installed MSVC and builds the NSIS
installer too when [NSIS](https://nsis.sourceforge.io/) is on PATH (or in a
standard install location). Override the version or SDK path:

```powershell
.\build.ps1 -Version 1.3.0 -AdlxSdk D:\adlx-sdk
.\build.ps1 -Test            # build + run the logic unit tests
```

### Option B: CMake (MSVC or MinGW, native or cross-compiled)

```bash
./fetch-adlx-sdk.sh                              # one-time, clones into vendor/ADLX
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release                # run the logic unit tests
```

Point at a different SDK with `-DADLX_ROOT=/path/to/ADLX`. On Linux, install
`mingw-w64` and cross-compile with a MinGW toolchain file; the build has no
Windows-SDK-only dependencies beyond what MinGW-w64 provides.

## How it works

| Data | Source |
|---|---|
| utilization, temps, clocks, power, fan, VRAM usage | ADLX 2.0 (`IADLXGPUMetrics`, runtime loaded dynamically from `amdadlx64.dll`) |
| device name, PCIe BDF | HIP Runtime (`hipGetDevicePropertiesR0600`, loaded at runtime from the driver-shipped `amdhip64_7.dll`) |
| per-process VRAM | PDH counters `GPU Process Memory` → `Dedicated/Shared Usage`; instances are named `pid_<n>_luid_<hi>_<lo>_<phys>` and filtered by the AMD adapter's DXGI LUID |
| driver version | registry |

## Known limitations

- `Pwr:Usage/Cap` shows the cap as a percentage (e.g. `100%`) because ADLX's
  PowerLimit interface returns a percentage relative to default TBP
- ECC / MIG / Compute M. are meaningless on Radeon — shown as `N/A` / `Default`
- `Disp.A` is approximated by "has an active desktop"
- Process memory comes from WDDM counters: ~1 s refresh delay, and a few
  processes may briefly linger after exit. Processes whose exe name can't be
  resolved show as `pid_<n>`
- The process table shows the top 10 processes by VRAM by default; the rest
  are summarized in a `... + N more (XMiB)` line, nvidia-smi style
- The third row (`Hot/Mem/GFX/MR`) is an AMD extra — hotspot temp, VRAM temp,
  GFX clock, VRAM clock; nvidia-smi has no equivalent line

## Credits

- [ADLX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/ADLX) — AMD's GPU
  services SDK (headers + helper compiled in; the runtime DLL ships with the driver)
- TUI layout mimics `nvidia-smi`; AMD and NVIDIA trademarks belong to their
  respective owners. This is an unofficial tool.

Released under the **MIT License** — see [LICENSE](LICENSE).