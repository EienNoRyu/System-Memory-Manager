#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include <deque>
#include <unordered_map>

namespace smm {

struct NetworkAdapterInfo {
    DWORD        if_index      = 0;
    std::wstring alias;
    std::wstring name;
    std::wstring type_str;
    std::wstring status_str;
    std::wstring ipv4;
    std::wstring mac;
    uint64_t     link_mbps     = 0;
    double       recv_bps      = 0.0;
    double       send_bps      = 0.0;
    double       util_pct      = 0.0;
    uint64_t     total_recv    = 0;
    uint64_t     total_send    = 0;
    std::deque<double> hist_util;
    std::deque<double> hist_recv_bps;
    std::deque<double> hist_send_bps;
};

struct GpuAdapterInfo {
    uint64_t     luid_key          = 0; // ((uint64_t)HighPart << 32) | LowPart
    std::wstring luid_hex;              // luid_0x00000000_0x00012345 (matches PDH instance!)
    std::wstring name;
    uint64_t     vram_total        = 0;
    uint64_t     vram_used         = 0;
    uint64_t     shared_total      = 0;
    uint64_t     shared_used       = 0;
    double       util_3d           = 0.0;
    double       util_copy         = 0.0;
    double       util_vid_dec      = 0.0;
    double       util_vid_enc      = 0.0;
    double       util_overall      = 0.0;
    double       vram_pct          = 0.0;
    std::deque<double> hist_3d;
    std::deque<double> hist_copy;
    std::deque<double> hist_vid_dec;
    std::deque<double> hist_vid_enc;
    std::deque<double> hist_vram_pct;
};

struct HardwareTelemetry {
    // CPU extended
    std::wstring cpu_brand;
    uint64_t     context_switches_per_sec = 0;
    uint64_t     system_calls_per_sec     = 0;

    // Disk I/O + Volumes
    double       disk_read_bps   = 0.0;
    double       disk_write_bps  = 0.0;
    double       disk_active_pct = 0.0;
    uint64_t     disk_read_iops  = 0;
    uint64_t     disk_write_iops = 0;
    std::wstring disk_volumes_summary;

    // Network (Aggregate + Permanent A-Z Per-Adapter)
    double       net_recv_bps     = 0.0;
    double       net_send_bps     = 0.0;
    double       net_util_pct     = 0.0;
    uint64_t     net_link_mbps    = 0;
    uint64_t     net_total_recv   = 0;
    uint64_t     net_total_send   = 0;
    std::wstring net_adapter_name;
    std::deque<double> net_hist_recv_bps;
    std::deque<double> net_hist_send_bps;
    std::vector<NetworkAdapterInfo> adapters;

    // GPU (Multi-GPU + Task Manager 4-Engine PDH + System-Wide VRAM)
    std::wstring gpu_name;
    uint64_t     gpu_vram_used    = 0;
    uint64_t     gpu_vram_total   = 0;
    uint64_t     gpu_shared_used  = 0;
    uint64_t     gpu_shared_total = 0;
    double       gpu_vram_pct     = 0.0;
    double       gpu_overall_pct  = 0.0;
    std::vector<GpuAdapterInfo> gpus;
};

struct ProcGpuUsage {
    double   gpu_pct    = 0.0;
    uint64_t vram_bytes = 0;
};

HardwareTelemetry QueryHardwareTelemetry();
std::unordered_map<DWORD, ProcGpuUsage> GetPerProcessGpuUsage();
std::wstring FormatRate(double bytes_per_sec);

} // namespace smm
