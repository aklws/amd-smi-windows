#pragma once
#include <string>
#include <vector>
#include "SDK/ADLXHelper/Windows/Cpp/ADLXHelper.h"
#include "SDK/Include/ISystem.h"
#include "SDK/Include/IPerformanceMonitoring3.h"
#include "SDK/Include/IGPUTuning.h"
#include "SDK/Include/IGPUManualPowerTuning.h"

// One GPU's snapshot. Units follow nvidia-smi conventions where possible.
struct GpuInfo {
    int         index = 0;
    std::string name;
    std::string vendorId;
    std::string deviceId;
    adlx_uint   totalVramMB = 0;
    std::string vramType;

    // live metrics (ADLX)
    double      gpuUsagePct = 0;
    int         gpuClockMHz = 0;
    int         vramClockMHz = 0;
    double      temperatureC = 0;
    double      hotspotC = 0;
    double      memoryTempC = 0;
    double      powerW = 0;
    double      totalBoardPowerW = 0;
    double      powerLimitW = 0;
    int         powerLimitPct = 0;
    int         fanSpeedRPM = 0;
    int         fanDutyPct = 0;
    adlx_int    vramUsedMB = 0;
    adlx_int    sharedMemMB = 0;
    int         voltageMv = 0;
    bool        hasDesktops = false;

    bool sUsage=false, sClock=false, sVramClock=false, sTemp=false, sHotspot=false;
    bool sMemTemp=false, sPower=false, sTbp=false, sFan=false, sVram=false, sShared=false, sVolt=false;
};

struct HipDeviceInfo {
    int          hipIndex = -1;
    std::string  name;
    int          computeUnits = 0;
    int          clockRateMHz = 0;
    size_t       globalMemBytes = 0;
    int          memoryClockMHz = 0;
    int          memoryBusWidth = 0;
    std::string  gcnArchName;
    int          pciBus = 0, pciDevice = 0, pciDomain = 0;
    bool         available = false;
};

struct ProcessInfo {
    int         pid = 0;
    std::string name;
    int         gpuIndex = 0;
    long long   dedicatedMB = 0;   // dedicated GPU memory (MiB)
    long long   sharedMB = 0;      // shared GPU memory (MiB)
    std::string type = "C";        // C = compute, G = graphics
};

class GpuDataProvider {
public:
    ~GpuDataProvider();
    bool initialize();
    void terminate();

    bool enumerate();
    bool refresh();

    const std::vector<GpuInfo>& gpus() const { return m_gpus; }
    std::vector<HipDeviceInfo>  hipDevices() const;
    std::vector<ProcessInfo>    processes() const;

    std::string driverVersion() const;
    std::string hipVersion() const;

private:
    void readOneGpu(size_t i);

    bool                                        m_initialized = false;
    ADLXHelper                                  m_helper;
    std::vector<GpuInfo>                        m_gpus;
    adlx::IADLXSystem*                          m_system = nullptr;
    adlx::IADLXPerformanceMonitoringServicesPtr m_perf;
    std::vector<adlx::IADLXGPUPtr>              m_adlxGpus;
};
