#include "telemetry_hw.h"
#include "ntapi_cleaner.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <dxgi1_4.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <cpuid.h>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <cstring>
#include <cwctype>

namespace smm {

namespace {

using NTSTATUS_T = LONG;
using PFN_NtQuerySystemInformation = NTSTATUS_T(NTAPI*)(ULONG, PVOID, ULONG, PULONG);

struct SMM_SYSTEM_PERFORMANCE_INFO {
    LARGE_INTEGER IdleProcessTime;
    LARGE_INTEGER IoReadTransferCount;
    LARGE_INTEGER IoWriteTransferCount;
    LARGE_INTEGER IoOtherTransferCount;
    ULONG         IoReadOperationCount;
    ULONG         IoWriteOperationCount;
    ULONG         IoOtherOperationCount;
    ULONG         AvailablePages;
    ULONG         CommittedPages;
    ULONG         CommitLimit;
    ULONG         PeakCommitment;
    ULONG         PageFaultCount;
    ULONG         CopyOnWriteCount;
    ULONG         TransitionCount;
    ULONG         CacheTransitionCount;
    ULONG         DemandZeroCount;
    ULONG         PageReadCount;
    ULONG         PageReadIoCount;
    ULONG         CacheReadCount;
    ULONG         CacheIoCount;
    ULONG         DirtyPagesWriteCount;
    ULONG         DirtyWriteIoCount;
    ULONG         MappedPagesWriteCount;
    ULONG         MappedWriteIoCount;
    ULONG         PagedPoolPages;
    ULONG         NonPagedPoolPages;
    ULONG         PagedPoolAllocs;
    ULONG         PagedPoolFrees;
    ULONG         NonPagedPoolAllocs;
    ULONG         NonPagedPoolFrees;
    ULONG         FreeSystemPtes;
    ULONG         ResidentSystemCodePage;
    ULONG         TotalSystemDriverPages;
    ULONG         TotalSystemCodePages;
    ULONG         NonPagedPoolLookasideHits;
    ULONG         PagedPoolLookasideHits;
    ULONG         AvailablePagedPoolPages;
    ULONG         ResidentSystemCachePage;
    ULONG         ResidentPagedPoolPage;
    ULONG         ResidentSystemDriverPage;
    ULONG         CcFastReadNoWait;
    ULONG         CcFastReadWait;
    ULONG         CcFastReadResourceMiss;
    ULONG         CcFastReadNotPossible;
    ULONG         CcFastMdlReadNoWait;
    ULONG         CcFastMdlReadWait;
    ULONG         CcFastMdlReadResourceMiss;
    ULONG         CcFastMdlReadNotPossible;
    ULONG         CcMapDataNoWait;
    ULONG         CcMapDataWait;
    ULONG         CcMapDataNoWaitMiss;
    ULONG         CcMapDataWaitMiss;
    ULONG         CcPinMappedDataCount;
    ULONG         CcPinReadNoWait;
    ULONG         CcPinReadWait;
    ULONG         CcPinReadNoWaitMiss;
    ULONG         CcPinReadWaitMiss;
    ULONG         CcCopyReadNoWait;
    ULONG         CcCopyReadWait;
    ULONG         CcCopyReadNoWaitMiss;
    ULONG         CcCopyReadWaitMiss;
    ULONG         CcMdlReadNoWait;
    ULONG         CcMdlReadWait;
    ULONG         CcMdlReadNoWaitMiss;
    ULONG         CcMdlReadWaitMiss;
    ULONG         CcReadAheadIos;
    ULONG         CcLazyWriteIos;
    ULONG         CcLazyWritePages;
    ULONG         CcDataFlushes;
    ULONG         CcDataPages;
    ULONG         ContextSwitches;
    ULONG         FirstLevelTbFills;
    ULONG         SecondLevelTbFills;
    ULONG         SystemCalls;
    ULONGLONG     CcTotalDirtyPages;
    ULONGLONG     CcDirtyPageThreshold;
    LONGLONG      ResidentAvailablePages;
    ULONGLONG     SharedCommittedPages;
};

struct PrevAdapterState {
    ULONGLONG in_bytes  = 0;
    ULONGLONG out_bytes = 0;
    std::deque<double> hist_util;
    std::deque<double> hist_recv_bps;
    std::deque<double> hist_send_bps;
};

struct PrevGpuState {
    std::deque<double> hist_3d;
    std::deque<double> hist_copy;
    std::deque<double> hist_vid_dec;
    std::deque<double> hist_vid_enc;
    std::deque<double> hist_vram_pct;
};

struct PdhGpuTracker {
    bool initialized = false;
    bool available   = false;
    PDH_HQUERY   hQuery  = nullptr;
    PDH_HCOUNTER hEng    = nullptr;
    PDH_HCOUNTER hDedMem = nullptr;
    PDH_HCOUNTER hShrMem     = nullptr;
    PDH_HCOUNTER hProcDedMem = nullptr;

