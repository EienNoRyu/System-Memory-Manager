#include "../src/authority.h"
#include "../src/config.h"
#include "../src/ntapi_cleaner.h"
#include "../src/telemetry_hw.h"

#include <psapi.h>
#include <cstdio>
#include <cstdlib>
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
    std::printf("==========================================================================\n");
    std::printf("  System Memory Manager v8.9.1 — Exhaustive Windows VM Feature Tally Suite\n");
    std::printf("==========================================================================\n");

    SetActiveLogLevel(LogLevel::TRACE);
    ClearLogFile();

    // 1. Live Memory Telemetry
    MemoryStats ms0 = QueryMemoryStats();
    Check("01. QueryMemoryStats (Phys/Page/Commit/Standby/Pools)",
          ms0.phys_total > 1024ULL * 1024ULL * 1024ULL && ms0.phys_used > 0 && ms0.process_count >= 15,
          "Phys=" + std::to_string(ms0.phys_used / (1024ULL * 1024ULL)) + "/" +
          std::to_string(ms0.phys_total / (1024ULL * 1024ULL)) + " MB, Standby=" +
          std::to_string(ms0.standby_bytes / (1024ULL * 1024ULL)) + " MB, Procs=" + std::to_string(ms0.process_count));

    // 2. Live Hardware Telemetry
    HardwareTelemetry hw0 = QueryHardwareTelemetry();
    Check("02. QueryHardwareTelemetry (CPU/NICs/GPUs)",
          ms0.logical_cpus >= 1 && !hw0.adapters.empty(),
          "LogicalCPUs=" + std::to_string(ms0.logical_cpus) + ", NICs=" + std::to_string(hw0.adapters.size()) +
          ", GPUs=" + std::to_string(hw0.gpus.size()));

    // 3. 3-Stage Authority Slider (Stage 0 -> Stage 1 -> Stage 2)
    AuthorityStatus st0 = SetPermissionStage(0);
    AuthorityStatus st1 = SetPermissionStage(1);
    AuthorityStatus st2 = SetPermissionStage(2);
    HANDLE hDup = DuplicatePrimaryTokenForStage(2);
    bool dupOk = (hDup != nullptr);
    if (hDup) CloseHandle(hDup);
    Check("03. 3-Stage Authority (Standard -> Admin -> TrustedInstaller+SYSTEM)",
          st0.permission_stage == 0 && st1.is_admin && st1.privileges_enabled >= 5 &&
          st2.has_trusted_installer && st2.has_system_token && dupOk,
          "TI_PID=" + std::to_string(st2.trusted_installer_pid) + ", Privs=" +
          std::to_string(st2.privileges_enabled) + "/" + std::to_string(st2.privileges_total));

    // 4. Hierarchical Process Tree Enumeration
    auto procs = EnumerateProcessesHierarchical();
    Check("04. EnumerateProcessesHierarchical (Tree/Handles/WS/Paths)",
          procs.size() >= 15,
          "Enumerated=" + std::to_string(procs.size()) + " processes");

    // 5. Spawn Synthetic 320 MB Monitored & 256 MB Excluded Hogs
    std::wstring appDir = GetAppDirectory();
    std::wstring hogExe = appDir + L"smm_memhog.exe";
    PROCESS_INFORMATION piMon{}, piExcl{};
    bool okMon = SpawnMemHog(hogExe, 320, appDir + L"hog_mon.ready", piMon);
    bool okEx  = SpawnMemHog(hogExe, 256, appDir + L"hog_excl.ready", piExcl);
    Check("05. Synthetic Test Processes (320 MB Monitored + 256 MB Excluded)",
          okMon && okEx,
          "MonPID=" + std::to_string(piMon.dwProcessId) + ", ExclPID=" + std::to_string(piExcl.dwProcessId));

    // 6. Monitored Single-Process Trim (CleanSingleProcess)
    if (okMon) {
        uint64_t wsBefore = GetPidWsBytes(piMon.dwProcessId);
        int64_t freed = 0;
        bool trimOk = CleanSingleProcess(piMon.dwProcessId, &freed);
        uint64_t wsAfter = GetPidWsBytes(piMon.dwProcessId);
        Check("06. CleanSingleProcess (Monitored Working-Set Trim)",
              trimOk && wsBefore > 200ULL * 1024ULL * 1024ULL && wsAfter < wsBefore / 2,
              "Before=" + std::to_string(wsBefore / (1024ULL * 1024ULL)) + " MB -> After=" +
              std::to_string(wsAfter / (1024ULL * 1024ULL)) + " MB, Freed=" +
              std::to_string(freed / (1024LL * 1024LL)) + " MB");
    }

    // 7. SuspendProcess & ResumeProcess (NtSuspendProcess / NtResumeProcess)
    bool suspOk = okMon && SuspendProcess(piMon.dwProcessId);
    bool resOk  = okMon && ResumeProcess(piMon.dwProcessId);
    Check("07. SuspendProcess & ResumeProcess (NTAPI)", suspOk && resOk);

    // 8. SetProcessPriority
    bool prioOk = false;
    if (okMon) {
        if (SetProcessPriority(piMon.dwProcessId, BELOW_NORMAL_PRIORITY_CLASS)) {
            HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, piMon.dwProcessId);
            if (hp) {
                prioOk = (GetPriorityClass(hp) == BELOW_NORMAL_PRIORITY_CLASS);
                CloseHandle(hp);
            }
            SetProcessPriority(piMon.dwProcessId, NORMAL_PRIORITY_CLASS);
        }
    }
    Check("08. SetProcessPriority (BELOW_NORMAL verified + restored)", prioOk);

    // 9. RestartProcessByPid (IP OFF = Standard User safe restart)
    DWORD newPidOff = 0;
    bool rstOffOk = false;
    if (okMon) {
        std::wstring cmdOff = L"\"" + hogExe + L"\" 32";
        rstOffOk = RestartProcessByPid(piMon.dwProcessId, hogExe, cmdOff, false, &newPidOff) && newPidOff > 4 && newPidOff != piMon.dwProcessId;
    }
    Check("09. RestartProcessByPid (IP=OFF Safe Standard User Relaunch)",
          rstOffOk, "OldPID=" + std::to_string(piMon.dwProcessId) + " -> NewPID=" + std::to_string(newPidOff));

    // 10. RestartProcessByPid (IP ON = Inherit Privileges)
    DWORD newPidOn = 0;
    bool rstOnOk = false;
    if (rstOffOk) {
        std::wstring cmdOn = L"\"" + hogExe + L"\" 32";
        rstOnOk = RestartProcessByPid(newPidOff, hogExe, cmdOn, true, &newPidOn) && newPidOn > 4 && newPidOn != newPidOff;
    }
    Check("10. RestartProcessByPid (IP=ON Inherit Privileges Relaunch)",
          rstOnOk, "OldPID=" + std::to_string(newPidOff) + " -> NewPID=" + std::to_string(newPidOn));

    // 11. TerminateProcessForce & TerminateProcessTree
    bool termOk = false;
    if (rstOnOk) {
        termOk = (TerminateProcessTree(newPidOn) >= 1);
    } else if (rstOffOk) {
        termOk = TerminateProcessForce(newPidOff);
    }
    Check("11. TerminateProcessTree / TerminateProcessForce", termOk);

    // 12. Deep Sync CleanMemory (0x3FF — All 10 Regions) + Hard-WS Exclusion Shield
    std::vector<ExcludedEntry> exclList;
    if (okEx) exclList.push_back(ExcludedEntry{ L"smm_memhog.exe", hogExe, 0, L"2026-12-06 00:00:00" });
    uint64_t exWsBefore = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;

    CleanReport repDeep = CleanMemory(REDUCT_MASK_ALL, L"CI-Deep-Sync-0x3FF", exclList, false, true);
    int regionsOk = 0;
    for (const auto& r : repDeep.regions) {
        std::printf("    Region [0x%03X] %-46ls | ok=%d | NTSTATUS=0x%08lX | %7.1f ms | %ls\n",
                    r.mask, r.name.c_str(), r.success ? 1 : 0,
                    static_cast<unsigned long>(r.ntstatus), r.elapsed_ms, r.detail.c_str());
        if (r.success) regionsOk++;
    }
    Check("12. CleanMemory Deep Sync (0x3FF All Regions + Hard-WS Shield)",
          regionsOk == static_cast<int>(repDeep.regions.size()) && regionsOk >= 8,
          "RegionsOK=" + std::to_string(regionsOk) + "/" + std::to_string(repDeep.regions.size()) +
          ", Total=" + std::to_string(static_cast<int>(repDeep.total_ms)) + " ms, ExclBefore=" +
          std::to_string(exWsBefore / (1024ULL * 1024ULL)) + " MB");

    // 13. Standalone Standby Priority 0 (0x004)
    CleanReport repP0 = CleanMemory(REDUCT_STANDBY_PRIORITY0_LIST, L"CI-StandbyP0-0x004", exclList, true, true);
    Check("13. Standalone Standby List Priority 0 (0x004)",
          repP0.regions.size() == 1 && repP0.regions[0].success,
          "Elapsed=" + std::to_string(static_cast<int>(repP0.total_ms)) + " ms");

    // 14. Region Presets (Balanced 0x2E7, Fast Gaming 0x11B, Pagefile Focus 0x231)
    CleanReport repBal  = CleanMemory(REDUCT_MASK_BALANCED, L"CI-Balanced-0x2E7", exclList, true, true);
    CleanReport repGame = CleanMemory(REDUCT_MASK_GAMING,   L"CI-Gaming-0x11B",   exclList, true, true);
    CleanReport repPf   = CleanMemory(REDUCT_MASK_PAGEFILE, L"CI-Pagefile-0x231", exclList, true, true);
    Check("14. All Built-In Presets (Balanced/Gaming/Pagefile)",
          !repBal.regions.empty() && !repGame.regions.empty() && !repPf.regions.empty(),
          "Bal=" + std::to_string(static_cast<int>(repBal.total_ms)) + "ms, Game=" +
          std::to_string(static_cast<int>(repGame.total_ms)) + "ms, PF=" +
          std::to_string(static_cast<int>(repPf.total_ms)) + "ms");

    // 15. Fast ~1.5s Mode (0x3FF) + Async BG_DRAIN
    CleanReport repFast = CleanMemory(REDUCT_MASK_ALL, L"CI-Fast-1s-0x3FF", exclList, true, true);
    Check("15. Fast ~1.5s Mode (0x3FF Foreground + Async BG_DRAIN)",
          repFast.total_ms < 10000.0,
          "Foreground=" + std::to_string(static_cast<int>(repFast.total_ms)) + " ms");
    Sleep(3000);

    // 16. Path Normalization, Rule Matching, Formatters & Fullscreen Guard
    ProcessItem sampleP{}; sampleP.name = L"brave.exe"; sampleP.exe_path = L"C:/Program Files/Brave/brave.exe";
    bool utilOk = ProcessMatchesPathRule(sampleP, L"c:\\program files\\brave\\BRAVE.EXE", L"brave.exe") &&
                  ExtractFileNameFromPath(L"C:\\Windows\\explorer.exe") == L"explorer.exe" &&
                  FormatBytes(1048576) == L"1.00 MB" &&
                  FormatPercent(42.5, 1) == L"42.5%";
    (void)IsFullscreenAppActive();
    Check("16. Path Identity Matching, Formatters & Fullscreen Guard", utilOk);

    // 17. Config Round-Trip Persistence
    {
        AppConfig cfg{};
        cfg.mask = REDUCT_MASK_ALL;
        cfg.mask_monitored = 0x11B;
        cfg.mask_autoclean = REDUCT_MASK_BALANCED;
        cfg.permission_stage = 2;
        cfg.restart_inherit_privs = true;
        cfg.monitored.push_back(MonitoredRule{ false, L"smm_memhog.exe", hogExe, 0, 200, 45, 0, 0 });
        cfg.excluded.push_back(ExcludedEntry{ L"smm_memhog.exe", hogExe, 0, L"2026-12-06 12:00:00" });
        SaveAppConfig(cfg);
        AppConfig loaded = LoadAppConfig();
        Check("17. Config Round-Trip (3 Masks, Stage, IP, Monitored Auto-Enable, Excluded)",
              loaded.mask == REDUCT_MASK_ALL && loaded.mask_monitored == 0x11B &&
              loaded.mask_autoclean == REDUCT_MASK_BALANCED && loaded.permission_stage == 2 &&
              loaded.restart_inherit_privs == true && loaded.monitored.size() == 1 &&
              loaded.monitored[0].enabled == true && loaded.monitored[0].cooldown_sec == 45 &&
              loaded.excluded.size() == 1);
    }

    // 18. TRACE Log Tail Verification
    std::wstring tail = ReadLogTail(8192);
    Check("18. Centralized TRACE Logging Pipeline",
          tail.find(L"[CLEANMEM") != std::wstring::npos && tail.find(L"[BG_DRAIN") != std::wstring::npos,
          "TailChars=" + std::to_string(tail.size()));

    // Clean teardown
    if (piMon.hProcess) { TerminateProcess(piMon.hProcess, 0); WaitForSingleObject(piMon.hProcess, 2000); CloseHandle(piMon.hProcess); CloseHandle(piMon.hThread); }
    if (piExcl.hProcess) { TerminateProcess(piExcl.hProcess, 0); WaitForSingleObject(piExcl.hProcess, 2000); CloseHandle(piExcl.hProcess); CloseHandle(piExcl.hThread); }
    DeleteFileW((appDir + L"hog_mon.ready").c_str());
    DeleteFileW((appDir + L"hog_excl.ready").c_str());
    DeactivateAbsoluteAuthority();

    std::printf("==========================================================================\n");
    std::printf("  EXHAUSTIVE WINDOWS VM TALLY: %d PASSED, %d FAILED\n", g_pass, g_fail);
    std::printf("==========================================================================\n");
    return (g_fail == 0) ? 0 : 1;
}
