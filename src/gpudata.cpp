#include "gpudata.h"
#include "hipdyn.h"

#include <cstdio>
#include <string>

using namespace adlx;

// helper: read a const char* returning GPU method into std::string
template <typename Fn>
static bool getStr(IADLXGPUPtr& gpu, Fn fn, std::string& out)
{
    const char* v = nullptr;
    ADLX_RESULT r = ((*gpu).*fn)(&v);
    if (ADLX_SUCCEEDED(r) && v) { out = v; return true; }
    return false;
}

// ---------- lifecycle ----------
GpuDataProvider::~GpuDataProvider() { terminate(); }

bool GpuDataProvider::initialize()
{
    if (m_initialized) return true;
    ADLX_RESULT r = m_helper.Initialize();
    if (ADLX_FAILED(r))
        r = m_helper.InitializeWithIncompatibleDriver();
    if (ADLX_FAILED(r)) return false;

    m_system = m_helper.GetSystemServices();
    if (!m_system) { m_helper.Terminate(); return false; }

    r = m_system->GetPerformanceMonitoringServices(&m_perf);
    if (ADLX_FAILED(r)) { m_helper.Terminate(); m_system = nullptr; return false; }

    // HIP is optional: the driver ships amdhip64_7.dll in System32, but on
    // systems without it we simply lose Bus-Id / HIP version (graceful degrade).
    hipdyn::load();

    m_initialized = true;
    return true;
}

void GpuDataProvider::terminate()
{
    m_adlxGpus.clear();
    m_perf = nullptr;
    if (m_initialized) { m_helper.Terminate(); m_initialized = false; }
    m_system = nullptr;
    hipdyn::unload();
}

bool GpuDataProvider::enumerate()
{
    if (!m_initialized) return false;
    IADLXGPUListPtr list;
    if (ADLX_FAILED(m_system->GetGPUs(&list))) return false;

    m_gpus.clear();
    m_adlxGpus.clear();
    adlx_uint n = list->Size();
    for (adlx_uint i = 0; i < n; ++i) {
        IADLXGPUPtr gpu;
        if (ADLX_FAILED(list->At(list->Begin() + i, &gpu))) continue;

        GpuInfo g;
        g.index = (int)m_gpus.size();
        getStr(gpu, &IADLXGPU::Name, g.name);
        getStr(gpu, &IADLXGPU::VendorId, g.vendorId);
        getStr(gpu, &IADLXGPU::DeviceId, g.deviceId);
        getStr(gpu, &IADLXGPU::VRAMType, g.vramType);
        (*gpu).TotalVRAM(&g.totalVramMB);
        (*gpu).HasDesktops(&g.hasDesktops);

        m_gpus.push_back(g);
        m_adlxGpus.push_back(gpu);
    }
    return !m_gpus.empty();
}

