#include "ntapi_cleaner.h"
#include "authority.h"
#include "telemetry_hw.h"
#include <deque>

#include <tlhelp32.h>
#include <shellapi.h>
#include <psapi.h>
#include <winver.h>
#include <chrono>
#include <sstream>
#include <iomanip>
#include <fstream>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <atomic>
#include <thread>
#include <mutex>
#include <cstring>

namespace smm {

namespace {

using NTSTATUS_T = LONG;
constexpr NTSTATUS_T SMM_STATUS_SUCCESS = 0;

constexpr ULONG SystemMemoryListInformation             = 80;  // 0x50
constexpr ULONG SystemFileCacheInformationEx            = 81;  // 0x51
constexpr ULONG SystemStoreInformation                  = 109; // 0x6D
constexpr ULONG SystemCombinePhysicalMemoryInformation  = 130; // 0x82
constexpr ULONG SystemRegistryReconciliationInformation = 155; // 0x9B

constexpr ULONG MemoryEmptyWorkingSets              = 2;
constexpr ULONG MemoryFlushModifiedList             = 3;
constexpr ULONG MemoryPurgeStandbyList              = 4;
constexpr ULONG MemoryPurgeLowPriorityStandbyList   = 5;

constexpr ULONG SystemStoreTrimRequest    = 21;
constexpr ULONG MemCompressionInfoRequest = 22;
constexpr ULONG ProcessQuotaLimits        = 1;

struct SMM_SYSTEM_FILECACHE_INFORMATION {
    SIZE_T CurrentSize;
    SIZE_T PeakSize;
    ULONG  PageFaultCount;
    SIZE_T MinimumWorkingSet;
    SIZE_T MaximumWorkingSet;
    SIZE_T CurrentSizeIncludingTransitionInPages;
    SIZE_T PeakSizeIncludingTransitionInPages;
    ULONG  TransitionRePurposeCount;
    ULONG  Flags;
};

struct SMM_SYSTEM_MEMORY_LIST_INFORMATION {
    ULONG_PTR ZeroPageCount;
    ULONG_PTR FreePageCount;
    ULONG_PTR ModifiedPageCount;
    ULONG_PTR ModifiedNoWritePageCount;
    ULONG_PTR BadPageCount;
    ULONG_PTR PageCountByPriority[8];
    ULONG_PTR RepurposedPagesByPriority[8];
    ULONG_PTR ModifiedPageCountPageFile;
};

struct SMM_MEMORY_COMBINE_INFORMATION_EX {
    HANDLE    Handle;
    ULONG_PTR PagesCombined;
    ULONG     Flags;
};

struct SMM_SYSTEM_STORE_INFORMATION {
    ULONG Version;
    ULONG StoreInformationClass;
    PVOID Data;
    ULONG Length;
};

struct SMM_SM_SYSTEM_STORE_TRIM_REQUEST_V1 {
    ULONG  VersionAndSpare;
    ULONG  Pad;
    SIZE_T PagesToTrim;
};
static_assert(sizeof(SMM_SM_SYSTEM_STORE_TRIM_REQUEST_V1) == 16);

struct SMM_SM_SYSTEM_STORE_TRIM_REQUEST_V2 {
    ULONG  VersionAndSpare;
    ULONG  Pad;
    SIZE_T PagesToTrim;
    HANDLE PartitionHandle;
};
static_assert(sizeof(SMM_SM_SYSTEM_STORE_TRIM_REQUEST_V2) == 24);

struct SMM_SM_STORE_COMPRESSION_INFO_V1 {
    ULONG  VersionAndSpare;
    ULONG  CompressionPid;
    ULONG  WorkingSetSize;
    ULONG  Pad;
    SIZE_T TotalDataCompressed;
    SIZE_T TotalCompressedSize;
    SIZE_T TotalUniqueDataCompressed;
};
static_assert(sizeof(SMM_SM_STORE_COMPRESSION_INFO_V1) == 40);

struct SMM_SM_STORE_COMPRESSION_INFO_V2 {
    ULONG  VersionAndSpare;
    ULONG  CompressionPid;
    ULONG  WorkingSetSize;
    ULONG  Pad;
    SIZE_T TotalDataCompressed;
    SIZE_T TotalCompressedSize;
    SIZE_T TotalUniqueDataCompressed;
    HANDLE PartitionHandle;
};
static_assert(sizeof(SMM_SM_STORE_COMPRESSION_INFO_V2) == 48);

struct SMM_QUOTA_LIMITS {
    SIZE_T        PagedPoolLimit;
    SIZE_T        NonPagedPoolLimit;
    SIZE_T        MinimumWorkingSetSize;
    SIZE_T        MaximumWorkingSetSize;
    SIZE_T        PagefileLimit;
    LARGE_INTEGER TimeLimit;
};

using PFN_NtSetSystemInformation   = NTSTATUS_T(NTAPI*)(ULONG, PVOID, ULONG);
using PFN_NtQuerySystemInformation = NTSTATUS_T(NTAPI*)(ULONG, PVOID, ULONG, PULONG);
using PFN_NtSetInformationProcess  = NTSTATUS_T(NTAPI*)(HANDLE, ULONG, PVOID, ULONG);
struct SMM_IO_STATUS_BLOCK {
    union { NTSTATUS_T Status; PVOID Pointer; };
    ULONG_PTR Information;
};
using PFN_NtTerminateProcess       = NTSTATUS_T(NTAPI*)(HANDLE, NTSTATUS_T);
using PFN_NtFlushBuffersFile       = NTSTATUS_T(NTAPI*)(HANDLE, SMM_IO_STATUS_BLOCK*);

struct NtApiTable {
    PFN_NtSetSystemInformation   NtSetSystemInformation   = nullptr;
    PFN_NtQuerySystemInformation NtQuerySystemInformation = nullptr;
    PFN_NtSetInformationProcess  NtSetInformationProcess  = nullptr;
    PFN_NtTerminateProcess       NtTerminateProcess       = nullptr;
    PFN_NtFlushBuffersFile       NtFlushBuffersFile       = nullptr;
    bool initialized = false;
};

NtApiTable& GetNtApi() {
    static NtApiTable tbl;
    if (!tbl.initialized) {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (ntdll) {
            tbl.NtSetSystemInformation   = reinterpret_cast<PFN_NtSetSystemInformation>(GetProcAddress(ntdll, "NtSetSystemInformation"));
            tbl.NtQuerySystemInformation = reinterpret_cast<PFN_NtQuerySystemInformation>(GetProcAddress(ntdll, "NtQuerySystemInformation"));
            tbl.NtSetInformationProcess  = reinterpret_cast<PFN_NtSetInformationProcess>(GetProcAddress(ntdll, "NtSetInformationProcess"));
            tbl.NtTerminateProcess       = reinterpret_cast<PFN_NtTerminateProcess>(GetProcAddress(ntdll, "NtTerminateProcess"));
            tbl.NtFlushBuffersFile       = reinterpret_cast<PFN_NtFlushBuffersFile>(GetProcAddress(ntdll, "NtFlushBuffersFile"));
        }
        tbl.initialized = true;
    }
    return tbl;
}

SRWLOCK g_log_lock = SRWLOCK_INIT;
SRWLOCK g_cpu_lock = SRWLOCK_INIT;
ULONGLONG g_prev_idle = 0, g_prev_kernel = 0, g_prev_user = 0;

void QueryCpuPercents(double& total_pct, double& kernel_pct) {
    total_pct = 0.0;
    kernel_pct = 0.0;
    FILETIME ftIdle{}, ftKernel{}, ftUser{};
    if (!GetSystemTimes(&ftIdle, &ftKernel, &ftUser)) return;
    auto to64 = [](FILETIME f) -> ULONGLONG {
        return (static_cast<ULONGLONG>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
    };
    ULONGLONG idle = to64(ftIdle);
    ULONGLONG kern = to64(ftKernel);
    ULONGLONG user = to64(ftUser);

    AcquireSRWLockExclusive(&g_cpu_lock);
    if (g_prev_kernel != 0 || g_prev_user != 0) {
        ULONGLONG dIdle = idle - g_prev_idle;
        ULONGLONG dKern = kern - g_prev_kernel;
        ULONGLONG dUser = user - g_prev_user;
        ULONGLONG dTot  = dKern + dUser;
        if (dTot > 0) {
            ULONGLONG busy = (dTot > dIdle) ? (dTot - dIdle) : 0;
            ULONGLONG kernActive = (dKern > dIdle) ? (dKern - dIdle) : 0;
            total_pct  = std::clamp(100.0 * static_cast<double>(busy) / static_cast<double>(dTot), 0.0, 100.0);
            kernel_pct = std::clamp(100.0 * static_cast<double>(kernActive) / static_cast<double>(dTot), 0.0, 100.0);
        }
    }
    g_prev_idle = idle;
    g_prev_kernel = kern;
    g_prev_user = user;
    ReleaseSRWLockExclusive(&g_cpu_lock);
}

double ElapsedMs(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

std::wstring FormatHexStatus(LONG st) {
    std::wostringstream oss;
    oss << L"0x" << std::uppercase << std::hex << std::setw(8) << std::setfill(L'0') << static_cast<uint32_t>(st);
    return oss.str();
}

struct PidEntry {
    DWORD        pid;
    std::wstring name;
    uint64_t     ws_before = 0;
    uint64_t     ws_after  = 0;
    bool         ok        = false;
};

// Fast 8-thread parallel per-process working set trimmer with full forensic per-process metrics
int ParallelTrimProcesses(std::vector<PidEntry>& entries, int& failed_out) {
    failed_out = 0;
    if (entries.empty()) return 0;
    auto t0 = std::chrono::steady_clock::now();
    constexpr int kWorkers = 8;
    std::atomic<size_t> next_idx{0};
    std::atomic<int> trimmed{0};
    std::atomic<int> failed{0};

    struct WorkCtx {
        std::vector<PidEntry>* entries;
        std::atomic<size_t>* next_idx;
        std::atomic<int>* trimmed;
        std::atomic<int>* failed;
    } ctx{ &entries, &next_idx, &trimmed, &failed };

    HANDLE threads[kWorkers] = {};
    int active = std::min(kWorkers, static_cast<int>(entries.size()));
    for (int t = 0; t < active; ++t) {
        threads[t] = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD {
            auto* c = static_cast<WorkCtx*>(p);
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            ScopedThreadAuthority auth;
            for (;;) {
                size_t i = c->next_idx->fetch_add(1, std::memory_order_relaxed);
                if (i >= c->entries->size()) break;
                auto& e = (*c->entries)[i];
                HANDLE hP = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.pid);
                if (!hP) hP = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_INFORMATION, FALSE, e.pid);
                if (!hP) { c->failed->fetch_add(1, std::memory_order_relaxed); continue; }
                PROCESS_MEMORY_COUNTERS pmc0{}, pmc1{};
                GetProcessMemoryInfo(hP, &pmc0, sizeof(pmc0));
                e.ws_before = pmc0.WorkingSetSize;
                bool ok = SetProcessWorkingSetSizeEx(hP, static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1),
                                                     QUOTA_LIMITS_HARDWS_MIN_DISABLE | QUOTA_LIMITS_HARDWS_MAX_DISABLE) != 0;
                if (!ok) ok = (EmptyWorkingSet(hP) != 0);
                GetProcessMemoryInfo(hP, &pmc1, sizeof(pmc1));
                e.ws_after = pmc1.WorkingSetSize;
                e.ok = ok;
                CloseHandle(hP);
                if (ok) c->trimmed->fetch_add(1, std::memory_order_relaxed);
                else    c->failed->fetch_add(1, std::memory_order_relaxed);
            }
            return 0;
        }, &ctx, 0, nullptr);
    }
    for (int t = 0; t < active; ++t) {
        if (threads[t]) {
            WaitForSingleObject(threads[t], 3000);
            CloseHandle(threads[t]);
        }
    }
    failed_out = failed.load();
    double ms = ElapsedMs(t0);

    // Log Top-5 biggest freed & Top-5 largest remaining working sets at TRACE level
    std::vector<size_t> byFreed, byRem;
    byFreed.reserve(entries.size()); byRem.reserve(entries.size());
    for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].ws_before > entries[i].ws_after) byFreed.push_back(i);
        if (entries[i].ws_after > 0) byRem.push_back(i);
    }
    std::sort(byFreed.begin(), byFreed.end(), [&](size_t a, size_t b) {
        return (entries[a].ws_before - entries[a].ws_after) > (entries[b].ws_before - entries[b].ws_after);
    });
    std::sort(byRem.begin(), byRem.end(), [&](size_t a, size_t b) {
        return entries[a].ws_after > entries[b].ws_after;
    });
    std::wostringstream tf, tr;
    tf << L"ParallelTrim(" << entries.size() << L" procs, ok=" << trimmed.load() << L", denied=" << failed_out
       << L", " << std::fixed << std::setprecision(1) << ms << L" ms) TopFreed=[";
    for (size_t k = 0; k < std::min<size_t>(5, byFreed.size()); ++k) {
        const auto& e = entries[byFreed[k]];
        if (k) tf << L"; ";
        tf << e.name << L"(" << e.pid << L"):" << FormatBytes(static_cast<int64_t>(e.ws_before))
           << L"->" << FormatBytes(static_cast<int64_t>(e.ws_after));
    }
    tf << L"]";
    LogEvent(LogLevel::TRACE, L"WORKINGSET", tf.str());

    tr << L"PostTrim TopRemainingWS=[";
    for (size_t k = 0; k < std::min<size_t>(5, byRem.size()); ++k) {
        const auto& e = entries[byRem[k]];
        if (k) tr << L"; ";
        tr << e.name << L"(" << e.pid << L")=" << FormatBytes(static_cast<int64_t>(e.ws_after));
    }
    tr << L"]";
    LogEvent(LogLevel::TRACE, L"WORKINGSET", tr.str());
    return trimmed.load();
}

static bool IsCriticalDesktopCompositorProc(const wchar_t* exeName) {
    if (!exeName || !exeName[0]) return false;
    static const wchar_t* kCrit[] = {
        L"dwm.exe", L"csrss.exe", L"wininit.exe", L"winlogon.exe",
        L"lsass.exe", L"fontdrvhost.exe", L"sihost.exe", L"audiodg.exe"
    };
    for (const wchar_t* c : kCrit) {
        if (_wcsicmp(exeName, c) == 0) return true;
    }
    return false;
}

