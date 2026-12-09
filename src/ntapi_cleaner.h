#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

namespace smm {

constexpr uint32_t REDUCT_WORKING_SET            = 0x001;
constexpr uint32_t REDUCT_SYSTEM_FILE_CACHE      = 0x002;
constexpr uint32_t REDUCT_STANDBY_PRIORITY0_LIST = 0x004;
constexpr uint32_t REDUCT_STANDBY_LIST           = 0x008;
constexpr uint32_t REDUCT_MODIFIED_LIST          = 0x010;
constexpr uint32_t REDUCT_COMBINE_MEMORY_LISTS   = 0x020;
constexpr uint32_t REDUCT_REGISTRY_CACHE         = 0x040;
constexpr uint32_t REDUCT_MODIFIED_FILE_CACHE    = 0x080;
constexpr uint32_t REDUCT_COMPRESSION_STORE      = 0x100;
constexpr uint32_t REDUCT_VIRTUAL_RAM            = 0x200;
constexpr uint32_t REDUCT_MASK_ALL               = 0x3FF;
constexpr uint32_t REDUCT_MASK_BALANCED          = 0x2E7;
constexpr uint32_t REDUCT_MASK_GAMING            = 0x11B;
constexpr uint32_t REDUCT_MASK_PAGEFILE          = 0x231;

enum class LogLevel : int {
    TRACE = 0,
    INFO  = 1,
    WARN  = 2,
    ERR   = 3
};

struct MemoryStats {
    uint64_t phys_total         = 0;
    uint64_t phys_avail         = 0;
    uint64_t phys_used          = 0;
    double   phys_pct           = 0.0;

    uint64_t page_total         = 0;
    uint64_t page_avail         = 0;
    uint64_t page_used          = 0;
    double   page_pct           = 0.0;
    uint64_t pagefile_disk_total = 0;
    uint64_t pagefile_disk_used  = 0;
    uint64_t pagefile_disk_peak  = 0;

    uint64_t standby_bytes      = 0;
    uint64_t standby_prio[8]    = {};
    uint64_t repurp_prio[8]     = {};
    uint64_t modified_bytes     = 0;
    uint64_t mod_nowrite_bytes  = 0;
    uint64_t mod_pagefile_bytes = 0;
    uint64_t bad_bytes          = 0;
    uint64_t free_bytes         = 0;
    uint64_t zero_bytes         = 0;
    uint64_t cache_bytes        = 0;
    uint64_t commit_total       = 0;
    uint64_t commit_limit       = 0;
    uint64_t commit_peak        = 0;
    uint64_t kernel_paged       = 0;
    uint64_t kernel_nonpaged    = 0;
    uint64_t comp_ws_bytes      = 0;
    uint64_t comp_compressed    = 0;