    void Init() {
        if (initialized) return;
        initialized = true;
        if (PdhOpenQueryW(nullptr, 0, &hQuery) != ERROR_SUCCESS) return;
        bool okAny = false;
        if (PdhAddEnglishCounterW(hQuery, L"\\GPU Engine(*)\\Utilization Percentage", 0, &hEng) == ERROR_SUCCESS) okAny = true;
        if (PdhAddEnglishCounterW(hQuery, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0, &hDedMem) == ERROR_SUCCESS) okAny = true;
        if (PdhAddEnglishCounterW(hQuery, L"\\GPU Adapter Memory(*)\\Shared Usage", 0, &hShrMem) == ERROR_SUCCESS) okAny = true;
        if (PdhAddEnglishCounterW(hQuery, L"\\GPU Process Memory(*)\\Dedicated Usage", 0, &hProcDedMem) == ERROR_SUCCESS) okAny = true;
        if (okAny) {
            PdhCollectQueryData(hQuery);
            available = true;
            LogEvent(LogLevel::INFO, L"GPU_PDH", L"Initialized native Windows PDH GPU Engine + Adapter Memory counters.");
        } else {
            PdhCloseQuery(hQuery);
            hQuery = nullptr;
        }
    }

    struct GpuPdhSample {
        double util_3d      = 0.0;
        double util_copy    = 0.0;
        double util_vid_dec = 0.0;
        double util_vid_enc = 0.0;
        uint64_t ded_bytes  = 0;
        uint64_t shr_bytes  = 0;
    };

    static DWORD ExtractPidFromInst(const std::wstring& instName) {
        size_t pos = instName.find(L"pid_");
        if (pos == std::wstring::npos) pos = instName.find(L"PID_");
        if (pos == std::wstring::npos) return 0;
        pos += 4;
        DWORD pid = 0;
        while (pos < instName.size() && instName[pos] >= L'0' && instName[pos] <= L'9') {
            pid = pid * 10 + static_cast<DWORD>(instName[pos] - L'0');
            ++pos;
        }
        return pid;
    }

    static std::wstring ExtractLuidKey(const std::wstring& instName) {
        // PDH instance names contain "luid_0x00000000_0x00012345" (lowercase hex)
        std::wstring lower = instName;
        for (auto& c : lower) c = static_cast<wchar_t>(std::towlower(c));
        size_t pos = lower.find(L"luid_0x");
        if (pos == std::wstring::npos) return L"";
        size_t end = lower.find(L"_phys_", pos);
        if (end == std::wstring::npos) end = std::min(lower.size(), pos + 26);
        return lower.substr(pos, end - pos);
    }