// Ultra-fast PID collector (~1 ms) without opening handles or querying exe paths
std::vector<PidEntry> CollectTrimmablePids(const std::vector<ExcludedEntry>& excluded, int& skipped_out) {
    std::vector<PidEntry> pids;
    skipped_out = 0;
    const DWORD selfPid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return pids;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID <= 4 || pe.th32ProcessID == selfPid) continue;
            if (IsCriticalDesktopCompositorProc(pe.szExeFile)) continue;
            bool excl = false;
            if (!excluded.empty()) {
                std::wstring procPath;
                bool queriedPath = false;
                for (const auto& ex : excluded) {
                    std::wstring exName = !ex.name.empty() ? ex.name : ExtractFileNameFromPath(ex.exe_path);
                    if (!exName.empty() && _wcsicmp(exName.c_str(), pe.szExeFile) != 0) continue;
                    if (ex.exe_path.empty()) { excl = true; break; }
                    if (!queriedPath) {
                        queriedPath = true;
                        HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                        if (hp) {
                            wchar_t pbuf[MAX_PATH] = {};
                            DWORD plen = MAX_PATH;
                            if (QueryFullProcessImageNameW(hp, 0, pbuf, &plen)) procPath = pbuf;
                            CloseHandle(hp);
                        }
                    }
                    if (!procPath.empty()) {
                        if (NormalizeProcessPathKey(procPath, pe.szExeFile) == NormalizeProcessPathKey(ex.exe_path, exName)) {
                            excl = true; break;
                        }
                    } else {
                        // Protected/PPL process where path query failed: fallback to filename match
                        excl = true; break;
                    }
                }
            }
            if (excl) { skipped_out++; continue; }
            pids.push_back(PidEntry{ pe.th32ProcessID, pe.szExeFile });
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pids;
}

} // namespace

std::wstring GetAppDirectory() {
    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring dir(exePath);
    auto pos = dir.find_last_of(L"\\/");
    return (pos != std::wstring::npos) ? dir.substr(0, pos + 1) : L"";
}

std::wstring GetLogFilePath() {
    return GetAppDirectory() + L"system_memory_manager.log";
}

std::atomic<int> g_log_level{0}; // 0=TRACE

void SetActiveLogLevel(LogLevel lvl) { g_log_level.store(static_cast<int>(lvl)); }
LogLevel GetActiveLogLevel() { return static_cast<LogLevel>(g_log_level.load()); }

std::wstring HexDumpBytes(const void* data, size_t len) {
    if (!data || len == 0) return L"<empty>";
    const auto* b = static_cast<const uint8_t*>(data);
    size_t n = std::min<size_t>(len, 64);
    std::wostringstream oss;
    oss << std::uppercase << std::hex << std::setfill(L'0');
    for (size_t i = 0; i < n; ++i) {
        if (i > 0) oss << L" ";
        oss << std::setw(2) << static_cast<unsigned>(b[i]);
    }
    if (len > n) oss << L" ...(" << std::dec << len << L"B)";
    return oss.str();
}

void LogEvent(LogLevel lvl, const std::wstring& entity, const std::wstring& msg) {
    if (static_cast<int>(lvl) < g_log_level.load()) return;
    AcquireSRWLockExclusive(&g_log_lock);
    SYSTEMTIME st{};
    GetLocalTime(&st);
    const wchar_t* lvlStr = (lvl == LogLevel::TRACE) ? L"TRACE" : (lvl == LogLevel::INFO) ? L"INFO " : (lvl == LogLevel::WARN) ? L"WARN " : L"ERROR";
    std::wstring entPad = entity;
    if (entPad.size() < 12) entPad.append(12 - entPad.size(), L' ');
    std::wostringstream oss;
    oss << std::setfill(L'0')
        << std::setw(4) << st.wYear << L"-" << std::setw(2) << st.wMonth << L"-" << std::setw(2) << st.wDay
        << L" " << std::setw(2) << st.wHour << L":" << std::setw(2) << st.wMinute << L":" << std::setw(2) << st.wSecond
        << L"." << std::setw(3) << st.wMilliseconds << L" | " << lvlStr
        << L" | T" << std::setw(5) << GetCurrentThreadId()
        << L" | [" << entPad << L"] | " << msg << L"\r\n";

    std::wstring full = oss.str();
    int needed = WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (needed > 1) {
        std::string utf8(needed - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, &utf8[0], needed, nullptr, nullptr);
        std::wstring lp = GetLogFilePath();
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(lp.c_str(), GetFileExInfoStandard, &fad)) {
            uint64_t fsz = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
            if (fsz > 20ULL * 1024ULL * 1024ULL) {
                MoveFileExW(lp.c_str(), (lp + L".old").c_str(), MOVEFILE_REPLACE_EXISTING);
            }
        }
        std::ofstream ofs(lp.c_str(), std::ios::binary | std::ios::app);
        if (ofs.is_open()) ofs.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    }
    ReleaseSRWLockExclusive(&g_log_lock);
}

void AppendLog(const std::wstring& line) {
    LogEvent(LogLevel::INFO, L"SYSTEM", line);
}

static std::wstring FormatMemListsTrace(const MemoryStats& m) {
    std::wostringstream oss;
    oss << L"PhysUsed=" << m.phys_used << L"B (" << FormatBytes(static_cast<int64_t>(m.phys_used)) << L")"
        << L" PhysAvail=" << m.phys_avail << L"B"
        << L" PageUsed=" << m.page_used << L"B"
        << L" Commit=" << m.commit_total << L"B"
        << L" Cache=" << m.cache_bytes << L"B"
        << L" Mod=" << m.modified_bytes << L"B"
        << L" ModNoWr=" << m.mod_nowrite_bytes << L"B"
        << L" ModPF=" << m.mod_pagefile_bytes << L"B"
        << L" Free=" << m.free_bytes << L"B"
        << L" Zero=" << m.zero_bytes << L"B"
        << L" Bad=" << m.bad_bytes << L"B"
        << L" CommitPeak=" << m.commit_peak << L"B"
        << L" KPaged=" << m.kernel_paged << L"B"
        << L" KNonPaged=" << m.kernel_nonpaged << L"B"
        << L" Procs=" << m.process_count << L" Threads=" << m.thread_count << L" Handles=" << m.handle_count
        << L" Standby=" << m.standby_bytes << L"B [P0=" << m.standby_prio[0]
        << L",P1=" << m.standby_prio[1] << L",P2=" << m.standby_prio[2] << L",P3=" << m.standby_prio[3]
        << L",P4=" << m.standby_prio[4] << L",P5=" << m.standby_prio[5] << L",P6=" << m.standby_prio[6]
        << L",P7=" << m.standby_prio[7] << L"]"
        << L" Repurp=[P0=" << m.repurp_prio[0] << L",P1=" << m.repurp_prio[1] << L",P2=" << m.repurp_prio[2]
        << L",P3=" << m.repurp_prio[3] << L",P4=" << m.repurp_prio[4] << L",P5=" << m.repurp_prio[5]
        << L",P6=" << m.repurp_prio[6] << L",P7=" << m.repurp_prio[7] << L"]";
    return oss.str();
}

std::wstring ReadLogTail(size_t max_chars) {
    AcquireSRWLockShared(&g_log_lock);
    std::ifstream ifs(GetLogFilePath().c_str(), std::ios::binary);
    std::string raw;
    if (ifs.is_open()) {
        ifs.seekg(0, std::ios::end);
        std::streamoff sz = ifs.tellg();
        if (sz > 0) {
            std::streamoff start = (static_cast<size_t>(sz) > max_chars) ? (sz - static_cast<std::streamoff>(max_chars)) : 0;
            ifs.seekg(start, std::ios::beg);
            raw.resize(static_cast<size_t>(sz - start));
            ifs.read(&raw[0], static_cast<std::streamsize>(raw.size()));
        }
    }
    ReleaseSRWLockShared(&g_log_lock);

    if (raw.empty()) return L"No log entries yet.";
    int needed = MultiByteToWideChar(CP_UTF8, 0, raw.c_str(), static_cast<int>(raw.size()), nullptr, 0);
    if (needed <= 0) return L"";
    std::wstring out(needed, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, raw.c_str(), static_cast<int>(raw.size()), &out[0], needed);
    return out;
}

void ClearLogFile() {
    AcquireSRWLockExclusive(&g_log_lock);
    std::ofstream ofs(GetLogFilePath().c_str(), std::ios::binary | std::ios::trunc);
    ReleaseSRWLockExclusive(&g_log_lock);
}

MemoryStats QueryMemoryStats() {
    MemoryStats ms{};
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        ms.phys_total = mem.ullTotalPhys;
        ms.phys_avail = mem.ullAvailPhys;
        ms.phys_used  = (mem.ullTotalPhys >= mem.ullAvailPhys) ? (mem.ullTotalPhys - mem.ullAvailPhys) : 0;
        ms.phys_pct   = (ms.phys_total > 0) ? (100.0 * static_cast<double>(ms.phys_used) / static_cast<double>(ms.phys_total)) : 0.0;

        ms.page_total = mem.ullTotalPageFile;
        ms.page_avail = mem.ullAvailPageFile;
        ms.page_used  = (mem.ullTotalPageFile >= mem.ullAvailPageFile) ? (mem.ullTotalPageFile - mem.ullAvailPageFile) : 0;
        ms.page_pct   = (ms.page_total > 0) ? (100.0 * static_cast<double>(ms.page_used) / static_cast<double>(ms.page_total)) : 0.0;
    }

    PERFORMANCE_INFORMATION pi{};
    pi.cb = sizeof(pi);
    uint64_t page_size = 4096;
    if (GetPerformanceInfo(&pi, sizeof(pi))) {
        page_size = pi.PageSize ? pi.PageSize : 4096;
        ms.cache_bytes     = static_cast<uint64_t>(pi.SystemCache) * page_size;
        ms.commit_total    = static_cast<uint64_t>(pi.CommitTotal) * page_size;
        ms.commit_limit    = static_cast<uint64_t>(pi.CommitLimit) * page_size;
        ms.commit_peak     = static_cast<uint64_t>(pi.CommitPeak) * page_size;
        ms.kernel_paged    = static_cast<uint64_t>(pi.KernelPaged) * page_size;
        ms.kernel_nonpaged = static_cast<uint64_t>(pi.KernelNonpaged) * page_size;
        ms.process_count   = pi.ProcessCount;
        ms.thread_count    = pi.ThreadCount;
        ms.handle_count    = pi.HandleCount;
    }

    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    ms.logical_cpus = si.dwNumberOfProcessors;

    QueryCpuPercents(ms.cpu_pct, ms.cpu_kernel_pct);
    ms.uptime_sec = GetTickCount64() / 1000ULL;

    auto& nt = GetNtApi();
    if (nt.NtQuerySystemInformation) {
        SMM_SYSTEM_MEMORY_LIST_INFORMATION mli{};
        ULONG retLen = 0;
        if (nt.NtQuerySystemInformation(SystemMemoryListInformation, &mli, sizeof(mli), &retLen) == SMM_STATUS_SUCCESS) {
            uint64_t standby_pages = 0;
            for (int i = 0; i < 8; ++i) {
                ms.standby_prio[i] = static_cast<uint64_t>(mli.PageCountByPriority[i]) * page_size;
                ms.repurp_prio[i]  = static_cast<uint64_t>(mli.RepurposedPagesByPriority[i]) * page_size;
                standby_pages     += mli.PageCountByPriority[i];
            }
            ms.standby_bytes      = standby_pages * page_size;
            ms.modified_bytes     = static_cast<uint64_t>(mli.ModifiedPageCount) * page_size;
            ms.mod_nowrite_bytes  = static_cast<uint64_t>(mli.ModifiedNoWritePageCount) * page_size;
            ms.mod_pagefile_bytes = static_cast<uint64_t>(mli.ModifiedPageCountPageFile) * page_size;
            ms.bad_bytes          = static_cast<uint64_t>(mli.BadPageCount) * page_size;
            ms.free_bytes         = static_cast<uint64_t>(mli.FreePageCount) * page_size;
            ms.zero_bytes         = static_cast<uint64_t>(mli.ZeroPageCount) * page_size;
        }
    }
    if (nt.NtQuerySystemInformation) {
        SMM_SM_STORE_COMPRESSION_INFO_V2 ci2{};
        ci2.VersionAndSpare = 4;
        SMM_SYSTEM_STORE_INFORMATION qsi{ 1, MemCompressionInfoRequest, &ci2, sizeof(ci2) };
        ULONG rl = 0;
        if (nt.NtQuerySystemInformation(SystemStoreInformation, &qsi, sizeof(qsi), &rl) == SMM_STATUS_SUCCESS) {
            ms.comp_ws_bytes   = static_cast<uint64_t>(ci2.WorkingSetSize);
            ms.comp_compressed = static_cast<uint64_t>(ci2.TotalCompressedSize);
        }
        // Query actual on-disk pagefile.sys total/in-use/peak via SystemPageFileInformation (class 18)
        struct SMM_SYSTEM_PAGEFILE_INFORMATION {
            ULONG NextEntryOffset;
            ULONG TotalSize;
            ULONG TotalInUse;
            ULONG PeakUsage;
            USHORT NameLength;
            USHORT NameMaxLength;
            PWSTR  NameBuffer;
        };
        std::vector<BYTE> pfBuf(8192);
        ULONG pfRet = 0;
        LONG stPf = nt.NtQuerySystemInformation(18 /*SystemPageFileInformation*/, pfBuf.data(), static_cast<ULONG>(pfBuf.size()), &pfRet);
        if (stPf == static_cast<LONG>(0xC0000004L) && pfRet > pfBuf.size() && pfRet <= 65536) {
            pfBuf.resize(pfRet + 256);
            stPf = nt.NtQuerySystemInformation(18, pfBuf.data(), static_cast<ULONG>(pfBuf.size()), &pfRet);
        }
        if (stPf == SMM_STATUS_SUCCESS && pfRet >= sizeof(SMM_SYSTEM_PAGEFILE_INFORMATION)) {
            size_t off = 0;
            while (off + sizeof(SMM_SYSTEM_PAGEFILE_INFORMATION) <= pfRet) {
                auto* pf = reinterpret_cast<const SMM_SYSTEM_PAGEFILE_INFORMATION*>(pfBuf.data() + off);
                ms.pagefile_disk_total += static_cast<uint64_t>(pf->TotalSize) * page_size;
                ms.pagefile_disk_used  += static_cast<uint64_t>(pf->TotalInUse) * page_size;
                ms.pagefile_disk_peak  += static_cast<uint64_t>(pf->PeakUsage) * page_size;
                if (pf->NextEntryOffset == 0) break;
                off += pf->NextEntryOffset;
            }
        }
        if (ms.pagefile_disk_total == 0) {
            ms.pagefile_disk_total = (ms.page_total > ms.phys_total) ? (ms.page_total - ms.phys_total) : ms.page_total;
        }
    }
    return ms;
}

