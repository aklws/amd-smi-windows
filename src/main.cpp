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

static const char* TOOL_VERSION = "1.2.0";

// ---------- string helpers ----------
static std::string center(const std::string& s, size_t w) {
    if (s.size() >= w) return s.substr(0, w);
    size_t l = (w - s.size()) / 2;
    return std::string(l, ' ') + s + std::string(w - s.size() - l, ' ');
}
static std::string rep(char c, size_t n) { return std::string(n, c); }

// Effective table width. nvidia-smi's modern (wide-terminal) layout is 90
// columns: '|' + 41 + '|' + 24 + '|' + 21 + '|' = 90, with separators at
// cols 0 / 42 / 67 / 89. When the console is narrower we fall back to the
// classic 78-column layout (0 / 36 / 57 / 77), then to the shrinking layout
// that drops column groups (see layout.h).
static int g_width = 78;        // active layout width
static int g_drops = 0;         // column groups dropped (see layout.h)

static void computeLayout(int forcedWidth) {
    if (forcedWidth > 0) {
        g_width = forcedWidth < 40 ? 40 : (forcedWidth > 90 ? 90 : forcedWidth);
    } else if (!g_isConsole) {
        g_width = 78;  // redirected to file/pipe: classic 78-col layout
    } else {
        int w = consoleWidth();
        if (w >= 90) g_width = 90;            // nvidia-smi wide layout
        else if (w > 0 && w < 78) g_width = w; // shrink
        else g_width = 78;                    // classic
    }
    g_drops = layout::dropCountForWidth(g_width);
}

// Strict cell grid. Wide layout (>= 90 cols, nvidia-smi modern):
// '|' + 41 + '|' + 24 + '|' + 21 + '|' = 90 -> separators at 0, 42, 67, 89.
// Classic layout (78 cols): separators at 0, 36, 57, 77.
// Narrow widths shrink by dropping column groups.
static size_t G_C1 = 36, G_C2 = 57, G_C3 = 77;

