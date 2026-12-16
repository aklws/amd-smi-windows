#pragma once
// Runtime-loaded HIP runtime.
//
// The AMD Adrenalin driver ships `amdhip64_7.dll` in System32, so a plain
// RX card with only the driver installed can use HIP. We dlopen it at run
// time instead of linking against the ROCm import library, which keeps the
// build free of any HIP SDK dependency and the exe free of a hard DLL import.
//
// Only the entry points amd-smi needs are resolved. DeviceProp below mirrors
// the AMD Windows x64 ABI layout of hipDeviceProp_t (the R0600 variant that
// `hipGetDeviceProperties` resolves to); offsets were verified against the
// ROCm 7.x header with offsetof. Fields we never read are collapsed into
// padding, but every field we DO read sits at its exact ABI offset.

#include <cstddef>
#include <cstdint>

namespace hipdyn {

// hipDeviceProp_t (AMD Windows x64, R0600). sizeof = 1472.
struct DeviceProp {
    char     name[256];               // 0    device name
    char     uuid[16];                // 256
    char     luid[8];                 // 272  LUID (Windows only)
    unsigned luidDeviceNodeMask;      // 280
    size_t   totalGlobalMem;          // 288
    size_t   sharedMemPerBlock;       // 296
    int      regsPerBlock;            // 304
    int      warpSize;                // 308
    size_t   memPitch;                // 312
    int      maxThreadsPerBlock;      // 320
    int      maxThreadsDim[3];        // 324
    int      maxGridSize[3];          // 336
    int      clockRate;               // 348  kHz
    size_t   totalConstMem;           // 352
    int      major;                   // 360
    int      minor;                   // 364
    size_t   textureAlignment;        // 368
    size_t   texturePitchAlignment;   // 376
    int      deviceOverlap;           // 384
    int      multiProcessorCount;     // 388
    int      kernelExecTimeoutEnabled;// 392
    int      integrated;              // 396
    int      canMapHostMemory;        // 400
    int      computeMode;             // 404
    int      maxTexture1D;            // 408
    int      maxTexture1DMipmap;      // 412
    int      maxTexture1DLinear;      // 416
    int      maxTexture2D[2];         // 420
    int      maxTexture2DMipmap[2];   // 428
    int      maxTexture2DLinear[3];   // 436
    int      maxTexture2DGather[2];   // 448
    int      maxTexture3D[3];         // 456
    int      maxTexture3DAlt[3];      // 468
    int      maxTextureCubemap;       // 480
    int      maxTexture1DLayered[2];  // 484
    int      maxTexture2DLayered[3];  // 492
    int      maxTextureCubemapLayered[2]; // 504
    int      maxSurface1D;            // 512
    int      maxSurface2D[2];         // 516
    int      maxSurface3D[3];         // 524
    int      maxSurface1DLayered[2];  // 536
    int      maxSurface2DLayered[3];  // 544
    int      maxSurfaceCubemap;       // 556
    int      maxSurfaceCubemapLayered[2]; // 560
    size_t   surfaceAlignment;        // 568
    int      concurrentKernels;       // 576
    int      ECCEnabled;              // 580
    int      pciBusID;                // 584
    int      pciDeviceID;             // 588
    int      pciDomainID;             // 592
    int      tccDriver;               // 596
    int      asyncEngineCount;        // 600
    int      unifiedAddressing;       // 604
    int      memoryClockRate;         // 608  kHz
    int      memoryBusWidth;          // 612  bits
    int      l2CacheSize;             // 616
    int      persistingL2CacheMaxSize;// 620
    int      maxThreadsPerMultiProcessor; // 624
    int      streamPrioritiesSupported;   // 628
    int      globalL1CacheSupported;      // 632
    int      localL1CacheSupported;       // 636
    size_t   sharedMemPerMultiprocessor;  // 640
    int      regsPerMultiprocessor;       // 648
    int      managedMemory;                // 652
    int      isMultiGpuBoard;              // 656
    int      multiGpuBoardGroupID;         // 660
    int      hostNativeAtomicSupported;    // 664
    int      singleToDoublePrecisionPerfRatio; // 668
    int      pageableMemoryAccess;         // 672
    int      concurrentManagedAccess;      // 676
    int      computePreemptionSupported;   // 680
    int      canUseHostPointerForRegisteredMem; // 684
    int      cooperativeLaunch;            // 688
    int      cooperativeMultiDeviceLaunch; // 692
    size_t   sharedMemPerBlockOptin;       // 696
    int      pageableMemoryAccessUsesHostPageTables; // 704
    int      directManagedMemAccessFromHost;          // 708
    int      maxBlocksPerMultiProcessor;   // 712
    int      accessPolicyMaxWindowSize;    // 716
    size_t   reservedSharedMemPerBlock;    // 720
    int      hostRegisterSupported;        // 728
    int      sparseHipArraySupported;      // 732
    int      hostRegisterReadOnlySupported;// 736
    int      timelineSemaphoreInteropSupported; // 740
    int      memoryPoolsSupported;         // 744
    int      gpuDirectRDMASupported;       // 748
    unsigned gpuDirectRDMAFlushWritesOptions; // 752
    int      gpuDirectRDMAWritesOrdering;  // 756
    unsigned memoryPoolSupportedHandleTypes;  // 760
    int      deferredMappingHipArraySupported; // 764
    int      ipcEventSupported;            // 768
    int      clusterLaunch;                // 772
    int      unifiedFunctionPointers;      // 776
    int      reserved[63];                 // 780
    int      hipReserved[32];              // 1032
    char     gcnArchName[256];             // 1160
    size_t   maxSharedMemoryPerMultiProcessor; // 1416
    int      clockInstructionRate;         // 1424
    char     archPad[4];                   // 1428 (hipDeviceArch_t, unused)
    void*    hdpMemFlushCntl;              // 1432
    void*    hdpRegFlushCntl;              // 1440
    int      cooperativeMultiDeviceUnmatchedFunc;   // 1448
    int      cooperativeMultiDeviceUnmatchedGridDim;// 1452
    int      cooperativeMultiDeviceUnmatchedBlockDim; // 1456
    int      cooperativeMultiDeviceUnmatchedSharedMem; // 1460
    int      isLargeBar;                   // 1464
    int      asicRevision;                 // 1468
};
static_assert(sizeof(DeviceProp) == 1472, "DeviceProp must match hipDeviceProp_t ABI");
static_assert(offsetof(DeviceProp, name) == 0, "");
static_assert(offsetof(DeviceProp, totalGlobalMem) == 288, "");
static_assert(offsetof(DeviceProp, clockRate) == 348, "");
static_assert(offsetof(DeviceProp, multiProcessorCount) == 388, "");
static_assert(offsetof(DeviceProp, pciBusID) == 584, "");
static_assert(offsetof(DeviceProp, pciDeviceID) == 588, "");
static_assert(offsetof(DeviceProp, pciDomainID) == 592, "");
static_assert(offsetof(DeviceProp, memoryClockRate) == 608, "");
static_assert(offsetof(DeviceProp, memoryBusWidth) == 612, "");
static_assert(offsetof(DeviceProp, gcnArchName) == 1160, "");
//static_assert(sizeof(DeviceProp) == 1472, "DeviceProp must match hipDeviceProp_t ABI");
//static_assert(offsetof(DeviceProp, name) == 0, "");
//static_assert(offsetof(DeviceProp, totalGlobalMem) == 288, "");
//static_assert(offsetof(DeviceProp, clockRate) == 348, "");
//static_assert(offsetof(DeviceProp, multiProcessorCount) == 388, "");
//static_assert(offsetof(DeviceProp, pciBusID) == 584, "");
//static_assert(offsetof(DeviceProp, pciDeviceID) == 588, "");
//static_assert(offsetof(DeviceProp, pciDomainID) == 592, "");
//static_assert(offsetof(DeviceProp, memoryClockRate) == 608, "");
//static_assert(offsetof(DeviceProp, memoryBusWidth) == 612, "");
//static_assert(offsetof(DeviceProp, gcnArchName) == 1160, "");

// Load amdhip64_7.dll (System32 copy shipped by the AMD driver). Returns
// false if no HIP runtime is present ï¿?callers must then degrade gracefully.
bool load();
void unload();
bool loaded();

// Raw entry points (nullptr until load()).
inline int  (*pRuntimeGetVersion)(int*) = nullptr;      // hipError_t
inline int  (*pGetDeviceCount)(int*) = nullptr;
inline int  (*pGetDeviceProperties)(DeviceProp*, int) = nullptr;

// Convenience wrapper: encoded runtime version (hip scheme), or -1.
int runtimeVersion();

} // namespace hipdyn