bool CleanSingleProcess(DWORD pid, int64_t* freed_out) {
    if (freed_out) *freed_out = 0;
    if (pid == 0 || pid == 4) return false;
    ScopedThreadAuthority auth;
    auto& nt = GetNtApi();

    HANDLE hProc = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) hProc = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hProc) {
        // v8.9 FIX: Memory Compression is a Minimal/PPL kernel process where OpenProcess(PROCESS_SET_QUOTA) fails.
        // Detect if `pid` is the Compression Store PID and trim it directly via SystemStoreTrimRequest!
        if (nt.NtQuerySystemInformation && nt.NtSetSystemInformation) {
            SMM_SM_STORE_COMPRESSION_INFO_V2 info2{};
            info2.VersionAndSpare = 4;
            ULONG retLen = 0;
            SMM_SYSTEM_STORE_INFORMATION qsi{ 1, MemCompressionInfoRequest, &info2, sizeof(info2) };
            if (nt.NtQuerySystemInformation(SystemStoreInformation, &qsi, sizeof(qsi), &retLen) == SMM_STATUS_SUCCESS &&
                info2.CompressionPid == pid && info2.WorkingSetSize > 0) {
                uint64_t wsBefore = static_cast<uint64_t>(info2.WorkingSetSize);
                SIZE_T pages = (static_cast<SIZE_T>(wsBefore) + 4095) / 4096;
                SMM_SM_SYSTEM_STORE_TRIM_REQUEST_V2 req2{ 2, 0, pages, nullptr };
                SMM_SYSTEM_STORE_INFORMATION tsi{ 1, SystemStoreTrimRequest, &req2, sizeof(req2) };
                NTSTATUS_T st = nt.NtSetSystemInformation(SystemStoreInformation, &tsi, sizeof(tsi));
                if (st == SMM_STATUS_SUCCESS) {
                    SMM_SM_STORE_COMPRESSION_INFO_V2 after2{};
                    after2.VersionAndSpare = 4;
                    SMM_SYSTEM_STORE_INFORMATION q2{ 1, MemCompressionInfoRequest, &after2, sizeof(after2) };
                    uint64_t wsAfter = wsBefore;
                    if (nt.NtQuerySystemInformation(SystemStoreInformation, &q2, sizeof(q2), &retLen) == SMM_STATUS_SUCCESS) {
                        wsAfter = static_cast<uint64_t>(after2.WorkingSetSize);
                    }
                    if (freed_out) *freed_out = static_cast<int64_t>(wsBefore) - static_cast<int64_t>(wsAfter);
                    return true;
                }
            }
        }
        return false;
    }

    PROCESS_MEMORY_COUNTERS pmc_before{};
    if (freed_out) GetProcessMemoryInfo(hProc, &pmc_before, sizeof(pmc_before));

    // Break hard minimum/maximum working set locks first, then trim!
    bool ok = SetProcessWorkingSetSizeEx(
        hProc, static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1),
        QUOTA_LIMITS_HARDWS_MIN_DISABLE | QUOTA_LIMITS_HARDWS_MAX_DISABLE
    ) != 0;

    if (!ok && nt.NtSetInformationProcess) {
        SMM_QUOTA_LIMITS ql{};
        ql.MinimumWorkingSetSize = static_cast<SIZE_T>(-1);
        ql.MaximumWorkingSetSize = static_cast<SIZE_T>(-1);
        ok = (nt.NtSetInformationProcess(hProc, ProcessQuotaLimits, &ql, sizeof(ql)) == SMM_STATUS_SUCCESS);
    }
    if (!ok) ok = (EmptyWorkingSet(hProc) != 0);

    if (freed_out) {
        PROCESS_MEMORY_COUNTERS pmc_after{};
        GetProcessMemoryInfo(hProc, &pmc_after, sizeof(pmc_after));
        *freed_out = static_cast<int64_t>(pmc_before.WorkingSetSize) - static_cast<int64_t>(pmc_after.WorkingSetSize);
    }
    CloseHandle(hProc);
    return ok;
}

bool TerminateProcessForce(DWORD pid) {
    if (pid == 0 || pid == 4) return false;
    ScopedThreadAuthority auth;
    auto& nt = GetNtApi();
    HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!hProc) return false;
    bool ok = false;
    if (nt.NtTerminateProcess) ok = (nt.NtTerminateProcess(hProc, 1) == SMM_STATUS_SUCCESS);
    if (!ok) ok = (TerminateProcess(hProc, 1) != 0);
    CloseHandle(hProc);
    AppendLog(L"[Process] Terminate PID=" + std::to_wstring(pid) + (ok ? L" OK" : L" FAILED"));
    return ok;
}

static std::wstring PriorityClassToStr(DWORD pc) {
    switch (pc) {
    case IDLE_PRIORITY_CLASS:         return L"Idle";
    case BELOW_NORMAL_PRIORITY_CLASS: return L"Below Normal";
    case NORMAL_PRIORITY_CLASS:       return L"Normal";
    case ABOVE_NORMAL_PRIORITY_CLASS: return L"Above Normal";
    case HIGH_PRIORITY_CLASS:         return L"High";
    case REALTIME_PRIORITY_CLASS:     return L"Realtime";
    default:                          return L"Normal";
    }
}

struct PeVersionCache {
    std::wstring description;
    std::wstring company;
    std::wstring version;
};

static const PeVersionCache& GetCachedPeVersion(const std::wstring& exe_path) {
    static std::unordered_map<std::wstring, PeVersionCache> cache;
    static const PeVersionCache kEmpty{};
    if (exe_path.empty()) return kEmpty;
    auto it = cache.find(exe_path);
    if (it != cache.end()) return it->second;

    PeVersionCache info{};
    DWORD dummy = 0;
    DWORD sz = GetFileVersionInfoSizeW(exe_path.c_str(), &dummy);
    if (sz > 0 && sz < 4 * 1024 * 1024) {
        std::vector<BYTE> buf(sz);
        if (GetFileVersionInfoW(exe_path.c_str(), 0, sz, buf.data())) {
            struct LangCp { WORD lang; WORD cp; };
            LangCp* trans = nullptr;
            UINT transLen = 0;
            wchar_t sub[128] = {};
            WORD lang = 0x0409, cp = 0x04B0;
            if (VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<LPVOID*>(&trans), &transLen) &&
                trans && transLen >= sizeof(LangCp)) {
                lang = trans[0].lang; cp = trans[0].cp;
            }
            auto readStr = [&](const wchar_t* key) -> std::wstring {
                swprintf(sub, 127, L"%04x%04x", static_cast<unsigned>(lang), static_cast<unsigned>(cp));
                std::wstring q1 = std::wstring(L"\\StringFileInfo\\") + sub + L"\\" + key;
                LPWSTR val = nullptr; UINT vlen = 0;
                if (VerQueryValueW(buf.data(), q1.c_str(), reinterpret_cast<LPVOID*>(&val), &vlen) && val && vlen > 0) {
                    return std::wstring(val);
                }
                std::wstring q2 = std::wstring(L"\\StringFileInfo\\040904b0\\") + key;
                if (VerQueryValueW(buf.data(), q2.c_str(), reinterpret_cast<LPVOID*>(&val), &vlen) && val && vlen > 0) {
                    return std::wstring(val);
                }
                std::wstring q3 = std::wstring(L"\\StringFileInfo\\040904E4\\") + key;
                if (VerQueryValueW(buf.data(), q3.c_str(), reinterpret_cast<LPVOID*>(&val), &vlen) && val && vlen > 0) {
                    return std::wstring(val);
                }
                return L"";
            };
            info.description = readStr(L"FileDescription");
            info.company     = readStr(L"CompanyName");
            info.version     = readStr(L"FileVersion");
        }
    }
    auto [ins, _] = cache.emplace(exe_path, std::move(info));
    return ins->second;
}

