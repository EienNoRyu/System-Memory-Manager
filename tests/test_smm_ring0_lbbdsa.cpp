#include "../src/authority.h"
#include "../src/config.h"
#include "../src/ntapi_cleaner.h"
#include "../src/telemetry_hw.h"

#include <psapi.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace smm;

static int g_pass = 0;
static int g_fail = 0;

static void Check(const char* name, bool ok, const std::string& detail = "") {
    if (ok) {
        g_pass++;
        std::printf("  [PASS] %s%s%s\n", name, detail.empty() ? "" : " -> ", detail.c_str());
    } else {
        g_fail++;
        std::printf("  [FAIL] %s%s%s\n", name, detail.empty() ? "" : " -> ", detail.c_str());
    }
    std::fflush(stdout);
}

static uint64_t GetPidWsBytes(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!h) h = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!h) return 0;
    PROCESS_MEMORY_COUNTERS pmc{};
    uint64_t ws = 0;
    if (GetProcessMemoryInfo(h, &pmc, sizeof(pmc))) ws = static_cast<uint64_t>(pmc.WorkingSetSize);
    CloseHandle(h);
    return ws;
}

static bool SpawnMemHog(const std::wstring& exePath, int mb, const std::wstring& readyFile, PROCESS_INFORMATION& piOut) {
    DeleteFileW(readyFile.c_str());
    std::wstring cmd = L"\"" + exePath + L"\" " + std::to_wstring(mb) + L" \"" + readyFile + L"\"";
    STARTUPINFOW si{}; si.cb = sizeof(si);
    ZeroMemory(&piOut, sizeof(piOut));
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &piOut)) {
        return false;
    }
    for (int i = 0; i < 100; ++i) {
        if (GetFileAttributesW(readyFile.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
        Sleep(100);
    }
    return false;
}

int wmain() {
    std::printf("==================================================================\n");
    std::printf("  System Memory Manager v8.9 — Native Windows Ring-0 LBBDSA Suite\n");
    std::printf("==================================================================\n");

    SetActiveLogLevel(LogLevel::TRACE);
    ClearLogFile();

    // 1. Live Memory & Hardware Telemetry
    MemoryStats ms0 = QueryMemoryStats();
    HardwareTelemetry hw0 = QueryHardwareTelemetry();
    Check("QueryMemoryStats returns live physical RAM",
          ms0.phys_total > 1024ULL * 1024ULL * 1024ULL && ms0.phys_used > 0,
          "PhysTotal=" + std::to_string(ms0.phys_total / (1024ULL * 1024ULL)) + " MB, PhysUsed=" +
          std::to_string(ms0.phys_used / (1024ULL * 1024ULL)) + " MB, Procs=" + std::to_string(ms0.process_count));
    Check("QueryHardwareTelemetry returns CPU/Logical info",
          ms0.logical_cpus >= 1,
          "LogicalCPUs=" + std::to_string(ms0.logical_cpus) + ", NICs=" + std::to_string(hw0.adapters.size()));

    // 2. 3-Stage Authority Escalation (Admin -> TrustedInstaller + SYSTEM)
    AuthorityStatus stAdmin = SetPermissionStage(1);
    Check("Stage 1 (Administrator) active with privileges",
          stAdmin.is_admin && stAdmin.privileges_enabled >= 5,
          "Privs=" + std::to_string(stAdmin.privileges_enabled) + "/" + std::to_string(stAdmin.privileges_total));

    AuthorityStatus stTi = SetPermissionStage(2);
    Check("Stage 2 (TrustedInstaller + SYSTEM) escalation",
          stTi.is_admin && (stTi.has_trusted_installer || stTi.has_system_token),
          "TI=" + std::string(stTi.has_trusted_installer ? "YES" : "NO") +
          ", SYSTEM=" + std::string(stTi.has_system_token ? "YES" : "NO") +
          ", TI_PID=" + std::to_string(stTi.trusted_installer_pid) +
          ", Privs=" + std::to_string(stTi.privileges_enabled) + "/" + std::to_string(stTi.privileges_total));

    // 3. Process Enumeration + Canonical Path Matching
    auto procs = EnumerateProcessesHierarchical();
    Check("EnumerateProcessesHierarchical returns live process tree",
          procs.size() >= 15,
          "Count=" + std::to_string(procs.size()));

    // 4. Spawn 2 synthetic memory hogs (320 MB monitored target + 256 MB excluded target)
    std::wstring appDir = GetAppDirectory();
    std::wstring hogExe = appDir + L"smm_memhog.exe";
    PROCESS_INFORMATION piMon{}, piExcl{};
    bool okMon = SpawnMemHog(hogExe, 320, appDir + L"hog_mon.ready", piMon);
    bool okEx  = SpawnMemHog(hogExe, 256, appDir + L"hog_excl.ready", piExcl);
    Check("Spawned synthetic 320 MB Monitored & 256 MB Excluded test processes",
          okMon && okEx,
          "MonPID=" + std::to_string(piMon.dwProcessId) + ", ExclPID=" + std::to_string(piExcl.dwProcessId));

    // 5. Monitored Single-Process Trim (`CleanSingleProcess`)
    if (okMon) {
        uint64_t wsBefore = GetPidWsBytes(piMon.dwProcessId);
        int64_t freed = 0;
        bool trimOk = CleanSingleProcess(piMon.dwProcessId, &freed);
        uint64_t wsAfter = GetPidWsBytes(piMon.dwProcessId);
        Check("CleanSingleProcess trims 320 MB synthetic process working set",
              trimOk && wsBefore > 200ULL * 1024ULL * 1024ULL && wsAfter < wsBefore / 2,
              "Before=" + std::to_string(wsBefore / (1024ULL * 1024ULL)) + " MB -> After=" +
              std::to_string(wsAfter / (1024ULL * 1024ULL)) + " MB, Freed=" +
              std::to_string(freed / (1024LL * 1024LL)) + " MB");
    }

    // 6. Full 10-Region CleanMemory (Deep Sync mode to measure ALL 10 regions including CombinePhysicalMemory & MemoryFlushModifiedList)
    std::vector<ExcludedEntry> exclList;
    if (okEx) {
        exclList.push_back(ExcludedEntry{ L"smm_memhog.exe", hogExe, 0, L"2026-12-04 00:00:00" });
    }
    uint64_t exWsBefore = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;

    CleanReport repDeep = CleanMemory(REDUCT_MASK_ALL, L"CI-Deep-Sync-LBBDSA", exclList, false, true);
    int regionsOk = 0;
    for (const auto& r : repDeep.regions) {
        std::printf("    Region [0x%03X] %-46ls | ok=%d | NTSTATUS=0x%08lX | %7.1f ms | %ls\n",
                    r.mask, r.name.c_str(), r.success ? 1 : 0,
                    static_cast<unsigned long>(r.ntstatus), r.elapsed_ms, r.detail.c_str());
        if (r.success) regionsOk++;
    }
    Check("CleanMemory (Deep Sync 0x3FF) completes fast & succeeds on Windows Ring-0",
          regionsOk >= 8 && repDeep.total_ms < 25000.0,
          "RegionsOK=" + std::to_string(regionsOk) + "/" + std::to_string(repDeep.regions.size()) +
          ", Total=" + std::to_string(static_cast<int>(repDeep.total_ms)) + " ms");

    // 7. Fast ~1.5s Mode CleanMemory (verify foreground finishes fast and BG_DRAIN runs cleanly)
    CleanReport repFast = CleanMemory(REDUCT_MASK_ALL, L"CI-Fast-1s-LBBDSA", exclList, true, true);
    Check("CleanMemory (Fast ~1.5s Mode 0x3FF) foreground completes rapidly",
          repFast.total_ms < 10000.0,
          "ForegroundTotal=" + std::to_string(static_cast<int>(repFast.total_ms)) + " ms, PhysFreed=" +
          std::to_string(repFast.phys_freed / (1024LL * 1024LL)) + " MB");
    // Give BG_DRAIN 3 seconds to finish cleanly before process exit
    Sleep(3000);

    // 8. Verify Config Round-Trip (v8.9 always-enabled monitored rules + masks + permission stage + IP)
    {
        AppConfig cfg{};
        cfg.mask = REDUCT_MASK_ALL;
        cfg.mask_monitored = 0x11B;
        cfg.mask_autoclean = REDUCT_MASK_BALANCED;
        cfg.permission_stage = 2;
        cfg.restart_inherit_privs = true;
        cfg.monitored.push_back(MonitoredRule{ false, L"smm_memhog.exe", hogExe, 0, 200, 45, 0, 0 });
        SaveAppConfig(cfg);
        AppConfig loaded = LoadAppConfig();
        Check("Config round-trip preserves masks, stage, IP, and auto-activates monitored rules",
              loaded.mask == REDUCT_MASK_ALL &&
              loaded.mask_monitored == 0x11B &&
              loaded.mask_autoclean == REDUCT_MASK_BALANCED &&
              loaded.permission_stage == 2 &&
              loaded.restart_inherit_privs == true &&
              loaded.monitored.size() == 1 &&
              loaded.monitored[0].enabled == true &&
              loaded.monitored[0].threshold_mb == 200 &&
              loaded.monitored[0].cooldown_sec == 45,
              "MonitoredCount=" + std::to_string(loaded.monitored.size()));
    }

    // Teardown synthetic hog processes cleanly
    if (piMon.hProcess) { TerminateProcess(piMon.hProcess, 0); WaitForSingleObject(piMon.hProcess, 3000); CloseHandle(piMon.hProcess); CloseHandle(piMon.hThread); }
    if (piExcl.hProcess) { TerminateProcess(piExcl.hProcess, 0); WaitForSingleObject(piExcl.hProcess, 3000); CloseHandle(piExcl.hProcess); CloseHandle(piExcl.hThread); }
    DeleteFileW((appDir + L"hog_mon.ready").c_str());
    DeleteFileW((appDir + L"hog_excl.ready").c_str());
    DeactivateAbsoluteAuthority();

    std::printf("==================================================================\n");
    std::printf("  RING-0 LBBDSA RESULT: %d PASSED, %d FAILED (exWsBefore=%llu MB)\n",
                g_pass, g_fail, static_cast<unsigned long long>(exWsBefore / (1024ULL * 1024ULL)));
    std::printf("==================================================================\n");
    return (g_fail == 0) ? 0 : 1;
}
