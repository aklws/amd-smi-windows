#include "gpudata.h"

#include <chrono>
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
#else
static bool enableAnsi() { return true; }
static void clearScreen() { system("clear"); }
#endif
static void sleepSec(int s) { std::this_thread::sleep_for(std::chrono::seconds(s)); }

static const char* TOOL_VERSION = "1.0.0";

// ---------- string helpers ----------
static std::string center(const std::string& s, size_t w) {
    if (s.size() >= w) return s.substr(0, w);
    size_t l = (w - s.size()) / 2;
    return std::string(l, ' ') + s + std::string(w - s.size() - l, ' ');
}
static std::string rep(char c, size_t n) { return std::string(n, c); }

// Strict cell grid, nvidia-smi classic 78-char layout.
// Main box: '|' + 29 + '|' + 22 + '|' + 25 + '|' = 78 chars.
// Separators always land at absolute cols 0, 30, 53, 77.
static const size_t W    = 78;   // total width
static const size_t C1   = 30;   // first separator col
static const size_t C2   = 53;   // second separator col
static const size_t C3   = 77;   // last separator col
// interior content columns (after skipping the '|' separators)
static const size_t A0   = 1;    // col1 start
static const size_t B0   = 31;   // col2 start
static const size_t C0   = 54;   // col3 start

struct Grid {
    std::string s;
    Grid() : s(W - 1, ' ') { s[0] = '|'; s[C1] = '|'; s[C2] = '|'; }
    void set(size_t col, const std::string& text) {
        std::string t = text.size() > W - 2 ? text.substr(0, W - 2) : text;
        if (s.size() < col + t.size()) s.resize(col + t.size(), ' ');
        s.replace(col, t.size(), t);
    }
    // write into cell starting at absolute col, truncate to width, pad with spaces
    void cell(size_t col, size_t width, const std::string& text) {
        std::string t = text.size() > width ? text.substr(0, width) : text;
        std::string out = t + std::string(width - t.size(), ' ');
        set(col, out);
    }
    // full row: interior is cols 1..108, closing '|' at col 109
    std::string str() const {
        std::string r = s;
        if (r.size() < C3 + 1) r.resize(C3 + 1, ' ');
        r[C3] = '|';
        return r;
    }
};

// full-width row without internal separators (banner style)
struct PlainRow {
    std::string s;
    PlainRow() : s(W - 1, ' ') {}
    void set(size_t col, const std::string& text) {
        size_t end = col + text.size();
        if (end > C3) end = C3;  // never spill past the closing pipe
        s.replace(col, end - col, text.substr(0, end - col));
    }
    std::string str() const {
        std::string r = s;
        if (r.size() < C3 + 1) r.resize(C3 + 1, ' ');
        r[0] = '|'; r[C3] = '|';
        return r;
    }
};

static std::string colSep() {
    std::string s(W, '-');
    s[0] = '+'; s[C1] = '+'; s[C2] = '+'; s[C3] = '+';
    return s;
}
static std::string colRule(char c) {
    std::string s;
    s.reserve(W);
    s += c; s += rep(c, C1 - 1); s += '+';
    s += rep(c, C2 - C1 - 1); s += '+';
    s += rep(c, C3 - C2 - 1); s += '+';
    return s;
}

static void printTableHeader(const std::string& drv, const std::string& hip) {
    std::cout << rep('-', W) << "\n";
    // banner: full-width row, no internal separators
    {
        PlainRow r;
        std::string left = "AMD-SMI v" + std::string(TOOL_VERSION) + "    ";
        std::string info = "Driver: " + drv + "  HIP: " + hip;
        r.set(1, left);
        size_t icol = C3 - 1 - info.size();
        if (icol < C1) icol = C1;
        r.set(icol, info);
        std::cout << r.str() << "\n";
    }
    // header rows built on the same grid so pipes land exactly on data-row separators
    {
        Grid h;  // pipes pre-set at 0, C1=30, C2=53, C3=77 by str()
        h.set(A0, " GPU  Name");
        h.set(B0 + 1, "Bus-Id");
        h.set(47, "Disp.A");
        h.set(C0, " Volatile Uncorr. ECC");
        std::cout << h.str() << "\n";
    }
    {
        Grid h;
        h.set(A0, "Fan  Temp  Perf Pwr:Usage/Cap");  // exactly 29 chars, cols 1..29
        h.set(B0 + 5, "Memory-Usage");               // centered-ish in col2
        h.set(C0, " GPU-Util  Compute M.");
        std::cout << h.str() << "\n";
    }
    {
        Grid h;
        h.set(C0 + 15, "MIG M.");
        std::cout << h.str() << "\n";
    }
    std::cout << colRule('=') << "\n";
}

static std::string fmtPct(double v){ return std::to_string((int)v) + "%"; }
static std::string fmtTemp(double v){ return std::to_string((int)v) + "C"; }
static std::string fmtPower(double v){ return std::to_string((int)v) + "W"; }