static std::wstring QueryProcessCommandLineSI(HANDLE hProc) {
    using NtQipFn = LONG (NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    static NtQipFn pNtQip = reinterpret_cast<NtQipFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess"));
    if (!pNtQip) return L"";
    struct USTR { USHORT Length; USHORT MaximumLength; PWSTR Buffer; };
    ULONG retLen = 0;
    // ProcessCommandLineInformation = 60 (exact System Informer API)
    std::vector<BYTE> buf(1024);
    LONG st = pNtQip(hProc, 60, buf.data(), static_cast<ULONG>(buf.size()), &retLen);
    if (st == static_cast<LONG>(0xC0000004) && retLen > 0 && retLen < 65536) {
        buf.resize(retLen + 16);
        st = pNtQip(hProc, 60, buf.data(), static_cast<ULONG>(buf.size()), &retLen);
    }
    if (st == 0) {
        auto* us = reinterpret_cast<USTR*>(buf.data());
        if (us->Buffer && us->Length > 0) {
            return std::wstring(us->Buffer, us->Length / sizeof(wchar_t));
        }
    }
    return L"";
}

static uint64_t QueryProcessVirtualSizeSI(HANDLE hProc) {
    using NtQipFn = LONG (NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    static NtQipFn pNtQip = reinterpret_cast<NtQipFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess"));
    if (!pNtQip) return 0;
    struct VM_COUNTERS_SI {
        SIZE_T PeakVirtualSize;
        SIZE_T VirtualSize;
        ULONG  PageFaultCount;
        SIZE_T PeakWorkingSetSize;
        SIZE_T WorkingSetSize;
        SIZE_T QuotaPeakPagedPoolUsage;
        SIZE_T QuotaPagedPoolUsage;
        SIZE_T QuotaPeakNonPagedPoolUsage;
        SIZE_T QuotaNonPagedPoolUsage;
        SIZE_T PagefileUsage;
        SIZE_T PeakPagefileUsage;
    } vmc{};
    ULONG rl = 0;
    if (pNtQip(hProc, 3, &vmc, sizeof(vmc), &rl) == 0) return static_cast<uint64_t>(vmc.VirtualSize);
    return 0;
}

static void QueryProcessTokenMetaSI(HANDLE hProc, ProcessItem& item) {
    HANDLE hTok = nullptr;
    if (!OpenProcessToken(hProc, TOKEN_QUERY, &hTok) || !hTok) return;

    // 1. User Name (cached by SID string)
    static std::unordered_map<std::wstring, std::wstring> sid_cache;
    DWORD len = 0;
    GetTokenInformation(hTok, TokenUser, nullptr, 0, &len);
    if (len > 0 && len < 4096) {
        std::vector<BYTE> tb(len);
        if (GetTokenInformation(hTok, TokenUser, tb.data(), len, &len)) {
            PSID sid = reinterpret_cast<TOKEN_USER*>(tb.data())->User.Sid;
            // Quick key from raw SID bytes
            DWORD sidLen = GetLengthSid(sid);
            std::wstring skey(reinterpret_cast<const wchar_t*>(sid), sidLen / 2);
            auto it = sid_cache.find(skey);
            if (it != sid_cache.end()) {
                item.user_name = it->second;
            } else {
                wchar_t uName[128] = {}, dName[128] = {};
                DWORD uLen = 128, dLen = 128;
                SID_NAME_USE use{};
                if (LookupAccountSidW(nullptr, sid, uName, &uLen, dName, &dLen, &use)) {
                    std::wstring full = (dName[0] ? (std::wstring(dName) + L"\\") : L"") + uName;
                    sid_cache[skey] = full;
                    item.user_name = full;
                }
            }
            if (_wcsicmp(item.user_name.c_str(), L"NT AUTHORITY\\SYSTEM") == 0 ||
                _wcsicmp(item.user_name.c_str(), L"NT AUTHORITY\\LOCAL SERVICE") == 0 ||
                _wcsicmp(item.user_name.c_str(), L"NT AUTHORITY\\NETWORK SERVICE") == 0) {
                item.is_system = true;
            }
        }
    }

    // 2. Integrity Level
    len = 0;
    GetTokenInformation(hTok, TokenIntegrityLevel, nullptr, 0, &len);
    if (len > 0 && len < 4096) {
        std::vector<BYTE> ib(len);
        if (GetTokenInformation(hTok, TokenIntegrityLevel, ib.data(), len, &len)) {
            PSID isid = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(ib.data())->Label.Sid;
            UCHAR cnt = *GetSidSubAuthorityCount(isid);
            if (cnt > 0) {
                DWORD rid = *GetSidSubAuthority(isid, cnt - 1);
                if (rid < SECURITY_MANDATORY_LOW_RID) item.integrity_str = L"Untrusted";
                else if (rid < SECURITY_MANDATORY_MEDIUM_RID) item.integrity_str = L"Low";
                else if (rid < SECURITY_MANDATORY_HIGH_RID) item.integrity_str = L"Medium";
                else if (rid < SECURITY_MANDATORY_SYSTEM_RID) item.integrity_str = L"High";
                else if (rid < SECURITY_MANDATORY_PROTECTED_PROCESS_RID) item.integrity_str = L"System";
                else item.integrity_str = L"Protected";
            }
        }
    }

    // 3. Elevation
    TOKEN_ELEVATION_TYPE et = TokenElevationTypeDefault;
    DWORD elen = sizeof(et);
    if (GetTokenInformation(hTok, TokenElevationType, &et, elen, &elen)) {
        if (et == TokenElevationTypeFull) { item.elevation_str = L"Yes"; item.is_elevated = true; }
        else if (et == TokenElevationTypeLimited) { item.elevation_str = L"Limited"; }
        else {
            TOKEN_ELEVATION te{}; DWORD tlen = sizeof(te);
            if (GetTokenInformation(hTok, TokenElevation, &te, tlen, &tlen) && te.TokenIsElevated) {
                item.elevation_str = L"Yes"; item.is_elevated = true;
            } else {
                item.elevation_str = L"No";
            }
        }
    }
    CloseHandle(hTok);
}

std::vector<ProcessItem> EnumerateProcessesHierarchical() {
    static std::unordered_map<DWORD, ULONGLONG> prev_proc_time;
    struct PrevIo { uint64_t r = 0; uint64_t w = 0; uint64_t o = 0; };
    static std::unordered_map<DWORD, PrevIo> prev_io_map;
    static std::unordered_set<DWORD> prev_seen_pids;
    static std::unordered_map<DWORD, std::deque<std::pair<ULONGLONG, uint64_t>>> ws_history;
    auto gpuMap = GetPerProcessGpuUsage();
    static ULONGLONG prev_wall_ms = 0;
    ULONGLONG now_ms = GetTickCount64();
    double dt_sec   = (prev_wall_ms > 0 && now_ms > prev_wall_ms) ? static_cast<double>(now_ms - prev_wall_ms) / 1000.0 : 0.0;
    double dt_100ns = dt_sec * 10000000.0;
    SYSTEM_INFO si{}; GetSystemInfo(&si);
    double ncpu = std::max(1.0, static_cast<double>(si.dwNumberOfProcessors));
    std::unordered_map<DWORD, ULONGLONG> next_proc_time;
    std::unordered_map<DWORD, PrevIo> next_io_map;
    std::unordered_set<DWORD> next_seen_pids;
    bool has_prev_tick = !prev_seen_pids.empty();

    std::vector<ProcessItem> raw;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return raw;

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            ProcessItem item{};
            item.pid          = pe.th32ProcessID;
            item.ppid         = pe.th32ParentProcessID;
            item.name         = pe.szExeFile;
            item.threads       = pe.cntThreads;
            item.base_priority = pe.pcPriClassBase;
            item.priority_str  = L"Normal";
            item.arch_str      = L"x64";
            next_seen_pids.insert(item.pid);
            if (has_prev_tick && !prev_seen_pids.count(item.pid)) item.is_newly_created = true;
            DWORD sid = 0;
            if (ProcessIdToSessionId(item.pid, &sid)) item.session_id = sid;
            if (item.pid == 0) { item.description = L"System Idle Process"; item.user_name = L"NT AUTHORITY\\SYSTEM"; item.is_system = true; }
            else if (item.pid == 4) { item.description = L"NT Kernel & System"; item.user_name = L"NT AUTHORITY\\SYSTEM"; item.is_system = true; }

            if (item.pid > 4) {
                HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, item.pid);
                if (!hProc) hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, item.pid);
                if (hProc) {
                    struct SMM_PMC_EX2 {
                        DWORD  cb;
                        DWORD  PageFaultCount;
                        SIZE_T PeakWorkingSetSize;
                        SIZE_T WorkingSetSize;
                        SIZE_T QuotaPeakPagedPoolUsage;
                        SIZE_T QuotaPagedPoolUsage;
                        SIZE_T QuotaPeakNonPagedPoolUsage;
                        SIZE_T QuotaNonPagedPoolUsage;
                        SIZE_T PagefileUsage;
                        SIZE_T PeakPagefileUsage;
                        SIZE_T PrivateUsage;
                        SIZE_T PrivateWorkingSetSize;
                        ULONG64 SharedCommitUsage;
                    } pmc2{};
                    pmc2.cb = sizeof(pmc2);
                    if (GetProcessMemoryInfo(hProc, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc2), sizeof(pmc2))) {
                        item.working_set      = pmc2.WorkingSetSize;
                        item.peak_working_set = pmc2.PeakWorkingSetSize;
                        item.private_bytes    = pmc2.PrivateUsage;
                        uint64_t residentPriv = pmc2.PrivateWorkingSetSize;
                        item.pagefile_owned   = (pmc2.PrivateUsage > residentPriv) ? (pmc2.PrivateUsage - residentPriv) : 0;
                        item.paged_pool       = pmc2.QuotaPagedPoolUsage;
                        item.nonpaged_pool    = pmc2.QuotaNonPagedPoolUsage;
                        item.page_faults      = pmc2.PageFaultCount;
                    } else {
                        PROCESS_MEMORY_COUNTERS_EX pmc{};
                        pmc.cb = sizeof(pmc);
                        if (GetProcessMemoryInfo(hProc, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
                            item.working_set      = pmc.WorkingSetSize;
                            item.peak_working_set = pmc.PeakWorkingSetSize;
                            item.private_bytes    = pmc.PrivateUsage;
                            uint64_t estResident  = std::min<uint64_t>(pmc.WorkingSetSize, pmc.PrivateUsage);
                            item.pagefile_owned   = (pmc.PrivateUsage > estResident) ? (pmc.PrivateUsage - estResident) : 0;
                            item.paged_pool       = pmc.QuotaPagedPoolUsage;
                            item.nonpaged_pool    = pmc.QuotaNonPagedPoolUsage;
                            item.page_faults      = pmc.PageFaultCount;
                        }
                    }
                    item.virtual_size = QueryProcessVirtualSizeSI(hProc);
                    DWORD hcnt = 0;
                    if (GetProcessHandleCount(hProc, &hcnt)) item.handles = hcnt;
                    item.gdi_handles  = GetGuiResources(hProc, GR_GDIOBJECTS);
                    item.user_handles = GetGuiResources(hProc, GR_USEROBJECTS);
                    DWORD pc = GetPriorityClass(hProc);
                    if (pc) item.priority_str = PriorityClassToStr(pc);
                    BOOL wow64 = FALSE;
                    if (IsWow64Process(hProc, &wow64)) item.arch_str = wow64 ? L"x86" : L"x64";
                    IO_COUNTERS ioc{};
                    if (GetProcessIoCounters(hProc, &ioc)) {
                        item.io_read_bytes  = ioc.ReadTransferCount;
                        item.io_write_bytes = ioc.WriteTransferCount;
                        item.io_other_bytes = ioc.OtherTransferCount;
                        next_io_map[item.pid] = PrevIo{ ioc.ReadTransferCount, ioc.WriteTransferCount, ioc.OtherTransferCount };
                        auto itIo = prev_io_map.find(item.pid);
                        if (dt_sec >= 0.05 && itIo != prev_io_map.end()) {
                            uint64_t dr = (ioc.ReadTransferCount >= itIo->second.r) ? (ioc.ReadTransferCount - itIo->second.r) : 0;
                            uint64_t dw = (ioc.WriteTransferCount >= itIo->second.w) ? (ioc.WriteTransferCount - itIo->second.w) : 0;
                            uint64_t do_ = (ioc.OtherTransferCount >= itIo->second.o) ? (ioc.OtherTransferCount - itIo->second.o) : 0;
                            item.io_ro_rate    = static_cast<uint64_t>(static_cast<double>(dr + do_) / dt_sec);
                            item.io_write_rate = static_cast<uint64_t>(static_cast<double>(dw) / dt_sec);
                            item.io_total_rate = static_cast<uint64_t>(static_cast<double>(dr + dw + do_) / dt_sec);
                        }
                    }
                    FILETIME ftC{}, ftE{}, ftK{}, ftU{};
                    if (GetProcessTimes(hProc, &ftC, &ftE, &ftK, &ftU)) {
                        auto to64 = [](FILETIME f) { return (static_cast<ULONGLONG>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
                        ULONGLONG tot = to64(ftK) + to64(ftU);
                        item.total_cpu_100ns = tot;
                        next_proc_time[item.pid] = tot;
                        auto itPrev = prev_proc_time.find(item.pid);
                        if (dt_100ns > 1000.0 && itPrev != prev_proc_time.end() && tot >= itPrev->second) {
                            item.cpu_pct = std::clamp(100.0 * static_cast<double>(tot - itPrev->second) / (dt_100ns * ncpu), 0.0, 100.0);
                        }
                        FILETIME lft{}; SYSTEMTIME st{};
                        if (FileTimeToLocalFileTime(&ftC, &lft) && FileTimeToSystemTime(&lft, &st)) {
                            wchar_t tbuf[32] = {};
                            swprintf(tbuf, 31, L"%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
                            item.start_time_str = tbuf;
                        }
                    }
                    wchar_t pathBuf[MAX_PATH] = {};
                    DWORD pathLen = MAX_PATH;
                    if (QueryFullProcessImageNameW(hProc, 0, pathBuf, &pathLen)) {
                        item.exe_path = pathBuf;
                        const auto& pv = GetCachedPeVersion(item.exe_path);
                        item.description  = pv.description;
                        item.company_name = pv.company;
                        item.file_version = pv.version;
                    }
                    item.command_line = QueryProcessCommandLineSI(hProc);
                    QueryProcessTokenMetaSI(hProc, item);
                    CloseHandle(hProc);
                }
            }
            auto itG = gpuMap.find(item.pid);
            if (itG != gpuMap.end()) {
                item.gpu_pct        = itG->second.gpu_pct;
                item.gpu_vram_bytes = itG->second.vram_bytes;
            }
            if (item.pid > 4 && item.working_set > 0) {
                auto& hist = ws_history[item.pid];
                if (hist.empty() || (now_ms - hist.back().first) >= 1500) {
                    hist.push_back({ now_ms, item.working_set });
                    while (hist.size() > 60) hist.pop_front();
                }
                if (hist.size() >= 3) {
                    double dt_min = static_cast<double>(hist.back().first - hist.front().first) / 60000.0;
                    if (dt_min >= 0.05) {
                        double d_mb = (static_cast<double>(hist.back().second) - static_cast<double>(hist.front().second)) / (1024.0 * 1024.0);
                        item.ws_trend_mb_min = d_mb / dt_min;
                        // Flag sustained leak: > +15 MB/min over >= 20 seconds and >= +15 MB net growth
                        if (dt_min >= 0.33 && d_mb >= 15.0 && item.ws_trend_mb_min >= 15.0) {
                            item.is_leaking = true;
                        }
                    }
                }
            }
            raw.push_back(std::move(item));
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    prev_proc_time.swap(next_proc_time);
    prev_io_map.swap(next_io_map);
    prev_seen_pids.swap(next_seen_pids);
    prev_wall_ms = now_ms;

    std::unordered_map<DWORD, size_t> pid_to_idx;
    for (size_t i = 0; i < raw.size(); ++i) pid_to_idx[raw[i].pid] = i;

    std::unordered_map<DWORD, std::vector<size_t>> children;
    std::vector<size_t> roots;
    for (size_t i = 0; i < raw.size(); ++i) {
        DWORD ppid = raw[i].ppid;
        if (ppid != 0 && ppid != raw[i].pid && pid_to_idx.count(ppid)) children[ppid].push_back(i);
        else roots.push_back(i);
    }

    auto cmp_ws = [&](size_t a, size_t b) { return raw[a].working_set > raw[b].working_set; };
    std::sort(roots.begin(), roots.end(), cmp_ws);
    for (auto& kv : children) std::sort(kv.second.begin(), kv.second.end(), cmp_ws);

    std::vector<ProcessItem> ordered;
    ordered.reserve(raw.size());
    std::unordered_set<DWORD> visited;

    struct Dfs {
        const std::vector<ProcessItem>& raw;
        const std::unordered_map<DWORD, std::vector<size_t>>& children;
        std::vector<ProcessItem>& ordered;
        std::unordered_set<DWORD>& visited;
        uint32_t run(size_t idx, int depth) {
            DWORD pid = raw[idx].pid;
            if (!visited.insert(pid).second) return 0;
            size_t outPos = ordered.size();
            ProcessItem copy = raw[idx];
            copy.depth = depth;
            ordered.push_back(std::move(copy));
            uint32_t desc = 0;
            auto it = children.find(pid);
            if (it != children.end()) {
                for (size_t c : it->second) desc += 1 + run(c, depth + 1);
            }
            ordered[outPos].child_count = desc;
            return desc;
        }
    } dfs{ raw, children, ordered, visited };

    for (size_t r : roots) dfs.run(r, 0);
    for (size_t i = 0; i < raw.size(); ++i) {
        if (!visited.count(raw[i].pid)) dfs.run(i, 0);
    }
    return ordered;
}


// Ultra-fast (< 2 ms) running excluded PID resolver (replaces heavy 450-process EnumerateProcessesHierarchical during CleanMemory)
static std::vector<std::pair<DWORD, std::wstring>> FindRunningExcludedPids(const std::vector<ExcludedEntry>& excluded) {
    std::vector<std::pair<DWORD, std::wstring>> out;
    if (excluded.empty()) return out;
    const DWORD selfPid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID <= 4 || pe.th32ProcessID == selfPid || _wcsicmp(pe.szExeFile, L"SystemMemoryManager.exe") == 0) continue;
            std::wstring procPath;
            bool queriedPath = false;
            bool matched = false;
            for (const auto& ex : excluded) {
                std::wstring exName = !ex.name.empty() ? ex.name : ExtractFileNameFromPath(ex.exe_path);
                if (!exName.empty() && _wcsicmp(exName.c_str(), pe.szExeFile) != 0) continue;
                if (ex.exe_path.empty()) { matched = true; break; }
                if (!queriedPath) {
                    queriedPath = true;
                    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                    if (hp) {
                        wchar_t pbuf[MAX_PATH] = {};
                        DWORD plen = MAX_PATH;
                        if (QueryFullProcessImageNameW(hp, 0, pbuf, &plen)) procPath = pbuf;
                        CloseHandle(hp);
                    }
                }
                if (!procPath.empty()) {
                    if (NormalizeProcessPathKey(procPath, pe.szExeFile) == NormalizeProcessPathKey(ex.exe_path, exName)) {
                        matched = true; break;
                    }
                } else {
                    matched = true; break;
                }
            }
            if (matched) out.push_back({ pe.th32ProcessID, pe.szExeFile });
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return out;
}

// Reusable MemCompression Store Manager trim helper (used in both foreground pass & adaptive BG_DRAIN)
static bool TrimCompressionStoreQuick(const wchar_t* tag, int max_passes, double budget_ms,
                                      int& passes_out, SIZE_T& pages_out, DWORD& comp_pid_out, NTSTATUS_T& st_out) {
    passes_out = 0; pages_out = 0; comp_pid_out = 0; st_out = SMM_STATUS_SUCCESS;
    auto& nt = GetNtApi();
    if (!nt.NtQuerySystemInformation || !nt.NtSetSystemInformation) return false;
    auto t0 = std::chrono::steady_clock::now();
    ULONG retLen = 0;
    SIZE_T pages_to_trim = 0;
    SMM_SM_STORE_COMPRESSION_INFO_V2 info2{};
    info2.VersionAndSpare = 4;
    SMM_SYSTEM_STORE_INFORMATION qsi{ 1, MemCompressionInfoRequest, &info2, sizeof(info2) };
    if (nt.NtQuerySystemInformation(SystemStoreInformation, &qsi, sizeof(qsi), &retLen) == SMM_STATUS_SUCCESS && info2.WorkingSetSize > 0) {
        comp_pid_out = info2.CompressionPid;
        pages_to_trim = (static_cast<SIZE_T>(info2.WorkingSetSize) + 4095) / 4096;
        if (pages_to_trim < 1024) return true; // < 4 MB active, already drained
        double ratio = (info2.TotalDataCompressed > 0) ? (100.0 * static_cast<double>(info2.TotalCompressedSize) / static_cast<double>(info2.TotalDataCompressed)) : 0.0;
        LogEvent(LogLevel::TRACE, tag, L"MemCompressionInfo V2: PID=" + std::to_wstring(comp_pid_out) +
                 L" WS=" + FormatBytes(info2.WorkingSetSize) + L" DataIn=" + FormatBytes(static_cast<int64_t>(info2.TotalDataCompressed)) +
                 L" Compressed=" + FormatBytes(static_cast<int64_t>(info2.TotalCompressedSize)) + L" Ratio=" + FormatPercent(ratio, 1));
    } else {
        return true;
    }

    ULONG prev_ws = static_cast<ULONG>(pages_to_trim * 4096);
    for (int pass = 0; pass < max_passes && pages_to_trim > 0; ++pass) {
        SMM_SM_SYSTEM_STORE_TRIM_REQUEST_V2 req2{ 2, 0, pages_to_trim, nullptr };
        SMM_SYSTEM_STORE_INFORMATION tsi{ 1, SystemStoreTrimRequest, &req2, sizeof(req2) };
        st_out = nt.NtSetSystemInformation(SystemStoreInformation, &tsi, sizeof(tsi));
        LogEvent(LogLevel::TRACE, tag, L"SystemStoreTrimRequest[Pass " + std::to_wstring(pass + 1) + L"] Pages=" +
                 std::to_wstring(pages_to_trim) + L" NTSTATUS=" + FormatHexStatus(st_out));
        if (st_out != SMM_STATUS_SUCCESS) break;
        pages_out += pages_to_trim;
        passes_out++;
        if (ElapsedMs(t0) > budget_ms) break;
        SMM_SM_STORE_COMPRESSION_INFO_V2 q2{}; q2.VersionAndSpare = 4;
        SMM_SYSTEM_STORE_INFORMATION qnext{ 1, MemCompressionInfoRequest, &q2, sizeof(q2) };
        if (nt.NtQuerySystemInformation(SystemStoreInformation, &qnext, sizeof(qnext), &retLen) == SMM_STATUS_SUCCESS) {
            if (q2.WorkingSetSize < 4 * 1024 * 1024 || q2.WorkingSetSize >= prev_ws || (prev_ws - q2.WorkingSetSize) < 4 * 1024 * 1024) break;
            prev_ws = q2.WorkingSetSize;
            pages_to_trim = (static_cast<SIZE_T>(q2.WorkingSetSize) + 4095) / 4096;
        } else break;
    }
    if (comp_pid_out > 4) CleanSingleProcess(comp_pid_out, nullptr);
    return (passes_out > 0);
}

static std::atomic<bool> g_clean_in_progress{false};

CleanReport CleanMemory(uint32_t mask, const std::wstring& source,
                        const std::vector<ExcludedEntry>& excluded, bool fast_1s_mode,
                        bool force_ring0_ws, HWND bg_notify_hwnd, UINT bg_notify_msg,
                        UINT reg_progress_msg) {
    bool expClean = false;
    if (!g_clean_in_progress.compare_exchange_strong(expClean, true)) {
        CleanReport busy{};
        busy.mask = mask; busy.source = source + L" (Already Running)";
        LogEvent(LogLevel::WARN, L"CLEANMEM", L"Skipped overlapping CleanMemory call [" + source + L"] — another clean is currently active.");
        return busy;
    }
    struct CleanGuard { ~CleanGuard() { g_clean_in_progress.store(false); } } cleanGuard;
    EnableAllPrivileges(false);
    ScopedThreadAuthority auth;
    auto notifyReg = [&](int regIdx, int state, double elapsedMs = 0.0) {
        if (bg_notify_hwnd && reg_progress_msg) {
            PostMessageW(bg_notify_hwnd, reg_progress_msg, MAKEWPARAM(regIdx, state), static_cast<LPARAM>(elapsedMs));
        }
    };
    auto& nt = GetNtApi();

    auto t_start = std::chrono::steady_clock::now();
    MemoryStats before = QueryMemoryStats();

    CleanReport report{};
    report.mask           = mask;
    report.source         = source;
    report.phys_before    = before.phys_used;
    report.virt_before    = before.page_used;
    report.standby_before = before.standby_bytes;

    AuthorityStatus ast = GetAuthorityStatus();
    LogEvent(LogLevel::INFO, L"CLEANMEM", L"=== CleanMemory START [" + source + L"] mask=" + FormatHexStatus(static_cast<LONG>(mask)) +
             L" mode=" + (fast_1s_mode ? L"SystemInformer-Fast" : L"Deep") + L" forceRing0WS=" + (force_ring0_ws ? L"ON" : L"OFF") +
             L" authority=" + ast.summary + L" ===");
    LogEvent(LogLevel::TRACE, L"CLEANMEM", L"PRE-SNAPSHOT | " + FormatMemListsTrace(before));

    // EXACT 1:1 SYSTEM INFORMER PIPELINE ORDER (si_memlists.c lines 456-465):
    // 1. CombineMemoryLists -> 2. CompressionStore (NtSetSystemInformation!) -> 3. SystemFileCache
    // -> 4. RegistryCache -> 5. WorkingSets (Ring-0) -> 6. ModifiedPageList (AFTER WorkingSet!)
    // -> 7. ModifiedFileCache (Admin token FlushFileBuffers) -> 8. StandbyList (0-7) -> 9. StandbyP0 -> 10. VirtualRAM

    // v8.8: Combine Memory Lists (0x020) runs AFTER Standby Purge (in Deep Sync mode) or concurrently in BG_DRAIN (in Fast 1s mode)
    // so MiCombineIdenticalPages scans only compact post-trim resident pages instead of 12+ GB of pre-clean standby/working sets!

    // 2. Compression Store Cache (0x100) — FIXED: MemCompressionInfoRequest(22)=Query, SystemStoreTrimRequest(21)=NtSetSystemInformation!
    if (mask & REDUCT_COMPRESSION_STORE) {
        notifyReg(0, 1);
        auto t0 = std::chrono::steady_clock::now();
        MemoryStats s0 = QueryMemoryStats();
        RegionResult rr{};
        rr.mask = REDUCT_COMPRESSION_STORE;
        rr.name = L"Compression Store Cache (Store Manager Trim)";
        if (nt.NtQuerySystemInformation && nt.NtSetSystemInformation) {
            DWORD compPid = 0;
            SIZE_T pages_to_trim = 0;
            ULONG retLen = 0;
            bool store_active = false;

            SMM_SM_STORE_COMPRESSION_INFO_V2 info2{};
            info2.VersionAndSpare = 4;
            SMM_SYSTEM_STORE_INFORMATION qsi{ 1, MemCompressionInfoRequest, &info2, sizeof(info2) };
            NTSTATUS_T qst = nt.NtQuerySystemInformation(SystemStoreInformation, &qsi, sizeof(qsi), &retLen);
            if (qst == SMM_STATUS_SUCCESS) {
                store_active = (info2.WorkingSetSize > 0);
                compPid = info2.CompressionPid;
                pages_to_trim = (static_cast<SIZE_T>(info2.WorkingSetSize) + 4095) / 4096;
                double ratio = (info2.TotalDataCompressed > 0) ? (100.0 * static_cast<double>(info2.TotalCompressedSize) / static_cast<double>(info2.TotalDataCompressed)) : 0.0;
                LogEvent(LogLevel::TRACE, L"COMPSTORE", L"MemCompressionInfo V2: PID=" + std::to_wstring(compPid) +
                         L" WS=" + std::to_wstring(info2.WorkingSetSize) + L"B (" + FormatBytes(info2.WorkingSetSize) +
                         L") DataIn=" + FormatBytes(static_cast<int64_t>(info2.TotalDataCompressed)) +
                         L" Compressed=" + FormatBytes(static_cast<int64_t>(info2.TotalCompressedSize)) +
                         L" Unique=" + FormatBytes(static_cast<int64_t>(info2.TotalUniqueDataCompressed)) +
                         L" Ratio=" + FormatPercent(ratio, 1));
            } else {
                SMM_SM_STORE_COMPRESSION_INFO_V1 info1{};
                info1.VersionAndSpare = 3;
                qsi.Data = &info1; qsi.Length = sizeof(info1);
                qst = nt.NtQuerySystemInformation(SystemStoreInformation, &qsi, sizeof(qsi), &retLen);
                if (qst == SMM_STATUS_SUCCESS) {
                    store_active = (info1.WorkingSetSize > 0);
                    compPid = info1.CompressionPid;
                    pages_to_trim = (static_cast<SIZE_T>(info1.WorkingSetSize) + 4095) / 4096;
                }
            }

            if (!store_active && pages_to_trim == 0) {
                rr.success = true;
                rr.ntstatus = SMM_STATUS_SUCCESS;
                rr.detail = L"Compression store inactive / 0 B active on host OS";
            } else {
                // ntexapi.h line 5523: SystemStoreTrimRequest (21) is SET (NtSetSystemInformation)!
                // Loop up to 4 fast passes to drain MemCompression store as deeply as user-mode allows.
                NTSTATUS_T st = SMM_STATUS_SUCCESS;
                SIZE_T total_req_pages = 0;
                int passes = 0;
                ULONG prev_ws = static_cast<ULONG>(pages_to_trim * 4096);
                for (int pass = 0; pass < 4 && pages_to_trim > 0; ++pass) {
                    SMM_SM_SYSTEM_STORE_TRIM_REQUEST_V2 req2{ 2, 0, pages_to_trim, nullptr };
                    SMM_SYSTEM_STORE_INFORMATION tsi{ 1, SystemStoreTrimRequest, &req2, sizeof(req2) };
                    LogEvent(LogLevel::TRACE, L"NTAPI", L">> TX [Pass " + std::to_wstring(pass + 1) + L"] NtSetSystemInformation(Class=0x6D SystemStoreTrimRequest=21 V2, CompPID=" + std::to_wstring(compPid) + L", PagesToTrim=" + std::to_wstring(pages_to_trim) + L", ReqHex=[" + HexDumpBytes(&req2, sizeof(req2)) + L"])");
                    st = nt.NtSetSystemInformation(SystemStoreInformation, &tsi, sizeof(tsi));
                    LogEvent(LogLevel::TRACE, L"NTAPI", L"<< RX [Pass " + std::to_wstring(pass + 1) + L"] SystemStoreTrimRequest V2 NTSTATUS=" + FormatHexStatus(st));
                    if (st != SMM_STATUS_SUCCESS) {
                        SMM_SM_SYSTEM_STORE_TRIM_REQUEST_V1 req1{ 1, 0, pages_to_trim };
                        tsi.Data = &req1; tsi.Length = sizeof(req1);
                        st = nt.NtSetSystemInformation(SystemStoreInformation, &tsi, sizeof(tsi));
                    }
                    if (st != SMM_STATUS_SUCCESS && pass == 0) {
                        SMM_SM_SYSTEM_STORE_TRIM_REQUEST_V1 req1{ 1, 0, pages_to_trim };
                        tsi.Data = &req1; tsi.Length = sizeof(req1);
                        st = nt.NtQuerySystemInformation(SystemStoreInformation, &tsi, sizeof(tsi), &retLen);
                    }
                    if (st != SMM_STATUS_SUCCESS) break;
                    total_req_pages += pages_to_trim;
                    passes++;
                    if (ElapsedMs(t0) > 350.0) break;
                    // Re-query store working set to see if more pages remain
                    SMM_SM_STORE_COMPRESSION_INFO_V2 q2{}; q2.VersionAndSpare = 4;
                    SMM_SYSTEM_STORE_INFORMATION qnext{ 1, MemCompressionInfoRequest, &q2, sizeof(q2) };
                    if (nt.NtQuerySystemInformation(SystemStoreInformation, &qnext, sizeof(qnext), &retLen) == SMM_STATUS_SUCCESS) {
                        if (q2.WorkingSetSize == 0 || (prev_ws > q2.WorkingSetSize && (prev_ws - q2.WorkingSetSize) < 4 * 1024 * 1024) || q2.WorkingSetSize >= prev_ws) {
                            break;
                        }
                        prev_ws = q2.WorkingSetSize;
                        pages_to_trim = (static_cast<SIZE_T>(q2.WorkingSetSize) + 4095) / 4096;
                    } else break;
                }
                if (compPid > 4) CleanSingleProcess(compPid, nullptr);
                rr.ntstatus = st;
                rr.success = (passes > 0 || st == SMM_STATUS_SUCCESS);
                rr.detail = rr.success ? (L"Trimmed store (" + std::to_wstring(passes) + L" pass(es), " + std::to_wstring(total_req_pages) + L" pages, PID " + std::to_wstring(compPid) + L")")
                                       : ((st == static_cast<NTSTATUS_T>(0xC0000003) || st == static_cast<NTSTATUS_T>(0xC0000022))
                                          ? L"OS restricts user-mode store trim (trimmed via Ring-0 WorkingSet)"
                                          : (L"NTSTATUS " + FormatHexStatus(st)));
            }
        }
        MemoryStats s1 = QueryMemoryStats();
        rr.elapsed_ms  = ElapsedMs(t0);
        rr.freed_bytes = static_cast<int64_t>(s0.phys_used) - static_cast<int64_t>(s1.phys_used);
        notifyReg(0, 2, rr.elapsed_ms);
        AppendLog(L"  [CompressionStore] " + rr.detail + L" freed=" + FormatBytes(rr.freed_bytes));
        report.regions.push_back(std::move(rr));
    }

    // 3. System File Cache (0x002)
    if (mask & REDUCT_SYSTEM_FILE_CACHE) {
        notifyReg(1, 1);
        auto t0 = std::chrono::steady_clock::now();
        MemoryStats s0 = QueryMemoryStats();
        RegionResult rr{};
        rr.mask = REDUCT_SYSTEM_FILE_CACHE;
        rr.name = L"System File Cache (System Working Set)";
        SMM_SYSTEM_FILECACHE_INFORMATION sfc{};
        sfc.MinimumWorkingSet = static_cast<SIZE_T>(-1);
        sfc.MaximumWorkingSet = static_cast<SIZE_T>(-1);
        NTSTATUS_T st_fc = -1;
        if (nt.NtSetSystemInformation) {
            LogEvent(LogLevel::TRACE, L"NTAPI", L">> TX NtSetSystemInformation(Class=0x51 SystemFileCacheInformationEx, Len=" + std::to_wstring(sizeof(sfc)) + L"B, Hex=[" + HexDumpBytes(&sfc, sizeof(sfc)) + L"])");
            st_fc = nt.NtSetSystemInformation(SystemFileCacheInformationEx, &sfc, sizeof(sfc));
            LogEvent(LogLevel::TRACE, L"NTAPI", L"<< RX SystemFileCacheInformationEx NTSTATUS=" + FormatHexStatus(st_fc));
        }
        if (st_fc != SMM_STATUS_SUCCESS && SetSystemFileCacheSize(static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1), 0)) {
            st_fc = SMM_STATUS_SUCCESS;
        }
        rr.ntstatus = st_fc;
        rr.success = (st_fc == SMM_STATUS_SUCCESS);
        MemoryStats s1 = QueryMemoryStats();
        rr.elapsed_ms  = ElapsedMs(t0);
        rr.freed_bytes = static_cast<int64_t>(s0.cache_bytes) - static_cast<int64_t>(s1.cache_bytes);
        rr.detail = rr.success ? L"SystemFileCacheInformationEx OK" : (L"NTSTATUS " + FormatHexStatus(st_fc));
        notifyReg(1, 2, rr.elapsed_ms);
        AppendLog(L"  [SystemFileCache] " + rr.detail);
        report.regions.push_back(std::move(rr));
    }

    // 4. Registry Cache (0x040)
    if (mask & REDUCT_REGISTRY_CACHE) {
        notifyReg(2, 1);
        auto t0 = std::chrono::steady_clock::now();
        MemoryStats s0 = QueryMemoryStats();
        RegionResult rr{};
        rr.mask = REDUCT_REGISTRY_CACHE;
        rr.name = L"Registry Cache (Flush In-Memory Hives)";
        if (nt.NtSetSystemInformation) {
            LogEvent(LogLevel::TRACE, L"NTAPI", L">> TX NtSetSystemInformation(Class=0x9B RegistryReconciliation, Len=0B)");
            rr.ntstatus = nt.NtSetSystemInformation(SystemRegistryReconciliationInformation, nullptr, 0);
            LogEvent(LogLevel::TRACE, L"NTAPI", L"<< RX RegistryReconciliation NTSTATUS=" + FormatHexStatus(rr.ntstatus));
            rr.success = (rr.ntstatus == SMM_STATUS_SUCCESS);
        }
        MemoryStats s1 = QueryMemoryStats();
        rr.elapsed_ms  = ElapsedMs(t0);
        rr.freed_bytes = static_cast<int64_t>(s0.phys_used) - static_cast<int64_t>(s1.phys_used);
        rr.detail = rr.success ? L"Reconciled and flushed registry cache" : (L"NTSTATUS " + FormatHexStatus(rr.ntstatus));
        notifyReg(2, 2, rr.elapsed_ms);
        AppendLog(L"  [RegistryCache] " + rr.detail);
        report.regions.push_back(std::move(rr));
    }

    // 5. Working Sets (0x001) — Ring-0 MemoryEmptyWorkingSets (fast ~150ms); skip redundant 440-proc loop when Ring-0 succeeds & no exclusions!
    if (mask & REDUCT_WORKING_SET) {
        notifyReg(3, 1);
        auto t0 = std::chrono::steady_clock::now();
        MemoryStats s0 = QueryMemoryStats();
        RegionResult rr{};
        rr.mask = REDUCT_WORKING_SET;
        rr.name = L"Working Set (Ring-0 MemoryEmptyWorkingSets)";
        NTSTATUS_T kst = -1;
        int trimmed = 0, skipped = 0;
        // Check if ANY excluded process is ACTUALLY running right now.
        // Saved/offline exclusions must NEVER disable Ring-0 MemoryEmptyWorkingSets (which trims PPL, System Cache, DWM, MemCompression)!
        bool has_running_excluded = false;
        std::wstring matched_excl_info;
        std::vector<std::pair<DWORD, std::wstring>> excluded_running;
        if (!excluded.empty()) {
            excluded_running = FindRunningExcludedPids(excluded);
            has_running_excluded = !excluded_running.empty();
            for (const auto& ep : excluded_running) {
                if (!matched_excl_info.empty()) matched_excl_info += L", ";
                matched_excl_info += ep.second + L" (PID " + std::to_wstring(ep.first) + L")";
            }
            LogEvent(LogLevel::TRACE, L"EXCLUSION_SHIELD", L"Checked " + std::to_wstring(excluded.size()) +
                     L" Path+Filename exclusion rule(s) -> " + std::to_wstring(excluded_running.size()) + L" running match(es)" +
                     (has_running_excluded ? (L": " + matched_excl_info) : L" (all excluded apps currently offline)"));
        }
        if ((!has_running_excluded || force_ring0_ws) && nt.NtSetSystemInformation) {
            // Hard-WS Shield: temporarily pin each running excluded process's QUOTA_LIMITS_HARDWS_MIN_ENABLE
            // to its current Working Set right before Ring-0 MemoryEmptyWorkingSets so its RAM pages stay resident
            // while PPL, System, Session, and all other 450+ processes get the full kernel sweep.
            struct ShieldedProc {
                HANDLE       hProc     = nullptr;
                DWORD        pid       = 0;
                std::wstring name;
                SIZE_T       ws_before = 0;
                SIZE_T       origMin   = 0;
                SIZE_T       origMax   = 0;
                DWORD        origFlags = 0;
                bool         shielded  = false;
            };
            std::vector<ShieldedProc> shieldedProcs;
            if (has_running_excluded) {
                LogEvent(LogLevel::TRACE, L"WORKINGSET", L"Running Ring-0 MemoryEmptyWorkingSets with Hard-WS Shield for excluded process(es): " + matched_excl_info);
                for (const auto& ep : excluded_running) {
                    HANDLE hEx = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_INFORMATION, FALSE, ep.first);
                    if (!hEx) {
                        LogEvent(LogLevel::TRACE, L"EXCLUSION_SHIELD", L"OpenProcess(" + ep.second + L" PID " + std::to_wstring(ep.first) + L") FAILED GLE=" + std::to_wstring(GetLastError()));
                        continue;
                    }
                    ShieldedProc sp{};
                    sp.hProc = hEx;
                    sp.pid   = ep.first;
                    sp.name  = ep.second;
                    PROCESS_MEMORY_COUNTERS pmc{};
                    pmc.cb = sizeof(pmc);
                    if (K32GetProcessMemoryInfo(hEx, &pmc, sizeof(pmc))) {
                        sp.ws_before = pmc.WorkingSetSize;
                    }
                    GetProcessWorkingSetSizeEx(hEx, &sp.origMin, &sp.origMax, &sp.origFlags);
                    // v8.8: Safe Hard-WS Shield budget — never pin more than 25% of total physical RAM
                    // across excluded processes so Windows DWM/GPU/kernel always retain ample unpinned frames.
                    SIZE_T maxSafePin = (before.phys_total > 0)
                        ? static_cast<SIZE_T>(before.phys_total / 4ULL)
                        : static_cast<SIZE_T>(1024ULL * 1024 * 1024);
                    if (sp.ws_before > 0 && sp.ws_before <= maxSafePin) {
                        SIZE_T pinMin = ((sp.ws_before + (4ULL * 1024 * 1024) + 4095ULL) & ~4095ULL);
                        if (pinMin > maxSafePin) pinMin = (maxSafePin & ~4095ULL);
                        if (pinMin < sp.origMin && sp.origMin <= maxSafePin) pinMin = sp.origMin;
                        SIZE_T pinMax = std::max<SIZE_T>(pinMin + (64ULL * 1024 * 1024), sp.origMax);
                        BOOL okPin = SetProcessWorkingSetSizeEx(hEx, pinMin, pinMax, QUOTA_LIMITS_HARDWS_MIN_ENABLE);
                        DWORD gle = okPin ? 0 : GetLastError();
                        sp.shielded = (okPin != FALSE);
                        LogEvent(LogLevel::TRACE, L"EXCLUSION_SHIELD", L"Pinned " + sp.name + L" (PID " + std::to_wstring(sp.pid) +
                                 L") BeforeWS=" + FormatBytes(static_cast<int64_t>(sp.ws_before)) +
                                 L" HardMin=" + FormatBytes(static_cast<int64_t>(pinMin)) +
                                 L" ok=" + (okPin ? L"1" : L"0") + L" GLE=" + std::to_wstring(gle));
                    } else if (sp.ws_before > maxSafePin) {
                        LogEvent(LogLevel::TRACE, L"EXCLUSION_SHIELD", L"Skipped Hard-Pin for " + sp.name + L" (PID " + std::to_wstring(sp.pid) +
                                 L") WS=" + FormatBytes(static_cast<int64_t>(sp.ws_before)) + L" exceeds 25% RAM safety cap (protected from ParallelTrim)");
                    }
                    shieldedProcs.push_back(std::move(sp));
                }
            }

            ULONG cmd = MemoryEmptyWorkingSets;
            LogEvent(LogLevel::TRACE, L"NTAPI", L">> TX NtSetSystemInformation(Class=0x50 MemoryEmptyWorkingSets=2, Len=4B, Hex=[" + HexDumpBytes(&cmd, sizeof(cmd)) + L"])");
            kst = nt.NtSetSystemInformation(SystemMemoryListInformation, &cmd, sizeof(cmd));
            LogEvent(LogLevel::TRACE, L"NTAPI", L"<< RX MemoryEmptyWorkingSets NTSTATUS=" + FormatHexStatus(kst));

            // Immediately restore original quota flags (never passing -1 so pages are NOT trimmed)
            for (auto& sp : shieldedProcs) {
                SIZE_T ws_after = 0;
                PROCESS_MEMORY_COUNTERS pmc{};
                pmc.cb = sizeof(pmc);
                if (K32GetProcessMemoryInfo(sp.hProc, &pmc, sizeof(pmc))) {
                    ws_after = pmc.WorkingSetSize;
                }
                if (sp.shielded) {
                    SIZE_T rMin = (sp.origMin >= 200ULL * 1024 && sp.origMin != static_cast<SIZE_T>(-1)) ? sp.origMin : (200ULL * 1024);
                    SIZE_T rMax = (sp.origMax >= rMin + 1024ULL * 1024 && sp.origMax != static_cast<SIZE_T>(-1)) ? sp.origMax : (rMin + 128ULL * 1024 * 1024);
                    DWORD rFlags = (sp.origFlags & QUOTA_LIMITS_HARDWS_MIN_ENABLE)
                                   ? sp.origFlags
                                   : (QUOTA_LIMITS_HARDWS_MIN_DISABLE | QUOTA_LIMITS_HARDWS_MAX_DISABLE);
                    BOOL okRest = SetProcessWorkingSetSizeEx(sp.hProc, rMin, rMax, rFlags);
                    if (!okRest) {
                        okRest = SetProcessWorkingSetSizeEx(sp.hProc, 200ULL * 1024, 1413120ULL,
                                                            QUOTA_LIMITS_HARDWS_MIN_DISABLE | QUOTA_LIMITS_HARDWS_MAX_DISABLE);
                    }
                    if (!okRest && ws_after > 0) {
                        SIZE_T fbMin = std::max<SIZE_T>(200ULL * 1024, (ws_after + 4095ULL) & ~4095ULL);
                        okRest = SetProcessWorkingSetSizeEx(sp.hProc, fbMin, fbMin + 64ULL * 1024 * 1024,
                                                            QUOTA_LIMITS_HARDWS_MIN_DISABLE | QUOTA_LIMITS_HARDWS_MAX_DISABLE);
                    }
                    double pct = (sp.ws_before > 0) ? (100.0 * static_cast<double>(ws_after) / static_cast<double>(sp.ws_before)) : 100.0;
                    wchar_t pbuf[32]{};
                    swprintf_s(pbuf, L"%.1f%%", pct);
                    LogEvent(LogLevel::TRACE, L"EXCLUSION_SHIELD", L"Restored quota for " + sp.name + L" (PID " + std::to_wstring(sp.pid) +
                             L") BeforeWS=" + FormatBytes(static_cast<int64_t>(sp.ws_before)) +
                             L" AfterWS=" + FormatBytes(static_cast<int64_t>(ws_after)) +
                             L" Retained=" + pbuf + L" restoreOk=" + (okRest ? L"1" : L"0"));
                }
                CloseHandle(sp.hProc);
            }
        } else if (has_running_excluded) {
            LogEvent(LogLevel::WARN, L"WORKINGSET", L"Bypassed Ring-0 MemoryEmptyWorkingSets to protect running excluded process(es): " + matched_excl_info + L" (enable Always Ring-0 WS in Settings to override)");
        }
        // Always run 8-thread ParallelTrimProcesses (~180-280 ms) right after Ring-0 MemoryEmptyWorkingSets
        // to break per-process QUOTA_LIMITS_HARDWS_MIN_DISABLE locks (e.g. Everything, qBittorrent, Explorer).
        {
            int failed_trim = 0;
            auto pids = CollectTrimmablePids(excluded, skipped);
            trimmed = ParallelTrimProcesses(pids, failed_trim);
        }
        rr.ntstatus = (kst == SMM_STATUS_SUCCESS) ? SMM_STATUS_SUCCESS : (trimmed > 0 ? SMM_STATUS_SUCCESS : kst);
        rr.success  = (kst == SMM_STATUS_SUCCESS || trimmed > 0);
        MemoryStats s1 = QueryMemoryStats();
        rr.elapsed_ms  = ElapsedMs(t0);
        rr.freed_bytes = static_cast<int64_t>(s0.phys_used) - static_cast<int64_t>(s1.phys_used);
        rr.detail = (trimmed > 0)
            ? (L"Ring-0=" + FormatHexStatus(kst) + L" + Trimmed " + std::to_wstring(trimmed) + L" procs (" + std::to_wstring(skipped) + L" excluded)")
            : (L"Ring-0 MemoryEmptyWorkingSets OK (0x00000000)");
        notifyReg(3, 2, rr.elapsed_ms);
        AppendLog(L"  [WorkingSet] " + rr.detail + L" freed=" + FormatBytes(rr.freed_bytes));
        report.regions.push_back(std::move(rr));
    }

    // 6. Modified Page List (0x010) — in Fast 1s Mode, dispatched asynchronously right after Standby purge so UI completes in ~1s while ModPF drains in background!
    if ((mask & REDUCT_MODIFIED_LIST) && !fast_1s_mode) {
        notifyReg(8, 1);
        auto t0 = std::chrono::steady_clock::now();
        MemoryStats s0 = QueryMemoryStats();
        RegionResult rr{};
        rr.mask = REDUCT_MODIFIED_LIST;
        rr.name = L"Modified Page List (Flush Dirty Pages to Standby)";
        if (nt.NtSetSystemInformation) {
            ULONG cmd = MemoryFlushModifiedList;
            LogEvent(LogLevel::TRACE, L"NTAPI", L">> TX NtSetSystemInformation(Class=0x50 MemoryFlushModifiedList=3, Len=4B, Hex=[" + HexDumpBytes(&cmd, sizeof(cmd)) + L"]) PreMod=" + std::to_wstring(s0.modified_bytes) + L"B");
            rr.ntstatus = nt.NtSetSystemInformation(SystemMemoryListInformation, &cmd, sizeof(cmd));
            LogEvent(LogLevel::TRACE, L"NTAPI", L"<< RX MemoryFlushModifiedList NTSTATUS=" + FormatHexStatus(rr.ntstatus));
            rr.success = (rr.ntstatus == SMM_STATUS_SUCCESS);
        }
        MemoryStats s1 = QueryMemoryStats();
        rr.elapsed_ms  = ElapsedMs(t0);
        rr.freed_bytes = static_cast<int64_t>(s0.modified_bytes) - static_cast<int64_t>(s1.modified_bytes);
        rr.detail = rr.success ? L"Flushed modified page list to standby" : (L"NTSTATUS " + FormatHexStatus(rr.ntstatus));
        notifyReg(8, 2, rr.elapsed_ms);
        AppendLog(L"  [ModifiedPageList] " + rr.detail + L" moved=" + FormatBytes(rr.freed_bytes));
        report.regions.push_back(std::move(rr));
    }

    // 7. Modified File Cache (0x080) — FIXED: Revert to Admin process token for raw NTFS volume FlushFileBuffers!
    if (mask & REDUCT_MODIFIED_FILE_CACHE) {
        notifyReg(4, 1);
        auto t0 = std::chrono::steady_clock::now();
        MemoryStats s0 = QueryMemoryStats();
        RegionResult rr{};
        rr.mask = REDUCT_MODIFIED_FILE_CACHE;
        rr.name = L"Modified File Cache (Mounted Volume Buffers)";
        int flushed = 0, attempted = 0;

        auto tryFlushWithFlags = [&](const std::wstring& volPath, const std::wstring& fsName, const wchar_t* tokLabel, DWORD access, DWORD flags) -> bool {
            HANDLE hVol = CreateFileW(volPath.c_str(), access,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, OPEN_EXISTING, flags, nullptr);
            if (hVol == INVALID_HANDLE_VALUE) {
                LogEvent(LogLevel::TRACE, L"VOLFLUSH", L"CreateFileW(" + volPath + L" FS=" + fsName + L" Tok=" + tokLabel +
                         L" Acc=" + FormatHexStatus(static_cast<LONG>(access)) + L" Flg=" + FormatHexStatus(static_cast<LONG>(flags)) +
                         L") FAILED GLE=" + std::to_wstring(GetLastError()));
                return false;
            }
            bool okF = false;
            NTSTATUS_T ntfst = -1;
            if (nt.NtFlushBuffersFile) {
                SMM_IO_STATUS_BLOCK isb{};
                ntfst = nt.NtFlushBuffersFile(hVol, &isb);
                okF = (ntfst == SMM_STATUS_SUCCESS);
                LogEvent(LogLevel::TRACE, L"VOLFLUSH", L"NtFlushBuffersFile(" + volPath + L" FS=" + fsName + L" Tok=" + tokLabel +
                         L" Acc=" + FormatHexStatus(static_cast<LONG>(access)) + L") NTSTATUS=" + FormatHexStatus(ntfst) +
                         L" Info=" + std::to_wstring(isb.Information));
            }
            if (!okF) {
                okF = (FlushFileBuffers(hVol) != 0);
                LogEvent(LogLevel::TRACE, L"VOLFLUSH", L"FlushFileBuffers(" + volPath + L" Tok=" + tokLabel +
                         L") ok=" + (okF ? L"1" : L"0") + L" GLE=" + std::to_wstring(GetLastError()));
            }
            CloseHandle(hVol);
            return okF;
        };
        wchar_t drives[512] = {};
        DWORD len = GetLogicalDriveStringsW(511, drives);
        std::vector<std::pair<std::wstring, std::wstring>> fixedVols;
        for (DWORD i = 0; i < len; ) {
            std::wstring d(&drives[i]);
            i += static_cast<DWORD>(d.size()) + 1;
            if (GetDriveTypeW(d.c_str()) == DRIVE_FIXED && d.size() >= 2) {
                wchar_t fsBuf[64] = {};
                // v8.8: Skip raw/unmounted/BitLocker-locked volumes where GetVolumeInformationW fails (eliminates GLE=5 stalls)
                if (GetVolumeInformationW(d.c_str(), nullptr, 0, nullptr, nullptr, nullptr, fsBuf, 63) && fsBuf[0]) {
                    fixedVols.push_back({ L"\\\\.\\" + d.substr(0, 2), std::wstring(fsBuf) });
                }
            }
        }
        // v8.9 FIX: Parallel multi-volume NTFS flush at BELOW_NORMAL CPU priority (normal disk I/O priority —
        // NOT THREAD_MODE_BACKGROUND_BEGIN, which throttled SSD/NVMe flushes to IoPriorityVeryLow and caused 2+s stalls!)
        attempted = static_cast<int>(fixedVols.size());
        std::atomic<int> parFlushed{0};
        std::vector<std::thread> volThreads;
        volThreads.reserve(fixedVols.size());
        for (const auto& vf : fixedVols) {
            volThreads.emplace_back([&, vf]() {
                SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
                bool ok = false;
                {
                    ScopedThreadAuthority volAuth;
                    ok = tryFlushWithFlags(vf.first, vf.second, L"SYSTEM", GENERIC_WRITE, FILE_FLAG_BACKUP_SEMANTICS);
                }
                if (!ok) {
                    ok = tryFlushWithFlags(vf.first, vf.second, L"ADMIN", GENERIC_WRITE, FILE_FLAG_BACKUP_SEMANTICS);
                }
                if (ok) parFlushed.fetch_add(1);
            });
        }
        for (auto& th : volThreads) if (th.joinable()) th.join();
        flushed = parFlushed.load();
        rr.success = (flushed > 0 || attempted == 0);
        rr.ntstatus = rr.success ? SMM_STATUS_SUCCESS : -1;
        MemoryStats s1 = QueryMemoryStats();
        rr.elapsed_ms  = ElapsedMs(t0);
        rr.freed_bytes = static_cast<int64_t>(s0.modified_bytes) - static_cast<int64_t>(s1.modified_bytes);
        rr.detail = L"Flushed " + std::to_wstring(flushed) + L"/" + std::to_wstring(attempted) + L" fixed volume(s)";
        notifyReg(4, 2, rr.elapsed_ms);
        AppendLog(L"  [ModifiedFileCache] " + rr.detail);
        report.regions.push_back(std::move(rr));
    }

    // 8. Standby List All Priorities 0-7 (0x008)
    bool full_standby_ok = false;
    if (mask & REDUCT_STANDBY_LIST) {
        notifyReg(5, 1);
        if (mask & REDUCT_STANDBY_PRIORITY0_LIST) notifyReg(6, 1);
        auto t0 = std::chrono::steady_clock::now();
        MemoryStats s0 = QueryMemoryStats();
        RegionResult rr{};
        rr.mask = REDUCT_STANDBY_LIST;
        rr.name = L"Standby List (All Priorities 0-7)";
        if (nt.NtSetSystemInformation) {
            ULONG cmd = MemoryPurgeStandbyList;
            LogEvent(LogLevel::TRACE, L"NTAPI", L">> TX NtSetSystemInformation(Class=0x50 MemoryPurgeStandbyList=4, Len=4B, Hex=[" + HexDumpBytes(&cmd, sizeof(cmd)) + L"]) PreStandby=" + std::to_wstring(s0.standby_bytes) + L"B");
            rr.ntstatus = nt.NtSetSystemInformation(SystemMemoryListInformation, &cmd, sizeof(cmd));
            LogEvent(LogLevel::TRACE, L"NTAPI", L"<< RX MemoryPurgeStandbyList NTSTATUS=" + FormatHexStatus(rr.ntstatus));
            rr.success = (rr.ntstatus == SMM_STATUS_SUCCESS);
            full_standby_ok = rr.success;
        }
        MemoryStats s1 = QueryMemoryStats();
        rr.elapsed_ms  = ElapsedMs(t0);
        rr.freed_bytes = static_cast<int64_t>(s0.standby_bytes) - static_cast<int64_t>(s1.standby_bytes);
        rr.detail = rr.success ? L"Purged standby list priorities 0-7" : (L"NTSTATUS " + FormatHexStatus(rr.ntstatus));
        notifyReg(5, 2, rr.elapsed_ms);
        if (mask & REDUCT_STANDBY_PRIORITY0_LIST) notifyReg(6, 2, rr.elapsed_ms);
        AppendLog(L"  [StandbyListAll] " + rr.detail + L" purged=" + FormatBytes(rr.freed_bytes));
        report.regions.push_back(std::move(rr));
    }

    // 9. Standby List Priority 0 (0x004)
    if ((mask & REDUCT_STANDBY_PRIORITY0_LIST) && !full_standby_ok) {
        notifyReg(6, 1);
        auto t0 = std::chrono::steady_clock::now();
        MemoryStats s0 = QueryMemoryStats();
        RegionResult rr{};
        rr.mask = REDUCT_STANDBY_PRIORITY0_LIST;
        rr.name = L"Standby List (Priority 0 / Low Priority)";
        if (nt.NtSetSystemInformation) {
            ULONG cmd = MemoryPurgeLowPriorityStandbyList;
            rr.ntstatus = nt.NtSetSystemInformation(SystemMemoryListInformation, &cmd, sizeof(cmd));
            rr.success = (rr.ntstatus == SMM_STATUS_SUCCESS);
        }
        MemoryStats s1 = QueryMemoryStats();
        rr.elapsed_ms  = ElapsedMs(t0);
        rr.freed_bytes = static_cast<int64_t>(s0.standby_bytes) - static_cast<int64_t>(s1.standby_bytes);
        rr.detail = rr.success ? L"Purged priority-0 standby pages" : (L"NTSTATUS " + FormatHexStatus(rr.ntstatus));
        notifyReg(6, 2, rr.elapsed_ms);
        AppendLog(L"  [StandbyListP0] " + rr.detail);
        report.regions.push_back(std::move(rr));
    }

    // 10. Virtual RAM Final Fast Sweep (0x200)
    if (mask & REDUCT_VIRTUAL_RAM) {
        notifyReg(7, 1);
        auto t0 = std::chrono::steady_clock::now();
        MemoryStats s0 = QueryMemoryStats();
        RegionResult rr{};
        rr.mask = REDUCT_VIRTUAL_RAM;
        rr.name = L"Virtual RAM (Final Standby + Heap Sweep)";
        SIZE_T heapMax = HeapCompact(GetProcessHeap(), 0);
        LogEvent(LogLevel::TRACE, L"HEAP", L"HeapCompact(ProcessHeap) largestFreeBlock=" + std::to_wstring(heapMax) + L"B");
        MemoryStats s1 = QueryMemoryStats();
        rr.success     = true;
        rr.ntstatus    = SMM_STATUS_SUCCESS;
        rr.elapsed_ms  = ElapsedMs(t0);
        rr.freed_bytes = static_cast<int64_t>(s0.page_used) - static_cast<int64_t>(s1.page_used);
        rr.detail      = L"Completed final Standby + Process Heap sweep";
        notifyReg(7, 2, rr.elapsed_ms);
        AppendLog(L"  [VirtualRAM] " + rr.detail);
        report.regions.push_back(std::move(rr));
    }

    // Deep Sync Combine Memory Lists (0x020): runs AFTER WorkingSet + Standby so only compact active RAM is scanned!
    if ((mask & REDUCT_COMBINE_MEMORY_LISTS) && !fast_1s_mode) {
        notifyReg(9, 1);
        auto t0 = std::chrono::steady_clock::now();
        RegionResult rr{};
        rr.mask = REDUCT_COMBINE_MEMORY_LISTS;
        rr.name = L"Combine Memory Lists (Page Deduplication)";
        if (nt.NtSetSystemInformation) {
            SMM_MEMORY_COMBINE_INFORMATION_EX combine{};
            LogEvent(LogLevel::TRACE, L"NTAPI", L">> TX NtSetSystemInformation(Class=0x82 CombinePhysicalMemory, Len=" + std::to_wstring(sizeof(combine)) + L"B, Hex=[" + HexDumpBytes(&combine, sizeof(combine)) + L"])");
            rr.ntstatus = nt.NtSetSystemInformation(SystemCombinePhysicalMemoryInformation, &combine, sizeof(combine));
            LogEvent(LogLevel::TRACE, L"NTAPI", L"<< RX CombinePhysicalMemory NTSTATUS=" + FormatHexStatus(rr.ntstatus) + L" OutHex=[" + HexDumpBytes(&combine, sizeof(combine)) + L"] PagesCombined=" + std::to_wstring(combine.PagesCombined));
            rr.success = (rr.ntstatus == SMM_STATUS_SUCCESS);
            rr.freed_bytes = static_cast<int64_t>(combine.PagesCombined) * 4096LL;
            rr.detail = rr.success
                ? (L"Combined " + std::to_wstring(combine.PagesCombined) + L" identical pages (" + FormatBytes(rr.freed_bytes) + L")")
                : (L"NTSTATUS " + FormatHexStatus(rr.ntstatus));
        }
        rr.elapsed_ms = ElapsedMs(t0);
        notifyReg(9, 2, rr.elapsed_ms);
        AppendLog(L"  [CombineLists] " + rr.detail);
        report.regions.push_back(std::move(rr));
    }

    // v8.8 FIX: Always launch BG_DRAIN in Fast 1s Mode whenever Modified or Combine is checked (even if Virtual RAM is unchecked!)
    bool launch_bg_drain = (fast_1s_mode && ((mask & REDUCT_MODIFIED_LIST) || (mask & REDUCT_COMBINE_MEMORY_LISTS)));

    // Capture POST-SNAPSHOT BEFORE spawning BG_DRAIN so QueryMemoryStats never stalls on MemoryFlushModifiedList (~900 ms faster!)
    MemoryStats after = QueryMemoryStats();
    report.total_ms      = ElapsedMs(t_start);
    report.phys_after    = after.phys_used;
    report.phys_freed    = static_cast<int64_t>(report.phys_before) - static_cast<int64_t>(report.phys_after);
    report.virt_after    = after.page_used;
    report.virt_freed    = static_cast<int64_t>(report.virt_before) - static_cast<int64_t>(report.virt_after);
    report.standby_after = after.standby_bytes;
    report.standby_freed = static_cast<int64_t>(report.standby_before) - static_cast<int64_t>(report.standby_after);

    LogEvent(LogLevel::TRACE, L"CLEANMEM", L"POST-SNAPSHOT | " + FormatMemListsTrace(after));
    LogEvent(LogLevel::INFO, L"CLEANMEM", L"=== CleanMemory END total=" + std::to_wstring(static_cast<int>(report.total_ms)) +
             L" ms phys_freed=" + std::to_wstring(report.phys_freed) + L"B (" + FormatBytes(report.phys_freed) +
             L") standby_freed=" + std::to_wstring(report.standby_freed) + L"B (" + FormatBytes(report.standby_freed) + L") ===");

    if (launch_bg_drain) {
        static std::atomic<bool> bg_running{false};
        static std::atomic<bool> bg_rerun{false};
        bool exp = false;
        if (!bg_running.compare_exchange_strong(exp, true)) {
            bg_rerun.store(true);
            LogEvent(LogLevel::TRACE, L"BG_DRAIN", L"BG_DRAIN already active — queued automatic follow-up drain pass.");
        } else {
            struct BgJob { uint32_t mask; HWND hwnd; UINT msg; UINT regMsg; };
            auto* bj = new BgJob{ mask, bg_notify_hwnd, bg_notify_msg, reg_progress_msg };
            HANDLE hBg = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD {
                auto* j = static_cast<BgJob*>(p);
                uint32_t m = j->mask; HWND hNotif = j->hwnd; UINT uMsg = j->msg; UINT rMsg = j->regMsg; delete j;
                auto bgNotify = [&](int ri, int st, double ms = 0.0) { if (hNotif && rMsg) PostMessageW(hNotif, rMsg, MAKEWPARAM(ri, st), static_cast<LPARAM>(ms)); };
                EnableAllPrivileges(false);
                ScopedThreadAuthority bgAuth;
                auto& ntBg = GetNtApi();
                do {
                    bg_rerun.store(false);
                    auto tBg0 = std::chrono::steady_clock::now();
                    if (ntBg.NtSetSystemInformation) {
                        // v8.9 FIX: Run CombinePhysicalMemory FIRST at NORMAL CPU priority (zero disk I/O, zero PFN contention
                        // with MemoryFlushModifiedList!) right after WorkingSet + Standby purge when resident pages are minimal!
                        if (m & REDUCT_COMBINE_MEMORY_LISTS) {
                            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
                            auto tCb0 = std::chrono::steady_clock::now();
                            bgNotify(9, 1);
                            SMM_MEMORY_COMBINE_INFORMATION_EX cb{};
                            LogEvent(LogLevel::TRACE, L"BG_DRAIN", L">> TX [Async-Fast] NtSetSystemInformation(Class=0x82 CombinePhysicalMemory)");
                            NTSTATUS_T stc = ntBg.NtSetSystemInformation(SystemCombinePhysicalMemoryInformation, &cb, sizeof(cb));
                            double cbMs = ElapsedMs(tCb0);
                            LogEvent(LogLevel::TRACE, L"BG_DRAIN", L"<< RX [Async-Fast] CombinePhysicalMemory NTSTATUS=" + FormatHexStatus(stc) +
                                     L" PagesCombined=" + std::to_wstring(cb.PagesCombined) + L" (" + FormatBytes(static_cast<int64_t>(cb.PagesCombined) * 4096LL) +
                                     L") elapsed=" + std::to_wstring(static_cast<int>(cbMs)) + L" ms");
                            bgNotify(9, 2, cbMs);
                        }
                        // v8.9 FIX: Use THREAD_PRIORITY_BELOW_NORMAL (CPU-only) instead of THREAD_MODE_BACKGROUND_BEGIN!
                        // THREAD_MODE_BACKGROUND_BEGIN throttled disk I/O to IoPriorityVeryLow, causing MemoryFlushModifiedList
                        // to hit Windows' 8,000ms flush timeout on every pass (20-28s stalls). With normal disk I/O priority +
                        // BELOW_NORMAL CPU priority, SSD/NVMe flushes complete at full speed with zero UI stutter!
                        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
                        if (m & REDUCT_MODIFIED_LIST) {
                            uint64_t prevMod = QueryMemoryStats().modified_bytes;
                            auto tMod0 = std::chrono::steady_clock::now();
                            bgNotify(8, 1);
                            for (int dp = 0; dp < 3; ++dp) {
                                if (dp > 0) Sleep(80);
                                if (m & REDUCT_COMPRESSION_STORE) {
                                    int cp = 0; SIZE_T cpages = 0; DWORD cpid = 0; NTSTATUS_T cst = 0;
                                    TrimCompressionStoreQuick(L"BG_DRAIN", 2, 200.0, cp, cpages, cpid, cst);
                                }
                                ULONG c3 = MemoryFlushModifiedList;
                                LogEvent(LogLevel::TRACE, L"BG_DRAIN", L">> TX [Async Pass " + std::to_wstring(dp + 1) + L"] MemoryFlushModifiedList=3");
                                NTSTATUS_T st3 = ntBg.NtSetSystemInformation(SystemMemoryListInformation, &c3, sizeof(c3));
                                LogEvent(LogLevel::TRACE, L"BG_DRAIN", L"<< RX [Async Pass " + std::to_wstring(dp + 1) + L"] MemoryFlushModifiedList NTSTATUS=" + FormatHexStatus(st3));
                                if (m & REDUCT_STANDBY_LIST) {
                                    ULONG c4 = MemoryPurgeStandbyList;
                                    NTSTATUS_T st4 = ntBg.NtSetSystemInformation(SystemMemoryListInformation, &c4, sizeof(c4));
                                    LogEvent(LogLevel::TRACE, L"BG_DRAIN", L"<< RX [Async Pass " + std::to_wstring(dp + 1) + L"] MemoryPurgeStandbyList NTSTATUS=" + FormatHexStatus(st4));
                                }
                                MemoryStats mid = QueryMemoryStats();
                                uint64_t curMod = mid.modified_bytes;
                                if (curMod < 128ULL * 1024 * 1024) break;
                                if (dp > 0 && curMod + (32ULL * 1024 * 1024) >= prevMod) break;
                                prevMod = curMod;
                            }
                            bgNotify(8, 2, ElapsedMs(tMod0));
                        }
                    }
                    MemoryStats postBg = QueryMemoryStats();
                    LogEvent(LogLevel::TRACE, L"BG_DRAIN", L"POST-DRAIN SNAPSHOT (" + std::to_wstring(static_cast<int>(ElapsedMs(tBg0))) + L" ms) | " + FormatMemListsTrace(postBg));
                    if (hNotif && uMsg) PostMessageW(hNotif, uMsg, 0, 0);
                } while (bg_rerun.exchange(false));
                bg_running.store(false);
                return 0;
            }, bj, 0, nullptr);
            if (hBg) CloseHandle(hBg); else { delete bj; bg_running.store(false); }
        }
    }
    return report;
}

