#pragma once
// Pure presentation logic shared by the TUI, the JSON/CSV emitters and the
// unit tests. No ADLX / HIP / Windows dependencies beyond <string>, so the
// logic can be tested on any host.

#include <string>
#include <vector>

namespace layout {

// ---------- JSON ----------

// Escape a string for use inside JSON double quotes.
inline std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

// ---------- responsive width ----------

// Column groups that can be dropped when the console is too narrow for the
// full 78-column nvidia-smi layout. Dropped in this order (first = dropped
// first) until the table fits. The GPU index, name, temperature, memory and
// utilization columns are never dropped.
enum ColumnGroup {
    COL_MIG = 0,        // "MIG M." row + cell
    COL_COMPUTE,        // "Compute M." / "Default"
    COL_ECC,            // "Volatile Uncorr. ECC" header + N/A cell
    COL_DISP,           // "Disp.A" column
    COL_BUSID,          // "Bus-Id" column
    COL_COUNT
};

// How many column groups to drop for a given terminal width.
// 0 drops = full 78-col layout. Each threshold is the *minimum* width that
// still fits that many drops; below it, one more group is dropped.
//   >= 78 : 0 drops (full nvidia-smi layout)
//   >= 71 : 1 drop  (MIG gone)
//   >= 63 : 2 drops (+ Compute M.)
//   >= 55 : 3 drops (+ ECC)
//   >= 47 : 4 drops (+ Disp.A)
//   <  47 : 5 drops (+ Bus-Id, compact layout)
inline int dropCountForWidth(int width) {
    if (width >= 78) return 0;
    if (width >= 71) return 1;
    if (width >= 63) return 2;
    if (width >= 55) return 3;
    if (width >= 47) return 4;
    return 5;
}

inline bool columnVisible(int drops, int group) {
    // groups are dropped from COL_MIG upward, so group < drops means hidden
    return group < drops ? false : true;
}

// ---------- formatters (mirror the TUI's cell text) ----------

inline std::string fmtPct(double v)  { return std::to_string((int)v) + "%"; }
inline std::string fmtTemp(double v) { return std::to_string((int)v) + "C"; }
inline std::string fmtPower(double v){ return std::to_string((int)v) + "W"; }

// "2902+19M" style per-process memory cell, or plain "123MiB".
inline std::string fmtProcMem(long long dedicatedMB, long long sharedMB) {
    if (sharedMB > 0)
        return std::to_string(dedicatedMB) + "+" + std::to_string(sharedMB) + "M";
    return std::to_string(dedicatedMB) + "MiB";
}

// Ellipsis row text for processes beyond the top-N cutoff.
inline std::string fmtMoreRow(size_t hidden, long long hiddenMB) {
    return "... + " + std::to_string(hidden) + " more (" + std::to_string(hiddenMB) + "MiB)";
}

} // namespace layout