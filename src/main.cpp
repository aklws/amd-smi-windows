#include "gpudata.h"
#include "layout.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
static bool g_isConsole = false;
static bool enableAnsi() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (!GetConsoleMode(h, &mode)) return false;
    g_isConsole = true;
    return SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
}
static void clearScreen() { if (g_isConsole) system("cls"); }
static int consoleWidth() {
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!GetConsoleScreenBufferInfo(h, &csbi)) return 0;
    return csbi.srWindow.Right - csbi.srWindow.Left + 1;
}
#else
static bool enableAnsi() { return true; }
static void clearScreen() { system("clear"); }
static int consoleWidth() { return 0; }
#endif
static void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static const char* TOOL_VERSION = "1.1.0";

// ---------- string helpers ----------
static std::string center(const std::string& s, size_t w) {
    if (s.size() >= w) return s.substr(0, w);
    size_t l = (w - s.size()) / 2;
    return std::string(l, ' ') + s + std::string(w - s.size() - l, ' ');
}
static std::string rep(char c, size_t n) { return std::string(n, c); }

// Effective table width: full 78 when redirected or wide enough, otherwise
// the nvidia-smi-classic layout shrunk by dropping column groups.
static int g_width = 78;        // active layout width
static int g_drops = 0;         // column groups dropped (see layout.h)

static void computeLayout(int forcedWidth) {
    if (forcedWidth > 0) {
        g_width = forcedWidth < 40 ? 40 : (forcedWidth > 78 ? 78 : forcedWidth);
    } else if (!g_isConsole) {
        g_width = 78;  // redirected to file/pipe: full layout
    } else {
        int w = consoleWidth();
        g_width = (w > 0 && w < 78) ? w : 78;
    }
    g_drops = layout::dropCountForWidth(g_width);
}

// Strict cell grid. Full layout: '|' + 29 + '|' + 22 + '|' + 25 + '|' = 78.
// Separators land at absolute cols 0, C1, C2, C3 (recomputed for narrow widths).
static size_t G_C1 = 30, G_C2 = 53, G_C3 = 77;

static void recomputeGrid() {
    // col1 (fan/temp/perf/power) keeps its 29 chars when possible; narrow
    // widths shave it first, then col3. col2 must fit "00000000:03:00.0"
    // (16) + "On" (6 with Disp.A) when those columns are visible.
    size_t w = (size_t)g_width;
    if (w >= 78) { G_C1 = 30; G_C2 = 53; G_C3 = 77; return; }
    size_t c1 = w >= 60 ? 29 : (w >= 50 ? 24 : 19);
    G_C1 = c1 + 1;
    G_C3 = w - 1;
    size_t rest = G_C3 - G_C1 - 1;       // cols available for col2+col3 interiors
    // col2 holds bus-id (16) + Disp.A (6) when shown; when bus-id is dropped
    // it holds the memory string ("5325MiB / 16304MiB" ~ 17). col3 (util)
    // needs at least 8.
    bool busShown = g_drops < layout::COL_BUSID;
    size_t c2min = busShown ? 22 : 17;
    size_t c2 = rest - 8;                // give col2 everything minus col3's minimum
    if (c2 < c2min) c2 = c2min;
    if (c2 > rest - 8) c2 = rest - 8;
    G_C2 = G_C1 + 1 + c2;
}

struct Grid {
    std::string s;
    Grid() : s(G_C3, ' ') { s[0] = '|'; s[G_C1] = '|'; s[G_C2] = '|'; }
    void set(size_t col, const std::string& text) {
        size_t end = col + text.size();
        if (end > G_C3) end = G_C3;
        if (end <= col) return;
        if (s.size() < end) s.resize(end, ' ');
        s.replace(col, end - col, text.substr(0, end - col));
    }
    void cell(size_t col, size_t width, const std::string& text) {
        std::string t = text.size() > width ? text.substr(0, width) : text;
        std::string out = t + std::string(width - t.size(), ' ');
        set(col, out);
    }
    std::string str() const {
        std::string r = s;
        if (r.size() < G_C3 + 1) r.resize(G_C3 + 1, ' ');
        r[0] = '|'; r[G_C3] = '|';
        return r;
    }
};