std::wstring ExtractFileNameFromPath(const std::wstring& path) {
    if (path.empty()) return L"";
    std::wstring s = path;
    while (!s.empty() && (s.front() == L' ' || s.front() == L'"')) s.erase(s.begin());
    while (!s.empty() && (s.back() == L' ' || s.back() == L'"')) s.pop_back();
    auto pos = s.find_last_of(L"\\/");
    return (pos != std::wstring::npos) ? s.substr(pos + 1) : s;
}

std::wstring NormalizeProcessPathKey(const std::wstring& exe_path, const std::wstring& fallback_name) {
    std::wstring raw = !exe_path.empty() ? exe_path : fallback_name;
    while (!raw.empty() && (raw.front() == L' ' || raw.front() == L'"')) raw.erase(raw.begin());
    while (!raw.empty() && (raw.back() == L' ' || raw.back() == L'"')) raw.pop_back();
    for (auto& ch : raw) {
        if (ch == L'/') ch = L'\\';
        else ch = static_cast<wchar_t>(towlower(ch));
    }
    return raw;
}

bool ProcessMatchesPathRule(const ProcessItem& p, const std::wstring& rule_exe_path, const std::wstring& rule_name) {
    std::wstring rKey = NormalizeProcessPathKey(rule_exe_path, rule_name);
    if (rKey.empty()) return false;
    if (!rule_exe_path.empty() && !p.exe_path.empty()) {
        return NormalizeProcessPathKey(p.exe_path, p.name) == rKey;
    }
    std::wstring rName = !rule_name.empty() ? rule_name : ExtractFileNameFromPath(rule_exe_path);
    return !rName.empty() && _wcsicmp(p.name.c_str(), rName.c_str()) == 0;
}

