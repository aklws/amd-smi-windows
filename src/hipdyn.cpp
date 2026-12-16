#include "hipdyn.h"

#include <windows.h>

namespace hipdyn {

static HMODULE g_hip = nullptr;

bool load()
{
    if (g_hip) return true;

    // The driver ships amdhip64_7.dll in System32. Try the versioned names
    // first (newest first), then fall back to the unversioned one some
    // ROCm installs provide. LoadLibrary searches System32 automatically.
    const char* names[] = { "amdhip64_7.dll", "amdhip64_6.dll", "amdhip64.dll" };
    for (const char* n : names) {
        HMODULE h = LoadLibraryA(n);
        if (h) {
            auto getVersion = (int(__stdcall*)(int*))GetProcAddress(h, "hipRuntimeGetVersion");
            auto getCount    = (int(__stdcall*)(int*))GetProcAddress(h, "hipGetDeviceCount");
            // Prefer the R0600 entry point: the plain "hipGetDeviceProperties"
            // export is a thunk with different argument handling on some driver
            // versions, which reads back garbage. R0600 matches the struct
            // layout in hipdyn.h exactly.
            auto getProps    = (int(__stdcall*)(DeviceProp*, int))GetProcAddress(h, "hipGetDevicePropertiesR0600");
            if (!getProps)
                getProps = (int(__stdcall*)(DeviceProp*, int))GetProcAddress(h, "hipGetDeviceProperties");
            if (getVersion && getCount && getProps) {
                g_hip = h;
                pRuntimeGetVersion = getVersion;
                pGetDeviceCount    = getCount;
                pGetDeviceProperties = getProps;
                return true;
            }
            FreeLibrary(h);
        }
    }
    return false;
}

void unload()
{
    if (g_hip) { FreeLibrary(g_hip); g_hip = nullptr; }
    pRuntimeGetVersion = nullptr;
    pGetDeviceCount    = nullptr;
    pGetDeviceProperties = nullptr;
}

bool loaded() { return g_hip != nullptr; }

int runtimeVersion()
{
    if (!g_hip || !pRuntimeGetVersion) return -1;
    int v = 0;
    if (pRuntimeGetVersion(&v) != 0) return -1;  // hipSuccess == 0
    return v;
}

} // namespace hipdyn