static void recomputeGrid() {
    size_t w = (size_t)g_width;
    if (w >= 90) { G_C1 = 42; G_C2 = 67; G_C3 = 89; return; }
    if (w >= 78) { G_C1 = 36; G_C2 = 57; G_C3 = 77; return; }
    size_t c1 = w >= 60 ? 29 : (w >= 50 ? 24 : 19);
    G_C1 = c1 + 1;
    G_C3 = w - 1;
    size_t rest = G_C3 - G_C1 - 1;       // cols available for col2+col3 interiors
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
    // left-aligned cell
    void cell(size_t col, size_t width, const std::string& text) {
        std::string t = text.size() > width ? text.substr(0, width) : text;
        std::string out = t + std::string(width - t.size(), ' ');
        set(col, out);
    }
    // right-aligned cell: text ends at col+width-1 (nvidia-smi style)
    void rcell(size_t col, size_t width, const std::string& text) {
        std::string t = text.size() > width ? text.substr(0, width) : text;
        std::string out = std::string(width - t.size(), ' ') + t;
        set(col, out);
    }
    // right-aligned so text ends at `end` (inclusive char col)
    void rend(size_t end, const std::string& text) {
        size_t start = text.size() > end ? 0 : end + 1 - text.size();
        set(start, text.size() > end + 1 ? text.substr(0, end + 1) : text);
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
    void rcell(size_t end, const std::string& text) {
        size_t start = text.size() > end ? 0 : end + 1 - text.size();
        set(start, text.size() > end + 1 ? text.substr(0, end + 1) : text);
    }
    void rend(size_t end, const std::string& text) {
        size_t start = text.size() > end ? 0 : end + 1 - text.size();
        set(start, text.size() > end + 1 ? text.substr(0, end + 1) : text);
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

// nvidia-smi style border: '+' at every segment junction, '-' in between.
static std::string topRule() {
    std::string s;
    s.reserve(G_C3 + 1);
    s += '+'; s += rep('-', G_C1 - 1); s += '+';
    s += rep('-', G_C2 - G_C1 - 1); s += '+';
    s += rep('-', G_C3 - G_C2 - 1); s += '+';
    return s;
}

static void printTableHeader(const std::string& drv, const std::string& hip) {
    recomputeGrid();
    std::cout << topRule() << "\n";
    {
        // title row: three blocks spread left / center / right
        //   | AMD-SMI v1.2.0          Driver: xx.xx      HIP: x.xx.x |
        PlainRow r;
        std::string left = " AMD-SMI v" + std::string(TOOL_VERSION);
        std::string mid  = "Driver: " + drv;
        std::string right = "HIP: " + hip;
        r.set(1, left);
        // center the driver block in the content area (cols 1..G_C3-1)
        size_t contentW = G_C3 - 1;
        size_t midStart = (contentW > mid.size()) ? (contentW - mid.size()) / 2 : 1;
        if (midStart > left.size() + 1) r.set(midStart, mid);
        else r.set(left.size() + 2, mid);
        // right block flush to the right edge
        size_t rStart = (contentW > right.size()) ? contentW - right.size() : 1;
        r.set(rStart, right);
        std::cout << r.str() << "\n";
    }
    std::cout << topRule() << "\n";      // nvidia-smi: '+---+' rule under the title row
    // --- header line 1: GPU Name Driver-Model | Bus-Id Disp.A | Volatile Uncorr. ECC ---
    {
        Grid h;
        h.set(2, "GPU  Name");
        if (layout::columnVisible(g_drops, layout::COL_BUSID)) {
            // nvidia-smi: "| Bus-Id          Disp.A |"
            h.set(G_C1 + 2, "Bus-Id");
            if (layout::columnVisible(g_drops, layout::COL_DISP))
                h.rend(G_C2 - 2, "Disp.A");
        }
        if (layout::columnVisible(g_drops, layout::COL_ECC)) {
            // nvidia-smi 90-col: "| Volatile Uncorr. ECC |" -> text starts one
            // cell after the '|' (G_C2+2) and runs to col 88. On the 78-col
            // classic layout col3 is 19 wide: fall back to the short label.
            std::string ecc = "Volatile Uncorr. ECC";
            size_t avail = G_C3 - 1 - (G_C2 + 2) + 1;
            if (ecc.size() > avail) ecc = "Uncorr. ECC";
            if (ecc.size() > avail) ecc = ecc.substr(0, avail);
            h.set(G_C2 + 2, ecc);
        }
        std::cout << h.str() << "\n";
    }
    // --- header line 2: Fan Temp Perf Pwr:Usage/Cap | Memory-Usage | GPU-Util Compute M. ---
    {
        Grid h;
        h.set(2, "Fan  Temp  Perf");
        h.rend(G_C1 - 2, "Pwr:Usage/Cap");
        std::string mem = "Memory-Usage";
        size_t mw = G_C2 - G_C1 - 1;
        h.set(G_C1 + 1 + (mw > mem.size() ? (mw - mem.size()) / 2 : 0), mem);
        // col3 holds "GPU-Util  Compute M." (20 chars) only when wide enough
        // (90-col); on the narrower classic layout show GPU-Util alone.
        bool showCompute = layout::columnVisible(g_drops, layout::COL_COMPUTE)
                           && G_C3 - G_C2 - 1 >= 20;
        if (showCompute) {
            h.rend(G_C3 - 13, "GPU-Util");
            h.rend(G_C3 - 1, "Compute M.");
        } else {
            h.rend(G_C3 - 1, "GPU-Util");
        }
        std::cout << h.str() << "\n";
    }
    if (layout::columnVisible(g_drops, layout::COL_MIG)) {
        Grid h;
        h.rend(G_C3 - 1, "MIG M.");
        std::cout << h.str() << "\n";
    }
    std::cout << colRule('=') << "\n";
}

static void printGpuRow(const GpuInfo& g, const HipDeviceInfo* h) {
    // ---- line 1: id + name | bus-id + disp | utilization ----
    {
        Grid r;
        // index: right-aligned to col 4 (nvidia-smi: "|  0 ")
        r.rend(4, std::to_string(g.index));
        std::string name = g.name;
        size_t nameW = G_C1 - 8;   // cols 7..G_C1-2 (index ends 4, 2-space gap)
        if (name.size() > nameW) name = name.substr(0, nameW);
        r.cell(7, nameW, name);

        size_t busCol = G_C1 + 2;
        if (layout::columnVisible(g_drops, layout::COL_BUSID)) {
            std::string bus = "N/A";
            if (h && h->available) {
                char buf[64];
                snprintf(buf, sizeof(buf), "%08x:%02x:%02x.0", h->pciDomain, h->pciBus, h->pciDevice);
                bus = buf;
            }
            // nvidia-smi: "| 00000000:03:00.0  Off |" -> bus starts one cell
            // after the '|' (G_C1+2), Disp.A right-aligned to G_C2-2
            r.set(busCol, bus);
            busCol += bus.size();
        }
        if (layout::columnVisible(g_drops, layout::COL_DISP))
            r.rend(G_C2 - 2, g.hasDesktops ? "On" : "Off");

        if (layout::columnVisible(g_drops, layout::COL_COMPUTE)
            && G_C3 - G_C2 - 1 >= 20) {
            // wide (90-col): GPU-Util ends col 76, Compute M. ends col 88
            r.rend(G_C3 - 13, g.sUsage ? layout::fmtPct(g.gpuUsagePct) : "N/A");
            r.rend(G_C3 - 1, "Default");
        } else {
            r.rend(G_C3 - 1, g.sUsage ? layout::fmtPct(g.gpuUsagePct) : "N/A");
        }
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
        std::string pw = curPw + " / " + cap;
        // nvidia-smi (90-col): Fan ends 4, Temp ends 10, Perf ends 16,
        // Pwr:Usage/Cap right-aligned to col 40
        r.rend(4, fan);
        r.rend(10, temp);
        r.rend(16, "P0");
        r.rend(G_C1 - 2, pw);

        std::string memUsed = g.sVram ? std::to_string(g.vramUsedMB) + "MiB" : "N/A";
        std::string memTotal = g.totalVramMB ? std::to_string(g.totalVramMB) + "MiB" : "N/A";
        std::string mem = memUsed + " / " + memTotal;
        size_t mw = G_C2 - G_C1 - 1;
        r.set(G_C1 + 1, center(mem, mw));

        if (layout::columnVisible(g_drops, layout::COL_ECC)) {
            // MIG row: N/A right-aligned to col 76; if MIG dropped, ECC value is N/A here
            r.rend(G_C3 - 1, "N/A");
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

// nvidia-smi process table column anchors measured from the 90-col wide
// layout, linearly scaled to the active width (classic 78-col falls out as
// 3 / 8 / 12 / 26 / 31 / 37 / mem-right 68).
static size_t procAnchor(size_t p90) {
    size_t n = G_C3 + 1;                 // active char columns
    return (p90 * n + 45) / 90;
}
static void printProcesses(const std::vector<ProcessInfo>& procs) {
    std::cout << topRule() << "\n";
    {
        PlainRow r;                                  // full-width, no inner separators
        r.set(1, " Processes:");
        std::cout << r.str() << "\n";
    }
    // --- header line 1 / 2: nvidia-smi style (90-col anchors scaled) ---
    const size_t A_GPU  = procAnchor(3);
    const size_t A_GI   = procAnchor(9);
    const size_t A_CI   = procAnchor(14);
    const size_t A_PID  = procAnchor(30);
    const size_t A_TYPE = procAnchor(36);
    const size_t A_NAME = procAnchor(43);
    const size_t A_MEM  = procAnchor(79);
    const size_t A_USE  = procAnchor(83);
    {
        PlainRow r;
        r.set(A_GPU,  "GPU");
        r.set(A_GI,   "GI");
        r.set(A_CI,   "CI");
        r.set(A_PID,  "PID");
        r.set(A_TYPE, "Type");
        r.set(A_NAME, "Process name");
        r.rend(G_C3 - 2, "GPU Memory");     // right edge, flush with the values
        std::cout << r.str() << "\n";
    }
    {
        PlainRow r;
        r.set(A_GI,  "ID");
        r.set(A_CI,  "ID");
        r.rend(G_C3 - 2, "Usage");
        std::cout << r.str() << "\n";
    }
    std::cout << "|" << rep('=', g_width - 2) << "|\n";
    if (procs.empty()) {
        PlainRow r;
        r.set(2, "No running processes found");
        std::cout << r.str() << "\n";
        std::cout << topRule() << "\n";
        return;
    }
    static const size_t MAX_ROWS = 10;
    size_t shown = procs.size() < MAX_ROWS ? procs.size() : MAX_ROWS;
    for (size_t i = 0; i < shown; ++i) {
        const auto& p = procs[i];
        PlainRow r;                                    // no inner separators
        r.rend(A_GPU + 2, std::to_string(p.gpuIndex)); // value under "GPU"
        r.rend(A_GI + 1, "N/A");
        r.rend(A_CI + 1, "N/A");
        r.rend(A_PID + 2, std::to_string(p.pid));
        r.set(A_TYPE, "C");
        std::string name = p.name;
        size_t nameW = A_MEM > A_NAME ? A_MEM - A_NAME - 2 : G_C3 - A_NAME;
        if (name.size() > nameW) name = name.substr(0, nameW);
        r.set(A_NAME, name);
        r.rend(G_C3 - 2, layout::fmtProcMem(p.dedicatedMB, p.sharedMB));
        std::cout << r.str() << "\n";
    }
    if (procs.size() > MAX_ROWS) {
        size_t hidden = procs.size() - MAX_ROWS;
        long long hiddenMB = 0;
        for (size_t i = MAX_ROWS; i < procs.size(); ++i) hiddenMB += procs[i].dedicatedMB;
        PlainRow r;
        std::string note = layout::fmtMoreRow(hidden, hiddenMB);
        size_t noteW = A_MEM > A_NAME ? A_MEM - A_NAME - 2 : G_C3 - A_NAME;
        if (note.size() > noteW) note = note.substr(0, noteW);
        r.set(A_NAME, note);
        std::cout << r.str() << "\n";
    }
    std::cout << topRule() << "\n";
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
    else std::cout << topRule() << "\n";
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