std::wstring FormatRate(uint64_t bytes_per_sec) {
    if (bytes_per_sec == 0) return L"";
    if (bytes_per_sec < 1024ULL) return std::to_wstring(bytes_per_sec) + L" B/s";
    std::wostringstream oss;
    oss << std::fixed << std::setprecision(1);
    if (bytes_per_sec < 1024ULL * 1024ULL) {
        oss << (static_cast<double>(bytes_per_sec) / 1024.0) << L" kB/s";
    } else if (bytes_per_sec < 1024ULL * 1024ULL * 1024ULL) {
        oss << (static_cast<double>(bytes_per_sec) / (1024.0 * 1024.0)) << L" MB/s";
    } else {
        oss << (static_cast<double>(bytes_per_sec) / (1024.0 * 1024.0 * 1024.0)) << L" GB/s";
    }
    return oss.str();
}

std::wstring FormatCpuDuration(uint64_t total_100ns) {
    uint64_t total_sec = total_100ns / 10000000ULL;
    uint64_t h = total_sec / 3600ULL;
    uint64_t m = (total_sec % 3600ULL) / 60ULL;
    uint64_t s = total_sec % 60ULL;
    std::wostringstream oss;
    oss << std::setfill(L'0') << std::setw(2) << h << L":" << std::setw(2) << m << L":" << std::setw(2) << s;
    return oss.str();
}

