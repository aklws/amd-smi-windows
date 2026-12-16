# amd-smi-windows

**English** | [简体中文](README.zh-CN.md)

Windows 平台的 `amd-smi` 风格 GPU 管理命令行工具，界面模仿 `nvidia-smi`。
AMD 官方的 `amd-smi` 只支持 Linux；这是一个从零编写的 Windows 移植版，
基于 AMD 在 Windows 上开放的三套组件构建：**ADLX**（遥测）、
**HIP Runtime**（设备信息）、**PDH 性能计数器**（每进程显存）。

![amd-smi 在 RX 9070 XT 上运行](screenshot.gif)

## 功能特性

- **nvidia-smi 经典 78 列 TUI** —— 严格网格布局，竖线永远对齐
- **ADLX 2.0 完整遥测**：GPU 利用率 %、核心温度、热点温度、显存温度、
  风扇转速、整板功耗 + 功耗上限、GPU/显存频率、显存占用
- **PDH 每进程显存**：每个 PID 的专用 + 共享显存，来自 WDDM
  `GPU Process Memory` 计数器，按 LUID 过滤到 AMD 显卡
- **HIP Runtime**：设备名称、PCIe BDF 地址
- **JSON 输出**（`--json`）：全部指标 + 每进程显存，方便脚本消费
- **自适应布局**：窄终端下 78 列表格按"可牺牲程度"依次丢列优雅收缩
  （`-width N` 可强制指定宽度）
- **采样控制**：`-l SEC`（秒级刷新）、`-i MS`（毫秒级间隔）、`-n N`（采样次数）
- 实时模式（`-l 1`）、CSV 查询模式（`--query-gpu=...`）、显卡列表（`-L`）

## 环境要求

- Windows 10/11 x64 + **AMD 显卡** + 较新的 Adrenalin 驱动

就这些。**不需要装 ROCm / HIP SDK**。驱动自带本工具用到的两个运行时 DLL
（遥测用 `amdadlx64.dll`、设备信息用 `amdhip64_7.dll`，都在 `System32` 里）；
amd-smi 在运行时动态加载它们，所以只装了驱动的普通 RX 卡开箱即用。

## 安装

从 [Releases](../../releases) 下载 `amd-smi-windows-setup-<version>.exe` 运行即可。
NSIS 向导默认装到 `C:\Program Files\AMD\ROCm\<version>\bin`（如果检测到 ROCm，
就和 HIP 运行时放一起），否则装到 `%LOCALAPPDATA%\Programs\amd-smi`：

```
C:\Program Files\AMD\ROCm\<version>\bin\amd-smi.exe
```

安装器会做这几件事：

1. 自动检测 `C:\Program Files\AMD\ROCm\<version>`（先查注册表，再探测
   7.2 → 6.2 已知版本，最后扫描目录；取最高版本）