void GpuDataProvider::readOneGpu(size_t i)
{
    GpuInfo& g = m_gpus[i];
    IADLXGPUPtr& gpu = m_adlxGpus[i];

    IADLXGPUMetricsSupportPtr support;
    if (ADLX_FAILED((*m_perf).GetSupportedGPUMetrics(&(*gpu), &support))) return;

    IADLXGPUMetricsPtr metrics;
    if (ADLX_FAILED((*m_perf).GetCurrentGPUMetrics(&(*gpu), &metrics))) return;

    adlx_bool b = false;
    adlx_double d = 0; adlx_int v = 0;

    if (ADLX_SUCCEEDED((*support).IsSupportedGPUUsage(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUUsage(&d))) { g.gpuUsagePct = d; g.sUsage = true; }
    if (ADLX_SUCCEEDED((*support).IsSupportedGPUClockSpeed(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUClockSpeed(&v))) { g.gpuClockMHz = v; g.sClock = true; }
    if (ADLX_SUCCEEDED((*support).IsSupportedGPUVRAMClockSpeed(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUVRAMClockSpeed(&v))) { g.vramClockMHz = v; g.sVramClock = true; }
    if (ADLX_SUCCEEDED((*support).IsSupportedGPUTemperature(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUTemperature(&d))) { g.temperatureC = d; g.sTemp = true; }
    if (ADLX_SUCCEEDED((*support).IsSupportedGPUHotspotTemperature(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUHotspotTemperature(&d))) { g.hotspotC = d; g.sHotspot = true; }
    if (ADLX_SUCCEEDED((*support).IsSupportedGPUPower(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUPower(&d))) { g.powerW = d; g.sPower = true; }
    if (ADLX_SUCCEEDED((*support).IsSupportedGPUTotalBoardPower(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUTotalBoardPower(&d))) { g.totalBoardPowerW = d; g.sTbp = true; }
    if (ADLX_SUCCEEDED((*support).IsSupportedGPUFanSpeed(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUFanSpeed(&v))) { g.fanSpeedRPM = v; g.sFan = true; }
    if (ADLX_SUCCEEDED((*support).IsSupportedGPUVRAM(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUVRAM(&v))) { g.vramUsedMB = v; g.sVram = true; }
    if (ADLX_SUCCEEDED((*support).IsSupportedGPUVoltage(&b)) && b &&
        ADLX_SUCCEEDED((*metrics).GPUVoltage(&v))) { g.voltageMv = v; g.sVolt = true; }

    IADLXGPUMetrics1Ptr m1(metrics);
    IADLXGPUMetricsSupport1Ptr s1(support);
    if (m1 && s1) {
        if (ADLX_SUCCEEDED((*s1).IsSupportedGPUMemoryTemperature(&b)) && b &&
            ADLX_SUCCEEDED((*m1).GPUMemoryTemperature(&d))) { g.memoryTempC = d; g.sMemTemp = true; }
    }
    IADLXGPUMetrics2Ptr m2(metrics);
    IADLXGPUMetricsSupport2Ptr s2(support);
    if (m2 && s2) {
        if (ADLX_SUCCEEDED((*s2).IsSupportedGPUSharedMemory(&b)) && b &&
            ADLX_SUCCEEDED((*m2).GPUSharedMemory(&v))) { g.sharedMemMB = v; g.sShared = true; }
    }
    IADLXGPUMetrics3Ptr m3(metrics);
    IADLXGPUMetricsSupport3Ptr s3(support);
    if (m3 && s3) {
        if (ADLX_SUCCEEDED((*s3).IsSupportedGPUFanDuty(&b)) && b &&
            ADLX_SUCCEEDED((*m3).GPUFanDuty(&v))) { g.fanDutyPct = v; }
    }

    // Power limit (percentage relative to default TBP)
    IADLXGPUTuningServicesPtr tune;
    if (ADLX_SUCCEEDED(m_system->GetGPUTuningServices(&tune)) && tune) {
        IADLXInterface* raw = nullptr;
        if (ADLX_SUCCEEDED((*tune).GetManualPowerTuning(&(*gpu), &raw)) && raw) {
            IADLXManualPowerTuningPtr pwr(raw);
            if (pwr) {
                adlx_int pct = 0;
                if (ADLX_SUCCEEDED((*pwr).GetPowerLimit(&pct))) {
                    g.powerLimitPct = pct;
                    // TBP reported by ADLX already reflects the current limit's ballpark;
                    // present the default TBP (TBP / (1+pct/100)) scaled to 100% as the "cap".
                    if (g.sTbp && g.totalBoardPowerW > 0)
                        g.powerLimitW = g.totalBoardPowerW;
                }
            }
            raw->Release();
        }
    }
}

bool GpuDataProvider::refresh()
{
    if (!m_initialized) return false;
    for (size_t i = 0; i < m_gpus.size(); ++i)
        readOneGpu(i);
    return true;
}

// ---------- HIP (loaded at runtime from the driver-shipped amdhip64_7.dll) ----------
std::string GpuDataProvider::hipVersion() const
{
    int runtime = hipdyn::runtimeVersion();
    if (runtime >= 0) {
        int major = runtime / 10000000;
        int minor = (runtime / 100000) % 100;
        int patch = (runtime / 1000) % 100;
        return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
    }
    return "N/A";
}

std::vector<HipDeviceInfo> GpuDataProvider::hipDevices() const
{
    std::vector<HipDeviceInfo> out;
    if (!hipdyn::loaded()) return out;

    int count = 0;
    if (hipdyn::pGetDeviceCount(&count) != 0) return out;

    for (int i = 0; i < count; ++i) {
        HipDeviceInfo d;
        d.hipIndex = i;
        hipdyn::DeviceProp p{};
        if (hipdyn::pGetDeviceProperties(&p, i) == 0) {
            d.available = true;
            d.name = p.name;
            d.computeUnits = p.multiProcessorCount;
            d.clockRateMHz = p.clockRate / 1000;
            d.globalMemBytes = p.totalGlobalMem;
            d.memoryClockMHz = p.memoryClockRate / 1000;
            d.memoryBusWidth = p.memoryBusWidth;
            d.gcnArchName = p.gcnArchName;
            d.pciBus = p.pciBusID;
            d.pciDevice = p.pciDeviceID;
            d.pciDomain = p.pciDomainID;
        }
        out.push_back(d);
    }
    return out;
}

// ---------- driver version from registry ----------
std::string GpuDataProvider::driverVersion() const
{
    HKEY key = nullptr;
    const char* roots[] = {
        "SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0000",
        "SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0001",
    };
    for (auto path : roots) {
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, path, 0, KEY_READ, &key) == ERROR_SUCCESS) {
            char buf[128] = {};
            DWORD sz = sizeof(buf);
            if (RegQueryValueExA(key, "DriverVersion", nullptr, nullptr, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
                RegCloseKey(key);
                std::string raw(buf);
                // AMD stores as "xx.xx.xx.xxx" occasionally with dots; return as-is
                return raw;
            }
            RegCloseKey(key);
        }
    }
    return "N/A";
}

// ---------- per-process GPU memory via Windows performance counters ----------
// The AMD WDDM driver exports a "GPU Process Memory" counter set with objects
// "Dedicated Usage" / "Shared Usage" (bytes). Instance names look like:
//   pid_12345_luid_0x00000000_0x0001C608_phys_0
// The 0x... token after luid is the adapter LUID low part. We resolve our own
// adapter's LUID via DXGI (EnumAdapters1, first AMD adapter) and keep only
// instances whose LUID matches.
#include <pdh.h>
#include <PdhMsg.h>
#include <d3d11_4.h>
#include <algorithm>
#include <map>
#include <cctype>
#pragma comment(lib, "pdh.lib")

static std::string wszToUtf8(const wchar_t* w)
{
    if (!w) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

// Look up a localized object/counter name by index; empty on failure.
static std::wstring pdhName(int index)
{
    wchar_t buf[256] = {};
    DWORD sz = 256;
    if (PdhLookupPerfNameByIndexW(nullptr, index, buf, &sz) != ERROR_SUCCESS) return {};
    return buf;
}

// Resolve the LUID low part of the first AMD GPU adapter via DXGI.
static unsigned long long amdAdapterLuid()
{
    HMODULE dxgi = LoadLibraryA("dxgi.dll");
    if (!dxgi) return 0;
    typedef HRESULT(STDAPICALLTYPE* PFCreate)(REFIID, void**);
    auto create = (PFCreate)GetProcAddress(dxgi, "CreateDXGIFactory1");
    if (!create) { FreeLibrary(dxgi); return 0; }
    IDXGIFactory4* factory = nullptr;
    if (FAILED(create(IID_PPV_ARGS(&factory)))) { FreeLibrary(dxgi); return 0; }
    unsigned long long result = 0;
    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, &adapter)); ++i) {
        DXGI_ADAPTER_DESC1 d{};
        adapter->GetDesc1(&d);
        if (d.VendorId == 0x1002) { result = d.AdapterLuid.LowPart; adapter->Release(); break; }
        adapter->Release();
    }
    factory->Release();
    FreeLibrary(dxgi);
    return result;
}

// Parse the Perflib counter table from registry. The "Counter" value is
// REG_MULTI_SZ: alternating "index" / "name" strings, e.g.
//   ..., "GPU Process Memory", "9362", "Total Committed", "9364", ...
// We need the *numeric index* of the object (for PdhAddCounterW paths like
// "\GPU Process Memory(9362)\Dedicated Usage(9368)") as well as the names.
struct PerflibCounters {
    std::wstring objName;    // "GPU Process Memory"
    int          objIndex = 0;
    std::wstring dedName;    // "Dedicated Usage"
    int          dedIndex = 0;
    std::wstring shareName;  // "Shared Usage"
    int          shareIndex = 0;
};

static bool parsePerflibCounters(PerflibCounters& c, bool dbg)
{
    const wchar_t* langs[] = { L"009", L"0804" };
    for (auto lang : langs) {
        HKEY hKey;
        std::wstring path = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Perflib\\";
        path += lang;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS)
            continue;
        std::vector<BYTE> raw(4 << 20);
        DWORD sz = (DWORD)raw.size();
        LONG rr = RegQueryValueExW(hKey, L"Counter", nullptr, nullptr, raw.data(), &sz);
        RegCloseKey(hKey);
        if (rr != ERROR_SUCCESS) continue;

        std::vector<std::wstring> items;
        const wchar_t* base = (const wchar_t*)raw.data();
        size_t maxChars = sz / sizeof(wchar_t);
        size_t pos = 0;
        while (pos < maxChars) {
            size_t len = 0;
            while (pos + len < maxChars && base[pos + len] != 0) ++len;
            if (len > 0) items.emplace_back(base + pos, len);
            pos += len + 1;
        }

        // scan: items alternate index/name. Object name is followed by its index,
        // then each counter is (index, name). Layout: ..., objIdx, objName,
        // ctrIdx, ctrName, ...
        bool inObj = false;
        int pendingIdx = 0;
        for (size_t t = 0; t < items.size(); ++t) {
            bool isNum = !items[t].empty() && items[t][0] >= L'0' && items[t][0] <= L'9';
            std::wstring lower = items[t];
            std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
            if (isNum) {
                pendingIdx = _wtoi(items[t].c_str());
            } else {
                if (lower.find(L"gpu process memory") != std::wstring::npos) {
                    c.objName = items[t];
                    c.objIndex = pendingIdx;
                    inObj = true;
                } else if (inObj && lower == L"dedicated usage") {
                    c.dedName = items[t];
                    c.dedIndex = pendingIdx;
                } else if (inObj && lower == L"shared usage") {
                    c.shareName = items[t];
                    c.shareIndex = pendingIdx;
                }
            }
        }
        if (dbg) fprintf(stderr, "[dbg] lang=%ls obj=%ls(%d) ded=%ls(%d) share=%ls(%d)\n",
                         lang, c.objName.c_str(), c.objIndex, c.dedName.c_str(),
                         c.dedIndex, c.shareName.c_str(), c.shareIndex);
        if (!c.objName.empty() && !c.dedName.empty() && !c.shareName.empty() &&
            c.objIndex && c.dedIndex && c.shareIndex)
            return true;
    }
    return false;
}

std::vector<ProcessInfo> GpuDataProvider::processes() const
{
    std::vector<ProcessInfo> out;
    bool dbg = getenv("AMDSMI_DEBUG") != nullptr;

    PerflibCounters pc;
    if (!parsePerflibCounters(pc, dbg)) {
        if (dbg) fprintf(stderr, "[dbg] perflib parse failed\n");
        return out;
    }

    // Our adapter's LUID; instances from other adapters are ignored.
    unsigned long long myLuid = amdAdapterLuid();

    PDH_HQUERY query = nullptr;
    if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS) return out;

    struct InstMem { long long dedicated = 0, shared = 0; };
    std::map<int, InstMem> byPid;

    auto readArray = [&](const std::wstring& counterName, bool isShared) {
        wchar_t path[512];
        swprintf_s(path, L"\\%s(*)\\%s", pc.objName.c_str(), counterName.c_str());
        PDH_HCOUNTER hc = nullptr;
        PDH_STATUS ar = PdhAddCounterW(query, path, 0, &hc);
        if (ar != ERROR_SUCCESS) {
            if (dbg) fprintf(stderr, "[dbg] AddCounter failed 0x%08X: %ls\n", (unsigned)ar, path);
            return;
        }
        PdhCollectQueryData(query);
        DWORD bufSize = 0, itemCount = 0;
        PDH_STATUS st = PdhGetFormattedCounterArrayW(hc, PDH_FMT_NOSCALE, &bufSize, &itemCount, nullptr);
        if (dbg) fprintf(stderr, "[dbg] array probe: st=0x%08X items=%u bufSize=%u\n", (unsigned)st, itemCount, bufSize);
        if (st != PDH_MORE_DATA || itemCount == 0 || bufSize == 0) {
            PdhRemoveCounter(hc);
            return;
        }
        std::vector<BYTE> buf(bufSize);
        st = PdhGetFormattedCounterArrayW(hc, PDH_FMT_NOSCALE, &bufSize, &itemCount,
                                          reinterpret_cast<PPDH_FMT_COUNTERVALUE_ITEM_W>(buf.data()));
        if (st == ERROR_SUCCESS) {
            auto items = reinterpret_cast<PPDH_FMT_COUNTERVALUE_ITEM_W>(buf.data());
            if (dbg) fprintf(stderr, "[dbg] counter %ls: %u items\n", counterName.c_str(), itemCount);
            for (DWORD i = 0; i < itemCount; ++i) {
                if (!items[i].szName) continue;
                std::wstring inst(items[i].szName);
                // parse: pid_<n>_luid_<hi>_<lo>_phys_<p>
                size_t p = inst.find(L"pid_");
                if (p == std::wstring::npos) continue;
                int pid = _wtoi(inst.c_str() + p + 4);
                size_t l = inst.find(L"luid_", p);
                if (pid <= 0 || l == std::wstring::npos) continue;
                // hex tokens after luid_: hi and lo
                size_t q = l + 5;                       // start of hi token
                size_t u = inst.find(L'_', q);          // end of hi token
                unsigned long long lo = 0;
                if (u != std::wstring::npos) {
                    size_t v = inst.find(L'_', u + 1);  // end of lo token
                    std::wstring loTok = inst.substr(u + 1, v == std::wstring::npos ? std::wstring::npos : v - u - 1);
                    if (!loTok.empty()) lo = _wcstoi64(loTok.c_str(), nullptr, 16);
                }
                if (myLuid && lo != myLuid) continue;  // other adapter
                long long bytes = (long long)items[i].FmtValue.doubleValue;
                InstMem& m = byPid[pid];
                if (isShared) m.shared += bytes; else m.dedicated += bytes;
            }
        }
        PdhRemoveCounter(hc);
    };

    readArray(pc.dedName, false);
    readArray(pc.shareName, true);
    PdhCloseQuery(query);

    for (auto& kv : byPid) {
        ProcessInfo pi;
        pi.pid = kv.first;
        pi.dedicatedMB = kv.second.dedicated / (1024 * 1024);
        pi.sharedMB = kv.second.shared / (1024 * 1024);
        if (pi.dedicatedMB <= 0 && pi.sharedMB <= 0) continue;
        // resolve process name
        HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pi.pid);
        if (hProc) {
            wchar_t exe[MAX_PATH]; DWORD sz = MAX_PATH;
            if (QueryFullProcessImageNameW(hProc, 0, exe, &sz)) {
                std::string full = wszToUtf8(exe);
                size_t slash = full.find_last_of("/\\");
                pi.name = slash == std::string::npos ? full : full.substr(slash + 1);
            }
            CloseHandle(hProc);
        }
        if (pi.name.empty()) pi.name = "pid_" + std::to_string(pi.pid);
        out.push_back(pi);
    }
    std::sort(out.begin(), out.end(), [](const ProcessInfo& a, const ProcessInfo& b) {
        return a.dedicatedMB > b.dedicatedMB;
    });
    return out;
}