struct PlainRow {
    std::string s;
    PlainRow() : s(G_C3, ' ') {}
    void set(size_t col, const std::string& text) {
        size_t end = col + text.size();
        if (end > G_C3) end = G_C3;
        if (end <= col) return;
        if (s.size() < end) s.resize(end, ' ');
        s.replace(col, end - col, text.substr(0, end - col));
    }
    std::string str() const {
        std::string r = s;
        if (r.size() < G_C3 + 1) r.resize(G_C3 + 1, ' ');
        r[0] = '|'; r[G_C3] = '|';
        return r;
    }
};

static std::string colRule(char c) {
    std::string s;
    s.reserve(G_C3 + 1);
    s += c; s += rep(c, G_C1 - 1); s += '+';
    s += rep(c, G_C2 - G_C1 - 1); s += '+';
    s += rep(c, G_C3 - G_C2 - 1); s += '+';
    return s;
}

static void printTableHeader(const std::string& drv, const std::string& hip) {
    recomputeGrid();
    std::cout << rep('-', g_width) << "\n";
    {
        PlainRow r;
        std::string left = "AMD-SMI v" + std::string(TOOL_VERSION) + "    ";
        std::string info = "Driver: " + drv + "  HIP: " + hip;
        r.set(1, left);
        size_t icol = G_C3 - 1 - info.size();
        if (icol < G_C1) icol = G_C1;
        r.set(icol, info);
        std::cout << r.str() << "\n";
    }
    {
        Grid h;
        h.set(1, " GPU  Name");
        size_t hcol = G_C1 + 1;
        if (layout::columnVisible(g_drops, layout::COL_BUSID)) {
            h.set(hcol, "Bus-Id");
            hcol += (layout::columnVisible(g_drops, layout::COL_DISP) && G_C2 - hcol >= 22) ? 16 : G_C2 - hcol;
        }
        if (layout::columnVisible(g_drops, layout::COL_DISP))
            h.set(hcol, "Disp.A");
        if (layout::columnVisible(g_drops, layout::COL_ECC))
            h.set(G_C2 + 1, " Volatile Uncorr. ECC");
        std::cout << h.str() << "\n";
    }
    {
        Grid h;
        std::string l1 = "Fan  Temp  Perf Pwr:Usage/Cap";
        if (l1.size() > G_C1 - 1) l1 = l1.substr(0, G_C1 - 1);
        h.set(1, l1);
        std::string mem = "Memory-Usage";
        size_t mw = G_C2 - G_C1 - 1;
        h.set(G_C1 + 1 + (mw > mem.size() ? (mw - mem.size()) / 2 : 0), mem);
        std::string util = layout::columnVisible(g_drops, layout::COL_COMPUTE)
                         ? " GPU-Util  Compute M." : " GPU-Util";
        h.set(G_C2 + 1, util);
        std::cout << h.str() << "\n";
    }
    if (layout::columnVisible(g_drops, layout::COL_MIG)) {
        Grid h;
        h.set(G_C2 + 16, "MIG M.");
        std::cout << h.str() << "\n";
    }
    std::cout << colRule('=') << "\n";
}