    void Collect(std::unordered_map<std::wstring, GpuPdhSample>& outMap,
                 std::unordered_map<DWORD, ProcGpuUsage>& outProcGpu) {
        Init();
        if (!available || !hQuery) return;
        if (PdhCollectQueryData(hQuery) != ERROR_SUCCESS) return;

        auto readArray = [](PDH_HCOUNTER hCtr, DWORD fmt, auto&& fn) {
            if (!hCtr) return;
            DWORD bufSz = 0, itemCnt = 0;
            PDH_STATUS st = PdhGetFormattedCounterArrayW(hCtr, fmt, &bufSz, &itemCnt, nullptr);
            if (st != static_cast<PDH_STATUS>(PDH_MORE_DATA) || bufSz == 0) return;
            std::vector<BYTE> buf(bufSz);
            auto* items = reinterpret_cast<PPDH_FMT_COUNTERVALUE_ITEM_W>(buf.data());
            if (PdhGetFormattedCounterArrayW(hCtr, fmt, &bufSz, &itemCnt, items) == ERROR_SUCCESS) {
                for (DWORD i = 0; i < itemCnt; ++i) {
                    if (items[i].FmtValue.CStatus == ERROR_SUCCESS && items[i].szName) {
                        fn(std::wstring(items[i].szName), items[i].FmtValue);
                    }
                }
            }
        };

        readArray(hEng, PDH_FMT_DOUBLE, [&](const std::wstring& name, const PDH_FMT_COUNTERVALUE& val) {
            double v = std::max(0.0, val.doubleValue);
            DWORD pid = ExtractPidFromInst(name);
            if (pid > 4 && v > 0.0) {
                outProcGpu[pid].gpu_pct = std::min(100.0, outProcGpu[pid].gpu_pct + v);
            }
            std::wstring key = ExtractLuidKey(name);
            if (key.empty()) return;
            std::wstring low = name;
            for (auto& c : low) c = static_cast<wchar_t>(std::towlower(c));
            auto& s = outMap[key];
            if (low.find(L"engtype_3d") != std::wstring::npos)               s.util_3d      += v;
            else if (low.find(L"engtype_copy") != std::wstring::npos)        s.util_copy    += v;
            else if (low.find(L"engtype_videodecode") != std::wstring::npos) s.util_vid_dec += v;
            else if (low.find(L"engtype_videoencode") != std::wstring::npos) s.util_vid_enc += v;
        });

        readArray(hDedMem, PDH_FMT_LARGE, [&](const std::wstring& name, const PDH_FMT_COUNTERVALUE& val) {
            std::wstring key = ExtractLuidKey(name);
            if (key.empty()) return;
            if (val.largeValue > 0) outMap[key].ded_bytes = std::max(outMap[key].ded_bytes, static_cast<uint64_t>(val.largeValue));
        });

        readArray(hShrMem, PDH_FMT_LARGE, [&](const std::wstring& name, const PDH_FMT_COUNTERVALUE& val) {
            std::wstring key = ExtractLuidKey(name);
            if (key.empty()) return;
            if (val.largeValue > 0) outMap[key].shr_bytes = std::max(outMap[key].shr_bytes, static_cast<uint64_t>(val.largeValue));
        });

        readArray(hProcDedMem, PDH_FMT_LARGE, [&](const std::wstring& name, const PDH_FMT_COUNTERVALUE& val) {
            DWORD pid = ExtractPidFromInst(name);
            if (pid > 4 && val.largeValue > 0) {
                outProcGpu[pid].vram_bytes += static_cast<uint64_t>(val.largeValue);
            }
        });

        for (auto& kv : outMap) {
            kv.second.util_3d      = std::clamp(kv.second.util_3d, 0.0, 100.0);
            kv.second.util_copy    = std::clamp(kv.second.util_copy, 0.0, 100.0);
            kv.second.util_vid_dec = std::clamp(kv.second.util_vid_dec, 0.0, 100.0);
            kv.second.util_vid_enc = std::clamp(kv.second.util_vid_enc, 0.0, 100.0);
        }
    }
};

struct PrevCounters {
    bool      valid     = false;
    ULONGLONG tick_ms   = 0;
    ULONGLONG disk_rd   = 0;
    ULONGLONG disk_wr   = 0;
    ULONG     disk_rd_i = 0;
    ULONG     disk_wr_i = 0;
    ULONG     ctx_sw    = 0;
    ULONG     syscalls  = 0;
    std::deque<double> agg_recv_bps;
    std::deque<double> agg_send_bps;
    std::unordered_map<DWORD, PrevAdapterState> adapters;
    std::unordered_map<uint64_t, PrevGpuState>  gpus;
    PdhGpuTracker pdh_gpu;
};

PrevCounters g_prev;
SRWLOCK g_proc_gpu_lock = SRWLOCK_INIT;
std::unordered_map<DWORD, ProcGpuUsage> g_proc_gpu_cache;

std::wstring ToLowerW(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

std::wstring DetectCpuBrand() {
    static std::wstring cached;
    if (!cached.empty()) return cached;
    char brand[64] = {};
    unsigned int regs[4] = {};
    __cpuid(0x80000000, regs[0], regs[1], regs[2], regs[3]);
    if (regs[0] >= 0x80000004) {
        for (unsigned int i = 0; i < 3; ++i) {
            __cpuid(0x80000002 + i, regs[0], regs[1], regs[2], regs[3]);
            std::memcpy(brand + i * 16, regs, 16);
        }
        std::string s(brand);
        while (!s.empty() && s.front() == ' ') s.erase(s.begin());
        cached.assign(s.begin(), s.end());
    }
    if (cached.empty()) cached = L"x86-64 Processor";
    return cached;
}

std::wstring QueryVolumesSummary() {
    wchar_t drives[512] = {};
    DWORD len = GetLogicalDriveStringsW(511, drives);
    std::wostringstream oss;
    int shown = 0;
    for (DWORD i = 0; i < len && shown < 4; ) {
        std::wstring d(&drives[i]);
        i += static_cast<DWORD>(d.size()) + 1;
        if (GetDriveTypeW(d.c_str()) == DRIVE_FIXED) {
            ULARGE_INTEGER avail{}, total{}, freeB{};
            if (GetDiskFreeSpaceExW(d.c_str(), &avail, &total, &freeB) && total.QuadPart > 0) {
                if (shown > 0) oss << L" | ";
                oss << d.substr(0, 2) << L" " << FormatBytes(static_cast<int64_t>(freeB.QuadPart))
                    << L"/" << FormatBytes(static_cast<int64_t>(total.QuadPart));
                shown++;
            }
        }
    }
    return shown ? oss.str() : L"No fixed volumes";
}

std::wstring FormatMac(const BYTE* addr, DWORD len) {
    if (!addr || len == 0) return L"-";
    std::wostringstream oss;
    DWORD n = std::min<DWORD>(len, 8);
    for (DWORD i = 0; i < n; ++i) {
        if (i > 0) oss << L"-";
        oss << std::uppercase << std::hex << std::setw(2) << std::setfill(L'0') << static_cast<unsigned>(addr[i]);
    }
    return oss.str();
}

std::wstring IfTypeToStr(DWORD t) {
    if (t == IF_TYPE_ETHERNET_CSMACD) return L"Ethernet";
    if (t == IF_TYPE_IEEE80211)       return L"Wi-Fi";
    if (t == IF_TYPE_TUNNEL)          return L"Tunnel/VPN";
    if (t == IF_TYPE_PPP)             return L"PPP";
    if (t == IF_TYPE_PROP_VIRTUAL)    return L"Virtual/VPN";
    return L"Adapter";
}

bool IsNoisePseudoInterface(const std::wstring& desc) {
    static const wchar_t* kNoise[] = {
        L"WAN Miniport",
        L"Kernel Debug",
        L"Microsoft Teredo",
        L"Microsoft 6to4",
        L"Microsoft IP-HTTPS",
        L"Microsoft ISATAP",
        L"WFP 802.3",
        L"WFP Native MAC",
        L"QoS Packet Scheduler",
        L"Native WiFi Filter",
        L"Virtual WiFi Filter",
        L"Lightweight Filter",
        L"Npcap Packet Driver"
    };
    for (const wchar_t* pat : kNoise) {
        if (desc.find(pat) != std::wstring::npos) return true;
    }
    return false;
}

void QueryGpuMultiEngine(HardwareTelemetry& out) {
    std::unordered_map<std::wstring, PdhGpuTracker::GpuPdhSample> pdhMap;
    std::unordered_map<DWORD, ProcGpuUsage> procGpuMap;
    g_prev.pdh_gpu.Collect(pdhMap, procGpuMap);
    AcquireSRWLockExclusive(&g_proc_gpu_lock);
    g_proc_gpu_cache.swap(procGpuMap);
    ReleaseSRWLockExclusive(&g_proc_gpu_lock);

    static HMODULE hDxgi = LoadLibraryW(L"dxgi.dll");
    if (hDxgi) {
        using PFN_CreateDXGIFactory1 = HRESULT(WINAPI*)(REFIID, void**);
        auto fnCreate = reinterpret_cast<PFN_CreateDXGIFactory1>(GetProcAddress(hDxgi, "CreateDXGIFactory1"));
        if (fnCreate) {
            IDXGIFactory1* factory = nullptr;
            if (SUCCEEDED(fnCreate(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))) && factory) {
                for (UINT i = 0; ; ++i) {
                    IDXGIAdapter1* ad = nullptr;
                    if (factory->EnumAdapters1(i, &ad) == DXGI_ERROR_NOT_FOUND) break;
                    if (!ad) continue;
                    DXGI_ADAPTER_DESC1 desc{};
                    if (SUCCEEDED(ad->GetDesc1(&desc))) {
                        bool isSoftware = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
                        if (!isSoftware) {
                            GpuAdapterInfo gi{};
                            gi.name         = desc.Description;
                            gi.vram_total   = desc.DedicatedVideoMemory;
                            gi.shared_total = desc.SharedSystemMemory;
                            gi.luid_key     = (static_cast<uint64_t>(static_cast<uint32_t>(desc.AdapterLuid.HighPart)) << 32) |
                                               static_cast<uint32_t>(desc.AdapterLuid.LowPart);
                            std::wostringstream lss;
                            lss << L"luid_0x" << std::hex << std::nouppercase << std::setw(8) << std::setfill(L'0')
                                << static_cast<uint32_t>(desc.AdapterLuid.HighPart)
                                << L"_0x" << std::setw(8) << std::setfill(L'0')
                                << static_cast<uint32_t>(desc.AdapterLuid.LowPart);
                            gi.luid_hex = lss.str();

                            // Prefer system-wide PDH counters (matches Task Manager & System Informer!)
                            auto it = pdhMap.find(gi.luid_hex);
                            if (it != pdhMap.end()) {
                                gi.util_3d      = it->second.util_3d;
                                gi.util_copy    = it->second.util_copy;
                                gi.util_vid_dec = it->second.util_vid_dec;
                                gi.util_vid_enc = it->second.util_vid_enc;
                                gi.vram_used    = it->second.ded_bytes;
                                gi.shared_used  = it->second.shr_bytes;
                            }
                            // Fallback to DXGIAdapter3 if PDH memory counter is unavailable
                            if (gi.vram_used == 0 && gi.shared_used == 0) {
                                IDXGIAdapter3* ad3 = nullptr;
                                if (SUCCEEDED(ad->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&ad3))) && ad3) {
                                    DXGI_QUERY_VIDEO_MEMORY_INFO localInfo{}, nonLocalInfo{};
                                    if (SUCCEEDED(ad3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &localInfo))) {
                                        gi.vram_used = localInfo.CurrentUsage;
                                        if (localInfo.Budget > 0 && gi.vram_total == 0) gi.vram_total = localInfo.Budget;
                                    }
                                    if (SUCCEEDED(ad3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &nonLocalInfo))) {
                                        gi.shared_used = nonLocalInfo.CurrentUsage;
                                    }
                                    ad3->Release();
                                }
                            }

                            gi.util_overall = std::max({ gi.util_3d, gi.util_copy, gi.util_vid_dec, gi.util_vid_enc });
                            if (gi.vram_total > 0) {
                                gi.vram_pct = std::clamp(100.0 * static_cast<double>(gi.vram_used) / static_cast<double>(gi.vram_total), 0.0, 100.0);
                            }

                            auto& pg = g_prev.gpus[gi.luid_key];
                            auto pushH = [](std::deque<double>& dq, double v) { dq.push_back(v); if (dq.size() > 60) dq.pop_front(); };
                            pushH(pg.hist_3d, gi.util_3d);
                            pushH(pg.hist_copy, gi.util_copy);
                            pushH(pg.hist_vid_dec, gi.util_vid_dec);
                            pushH(pg.hist_vid_enc, gi.util_vid_enc);
                            pushH(pg.hist_vram_pct, gi.vram_pct);
                            gi.hist_3d       = pg.hist_3d;
                            gi.hist_copy     = pg.hist_copy;
                            gi.hist_vid_dec  = pg.hist_vid_dec;
                            gi.hist_vid_enc  = pg.hist_vid_enc;
                            gi.hist_vram_pct = pg.hist_vram_pct;

                            out.gpus.push_back(std::move(gi));
                        }
                    }
                    ad->Release();
                }
                factory->Release();
            }
        }
    }

    // Sort GPUs permanently by name A-Z (discrete/higher VRAM ties broken consistently)
    std::sort(out.gpus.begin(), out.gpus.end(), [](const GpuAdapterInfo& a, const GpuAdapterInfo& b) {
        if (a.vram_total != b.vram_total) return a.vram_total > b.vram_total;
        return ToLowerW(a.name) < ToLowerW(b.name);
    });

    if (!out.gpus.empty()) {
        const auto& g0 = out.gpus[0];
        out.gpu_name         = g0.name;
        out.gpu_vram_used    = g0.vram_used;
        out.gpu_vram_total   = g0.vram_total;
        out.gpu_shared_used  = g0.shared_used;
        out.gpu_shared_total = g0.shared_total;
        out.gpu_vram_pct     = g0.vram_pct;
        out.gpu_overall_pct  = g0.util_overall;
    } else {
        out.gpu_name = L"Integrated / Virtual GPU";
    }
}