2. 把 `amd-smi.exe`（连同 `README.md` / `LICENSE`）复制到目标 `bin\` 目录
3. 把该目录加入**用户 PATH**，任何新终端里直接敲 `amd-smi` 就能用
4. 在 *设置 → 应用 → 安装的应用* 里注册卸载项，方便干净卸载

安装界面会自动跟随 Windows 显示语言切换：English、简体中文、繁體中文、日本語、
한국어、Deutsch、Français、Español、Русский（其他语言回退英文）。卸载器会沿用
安装时选中的语言。

想装别处？向导里任选目录，或者静默安装到自定义路径：

```powershell
.\amd-smi-windows-setup-1.2.0.exe /S /D=C:\tools\amd-smi
```

卸载走 *安装的应用*，或运行安装目录下的 `uninstall-amd-smi.exe` ——
它会删除文件、PATH 条目和注册表键，ROCm 自己的文件一概不动。

**升级**：直接运行新版安装包即可。当新版安装目录与旧版不同时，向导会多出一页，
列出旧安装位置并请用户确认删除（旧文件、卸载器、PATH 条目）后再安装；
同一目录升级则直接原地覆盖。

## 用法

```
amd-smi                    # 主表格 + 进程列表
amd-smi -l 1               # 每秒刷新（Ctrl+C 退出）
amd-smi -i 500 -n 10       # 每 500ms 采样一次，共 10 次
amd-smi --json             # JSON 输出（指标 + 进程）
amd-smi --no-process       # 隐藏进程表
amd-smi -L                 # 列出显卡 ID
amd-smi -v                 # 工具 / 驱动 / HIP 版本
amd-smi -width 60          # 强制 60 列布局
amd-smi --query-gpu=index,name,utilization.gpu,temperature.gpu,memory.used
```

`--query-gpu` 可用字段：`index, name, utilization.gpu, temperature.gpu,
temperature.memory, power.draw, clocks.current.graphics,
clocks.current.memory, memory.used, memory.total, fan.speed`

## 目录结构

```
amd-smi-windows\
├── src\
│   ├── main.cpp          TUI、命令行解析、JSON/CSV 输出
│   ├── gpudata.cpp/.h    ADLX + PDH 数据采集
│   ├── hipdyn.cpp/.h     运行时加载的 HIP（不需要 SDK）
│   ├── layout.h          纯表现逻辑（与单元测试共享）
├── tests\
│   └── test_logic.cpp    layout.h 的单元测试（不依赖 Windows SDK）
├── tools\
│   └── gen_gif.py        用实时 amd-smi 输出重新生成 screenshot.gif
├── CMakeLists.txt        CMake 构建（MSVC 或 MinGW，本机或交叉编译）
├── build.ps1             MSVC 构建脚本
├── fetch-adlx-sdk.sh     CMake 构建用的一次性 ADLX SDK 拉取脚本
├── installer.nsi         NSIS 安装器脚本
├── dist\                 构建产物，按版本分目录（git 忽略）
│   └── v1.2.0\
│       ├── amd-smi.exe
│       └── amd-smi-windows-setup-1.2.0.exe
├── screenshot.gif        README 演示（动态，由 tools/gen_gif.py 生成）
├── README.md             英文说明
├── README.zh-CN.md       本文件
└── LICENSE               MIT
```

## 从源码构建

**不需要 HIP SDK 或 ROCm** —— HIP 运行时从驱动自带的 `amdhip64_7.dll`
动态加载。[ADLX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/ADLX)
没有内置在仓库里（AMD 的许可覆盖你的目标代码，但不覆盖 SDK 本身）。

### 方式 A：build.ps1（Windows，MSVC）

需要 **MSVC**（Visual Studio Build Tools / Windows SDK）。把 ADLX SDK
克隆到本仓库旁边：

```
parent\
├── amd-smi-windows\     <- 本仓库
└── adlx-sdk\            <- git clone https://github.com/GPUOpen-LibrariesAndSDKs/ADLX
```

然后：

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

产物输出到 `dist\v<版本>\`：

```
dist\v1.2.0\amd-smi.exe                          便携版，免安装
dist\v1.2.0\amd-smi-windows-setup-1.2.0.exe      NSIS 安装包（找到 makensis 时构建）
```

脚本会自动探测最高版本的 MSVC；如果 PATH 里（或标准安装位置）有
[NSIS](https://nsis.sourceforge.io/)，会顺带打出安装包。指定版本或 SDK 路径、
顺便跑单元测试：

```powershell
.\build.ps1 -Version 1.3.0 -AdlxSdk D:\adlx-sdk
.\build.ps1 -Test            # 构建 + 运行逻辑层单元测试
```

### 方式 B：CMake（MSVC 或 MinGW，本机或交叉编译）

```bash
./fetch-adlx-sdk.sh                              # 一次性，克隆到 vendor/ADLX
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release                # 运行逻辑层单元测试
```

用 `-DADLX_ROOT=/path/to/ADLX` 指定别的 SDK 路径。在 Linux 上装好
`mingw-w64`、配合 MinGW 工具链文件即可交叉编译；除了 MinGW-w64 自带的，
构建不依赖任何 Windows SDK 专有部分。

## 实现原理

| 数据 | 来源 |
|---|---|
| 利用率、温度、频率、功耗、风扇、显存占用 | ADLX 2.0（`IADLXGPUMetrics`，运行时从 `amdadlx64.dll` 动态加载） |
| 设备名称、PCIe BDF | HIP Runtime（`hipGetDevicePropertiesR0600`，运行时从驱动自带的 `amdhip64_7.dll` 加载） |
| 每进程显存 | PDH 计数器 `GPU Process Memory` → `Dedicated/Shared Usage`；实例名形如 `pid_<n>_luid_<hi>_<lo>_<phys>`，按 AMD 显卡的 DXGI LUID 过滤 |
| 驱动版本 | 注册表 |

## 已知限制

- `Pwr:Usage/Cap` 的上限显示为百分比（如 `100%`），因为 ADLX 的 PowerLimit
  接口返回的是相对默认 TBP 的百分比
- ECC / MIG / Compute M. 在 Radeon 上没有意义 —— 显示为 `N/A` / `Default`
- `Disp.A` 用"是否有活动桌面"近似
- 进程显存来自 WDDM 计数器：约有 1 秒刷新延迟，个别进程退出后可能短暂残留。
  解析不到 exe 名的进程显示为 `pid_<n>`
- 进程表默认只显示显存占用前 10 的进程，其余汇总为一行
  `... + N more (XMiB)`，nvidia-smi 风格
- 第三行（`Hot/Mem/GFX/MR`）是 AMD 特有的 —— 热点温度、显存温度、
  GPU 频率、显存频率；nvidia-smi 没有对应行

## 致谢

- [ADLX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/ADLX) —— AMD 的 GPU
  服务 SDK（头文件 + helper 编译进来；运行时 DLL 随驱动分发）
- TUI 布局模仿 `nvidia-smi`；AMD 和 NVIDIA 商标归各自所有。本工具为非官方作品。

以 **MIT 协议**发布 —— 见 [LICENSE](LICENSE)。