static void printGpuRow(const GpuInfo& g, const HipDeviceInfo* h) {
    // ---- line 1: id + name | bus-id + disp | utilization ----
    {
        Grid r;
        r.cell(1, 4, std::to_string(g.index));
        std::string name = g.name;
        size_t nameW = G_C1 - 6;   // cols 5..G_C1-1
        if (name.size() > nameW) name = name.substr(0, nameW);
        r.cell(5, nameW, name);

        size_t busCol = G_C1 + 1;
        if (layout::columnVisible(g_drops, layout::COL_BUSID)) {
            std::string bus = "N/A";
            if (h && h->available) {
                char buf[64];
                snprintf(buf, sizeof(buf), "%08x:%02x:%02x.0", h->pciDomain, h->pciBus, h->pciDevice);
                bus = buf;
            }
            // bus takes 16 when Disp.A follows, otherwise the whole col2
            size_t bw = (layout::columnVisible(g_drops, layout::COL_DISP) && G_C2 - busCol >= 22)
                      ? 16 : G_C2 - busCol;
            r.cell(busCol, bw, bus);
            busCol += bw;
        }
        if (layout::columnVisible(g_drops, layout::COL_DISP))
            r.cell(busCol, 6, g.hasDesktops ? "On" : "Off");

        size_t utilW = layout::columnVisible(g_drops, layout::COL_COMPUTE) ? 8 : G_C3 - G_C2 - 1;
        r.cell(G_C2 + 1, utilW, g.sUsage ? layout::fmtPct(g.gpuUsagePct) : "N/A");
        if (layout::columnVisible(g_drops, layout::COL_COMPUTE))
            r.cell(G_C2 + 10, 10, "Default");
        std::cout << r.str() << "\n";
    }
    // ---- line 2: fan/temp/perf/power | memory | ECC/MIG ----
    {
        Grid r;
        std::string fan = g.sFan ? layout::fmtPct(g.fanDutyPct) : "N/A";
        std::string temp = g.sTemp ? layout::fmtTemp(g.temperatureC) : "N/A";
        std::string curPw = g.sTbp ? layout::fmtPower(g.totalBoardPowerW)
                                   : (g.sPower ? layout::fmtPower(g.powerW) : "N/A");
        std::string cap = (g.powerLimitPct != 0 || g.powerLimitW > 0)
                        ? std::to_string(100 + g.powerLimitPct) + "%" : "N/A";
        std::string pw = curPw + "/" + cap;
        size_t a = 1;
        r.cell(a, 4, fan);            a += 5;
        r.cell(a, 5, temp);           a += 6;
        r.cell(a, 5, "P0");           a += 6;
        size_t pwW = G_C1 - 1 - a;
        r.cell(a, pwW > 11 ? 11 : pwW, pw);

        std::string memUsed = g.sVram ? std::to_string(g.vramUsedMB) + "MiB" : "N/A";
        std::string memTotal = g.totalVramMB ? std::to_string(g.totalVramMB) + "MiB" : "N/A";
        std::string mem = memUsed + " / " + memTotal;
        size_t mw = G_C2 - G_C1 - 1;
        r.set(G_C1 + 1, center(mem, mw));

        if (layout::columnVisible(g_drops, layout::COL_ECC)) {
            // ECC column: N/A on the first line's row already; here MIG cell
            r.cell(G_C2 + 1, G_C3 - G_C2 - 1, layout::columnVisible(g_drops, layout::COL_MIG) ? "N/A" : "");
        }
        std::cout << r.str() << "\n";
    }
    // ---- line 3: extra telemetry (AMD specific) ----
    {
        Grid r;
        std::string extra = "Hot " + (g.sHotspot ? layout::fmtTemp(g.hotspotC) : "N/A")
            + " Mem " + (g.sMemTemp ? layout::fmtTemp(g.memoryTempC) : "N/A")
            + " GFX " + (g.sClock ? std::to_string(g.gpuClockMHz) : "N/A")
            + " MR " + (g.sVramClock ? std::to_string(g.vramClockMHz) : "N/A");
        size_t w = G_C1 - 2;
        if (extra.size() > w) extra = extra.substr(0, w);
        r.cell(1, w, extra);
        std::cout << r.str() << "\n";
    }
}