static void printGpuRow(const GpuInfo& g, const HipDeviceInfo* h) {
    // ---- line 1: id + name | bus-id + disp | utilization + compute mode ----
    {
        Grid r;
        r.cell(A0, 4, std::to_string(g.index));
        std::string name = g.name; if (name.size() > 25) name = name.substr(0, 25);
        r.cell(5, 25, name);

        std::string bus = "N/A";
        if (h && h->available) {
            char buf[64];
            snprintf(buf, sizeof(buf), "%08x:%02x:%02x.0", h->pciDomain, h->pciBus, h->pciDevice);
            bus = buf;
        }
        r.cell(B0, 16, bus);
        r.cell(47, 6, g.hasDesktops ? "On" : "Off");

        r.cell(C0, 8, g.sUsage ? fmtPct(g.gpuUsagePct) : "N/A");
        r.cell(C0 + 10, 10, "Default");
        std::cout << r.str() << "\n";
    }
    // ---- line 2: fan/temp/perf/power | memory | MIG ----
    {
        Grid r;
        std::string fan = g.sFan ? fmtPct(g.fanDutyPct) : "N/A";
        std::string temp = g.sTemp ? fmtTemp(g.temperatureC) : "N/A";
        std::string curPw = g.sTbp ? fmtPower(g.totalBoardPowerW) : (g.sPower ? fmtPower(g.powerW) : "N/A");
        std::string cap = (g.powerLimitPct != 0 || g.powerLimitW > 0)
                        ? std::to_string(100 + g.powerLimitPct) + "%" : "N/A";
        std::string pw = curPw + "/" + cap;
        r.cell(A0, 4, fan);
        r.cell(6, 5, temp);
        r.cell(12, 5, "P0");
        r.cell(18, 11, pw);

        std::string memUsed = g.sVram ? std::to_string(g.vramUsedMB) + "MiB" : "N/A";
        std::string memTotal = g.totalVramMB ? std::to_string(g.totalVramMB) + "MiB" : "N/A";
        std::string mem = memUsed + " / " + memTotal;
        size_t mw = C2 - B0 - 1;  // 21
        std::string m = center(mem, mw);
        r.set(B0, m);
        r.cell(C0, C3 - C0 - 1, "N/A");
        std::cout << r.str() << "\n";
    }
    // ---- line 3: extra telemetry (AMD specific), fits 29-char col1 ----
    {
        Grid r;
        std::string extra = "Hot " + (g.sHotspot ? fmtTemp(g.hotspotC) : "N/A")
            + " Mem " + (g.sMemTemp ? fmtTemp(g.memoryTempC) : "N/A")
            + " GFX " + (g.sClock ? std::to_string(g.gpuClockMHz) : "N/A")
            + " MR " + (g.sVramClock ? std::to_string(g.vramClockMHz) : "N/A");
        size_t w = C1 - A0 - 1;  // 28
        if (extra.size() > w) extra = extra.substr(0, w);
        r.cell(A0, w, extra);
        std::cout << r.str() << "\n";
    }
}

static void printProcesses(const std::vector<ProcessInfo>& procs) {
    std::cout << colRule('-') << "\n";
    {
        Grid r;
        r.cell(A0, 10, " Processes:");
        std::cout << r.str() << "\n";
    }
    {
        PlainRow r;
        r.set(2,  "GPU  ");   // data cols: gpu idx starts at 2
        r.set(11, "GI ");
        r.set(17, "CI ");
        r.set(22, "PID    ");
        r.set(31, "Type ");
        r.set(38, "Process name");
        r.set(67, "GPU Memory");  // cols 67..76, ends right before closing pipe
        std::cout << r.str() << "\n";
    }
    {
        PlainRow r;
        r.set(2,  "ID ");
        r.set(11, "ID ");
        r.set(17, "ID ");
        r.set(72, "Usage");   // right-aligns under "GPU Memory" (cols 67..76)
        std::cout << r.str() << "\n";
    }
    std::cout << "|" << rep('=', W - 2) << "|\n";
    if (procs.empty()) {
        PlainRow r;
        r.set(2, "No running processes found");
        std::cout << r.str() << "\n";
        std::cout << rep('-', W) << "\n";
        return;
    } else {
        // default view shows the top 10 processes by memory; the rest are
        // summarized in an ellipsis row (nvidia-smi style)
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
            std::string name = p.name; if (name.size() > 28) name = name.substr(0, 28);
            r.cell(38, 28, name);
            // memory column: cols 68..76 (9 chars), e.g. "2918MiB" or "668+88M"
            std::string mem = std::to_string(p.dedicatedMB) + "MiB";
            if (p.sharedMB > 0) mem = std::to_string(p.dedicatedMB) + "+" + std::to_string(p.sharedMB) + "M";
            r.cell(68, 9, mem);
            std::cout << r.str() << "\n";
        }
        if (procs.size() > MAX_ROWS) {
            size_t hidden = procs.size() - MAX_ROWS;
            long long hiddenMB = 0;
            for (size_t i = MAX_ROWS; i < procs.size(); ++i) hiddenMB += procs[i].dedicatedMB;
            Grid r;
            std::string note = "... + " + std::to_string(hidden) + " more (" + std::to_string(hiddenMB) + "MiB)";
            r.cell(38, 28, note.size() > 28 ? note.substr(0, 28) : note);
            std::cout << r.str() << "\n";
        }
    }
    std::cout << rep('-', W) << "\n";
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
        "  -q, --query                   Full query (default)\n"
        "  --query-gpu=FIELDS            Select fields, CSV output\n"
        "  --no-process                  Hide process table\n\n"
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

    int loopSec = 0;
    std::string queryGpu;
    bool listOnly=false, versionOnly=false, noProcess=false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a=="-h"||a=="--help") { printHelp(); provider.terminate(); return 0; }
        else if (a=="-v"||a=="--version") versionOnly=true;
        else if (a=="-L"||a=="--list-gpus") listOnly=true;
        else if (a=="--no-process") noProcess=true;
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

    do {
        provider.refresh();
        if (!queryGpu.empty()) printCsv(provider, queryGpu);
        else { if (loopSec>0) clearScreen(); printFull(provider, !noProcess); }
        if (loopSec>0) sleepSec(loopSec);
    } while (loopSec>0);

    provider.terminate();
    return 0;
}