void QueryNetworkPerAdapter(HardwareTelemetry& out, double dt_sec) {
    static HMODULE hIp = LoadLibraryW(L"iphlpapi.dll");
    if (!hIp) { out.net_adapter_name = L"Network Adapter"; return; }

    std::unordered_map<DWORD, std::wstring> idx_to_ip;
    using PFN_GetIpAddrTable = DWORD(WINAPI*)(PMIB_IPADDRTABLE, PULONG, BOOL);
    auto fnIp = reinterpret_cast<PFN_GetIpAddrTable>(GetProcAddress(hIp, "GetIpAddrTable"));
    if (fnIp) {
        ULONG sz = 0;
        if (fnIp(nullptr, &sz, FALSE) == ERROR_INSUFFICIENT_BUFFER && sz > 0) {
            std::vector<BYTE> buf(sz);
            auto* ipt = reinterpret_cast<PMIB_IPADDRTABLE>(buf.data());
            if (fnIp(ipt, &sz, FALSE) == NO_ERROR) {
                for (DWORD i = 0; i < ipt->dwNumEntries; ++i) {
                    DWORD addr = ipt->table[i].dwAddr;
                    std::wostringstream oss;
                    oss << (addr & 0xFF) << L"." << ((addr >> 8) & 0xFF) << L"."
                        << ((addr >> 16) & 0xFF) << L"." << ((addr >> 24) & 0xFF);
                    if (oss.str() != L"127.0.0.1" && oss.str() != L"0.0.0.0") {
                        idx_to_ip[ipt->table[i].dwIndex] = oss.str();
                    }
                }
            }
        }
    }

    double aggRecv = 0.0, aggSend = 0.0;
    ULONGLONG aggTotIn = 0, aggTotOut = 0;
    uint64_t bestSpeed = 0;
    bool usedV2 = false;

    using PFN_GetIfTable2  = DWORD(WINAPI*)(PMIB_IF_TABLE2*);
    using PFN_FreeMibTable = VOID(WINAPI*)(PVOID);
    auto fnGet2 = reinterpret_cast<PFN_GetIfTable2>(GetProcAddress(hIp, "GetIfTable2"));
    auto fnFree = reinterpret_cast<PFN_FreeMibTable>(GetProcAddress(hIp, "FreeMibTable"));

    if (fnGet2 && fnFree) {
        PMIB_IF_TABLE2 tbl2 = nullptr;
        if (fnGet2(&tbl2) == NO_ERROR && tbl2) {
            usedV2 = true;
            std::unordered_set<DWORD> seen_idx;
            for (ULONG i = 0; i < tbl2->NumEntries; ++i) {
                const MIB_IF_ROW2& row = tbl2->Table[i];
                if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
                if (row.InterfaceAndOperStatusFlags.FilterInterface) continue;

                std::wstring desc(row.Description);
                std::wstring alias(row.Alias);
                if (desc.empty()) desc = alias;
                if (desc.empty() || IsNoisePseudoInterface(desc)) continue;

                bool isRealType = row.InterfaceAndOperStatusFlags.HardwareInterface ||
                                  row.Type == IF_TYPE_ETHERNET_CSMACD ||
                                  row.Type == IF_TYPE_IEEE80211 ||
                                  row.Type == IF_TYPE_PROP_VIRTUAL ||
                                  row.Type == IF_TYPE_PPP ||
                                  (row.Type == IF_TYPE_TUNNEL && (row.OperStatus == IfOperStatusUp || row.InOctets > 0 || row.OutOctets > 0));
                if (!isRealType) continue;
                if (!seen_idx.insert(row.InterfaceIndex).second) continue;

                bool isUp = (row.OperStatus == IfOperStatusUp);
                bool isDormant = (row.OperStatus == IfOperStatusDormant);
                ULONGLONG rawSpeed = std::max<ULONGLONG>(row.ReceiveLinkSpeed, row.TransmitLinkSpeed);
                if (rawSpeed == static_cast<ULONGLONG>(-1)) rawSpeed = 0;

                NetworkAdapterInfo ai{};
                ai.if_index   = row.InterfaceIndex;
                ai.alias      = alias.empty() ? desc : alias;
                ai.name       = desc;
                ai.type_str   = IfTypeToStr(row.Type);
                ai.status_str = isUp ? L"Connected" : (isDormant ? L"Standby" : L"Disconnected");
                ai.ipv4       = idx_to_ip.count(row.InterfaceIndex) ? idx_to_ip[row.InterfaceIndex] : L"-";
                ai.mac        = FormatMac(row.PhysicalAddress, row.PhysicalAddressLength);
                ai.link_mbps  = rawSpeed / 1000000ULL;
                ai.total_recv = row.InOctets;
                ai.total_send = row.OutOctets;

                auto& prev = g_prev.adapters[row.InterfaceIndex];
                if (g_prev.valid && dt_sec > 0.05) {
                    if (row.InOctets >= prev.in_bytes)   ai.recv_bps = static_cast<double>(row.InOctets - prev.in_bytes) / dt_sec;
                    if (row.OutOctets >= prev.out_bytes) ai.send_bps = static_cast<double>(row.OutOctets - prev.out_bytes) / dt_sec;
                    double cap_bps = (rawSpeed > 0) ? (static_cast<double>(rawSpeed) / 8.0) : (125.0 * 1024.0 * 1024.0);
                    ai.util_pct = std::clamp(100.0 * (ai.recv_bps + ai.send_bps) / cap_bps, 0.0, 100.0);
                }
                prev.in_bytes  = row.InOctets;
                prev.out_bytes = row.OutOctets;
                auto pushH = [](std::deque<double>& dq, double v) { dq.push_back(v); if (dq.size() > 60) dq.pop_front(); };
                pushH(prev.hist_util, ai.util_pct);
                pushH(prev.hist_recv_bps, ai.recv_bps);
                pushH(prev.hist_send_bps, ai.send_bps);
                ai.hist_util     = prev.hist_util;
                ai.hist_recv_bps = prev.hist_recv_bps;
                ai.hist_send_bps = prev.hist_send_bps;

                if (isUp) {
                    aggRecv   += ai.recv_bps;
                    aggSend   += ai.send_bps;
                    aggTotIn  += ai.total_recv;
                    aggTotOut += ai.total_send;
                    if (ai.link_mbps > bestSpeed || out.net_adapter_name.empty()) {
                        bestSpeed = ai.link_mbps;
                        out.net_adapter_name = ai.name;
                    }
                }
                out.adapters.push_back(std::move(ai));
            }
            fnFree(tbl2);
        }
    }

    if (!usedV2) {
        using PFN_GetIfTable = DWORD(WINAPI*)(PMIB_IFTABLE, PULONG, BOOL);
        auto fnGet = reinterpret_cast<PFN_GetIfTable>(GetProcAddress(hIp, "GetIfTable"));
        if (fnGet) {
            ULONG sz = 0;
            if (fnGet(nullptr, &sz, FALSE) == ERROR_INSUFFICIENT_BUFFER && sz > 0) {
                std::vector<BYTE> buf(sz);
                auto* tbl = reinterpret_cast<PMIB_IFTABLE>(buf.data());
                if (fnGet(tbl, &sz, FALSE) == NO_ERROR) {
                    for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
                        const MIB_IFROW& row = tbl->table[i];
                        if (row.dwType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
                        std::string descA(reinterpret_cast<const char*>(row.bDescr), row.dwDescrLen);
                        while (!descA.empty() && descA.back() == '\0') descA.pop_back();
                        std::wstring desc(descA.begin(), descA.end());
                        if (desc.empty() || IsNoisePseudoInterface(desc)) continue;

                        bool isUp = (row.dwOperStatus == IF_OPER_STATUS_OPERATIONAL || row.dwOperStatus == IF_OPER_STATUS_CONNECTED);
                        NetworkAdapterInfo ai{};
                        ai.if_index   = row.dwIndex;
                        ai.alias      = desc;
                        ai.name       = desc;
                        ai.type_str   = IfTypeToStr(row.dwType);
                        ai.status_str = isUp ? L"Connected" : L"Disconnected";
                        ai.ipv4       = idx_to_ip.count(row.dwIndex) ? idx_to_ip[row.dwIndex] : L"-";
                        ai.mac        = FormatMac(row.bPhysAddr, row.dwPhysAddrLen);
                        ai.link_mbps  = row.dwSpeed / 1000000ULL;
                        ai.total_recv = row.dwInOctets;
                        ai.total_send = row.dwOutOctets;

                        auto& prev = g_prev.adapters[row.dwIndex];
                        if (g_prev.valid && dt_sec > 0.05) {
                            if (row.dwInOctets >= prev.in_bytes)   ai.recv_bps = static_cast<double>(row.dwInOctets - prev.in_bytes) / dt_sec;
                            if (row.dwOutOctets >= prev.out_bytes) ai.send_bps = static_cast<double>(row.dwOutOctets - prev.out_bytes) / dt_sec;
                            double cap_bps = (row.dwSpeed > 0) ? (static_cast<double>(row.dwSpeed) / 8.0) : (125.0 * 1024.0 * 1024.0);
                            ai.util_pct = std::clamp(100.0 * (ai.recv_bps + ai.send_bps) / cap_bps, 0.0, 100.0);
                        }
                        prev.in_bytes  = row.dwInOctets;
                        prev.out_bytes = row.dwOutOctets;
                        auto pushH = [](std::deque<double>& dq, double v) { dq.push_back(v); if (dq.size() > 60) dq.pop_front(); };
                        pushH(prev.hist_util, ai.util_pct);
                        pushH(prev.hist_recv_bps, ai.recv_bps);
                        pushH(prev.hist_send_bps, ai.send_bps);
                        ai.hist_util     = prev.hist_util;
                        ai.hist_recv_bps = prev.hist_recv_bps;
                        ai.hist_send_bps = prev.hist_send_bps;

                        if (isUp) {
                            aggRecv   += ai.recv_bps;
                            aggSend   += ai.send_bps;
                            aggTotIn  += ai.total_recv;
                            aggTotOut += ai.total_send;
                            if (ai.link_mbps > bestSpeed || out.net_adapter_name.empty()) {
                                bestSpeed = ai.link_mbps;
                                out.net_adapter_name = ai.name;
                            }
                        }
                        out.adapters.push_back(std::move(ai));
                    }
                }
            }
        }
    }

    // PERMANENT A-Z ASCENDING SORT BY NAME (so adapter pills & rows NEVER shift positions!)
    std::sort(out.adapters.begin(), out.adapters.end(), [](const NetworkAdapterInfo& a, const NetworkAdapterInfo& b) {
        std::wstring ka = ToLowerW(!a.alias.empty() ? a.alias : a.name);
        std::wstring kb = ToLowerW(!b.alias.empty() ? b.alias : b.name);
        if (ka != kb) return ka < kb;
        return a.if_index < b.if_index;
    });

    out.net_recv_bps   = aggRecv;
    out.net_send_bps   = aggSend;
    out.net_total_recv = aggTotIn;
    out.net_total_send = aggTotOut;
    out.net_link_mbps  = bestSpeed;
    double cap = (bestSpeed > 0) ? (static_cast<double>(bestSpeed) * 125000.0) : (125.0 * 1024.0 * 1024.0);
    out.net_util_pct   = std::clamp(100.0 * (aggRecv + aggSend) / cap, 0.0, 100.0);

    g_prev.agg_recv_bps.push_back(aggRecv);
    if (g_prev.agg_recv_bps.size() > 60) g_prev.agg_recv_bps.pop_front();
    g_prev.agg_send_bps.push_back(aggSend);
    if (g_prev.agg_send_bps.size() > 60) g_prev.agg_send_bps.pop_front();
    out.net_hist_recv_bps = g_prev.agg_recv_bps;
    out.net_hist_send_bps = g_prev.agg_send_bps;

    if (out.net_adapter_name.empty()) out.net_adapter_name = L"Ethernet / Wi-Fi";
}

} // namespace