static void printProcesses(const std::vector<ProcessInfo>& procs) {
    std::cout << colRule('-') << "\n";
    {
        Grid r;
        r.cell(1, 10, " Processes:");
        std::cout << r.str() << "\n";
    }
    {
        PlainRow r;
        r.set(2,  "GPU  ");
        r.set(11, "GI ");
        r.set(17, "CI ");
        r.set(22, "PID    ");
        r.set(31, "Type ");
        r.set(38, "Process name");
        if (G_C3 >= 77) r.set(67, "GPU Memory");
        std::cout << r.str() << "\n";
    }
    {
        PlainRow r;
        r.set(2,  "ID ");
        r.set(11, "ID ");
        r.set(17, "ID ");
        if (G_C3 >= 77) r.set(72, "Usage");
        std::cout << r.str() << "\n";
    }
    std::cout << "|" << rep('=', g_width - 2) << "|\n";
    if (procs.empty()) {
        PlainRow r;
        r.set(2, "No running processes found");
        std::cout << r.str() << "\n";
        std::cout << rep('-', g_width) << "\n";
        return;
    }
    static const size_t MAX_ROWS = 10;
    size_t shown = procs.size() < MAX_ROWS ? procs.size() : MAX_ROWS;
    for (size_t i = 0; i < shown; ++i) {
        const auto& p = procs[i];
        Grid r;
        r.cell(2, 4, std::to_string(p.gpuIndex));
        r.cell(11, 3, "N/A");
        r.cell(17, 3, "N/A");
        r.cell(22, 7, std::to_string(p.pid));
        r.cell(31, 5, "C");
        std::string name = p.name;
        size_t nameW = G_C3 >= 67 ? 28 : G_C3 - 39;
        if (name.size() > nameW) name = name.substr(0, nameW);
        r.cell(38, nameW, name);
        if (G_C3 >= 77) r.cell(68, 9, layout::fmtProcMem(p.dedicatedMB, p.sharedMB));
        std::cout << r.str() << "\n";
    }
    if (procs.size() > MAX_ROWS) {
        size_t hidden = procs.size() - MAX_ROWS;
        long long hiddenMB = 0;
        for (size_t i = MAX_ROWS; i < procs.size(); ++i) hiddenMB += procs[i].dedicatedMB;
        Grid r;
        std::string note = layout::fmtMoreRow(hidden, hiddenMB);
        size_t noteW = G_C3 >= 67 ? 28 : G_C3 - 39;
        if (note.size() > noteW) note = note.substr(0, noteW);
        r.cell(38, noteW, note);
        std::cout << r.str() << "\n";
    }
    std::cout << rep('-', g_width) << "\n";
}

static void printFull(GpuDataProvider& p, bool withProcesses) {
    auto gpus = p.gpus();
    auto hips = p.hipDevices();
    printTableHeader(p.driverVersion(), p.hipVersion());
    for (size_t i = 0; i < gpus.size(); ++i) {
        const HipDeviceInfo* h = nullptr;
        for (auto& d : hips) if (d.available && d.name.find(gpus[i].name) != std::string::npos) { h = &d; break; }
        if (!h && !hips.empty() && hips[0].available) h = &hips[0];
        printGpuRow(gpus[i], h);
    }
    if (withProcesses) printProcesses(p.processes());
    else std::cout << colRule('-') << "\n";
}

// ---------- JSON ----------

static std::string jsonNum(bool ok, const std::string& fmtVal) {
    return ok ? fmtVal : "null";
}