    double   cpu_pct            = 0.0;
    double   cpu_kernel_pct     = 0.0;
    uint64_t uptime_sec         = 0;
    uint32_t process_count      = 0;
    uint32_t thread_count       = 0;
    uint32_t handle_count       = 0;
    uint32_t logical_cpus       = 0;
};

struct RegionResult {
    uint32_t     mask        = 0;
    std::wstring name;
    bool         success     = false;
    LONG         ntstatus    = 0;
    double       elapsed_ms  = 0.0;
    int64_t      freed_bytes = 0;
    std::wstring detail;
};

struct CleanReport {
    double                    total_ms       = 0.0;
    uint64_t                  phys_before    = 0;
    uint64_t                  phys_after     = 0;
    int64_t                   phys_freed     = 0;
    uint64_t                  virt_before    = 0;
    uint64_t                  virt_after     = 0;
    int64_t                   virt_freed     = 0;
    uint64_t                  standby_before = 0;
    uint64_t                  standby_after  = 0;
    int64_t                   standby_freed  = 0;
    uint32_t                  mask           = 0;
    std::wstring              source;
    std::vector<RegionResult> regions;
};

struct ProcessItem {
    DWORD        pid                = 0;
    DWORD        ppid               = 0;
    int          depth              = 0;
    uint32_t     child_count        = 0;
    std::wstring name;
    std::wstring exe_path;
    std::wstring command_line;
    std::wstring user_name;
    std::wstring description;
    std::wstring company_name;
    std::wstring file_version;
    double       cpu_pct            = 0.0;
    uint64_t     working_set        = 0;
    uint64_t     peak_working_set   = 0;
    uint64_t     private_bytes      = 0;
    uint64_t     pagefile_owned     = 0;
    uint64_t     virtual_size       = 0;
    uint64_t     paged_pool         = 0;
    uint64_t     nonpaged_pool      = 0;
    uint32_t     page_faults        = 0;
    uint32_t     threads            = 0;
    uint32_t     handles            = 0;
    uint32_t     gdi_handles        = 0;
    uint32_t     user_handles       = 0;
    DWORD        session_id         = 0;
    int32_t      base_priority      = 8;
    std::wstring priority_str;
    std::wstring integrity_str;
    std::wstring elevation_str;
    std::wstring arch_str;
    std::wstring start_time_str;
    uint64_t     total_cpu_100ns    = 0;
    uint64_t     io_read_bytes      = 0;
    uint64_t     io_write_bytes     = 0;
    uint64_t     io_other_bytes     = 0;
    uint64_t     io_total_rate      = 0;
    uint64_t     io_ro_rate         = 0;
    uint64_t     io_write_rate      = 0;
    double       gpu_pct            = 0.0;
    uint64_t     gpu_vram_bytes     = 0;
    double       ws_trend_mb_min    = 0.0;
    bool         is_leaking         = false;
    bool         is_elevated        = false;
    bool         is_system          = false;
    bool         is_newly_created   = false;
};

struct MonitoredRule {
    bool         enabled       = true;
    std::wstring name;
    std::wstring exe_path;
    DWORD        pinned_pid    = 0; // Deprecated in v7.8 (always 0; Path+Filename canonical matching)
    uint32_t     threshold_mb  = 150;
    uint32_t     cooldown_sec  = 30;
    uint32_t     times_cleaned = 0;
    uint64_t     last_clean_ms = 0;
};

struct ExcludedEntry {
    std::wstring name;
    std::wstring exe_path;
    DWORD        pinned_pid = 0; // Deprecated in v7.8 (always 0; Path+Filename canonical matching)
    std::wstring timestamp;
};

// Canonical Path+Filename identity helpers (used across Excluded, Monitored, Config & Cleaner)
std::wstring NormalizeProcessPathKey(const std::wstring& exe_path, const std::wstring& fallback_name = L"");
std::wstring ExtractFileNameFromPath(const std::wstring& path);
bool ProcessMatchesPathRule(const ProcessItem& p, const std::wstring& rule_exe_path, const std::wstring& rule_name);

MemoryStats QueryMemoryStats();
CleanReport CleanMemory(uint32_t mask, const std::wstring& source,
                        const std::vector<ExcludedEntry>& excluded = {},
                        bool fast_1s_mode = true,
                        bool force_ring0_ws = false,
                        HWND bg_notify_hwnd = nullptr,
                        UINT bg_notify_msg = 0,
                        UINT reg_progress_msg = 0);
void RequestCleanerShutdown();
bool IsProtectedSystemProcess(DWORD pid);
bool CleanSingleProcess(DWORD pid, int64_t* freed_out = nullptr);
bool TerminateProcessForce(DWORD pid);
int  TerminateProcessTree(DWORD root_pid);
bool RestartProcessByPid(DWORD pid, const std::wstring& exe_path, const std::wstring& cmd_line, bool inherit_privileges = false, DWORD* new_pid_out = nullptr);
bool SuspendProcess(DWORD pid);
bool ResumeProcess(DWORD pid);
bool SetProcessPriority(DWORD pid, DWORD priority_class);
bool IsFullscreenAppActive();
std::wstring CurrentTimestampStr();
std::vector<ProcessItem> EnumerateProcessesHierarchical();

// Built-in Kernel Pool & Handle Leak Hunter + Apex Toolkit (v9.2.0)
struct PoolTagEntry {
    std::wstring tag;
    uint64_t     paged_bytes     = 0;
    uint64_t     nonpaged_bytes  = 0;
    uint64_t     paged_allocs    = 0;
    uint64_t     nonpaged_allocs = 0;
    std::wstring subsystem_hint;
    std::wstring driver_name;
    std::wstring driver_path;
    std::wstring driver_version;
};

struct HandleLeakEntry {
    DWORD        pid                 = 0;
    std::wstring name;
    std::wstring exe_path;
    uint32_t     handle_count        = 0;
    int32_t      handle_delta        = 0;
    double       handles_per_min     = 0.0;
    uint64_t     working_set         = 0; // Accurate Physical RAM resident in process
    uint64_t     private_working_set = 0; // Private Physical RAM unique to process
    double       phys_ram_pct        = 0.0;
    uint64_t     nonpaged_pool       = 0;
    uint64_t     paged_pool          = 0;
    uint64_t     private_bytes       = 0;
    bool         is_protected        = false;
    std::vector<std::wstring> hosted_services;
};

struct KernelLeakSnapshot {
    uint64_t total_handles         = 0;
    uint64_t phys_total_bytes      = 0;
    uint64_t phys_used_bytes       = 0;
    uint64_t standby_bytes         = 0;
    uint64_t modified_bytes        = 0;
    uint64_t free_bytes            = 0;
    uint64_t comp_ws_bytes         = 0;
    uint64_t sum_proc_private_ws   = 0;
    uint64_t kernel_paged_bytes    = 0;
    uint64_t kernel_nonpaged_bytes = 0;
    std::vector<HandleLeakEntry> top_handle_procs;
    std::vector<PoolTagEntry>    top_pool_tags;
};

struct BatchActionResult {
    uint32_t     succeeded          = 0;
    uint32_t     skipped_protected  = 0;
    uint32_t     failed             = 0;
    uint64_t     reclaimed_ws_bytes = 0;
    std::vector<DWORD> new_pids;
    std::wstring summary;
};

// v9.4.0: Target Free Physical RAM Reclaim Planner (Issue #31)
struct TargetReclaimPlan {
    uint64_t phys_total_bytes         = 0;
    uint64_t current_avail_bytes      = 0;
    uint64_t target_free_bytes        = 0;
    uint64_t deficit_bytes            = 0;
    uint64_t planned_reclaim_bytes    = 0;
    uint64_t max_safe_reclaim_bytes   = 0;
    uint64_t kernel_locked_bytes      = 0;
    double   projected_used_pct       = 0.0;
    bool     target_already_met       = false;
    bool     target_achievable_safely = false;
    std::vector<HandleLeakEntry> recommended_targets;
    std::wstring summary;
};

// Apex #1: Per-Process Handle-Type Breakdown & Safe Orphan-Handle Closer
struct HandleTypeCount {
    std::wstring type_name;
    uint32_t     count = 0;
};

struct OrphanHandleItem {
    HANDLE       handle_value   = nullptr;
    std::wstring type_name;
    uint32_t     granted_access = 0;
    uint32_t     attributes     = 0;
    bool         safe_to_close  = false;
};

struct ProcessHandleBreakdown {
    DWORD        pid           = 0;
    std::wstring process_name;
    uint32_t     total_handles = 0;
    uint32_t     closable_count = 0;
    std::vector<HandleTypeCount>  by_type;
    std::vector<OrphanHandleItem> closable_samples;
};

// Apex #3: Intelligent Game / Workload Profiles
enum class WorkloadProfile : int {
    Standard           = 0,
    Gaming             = 1,
    Recording          = 2,
    GamingAndRecording = 3
};

struct WorkloadProfileState {
    WorkloadProfile active_profile         = WorkloadProfile::Standard;
    std::wstring    profile_label;
    std::wstring    matched_trigger;
    uint32_t        effective_mask         = REDUCT_MASK_ALL;
    bool            effective_force_ring0  = false;
    bool            pause_periodic_clean   = false;
    int             effective_interval_sec = 300;
};

// Apex #5: Memory Compression Store Auto-Governor
struct CompressionStoreTelemetry {
    bool         available           = false;
    DWORD        comp_pid            = 0;
    uint64_t     ws_bytes            = 0;
    uint64_t     data_in_bytes       = 0;
    uint64_t     compressed_bytes    = 0;
    double       ratio_pct           = 0.0;
    int64_t      data_in_delta_bytes = 0;
    bool         should_trim         = false;
    bool         in_backoff          = false;
    std::wstring reason;
};

KernelLeakSnapshot QueryKernelLeakSnapshot(size_t max_procs = 60, size_t max_tags = 60, bool sort_by_phys_ram = true);
BatchActionResult  BatchRestartTargets(const std::vector<HandleLeakEntry>& targets, bool inherit_privileges = false);
BatchActionResult  BatchTerminateTargets(const std::vector<HandleLeakEntry>& targets);
// v9.5.0: Native Integrated 'Leaker -> Kernel Locker (Until Reboot) -> Treatment' Diagnostics (Issue #40)
struct LeakChainFinding {
    std::wstring severity;          // L"CRITICAL", L"WARNING", L"INFO", L"HEALTHY"
    std::wstring title;             // Concise plain-language headline
    std::wstring leaker;            // Who is leaking handles/objects/I-O
    std::wstring kernel_locker;     // Who is taking & locking it in kernel until reboot (or user-mode only)
    uint64_t     locked_bytes  = 0; // Estimated kernel pool bytes pinned
    bool         reboot_needed = false;
    std::wstring treatment;         // Plain-language recommended fix
    std::wstring action_cmd;        // Optional copyable PowerShell / sc command
    DWORD        target_pid    = 0; // Optional user-mode PID that can be restarted immediately
    std::wstring target_service;    // Optional Windows service name
};

struct LeakChainDiagnosticsReport {
    uint64_t total_handles            = 0;
    uint32_t system_pid4_handles      = 0;
    uint32_t system_pid4_file_handles = 0;
    uint64_t kernel_nonpaged_bytes    = 0;
    uint64_t kernel_paged_bytes       = 0;
    uint64_t etw_pool_bytes           = 0;
    uint32_t etw_active_sessions      = 0;
    uint64_t file_filter_chain_bytes  = 0;
    uint64_t wfp_net_chain_bytes      = 0;
    std::vector<HandleTypeCount>   system_pid4_top_types;
    std::vector<std::wstring>      etw_session_names;
    std::vector<LeakChainFinding>  findings;
    std::wstring                   headline_summary;
    std::wstring                   full_plain_report;
};

TargetReclaimPlan          PlanTargetFreeRamReclaim(const KernelLeakSnapshot& snap, uint64_t target_free_bytes, const std::vector<ExcludedEntry>& excluded = {});
LeakChainDiagnosticsReport RunKernelLeakChainDiagnostics(const KernelLeakSnapshot& snap);
bool               IsBgDrainActive();
bool               IsSafeVolumeForKernelFlush(const std::wstring& fs_name, const std::wstring& dos_device_target, bool has_physical_disk_number);
void ResetLeakHunterBaseline();
bool TrimSystemFileCacheOnly();
ProcessHandleBreakdown QueryProcessHandleBreakdown(DWORD pid, size_t max_closable = 64);
uint32_t CloseProcessOrphanHandles(DWORD pid, const std::vector<HANDLE>& handles_to_close);
std::vector<std::wstring> QueryServicesForPid(DWORD pid);
bool RestartWindowsServiceByName(const std::wstring& service_name, std::wstring* detail_out = nullptr);
WorkloadProfileState EvaluateWorkloadProfile(const std::vector<ProcessItem>& procs,
                                             uint32_t base_mask,
                                             bool base_force_ring0,
                                             int base_interval_sec,
                                             const std::wstring& game_list,
                                             const std::wstring& recorder_list);
CompressionStoreTelemetry QueryCompressionStoreTelemetry(uint32_t ws_threshold_mb = 512,
                                                         double ratio_degrade_pct = 55.0);
bool RunCompressionGovernorTick(uint32_t ws_threshold_mb = 512,
                                double ratio_degrade_pct = 55.0,
                                int64_t* freed_out = nullptr,
                                CompressionStoreTelemetry* telem_out = nullptr);

// Centralized TRACE Logging & Utilities
void SetActiveLogLevel(LogLevel lvl);
LogLevel GetActiveLogLevel();
void LogEvent(LogLevel lvl, const std::wstring& entity, const std::wstring& msg);
void AppendLog(const std::wstring& line);
std::wstring HexDumpBytes(const void* data, size_t len);
std::wstring GetAppDirectory();
std::wstring GetLogFilePath();
std::wstring ReadLogTail(size_t max_chars = 65536);
void ClearLogFile();
std::wstring FormatBytes(int64_t bytes);
std::wstring FormatRate(uint64_t bytes_per_sec);
std::wstring FormatCpuDuration(uint64_t total_100ns);
std::wstring FormatPercent(double pct, int decimals = 1);
std::wstring FormatReportText(const CleanReport& report);

} // namespace smm