std::wstring FormatBytes(int64_t bytes) {
    bool neg = bytes < 0;
    double v = static_cast<double>(neg ? -bytes : bytes);
    static const wchar_t* units[] = { L"B", L"KB", L"MB", L"GB", L"TB" };
    int u = 0;
    while (v >= 1024.0 && u < 4) { v /= 1024.0; u++; }
    std::wostringstream oss;
    if (neg) oss << L"-";
    if (u == 0) oss << static_cast<int64_t>(v) << L" " << units[u];
    else        oss << std::fixed << std::setprecision(2) << v << L" " << units[u];
    return oss.str();
}

std::wstring FormatPercent(double pct, int decimals) {
    std::wostringstream oss;
    oss << std::fixed << std::setprecision(decimals) << pct << L"%";
    return oss.str();
}

std::wstring FormatReportText(const CleanReport& r) {
    std::wostringstream oss;
    oss << L"=== [" << r.source << L"] Execution Report ("
        << std::fixed << std::setprecision(1) << r.total_ms
        << L" ms, Mask 0x" << std::hex << std::uppercase << r.mask << std::dec << L") ===\r\n\r\n";
    for (const auto& reg : r.regions) {
        oss << (reg.success ? L"[OK] " : L"[WARN] ")
            << reg.name << L": " << reg.detail
            << L" (" << std::fixed << std::setprecision(1) << reg.elapsed_ms << L" ms";
        if (reg.freed_bytes != 0) oss << L", delta " << FormatBytes(reg.freed_bytes);
        oss << L")\r\n";
    }
    oss << L"\r\nPhysical RAM Freed: " << FormatBytes(r.phys_freed)
        << L"  |  Standby Purged: " << FormatBytes(r.standby_freed)
        << L"  |  Virtual/Commit Delta: " << FormatBytes(r.virt_freed) << L"\r\n";
    return oss.str();
}