static void printJson(GpuDataProvider& p, bool withProcesses) {
    auto gpus = p.gpus();
    auto hips = p.hipDevices();
    std::ostringstream o;
    o << "{\n";
    o << "  \"driver_version\": \"" << layout::jsonEscape(p.driverVersion()) << "\",\n";
    o << "  \"hip_version\": \"" << layout::jsonEscape(p.hipVersion()) << "\",\n";
    o << "  \"gpu\": [\n";
    for (size_t i = 0; i < gpus.size(); ++i) {
        const auto& g = gpus[i];
        const HipDeviceInfo* h = nullptr;
        for (auto& d : hips) if (d.available && d.name.find(g.name) != std::string::npos) { h = &d; break; }
        if (!h && !hips.empty() && hips[0].available) h = &hips[0];

        o << "    {\n";
        o << "      \"index\": " << g.index << ",\n";
        o << "      \"name\": \"" << layout::jsonEscape(g.name) << "\",\n";
        o << "      \"uuid\": \"GPU-" << layout::jsonEscape(g.deviceId) << "-" << g.index << "\",\n";
        o << "      \"vendor\": \"AMD\",\n";
        o << "      \"pci_bus_id\": ";
        if (h && h->available) {
            char buf[64];
            snprintf(buf, sizeof(buf), "%08x:%02x:%02x.0", h->pciDomain, h->pciBus, h->pciDevice);
            o << "\"" << buf << "\"";
        } else o << "null";
        o << ",\n";
        o << "      \"display_active\": " << (g.hasDesktops ? "true" : "false") << ",\n";
        o << "      \"utilization_gpu\": " << jsonNum(g.sUsage, std::to_string((int)g.gpuUsagePct)) << ",\n";
        o << "      \"temperature_gpu\": " << jsonNum(g.sTemp, std::to_string((int)g.temperatureC)) << ",\n";
        o << "      \"temperature_hotspot\": " << jsonNum(g.sHotspot, std::to_string((int)g.hotspotC)) << ",\n";
        o << "      \"temperature_memory\": " << jsonNum(g.sMemTemp, std::to_string((int)g.memoryTempC)) << ",\n";
        o << "      \"fan_speed_pct\": " << jsonNum(g.sFan, std::to_string(g.fanDutyPct)) << ",\n";
        o << "      \"power_draw_w\": " << jsonNum(g.sTbp || g.sPower,
                std::to_string((int)(g.sTbp ? g.totalBoardPowerW : g.powerW))) << ",\n";
        o << "      \"power_limit_pct\": " << jsonNum(g.powerLimitPct != 0, std::to_string(100 + g.powerLimitPct)) << ",\n";
        o << "      \"clocksgraphics_mhz\": " << jsonNum(g.sClock, std::to_string(g.gpuClockMHz)) << ",\n";
        o << "      \"clocksmemory_mhz\": " << jsonNum(g.sVramClock, std::to_string(g.vramClockMHz)) << ",\n";
        o << "      \"memory_used_mib\": " << jsonNum(g.sVram, std::to_string(g.vramUsedMB)) << ",\n";
        o << "      \"memory_total_mib\": " << (g.totalVramMB ? std::to_string(g.totalVramMB) : std::string("null")) << ",\n";
        o << "      \"memory_shared_mib\": " << jsonNum(g.sShared, std::to_string(g.sharedMemMB)) << ",\n";
        if (withProcesses) {
            o << "      \"processes\": [\n";
            const auto procs = p.processes();
            for (size_t j = 0; j < procs.size(); ++j) {
                const auto& pr = procs[j];
                o << "        { \"pid\": " << pr.pid
                  << ", \"process_name\": \"" << layout::jsonEscape(pr.name) << "\""
                  << ", \"gpu_uuid\": \"GPU-" << layout::jsonEscape(g.deviceId) << "-" << g.index << "\""
                  << ", \"gpu_memory_dedicated_mib\": " << pr.dedicatedMB
                  << ", \"gpu_memory_shared_mib\": " << pr.sharedMB << " }";
                if (j + 1 < procs.size()) o << ",";
                o << "\n";
            }
            o << "      ]\n";
        } else {
            o << "      \"processes\": []\n";
        }
        o << "    }";
        if (i + 1 < gpus.size()) o << ",";
        o << "\n";
    }
    o << "  ]\n";
    o << "}\n";
    std::cout << o.str();
}

static void printCsv(GpuDataProvider& p, const std::string& fields) {
    std::vector<std::string> keys;
    std::string cur; std::istringstream is(fields);
    while (std::getline(is, cur, ',')) if (!cur.empty()) keys.push_back(cur);
    for (size_t i = 0; i < keys.size(); ++i) std::cout << keys[i] << (i+1<keys.size()?",":"");
    std::cout << "\n";
    for (auto& g : p.gpus()) {
        for (size_t i = 0; i < keys.size(); ++i) {
            const std::string& k = keys[i];
            std::string v = "N/A";
            if (k=="index") v=std::to_string(g.index);
            else if (k=="name") v=g.name;
            else if (k=="utilization.gpu") v=g.sUsage?std::to_string((int)g.gpuUsagePct):"N/A";
            else if (k=="temperature.gpu") v=g.sTemp?std::to_string((int)g.temperatureC):"N/A";
            else if (k=="temperature.memory") v=g.sMemTemp?std::to_string((int)g.memoryTempC):"N/A";
            else if (k=="power.draw") v=(g.sTbp&&g.totalBoardPowerW>0)?std::to_string((int)g.totalBoardPowerW):(g.sPower?std::to_string((int)g.powerW):"N/A");
            else if (k=="clocks.current.graphics") v=g.sClock?std::to_string(g.gpuClockMHz):"N/A";
            else if (k=="clocks.current.memory") v=g.sVramClock?std::to_string(g.vramClockMHz):"N/A";
            else if (k=="memory.used") v=g.sVram?std::to_string(g.vramUsedMB):"N/A";
            else if (k=="memory.total") v=g.totalVramMB?std::to_string(g.totalVramMB):"N/A";
            else if (k=="fan.speed") v=g.sFan?std::to_string(g.fanDutyPct):"N/A";
            std::cout << v << (i+1<keys.size()?",":"");
        }
        std::cout << "\n";
    }
}