std::unordered_map<DWORD, ProcGpuUsage> GetPerProcessGpuUsage() {
    AcquireSRWLockShared(&g_proc_gpu_lock);
    auto copy = g_proc_gpu_cache;
    ReleaseSRWLockShared(&g_proc_gpu_lock);
    return copy;
}

HardwareTelemetry QueryHardwareTelemetry() {
    HardwareTelemetry hw{};
    hw.cpu_brand = DetectCpuBrand();
    hw.disk_volumes_summary = QueryVolumesSummary();

    ULONGLONG now_ms = GetTickCount64();
    double dt_sec = g_prev.valid ? std::max(0.1, static_cast<double>(now_ms - g_prev.tick_ms) / 1000.0) : 1.0;

    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll) {
        auto fnQsi = reinterpret_cast<PFN_NtQuerySystemInformation>(GetProcAddress(ntdll, "NtQuerySystemInformation"));
        if (fnQsi) {
            SMM_SYSTEM_PERFORMANCE_INFO spi{};
            ULONG retLen = 0;
            if (fnQsi(2, &spi, sizeof(spi), &retLen) == 0) {
                ULONGLONG rd = static_cast<ULONGLONG>(spi.IoReadTransferCount.QuadPart);
                ULONGLONG wr = static_cast<ULONGLONG>(spi.IoWriteTransferCount.QuadPart);
                if (g_prev.valid && dt_sec > 0.05) {
                    if (rd >= g_prev.disk_rd) hw.disk_read_bps  = static_cast<double>(rd - g_prev.disk_rd) / dt_sec;
                    if (wr >= g_prev.disk_wr) hw.disk_write_bps = static_cast<double>(wr - g_prev.disk_wr) / dt_sec;
                    if (spi.IoReadOperationCount >= g_prev.disk_rd_i)
                        hw.disk_read_iops = static_cast<uint64_t>((spi.IoReadOperationCount - g_prev.disk_rd_i) / dt_sec);
                    if (spi.IoWriteOperationCount >= g_prev.disk_wr_i)
                        hw.disk_write_iops = static_cast<uint64_t>((spi.IoWriteOperationCount - g_prev.disk_wr_i) / dt_sec);
                    if (spi.ContextSwitches >= g_prev.ctx_sw)
                        hw.context_switches_per_sec = static_cast<uint64_t>((spi.ContextSwitches - g_prev.ctx_sw) / dt_sec);
                    if (spi.SystemCalls >= g_prev.syscalls)
                        hw.system_calls_per_sec = static_cast<uint64_t>((spi.SystemCalls - g_prev.syscalls) / dt_sec);
                    hw.disk_active_pct = std::clamp(100.0 * (hw.disk_read_bps + hw.disk_write_bps) / (500.0 * 1024.0 * 1024.0), 0.0, 100.0);
                }
                g_prev.disk_rd   = rd;
                g_prev.disk_wr   = wr;
                g_prev.disk_rd_i = spi.IoReadOperationCount;
                g_prev.disk_wr_i = spi.IoWriteOperationCount;
                g_prev.ctx_sw    = spi.ContextSwitches;
                g_prev.syscalls  = spi.SystemCalls;
            }
        }
    }

    QueryNetworkPerAdapter(hw, dt_sec);
    QueryGpuMultiEngine(hw);

    g_prev.tick_ms = now_ms;
    g_prev.valid   = true;
    return hw;
}

std::wstring FormatRate(double bytes_per_sec) {
    return FormatBytes(static_cast<int64_t>(std::max(0.0, bytes_per_sec))) + L"/s";
}

} // namespace smm