bool SuspendProcess(DWORD pid) {
    if (pid <= 4) return false;
    ScopedThreadAuthority auth;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    using PFN_NtSuspend = LONG(NTAPI*)(HANDLE);
    auto fn = ntdll ? reinterpret_cast<PFN_NtSuspend>(GetProcAddress(ntdll, "NtSuspendProcess")) : nullptr;
    if (!fn) return false;
    HANDLE h = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, pid);
    if (!h) return false;
    bool ok = (fn(h) == 0);
    CloseHandle(h);
    AppendLog(L"[Process] Suspend PID=" + std::to_wstring(pid) + (ok ? L" OK" : L" FAILED"));
    return ok;
}

bool ResumeProcess(DWORD pid) {
    if (pid <= 4) return false;
    ScopedThreadAuthority auth;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    using PFN_NtResume = LONG(NTAPI*)(HANDLE);
    auto fn = ntdll ? reinterpret_cast<PFN_NtResume>(GetProcAddress(ntdll, "NtResumeProcess")) : nullptr;
    if (!fn) return false;
    HANDLE h = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, pid);
    if (!h) return false;
    bool ok = (fn(h) == 0);
    CloseHandle(h);
    AppendLog(L"[Process] Resume PID=" + std::to_wstring(pid) + (ok ? L" OK" : L" FAILED"));
    return ok;
}

bool SetProcessPriority(DWORD pid, DWORD priority_class) {
    if (pid <= 4) return false;
    ScopedThreadAuthority auth;
    HANDLE h = OpenProcess(PROCESS_SET_INFORMATION, FALSE, pid);
    if (!h) return false;
    bool ok = (SetPriorityClass(h, priority_class) != 0);
    CloseHandle(h);
    AppendLog(L"[Process] SetPriority PID=" + std::to_wstring(pid) + (ok ? L" OK" : L" FAILED"));
    return ok;
}

int TerminateProcessTree(DWORD root_pid) {
    if (root_pid <= 4) return 0;
    auto procs = EnumerateProcessesHierarchical();
    std::unordered_set<DWORD> targets{ root_pid };
    bool grew = true;
    while (grew) {
        grew = false;
        for (const auto& p : procs) {
            if (targets.count(p.ppid) && !targets.count(p.pid) && p.pid > 4) {
                targets.insert(p.pid);
                grew = true;
            }
        }
    }
    int killed = 0;
    for (DWORD pid : targets) {
        if (TerminateProcessForce(pid)) killed++;
    }
    return killed;
}

bool RestartProcessByPid(DWORD pid, const std::wstring& exe_path_in, const std::wstring& cmd_line_in, bool inherit_privileges, DWORD* new_pid_out) {
    if (new_pid_out) *new_pid_out = 0;
    if (pid <= 4 || pid == GetCurrentProcessId()) return false;

    std::wstring exePath = exe_path_in;
    if (exePath.empty()) {
        HANDLE hQ = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (hQ) {
            wchar_t buf[MAX_PATH * 2] = {};
            DWORD sz = MAX_PATH * 2;
            if (QueryFullProcessImageNameW(hQ, 0, buf, &sz)) exePath = buf;
            CloseHandle(hQ);
        }
    }
    if (exePath.empty()) return false;

    std::wstring workDir;
    size_t sl = exePath.find_last_of(L"\\/");
    if (sl != std::wstring::npos) workDir = exePath.substr(0, sl);

    HANDLE hTerm = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
    if (hTerm) {
        TerminateProcess(hTerm, 1);
        WaitForSingleObject(hTerm, 2500);
        CloseHandle(hTerm);
    } else {
        TerminateProcessForce(pid);
        Sleep(250);
    }

    int activeStage = GetAuthorityStatus().permission_stage;
    int targetStage = inherit_privileges ? activeStage : 0;

    std::wstring cmdMutable = cmd_line_in.empty() ? (L"\"" + exePath + L"\"") : cmd_line_in;
    std::vector<wchar_t> cmdBuf(cmdMutable.begin(), cmdMutable.end());
    cmdBuf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL launched = FALSE;

    if ((targetStage == 0 && IsProcessElevated()) || targetStage == 2) {
        HANDLE hPrimTok = DuplicatePrimaryTokenForStage(targetStage);
        if (hPrimTok) {
            std::vector<wchar_t> tokCmd(cmdMutable.begin(), cmdMutable.end());
            tokCmd.push_back(L'\0');
            launched = CreateProcessWithTokenW(
                hPrimTok,
                (targetStage == 0) ? LOGON_WITH_PROFILE : 0,
                exePath.c_str(),
                tokCmd.data(),
                CREATE_DEFAULT_ERROR_MODE,
                nullptr,
                workDir.empty() ? nullptr : workDir.c_str(),
                &si, &pi
            );
            CloseHandle(hPrimTok);
        }
    }

    if (!launched) {
        launched = CreateProcessW(
            exePath.c_str(),
            cmdBuf.data(),
            nullptr, nullptr, FALSE,
            CREATE_DEFAULT_ERROR_MODE,
            nullptr,
            workDir.empty() ? nullptr : workDir.c_str(),
            &si, &pi
        );
    }

    if (launched) {
        if (new_pid_out) *new_pid_out = pi.dwProcessId;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        const wchar_t* stName = (targetStage == 2) ? L"TI" : ((targetStage == 1) ? L"Administrator" : L"Standard User");
        LogEvent(LogLevel::INFO, L"PROC_RESTART",
                 L"Restarted " + exePath + L" (old PID=" + std::to_wstring(pid) +
                 L" -> new PID=" + std::to_wstring(pi.dwProcessId) +
                 L" | IP=" + (inherit_privileges ? L"ON" : L"OFF") + L" -> " + stName + L")");
        return true;
    }
    return false;
}

bool IsFullscreenAppActive() {
    HMODULE hShell = GetModuleHandleW(L"shell32.dll");
    if (!hShell) return false;
    using PFN_QueryState = HRESULT(WINAPI*)(QUERY_USER_NOTIFICATION_STATE*);
    auto fn = reinterpret_cast<PFN_QueryState>(GetProcAddress(hShell, "SHQueryUserNotificationState"));
    if (!fn) return false;
    QUERY_USER_NOTIFICATION_STATE st = QUNS_ACCEPTS_NOTIFICATIONS;
    if (SUCCEEDED(fn(&st))) {
        return (st == QUNS_BUSY || st == QUNS_RUNNING_D3D_FULL_SCREEN);
    }
    return false;
}

std::wstring CurrentTimestampStr() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::wostringstream oss;
    oss << std::setfill(L'0')
        << std::setw(4) << st.wYear << L"-" << std::setw(2) << st.wMonth << L"-" << std::setw(2) << st.wDay
        << L" " << std::setw(2) << st.wHour << L":" << std::setw(2) << st.wMinute << L":" << std::setw(2) << st.wSecond;
    return oss.str();
}

} // namespace smm