static void printHelp() {
    std::cout <<
        "amd-smi - Windows AMD GPU System Management Interface (ADLX based)\n\n"
        "USAGE:\n  amd-smi [OPTION]\n\n"
        "OPTIONS:\n"
        "  -h, --help                    Show this help\n"
        "  -v, --version                 Show tool / driver / HIP versions\n"
        "  -L, --list-gpus               List GPUs with IDs\n"
        "  -l SEC, --loop=SEC            Continuously refresh every SEC seconds\n"
        "  -i MS, --interval=MS          Sampling period in milliseconds (with -n)\n"
        "  -n N, --iterations=N          Number of samples (default: unlimited with -l/-i)\n"
        "  -q, --query                   Full query (default)\n"
        "  --query-gpu=FIELDS            Select fields, CSV output\n"
        "  --json                        JSON output (all metrics + processes)\n"
        "  --no-process                  Hide process table\n"
        "  -width N                      Console width override (default: auto)\n\n"
        "FIELDS: index, name, utilization.gpu, temperature.gpu, temperature.memory,\n"
        "        power.draw, clocks.current.graphics, clocks.current.memory,\n"
        "        memory.used, memory.total, fan.speed\n";
}

int main(int argc, char** argv) {
    enableAnsi();
    GpuDataProvider provider;
    if (!provider.initialize()) {
        std::cerr << "amd-smi: failed to initialize ADLX. Is an AMD driver installed?\n";
        return 1;
    }
    if (!provider.enumerate()) {
        std::cerr << "amd-smi: no AMD GPU found.\n";
        provider.terminate();
        return 1;
    }

    int loopSec = 0;          // -l, seconds
    int intervalMs = 0;       // -i, milliseconds
    int iterations = 0;       // -n, 0 = unlimited
    int forcedWidth = 0;      // -width
    std::string queryGpu;
    bool listOnly=false, versionOnly=false, noProcess=false, jsonOut=false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a=="-h"||a=="--help") { printHelp(); provider.terminate(); return 0; }
        else if (a=="-v"||a=="--version") versionOnly=true;
        else if (a=="-L"||a=="--list-gpus") listOnly=true;
        else if (a=="--no-process") noProcess=true;
        else if (a=="--json") jsonOut=true;
        else if (a=="-width" && i+1<argc) forcedWidth=atoi(argv[++i]);
        else if (a=="-i" && i+1<argc) intervalMs=atoi(argv[++i]);
        else if (a.rfind("--interval=",0)==0) intervalMs=atoi(a.c_str()+11);
        else if (a=="-n" && i+1<argc) iterations=atoi(argv[++i]);
        else if (a.rfind("--iterations=",0)==0) iterations=atoi(a.c_str()+13);
        else if (a.rfind("--loop=",0)==0) loopSec=atoi(a.c_str()+7);
        else if (a=="-l" && i+1<argc) loopSec=atoi(argv[++i]);
        else if (a.rfind("--query-gpu=",0)==0) queryGpu=a.substr(12);
    }

    if (versionOnly) {
        std::cout << "AMD-SMI v" << TOOL_VERSION << "\nDriver Version: " << provider.driverVersion()
                  << "\nHIP Version:    " << provider.hipVersion() << "\n";
        provider.terminate(); return 0;
    }
    if (listOnly) {
        provider.refresh();
        for (auto& g : provider.gpus()) {
            char uuid[64];
            snprintf(uuid, sizeof(uuid), "GPU-%s-%d", g.deviceId.c_str(), g.index);
            std::cout << uuid << "  " << g.name << "\n";
        }
        provider.terminate(); return 0;
    }

    computeLayout(forcedWidth);

    // sampling period: -i ms wins over -l s; default single shot
    int periodMs = 0;
    if (intervalMs > 0) periodMs = intervalMs;
    else if (loopSec > 0) periodMs = loopSec * 1000;

    int produced = 0;
    do {
        provider.refresh();
        if (jsonOut) printJson(provider, !noProcess);
        else if (!queryGpu.empty()) printCsv(provider, queryGpu);
        else { if (periodMs > 0) clearScreen(); printFull(provider, !noProcess); }
        ++produced;
        if (periodMs > 0) sleepMs(periodMs);
    } while (periodMs > 0 && (iterations <= 0 || produced < iterations));

    provider.terminate();
    return 0;
}