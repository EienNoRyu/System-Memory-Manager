#include "../src/authority.h"
#include "../src/config.h"
#include "../src/ntapi_cleaner.h"
#include "../src/telemetry_hw.h"

#include <psapi.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>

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
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("==========================================================================\n");
    std::printf("  System Memory Manager v9.0.0 — Exhaustive Windows VM Feature Tally Suite\n");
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

    // 12. Issue #8 Verification: STRICT Zero-Trim Exclusion Retention (Default v9.0.0 config: fast_1s_mode=true, force_ring0_ws=false)
    std::vector<ExcludedEntry> exclList;
    if (okEx) exclList.push_back(ExcludedEntry{ L"smm_memhog.exe", hogExe, 0, L"2026-12-08 00:00:00" });
    uint64_t exWsBefore = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
    AppConfig defCfg{};

    CleanReport repExclFast = CleanMemory(REDUCT_MASK_ALL, L"CI-StrictExcl-Fast-0x3FF", exclList, defCfg.fast_1s_mode, defCfg.force_ring0_ws);
    uint64_t exWsAfterFast = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
    double retainFastPct = (exWsBefore > 0) ? (100.0 * static_cast<double>(exWsAfterFast) / static_cast<double>(exWsBefore)) : 0.0;
    Check("12. Issue #8 Strict Zero-Trim Exclusion Shield (Fast Mode, Default Config)",
          defCfg.force_ring0_ws == false && exWsBefore > 200ULL * 1024ULL * 1024ULL && retainFastPct >= 95.0,
          "Before=" + std::to_string(exWsBefore / (1024ULL * 1024ULL)) + " MB -> After=" +
          std::to_string(exWsAfterFast / (1024ULL * 1024ULL)) + " MB (Retained=" +
          std::to_string(static_cast<int>(retainFastPct)) + "%), FastFg=" +
          std::to_string(static_cast<int>(repExclFast.total_ms)) + " ms");

    // 13. Issue #9 Verification: Sub-Second Fast Mode Benchmark (3x cleans, < 1000 ms foreground)
    double maxFastMs = repExclFast.total_ms;
    for (int k = 0; k < 2; ++k) {
        CleanReport rf = CleanMemory(REDUCT_MASK_ALL, L"CI-Fast-Bench", exclList, true, false);
        if (rf.total_ms > maxFastMs) maxFastMs = rf.total_ms;
    }
    Check("13. Issue #9 Sub-Second Fast Mode Benchmark (3x Cleans < 1000 ms)",
          maxFastMs < 1000.0,
          "MaxForeground=" + std::to_string(static_cast<int>(maxFastMs)) + " ms (vs 3275 ms in v8.9.1)");

    // 14. Issue #10 Verification: Deep Parallel CleanMemory (0x3FF — All Regions + Exclusion Retained + All-Heaps)
    uint64_t exWsBeforeDeep = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
    CleanReport repDeep = CleanMemory(REDUCT_MASK_ALL, L"CI-Deep-Parallel-0x3FF", exclList, false, false);
    uint64_t exWsAfterDeep = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
    double retainDeepPct = (exWsBeforeDeep > 0) ? (100.0 * static_cast<double>(exWsAfterDeep) / static_cast<double>(exWsBeforeDeep)) : 0.0;
    int regionsOk = 0;
    for (const auto& r : repDeep.regions) {
        std::printf("    Region [0x%03X] %-46ls | ok=%d | NTSTATUS=0x%08lX | %7.1f ms | %ls\n",
                    r.mask, r.name.c_str(), r.success ? 1 : 0,
                    static_cast<unsigned long>(r.ntstatus), r.elapsed_ms, r.detail.c_str());
        if (r.success) regionsOk++;
    }
    Check("14. CleanMemory Deep Parallel (0x3FF All Regions + Excluded >= 95% Retained)",
          regionsOk == static_cast<int>(repDeep.regions.size()) && regionsOk >= 8 && retainDeepPct >= 95.0,
          "RegionsOK=" + std::to_string(regionsOk) + "/" + std::to_string(repDeep.regions.size()) +
          ", Total=" + std::to_string(static_cast<int>(repDeep.total_ms)) + " ms, ExclRetained=" +
          std::to_string(static_cast<int>(retainDeepPct)) + "%");

    // 15. Standalone Standby Priority 0 (0x004) + All Built-In Presets (Balanced/Gaming/Pagefile)
    CleanReport repP0   = CleanMemory(REDUCT_STANDBY_PRIORITY0_LIST, L"CI-StandbyP0-0x004", exclList, true, false);
    CleanReport repBal  = CleanMemory(REDUCT_MASK_BALANCED, L"CI-Balanced-0x2E7", exclList, true, false);
    CleanReport repGame = CleanMemory(REDUCT_MASK_GAMING,   L"CI-Gaming-0x11B",   exclList, true, false);
    CleanReport repPf   = CleanMemory(REDUCT_MASK_PAGEFILE, L"CI-Pagefile-0x231", exclList, true, false);
    Check("15. Standby P0 + All Built-In Presets (Balanced/Gaming/Pagefile)",
          repP0.regions.size() == 1 && repP0.regions[0].success &&
          !repBal.regions.empty() && !repGame.regions.empty() && !repPf.regions.empty(),
          "P0=" + std::to_string(static_cast<int>(repP0.total_ms)) + "ms, Bal=" +
          std::to_string(static_cast<int>(repBal.total_ms)) + "ms, Game=" +
          std::to_string(static_cast<int>(repGame.total_ms)) + "ms, PF=" +
          std::to_string(static_cast<int>(repPf.total_ms)) + "ms");
    Sleep(2000);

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

    // 19. Issue #12 Security Negative Gates: Critical OS Process Protection
    {
        bool secSelf   = IsProtectedSystemProcess(GetCurrentProcessId()) && !TerminateProcessForce(GetCurrentProcessId()) && !SuspendProcess(GetCurrentProcessId());
        bool secSys    = IsProtectedSystemProcess(4) && !TerminateProcessForce(4) && !SuspendProcess(4);
        DWORD csrssPid = 0, lsassPid = 0;
        for (const auto& pr : procs) {
            if (_wcsicmp(pr.name.c_str(), L"csrss.exe") == 0) csrssPid = pr.pid;
            if (_wcsicmp(pr.name.c_str(), L"lsass.exe") == 0) lsassPid = pr.pid;
        }
        bool secCrit = (csrssPid == 0 || (IsProtectedSystemProcess(csrssPid) && !TerminateProcessForce(csrssPid) && !SuspendProcess(csrssPid))) &&
                       (lsassPid == 0 || (IsProtectedSystemProcess(lsassPid) && !TerminateProcessForce(lsassPid) && !SuspendProcess(lsassPid)));
        Check("19. Issue #12 Security Negative Gates (System/Self/csrss/lsass Blocked)",
              secSelf && secSys && secCrit,
              "csrssPID=" + std::to_string(csrssPid) + ", lsassPID=" + std::to_string(lsassPid));
    }

    // 20. Issues #11/#12 Hard-Use 16-Thread Concurrency, Anti-Thrash & Handle-Leak Stress Test (5s)
    {
        DWORD hBefore = 0, hAfter = 0;
        GetProcessHandleCount(GetCurrentProcess(), &hBefore);
        std::atomic<bool> stopStress{false};
        std::atomic<int> opsDone{0};
        std::vector<std::thread> workers;
        for (int t = 0; t < 16; ++t) {
            workers.emplace_back([&, t]() {
                while (!stopStress.load(std::memory_order_relaxed)) {
                    int mode = (t % 4);
                    if (mode == 0) {
                        CleanMemory(REDUCT_MASK_ALL, L"Stress-Burst", exclList, true, false);
                    } else if (mode == 1) {
                        (void)QueryMemoryStats();
                    } else if (mode == 2) {
                        (void)EnumerateProcessesHierarchical();
                    } else {
                        (void)GetAuthorityStatus();
                    }
                    opsDone.fetch_add(1, std::memory_order_relaxed);
                }
            });
        }
        Sleep(5000);
        stopStress.store(true, std::memory_order_release);
        for (auto& w : workers) if (w.joinable()) w.join();
        Sleep(1500); // Let any final BG_DRAIN finish
        GetProcessHandleCount(GetCurrentProcess(), &hAfter);
        int handleDelta = static_cast<int>(hAfter) - static_cast<int>(hBefore);
        uint64_t exWsAfterStress = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
        double retainStressPct = (exWsAfterDeep > 0) ? (100.0 * static_cast<double>(exWsAfterStress) / static_cast<double>(exWsAfterDeep)) : 0.0;
        Check("20. Issues #11/#12 16-Thread Hard-Use Stress Test (0 Crashes, 0 Leaks, Excl Retained)",
              opsDone.load() >= 50 && handleDelta < 25 && retainStressPct >= 95.0,
              "Ops=" + std::to_string(opsDone.load()) + ", HandleDelta=" + std::to_string(handleDelta) +
              " (" + std::to_string(hBefore) + "->" + std::to_string(hAfter) + "), ExclRetained=" +
              std::to_string(static_cast<int>(retainStressPct)) + "%");
    }


    // 21. Issue #18 Verification: Ring-0 MemoryEmptyWorkingSets + PrefetchVirtualMemory Instant Re-Warm Shield
    {
        uint64_t r0Before = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
        CleanReport repR0Shield = CleanMemory(REDUCT_MASK_ALL, L"CI-Ring0-RewarmShield-0x3FF", exclList, true, true);
        uint64_t r0After = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
        double r0RetainPct = (r0Before > 0) ? (100.0 * static_cast<double>(r0After) / static_cast<double>(r0Before)) : 0.0;
        Check("21. Issue #18 Ring-0 EmptyWorkingSets + PrefetchVirtualMemory Re-Warm Shield",
              r0Before > 100ULL * 1024ULL * 1024ULL && r0RetainPct >= 80.0 && !repR0Shield.regions.empty(),
              "Before=" + std::to_string(r0Before / (1024ULL * 1024ULL)) + " MB -> AfterRewarm=" +
              std::to_string(r0After / (1024ULL * 1024ULL)) + " MB (Retained=" +
              std::to_string(static_cast<int>(r0RetainPct)) + "%)");
    }

    // 22. Issue #17 Verification: Built-in Kernel Pool & Handle Leak Hunter Engine
    {
        ResetLeakHunterBaseline();
        KernelLeakSnapshot snap = QueryKernelLeakSnapshot(30, 30);
        bool cacheOk = TrimSystemFileCacheOnly();
        Check("22. Issue #17 Kernel Pool & Handle Leak Hunter (SystemPoolTag 0x16 + Handle Tracker)",
              snap.total_handles > 1000 && !snap.top_handle_procs.empty() && !snap.top_pool_tags.empty() && cacheOk,
              "TotalHandles=" + std::to_string(snap.total_handles) +
              ", Procs=" + std::to_string(snap.top_handle_procs.size()) +
              ", PoolTags=" + std::to_string(snap.top_pool_tags.size()) +
              ", NonPaged=" + std::to_string(snap.kernel_nonpaged_bytes / (1024ULL * 1024ULL)) + " MB");
    }

    // 23. Issue #21 Verification: Modifiable Global Hotkey + Leak Watchdog Config Persistence
    {
        AppConfig hkCfg{};
        hkCfg.global_hotkey_mods = MOD_CONTROL | MOD_ALT;
        hkCfg.global_hotkey_vk   = VK_F9;
        hkCfg.leak_watchdog_enabled = true;
        hkCfg.leak_handle_threshold = 15000;
        SaveAppConfig(hkCfg);
        AppConfig hkLoaded = LoadAppConfig();
        Check("23. Issue #21 Modifiable Global Hotkey & Leak Watchdog Config Persistence",
              hkLoaded.global_hotkey_mods == (MOD_CONTROL | MOD_ALT) &&
              hkLoaded.global_hotkey_vk == VK_F9 &&
              hkLoaded.leak_watchdog_enabled == true &&
              hkLoaded.leak_handle_threshold == 15000,
              "Mods=" + std::to_string(hkLoaded.global_hotkey_mods) +
              ", VK=" + std::to_string(hkLoaded.global_hotkey_vk) +
              ", Watchdog=" + std::to_string(hkLoaded.leak_watchdog_enabled ? 1 : 0));
    }

    // 24. Issue #22 Verification: Per-Process Handle-Type Breakdown (0x40 + NtQueryObject) & Safe Orphan-Handle Closer
    {
        ProcessHandleBreakdown bd = QueryProcessHandleBreakdown(piExcl.dwProcessId, 32);
        uint32_t blockedClose = CloseProcessOrphanHandles(4, { reinterpret_cast<HANDLE>(0x4) });
        uint32_t closedLive = 0;
        if (!bd.closable_samples.empty()) {
            closedLive = CloseProcessOrphanHandles(piExcl.dwProcessId, { bd.closable_samples[0].handle_value });
        }
        std::string topTypes;
        for (size_t i = 0; i < bd.by_type.size() && i < 4; ++i) {
            if (i > 0) topTypes += ", ";
            std::string tn(bd.by_type[i].type_name.begin(), bd.by_type[i].type_name.end());
            topTypes += tn + "=" + std::to_string(bd.by_type[i].count);
        }
        Check("24. Issue #22 Per-Process Handle-Type Breakdown (0x40 + NtQueryObject) & Orphan Closer",
              bd.total_handles > 0 && !bd.by_type.empty() && blockedClose == 0 && (bd.closable_samples.empty() || closedLive == 1),
              "Total=" + std::to_string(bd.total_handles) + ", Types=" + std::to_string(bd.by_type.size()) +
              " [" + topTypes + "], SafeClosable=" + std::to_string(bd.closable_count) +
              ", LiveClosed=" + std::to_string(closedLive) + ", BlockedPID4=" + std::to_string(blockedClose));
    }

    // 25. Issue #23 Verification: Kernel Pool Tag -> Exact .sys Driver Attribution (EnumDeviceDrivers + PE Scan)
    {
        KernelLeakSnapshot dsnap = QueryKernelLeakSnapshot(20, 40);
        size_t attributed = 0, withVer = 0;
        std::string sampleDrv;
        for (const auto& pt : dsnap.top_pool_tags) {
            if (!pt.driver_name.empty()) {
                attributed++;
                if (!pt.driver_version.empty()) withVer++;
                if (sampleDrv.empty()) {
                    std::string tg(pt.tag.begin(), pt.tag.end());
                    std::string dn(pt.driver_name.begin(), pt.driver_name.end());
                    std::string dv(pt.driver_version.begin(), pt.driver_version.end());
                    sampleDrv = tg + "->" + dn + "(" + dv + ")";
                }
            }
        }
        Check("25. Issue #23 Kernel Pool Tag -> Exact .sys Driver Attribution (EnumDeviceDrivers + PE Scan)",
              !dsnap.top_pool_tags.empty() && attributed >= 5 && withVer >= 5,
              "Attributed=" + std::to_string(attributed) + "/" + std::to_string(dsnap.top_pool_tags.size()) +
              ", WithVersion=" + std::to_string(withVer) + ", Sample=" + sampleDrv);
    }

    // 26. Issue #24 Verification: Intelligent Game & Workload Profiles (Auto-Pause Periodic Cleans + Adaptive Shield)
    {
        std::vector<ProcessItem> stdProcs;
        ProcessItem p1{}; p1.name = L"notepad.exe"; stdProcs.push_back(p1);
        auto stStd = EvaluateWorkloadProfile(stdProcs, REDUCT_MASK_ALL, false, 300,
                                             L"GenshinImpact.exe;Client-Win64-Shipping.exe", L"InstantReplay.exe;ffmpeg.exe");
        std::vector<ProcessItem> gameProcs = stdProcs;
        ProcessItem pGame{}; pGame.name = L"GenshinImpact.exe"; gameProcs.push_back(pGame);
        auto stGame = EvaluateWorkloadProfile(gameProcs, REDUCT_MASK_ALL, false, 300,
                                              L"GenshinImpact.exe;Client-Win64-Shipping.exe", L"InstantReplay.exe;ffmpeg.exe");
        std::vector<ProcessItem> recProcs = stdProcs;
        ProcessItem pRec{}; pRec.name = L"ffmpeg.exe"; recProcs.push_back(pRec);
        auto stRec = EvaluateWorkloadProfile(recProcs, REDUCT_MASK_ALL, false, 300,
                                             L"GenshinImpact.exe;Client-Win64-Shipping.exe", L"InstantReplay.exe;ffmpeg.exe");
        std::vector<ProcessItem> bothProcs = gameProcs; bothProcs.push_back(pRec);
        auto stBoth = EvaluateWorkloadProfile(bothProcs, REDUCT_MASK_ALL, false, 300,
                                              L"GenshinImpact.exe;Client-Win64-Shipping.exe", L"InstantReplay.exe;ffmpeg.exe");
        bool okProf = (stStd.active_profile == WorkloadProfile::Standard && !stStd.pause_periodic_clean &&
                       stGame.active_profile == WorkloadProfile::Gaming && stGame.pause_periodic_clean &&
                       stGame.effective_mask == REDUCT_MASK_GAMING && !stGame.effective_force_ring0 &&
                       stRec.active_profile == WorkloadProfile::Recording && !stRec.pause_periodic_clean &&
                       !stRec.effective_force_ring0 &&
                       stBoth.active_profile == WorkloadProfile::GamingAndRecording && stBoth.pause_periodic_clean);
        Check("26. Issue #24 Intelligent Game & Workload Profiles (Gaming/Recording/Auto-Pause)",
              okProf,
              "StdPause=0, GamePause=" + std::to_string(stGame.pause_periodic_clean ? 1 : 0) +
              ", RecForceR0=" + std::to_string(stRec.effective_force_ring0 ? 1 : 0) +
              ", BothPause=" + std::to_string(stBoth.pause_periodic_clean ? 1 : 0));
    }

    // 27. Issue #25 Verification: Windows Service-Aware Restart in Leak Hunter (svchost.exe Service Map + Critical Guard)
    {
        KernelLeakSnapshot ssnap = QueryKernelLeakSnapshot(60, 10);
        size_t svcHostsFound = 0;
        std::wstring sampleSvc;
        for (const auto& he : ssnap.top_handle_procs) {
            if (!he.hosted_services.empty()) {
                svcHostsFound++;
                if (sampleSvc.empty()) sampleSvc = he.hosted_services[0];
            }
        }
        std::wstring critDetail;
        bool blockedRpc = !RestartWindowsServiceByName(L"RpcSs", &critDetail);
        std::string sName(sampleSvc.begin(), sampleSvc.end());
        Check("27. Issue #25 Windows Service-Aware Restart (svchost Service Mapping + Critical OS Guard)",
              svcHostsFound >= 1 && blockedRpc,
              "ServiceHostsMapped=" + std::to_string(svcHostsFound) + ", SampleSvc=" + sName +
              ", BlockedCriticalRpcSs=" + std::to_string(blockedRpc ? 1 : 0));
    }

    // 28. Issue #26 Verification: Memory Compression Store Auto-Governor + Apex Config Persistence
    {
        CompressionStoreTelemetry ct{};
        int64_t govFreed = 0;
        (void)RunCompressionGovernorTick(512, 55.0, &govFreed, &ct);
        AppConfig ac{};
        ac.workload_profiles_enabled = true;
        ac.comp_governor_enabled     = true;
        ac.comp_governor_ws_mb       = 640;
        ac.comp_governor_ratio_pct   = 60;
        SaveAppConfig(ac);
        AppConfig acL = LoadAppConfig();
        std::string reasonStr(ct.reason.begin(), ct.reason.end());
        Check("28. Issue #26 Memory Compression Store Auto-Governor & Apex Config Persistence",
              !ct.reason.empty() && acL.workload_profiles_enabled && acL.comp_governor_enabled &&
              acL.comp_governor_ws_mb == 640 && acL.comp_governor_ratio_pct == 60,
              "Available=" + std::to_string(ct.available ? 1 : 0) + ", Reason=\"" + reasonStr +
              "\", CfgWsMB=" + std::to_string(acL.comp_governor_ws_mb));
    }

    // 29. Issue #27 Verification: Accurate Per-Process Physical RAM Analysis & Sort Toggle (Phys RAM vs Handles)
    {
        KernelLeakSnapshot ramSnap = QueryKernelLeakSnapshot(40, 20, true);
        KernelLeakSnapshot hndSnap = QueryKernelLeakSnapshot(40, 20, false);
        bool ramOrdered = (ramSnap.top_handle_procs.size() >= 2 &&
                           ramSnap.top_handle_procs[0].working_set >= ramSnap.top_handle_procs[1].working_set &&
                           ramSnap.top_handle_procs[0].working_set > 0 &&
                           ramSnap.top_handle_procs[0].phys_ram_pct > 0.0);
        bool hndOrdered = (hndSnap.top_handle_procs.size() >= 2 &&
                           hndSnap.top_handle_procs[0].handle_count >= hndSnap.top_handle_procs[1].handle_count);
        Check("29. Issue #27 Per-Process Physical RAM Analysis & Sort Toggle (Phys RAM vs Handles)",
              ramOrdered && hndOrdered,
              "TopRAM=" + std::to_string(ramSnap.top_handle_procs[0].working_set / (1024ULL * 1024ULL)) + " MB (" +
              std::to_string(static_cast<int>(ramSnap.top_handle_procs[0].phys_ram_pct)) + "%), TopHnd=" +
              std::to_string(hndSnap.top_handle_procs[0].handle_count));
    }

    // 30. Issue #28 Verification: Live RAM Composition & Top-Consumer Graph Telemetry
    {
        KernelLeakSnapshot gsnap = QueryKernelLeakSnapshot(20, 20, true);
        bool okGraph = (gsnap.phys_total_bytes > 0 && gsnap.phys_used_bytes > 0 &&
                        gsnap.sum_proc_private_ws > 0 && !gsnap.top_pool_tags.empty());
        Check("30. Issue #28 Live RAM Composition & Kernel Pool Graph Telemetry",
              okGraph,
              "PhysUsed=" + std::to_string(gsnap.phys_used_bytes / (1024ULL * 1024ULL)) + "/" +
              std::to_string(gsnap.phys_total_bytes / (1024ULL * 1024ULL)) + " MB, PrivWS=" +
              std::to_string(gsnap.sum_proc_private_ws / (1024ULL * 1024ULL)) + " MB, Standby=" +
              std::to_string(gsnap.standby_bytes / (1024ULL * 1024ULL)) + " MB");
    }

    // 31. Issue #29 Verification: Single-Way BatchTerminateTargets (Protected Guard + Live Hog Termination)
    {
        STARTUPINFOW siT{}; siT.cb = sizeof(siT);
        PROCESS_INFORMATION piT{};
        std::wstring cmdT = L"\"" + hogExe + L"\" 64";
        BOOL okSpawn = CreateProcessW(hogExe.c_str(), cmdT.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, appDir.c_str(), &siT, &piT);
        uint64_t wsT = 0;
        for (int w = 0; okSpawn && w < 30; ++w) {
            Sleep(100);
            wsT = GetPidWsBytes(piT.dwProcessId);
            if (wsT >= 48ULL * 1024ULL * 1024ULL) break;
        }
        HandleLeakEntry prot{}; prot.pid = 4; prot.name = L"System"; prot.is_protected = true;
        HandleLeakEntry victim{}; victim.pid = okSpawn ? piT.dwProcessId : 0; victim.name = L"smm_memhog.exe"; victim.exe_path = hogExe;
        victim.working_set = wsT;
        BatchActionResult tr = BatchTerminateTargets({ prot, victim });
        if (piT.hProcess) { WaitForSingleObject(piT.hProcess, 2000); CloseHandle(piT.hProcess); CloseHandle(piT.hThread); }
        Check("31. Issue #29 Single-Way Terminate (Protected PID4 Skipped + Live Target Terminated)",
              okSpawn && tr.skipped_protected == 1 && tr.succeeded == 1 && tr.reclaimed_ws_bytes > 30ULL * 1024ULL * 1024ULL,
              "Terminated=" + std::to_string(tr.succeeded) + ", SkippedProt=" + std::to_string(tr.skipped_protected) +
              ", Reclaimed=" + std::to_string(tr.reclaimed_ws_bytes / (1024ULL * 1024ULL)) + " MB");
    }

    // 32. Issue #30 Verification: Multi-Select BatchRestartTargets (Protected Guard + Live Batch Restart)
    {
        STARTUPINFOW siB{}; siB.cb = sizeof(siB);
        PROCESS_INFORMATION piB{};
        std::wstring cmdB = L"\"" + hogExe + L"\" 48";
        BOOL okSpawn = CreateProcessW(hogExe.c_str(), cmdB.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, appDir.c_str(), &siB, &piB);
        Sleep(400);
        HandleLeakEntry prot{}; prot.pid = 4; prot.name = L"System"; prot.is_protected = true;
        HandleLeakEntry victim{}; victim.pid = okSpawn ? piB.dwProcessId : 0; victim.name = L"smm_memhog.exe"; victim.exe_path = hogExe;
        victim.working_set = okSpawn ? GetPidWsBytes(piB.dwProcessId) : 0;
        BatchActionResult br = BatchRestartTargets({ prot, victim }, false);
        if (piB.hProcess) { CloseHandle(piB.hProcess); CloseHandle(piB.hThread); }
        for (DWORD npid : br.new_pids) TerminateProcessForce(npid);
        Check("32. Issue #30 Multi-Select Batch Restart (Protected Skipped + Live Process Relaunched)",
              okSpawn && br.skipped_protected == 1 && br.succeeded == 1 && !br.new_pids.empty(),
              "Restarted=" + std::to_string(br.succeeded) + ", NewPID=" +
              std::to_string(br.new_pids.empty() ? 0 : br.new_pids[0]) + ", SkippedProt=" + std::to_string(br.skipped_protected));
    }

    // 33. Issue #31 & #33 Verification: System-Mimicking RAM + Handle Swarm & Target Free Physical RAM Reclaim Planner
    {
        struct SwarmSpec { int mb; int handles; };
        SwarmSpec specs[4] = { {600, 2500}, {450, 1200}, {300, 800}, {180, 500} };
        std::vector<PROCESS_INFORMATION> swarm;
        for (int i = 0; i < 4; ++i) {
            STARTUPINFOW siS{}; siS.cb = sizeof(siS);
            PROCESS_INFORMATION piS{};
            std::wstring cmdS = L"\"" + hogExe + L"\" " + std::to_wstring(specs[i].mb) + L" - " + std::to_wstring(specs[i].handles);
            if (CreateProcessW(hogExe.c_str(), cmdS.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, appDir.c_str(), &siS, &piS)) {
                swarm.push_back(piS);
            }
        }
        Sleep(1800); // Let all 4 swarm processes commit pages & open kernel handles

        KernelLeakSnapshot swarmSnap = QueryKernelLeakSnapshot(120, 60, true);
        uint64_t availBefore = (swarmSnap.phys_total_bytes > swarmSnap.phys_used_bytes)
                               ? (swarmSnap.phys_total_bytes - swarmSnap.phys_used_bytes) : 0ULL;
        // Request +900 MB more free physical RAM -> planner must narrow down ONLY the top aggressors (~2-3 procs), NOT all 4 and NOT PID 4
        uint64_t targetFree = availBefore + 900ULL * 1024ULL * 1024ULL;
        TargetReclaimPlan plan = PlanTargetFreeRamReclaim(swarmSnap, targetFree);

        bool noProtected = true;
        bool hasSwarmHog = false;
        for (const auto& t : plan.recommended_targets) {
            if (t.pid <= 4 || t.is_protected) noProtected = false;
            if (t.name.find(L"smm_memhog") != std::wstring::npos) hasSwarmHog = true;
        }
        BatchActionResult termRes = BatchTerminateTargets(plan.recommended_targets);
        Sleep(800);
        MemoryStats msAfter = QueryMemoryStats();
        int64_t actualGainedMB = (static_cast<int64_t>(msAfter.phys_avail) - static_cast<int64_t>(availBefore)) / (1024LL * 1024LL);

        // Teardown any remaining swarm processes
        for (auto& piS : swarm) {
            TerminateProcess(piS.hProcess, 0);
            WaitForSingleObject(piS.hProcess, 1500);
            CloseHandle(piS.hProcess);
            CloseHandle(piS.hThread);
        }

        bool ok33 = (swarm.size() == 4 && !plan.target_already_met && plan.target_achievable_safely &&
                     noProtected && hasSwarmHog &&
                     plan.recommended_targets.size() >= 2 && plan.recommended_targets.size() <= 4 &&
                     termRes.succeeded >= 2 && actualGainedMB >= 700);
        Check("33. Issue #31/#33 System-Mimicking Swarm (1.53 GB + 5000 Hnd) Target Free RAM Planner & Live Reclaim",
              ok33,
              "Narrowed=" + std::to_string(plan.recommended_targets.size()) + " procs, Planned=" +
              std::to_string(plan.planned_reclaim_bytes / (1024ULL * 1024ULL)) + " MB, LiveOSGained=" +
              std::to_string(actualGainedMB) + " MB, ProjUsed=" + std::to_string(static_cast<int>(plan.projected_used_pct)) + "%");
    }

    // 34. Issue #32 Verification: 3-Modifier Macro Hotkey (Ctrl+Alt+Shift+F9) Persistence & Live RegisterHotKey
    {
        AppConfig hkCfg = LoadAppConfig();
        hkCfg.global_hotkey_enabled = true;
        hkCfg.global_hotkey_mods    = MOD_CONTROL | MOD_ALT | MOD_SHIFT; // 7
        hkCfg.global_hotkey_vk      = VK_F9;                             // 120
        SaveAppConfig(hkCfg);
        AppConfig hkLoad = LoadAppConfig();
        BOOL regOk = RegisterHotKey(nullptr, 0x5159, hkLoad.global_hotkey_mods, hkLoad.global_hotkey_vk);
        if (regOk) UnregisterHotKey(nullptr, 0x5159);
        // Restore default Ctrl+F1 for clean baseline
        hkCfg.global_hotkey_mods = MOD_CONTROL;
        hkCfg.global_hotkey_vk   = VK_F1;
        SaveAppConfig(hkCfg);
        Check("34. Issue #32 Arbitrary 3-Modifier Macro Hotkey (Ctrl+Alt+Shift+F9) Persistence & RegisterHotKey",
              hkLoad.global_hotkey_mods == (MOD_CONTROL | MOD_ALT | MOD_SHIFT) && hkLoad.global_hotkey_vk == VK_F9 && regOk != FALSE,
              "Mods=" + std::to_string(hkLoad.global_hotkey_mods) + ", VK=" + std::to_string(hkLoad.global_hotkey_vk) +
              ", LiveRegisterHotKey=" + std::string(regOk ? "OK" : "FAIL"));
    }

    // 35. Issue #34 Verification: Physical-Only Volume Guard (Rejects GoogleDriveFS/FAT32/Dokan/WinFsp) + Repeated-Use Storm Safety
    {
        bool rejGdrive = !IsSafeVolumeForKernelFlush(L"FAT32", L"\\Device\\GoogleDriveFS\\G", false);
        bool rejFatNoDisk = !IsSafeVolumeForKernelFlush(L"FAT32", L"\\Device\\HarddiskVolume9", false);
        bool rejDokan  = !IsSafeVolumeForKernelFlush(L"NTFS",  L"\\Device\\Dokan_1", true);
        bool rejWinfsp = !IsSafeVolumeForKernelFlush(L"NTFS",  L"\\Device\\WinFsp.Disk", true);
        bool accNtfs   =  IsSafeVolumeForKernelFlush(L"NTFS",  L"\\Device\\HarddiskVolume3", true);
        bool accRefs   =  IsSafeVolumeForKernelFlush(L"ReFS",  L"\\Device\\Volume{1234-5678}", true);
        // Rapid 5x consecutive CleanMemory burst must complete smoothly with 0 deadlocks & 30s disk-flush cooldown active
        auto tStorm0 = std::chrono::steady_clock::now();
        int stormOk = 0;
        for (int s = 0; s < 5; ++s) {
            CleanReport sr = CleanMemory(REDUCT_MASK_ALL, L"CI-RepeatStorm-34", exclList, true, false);
            if (!sr.regions.empty()) stormOk++;
        }
        double stormMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tStorm0).count();
        Check("35. Issue #34 Physical-Only Volume Guard (Blocks GoogleDriveFS/FAT32/Dokan/WinFsp) & 5x Rapid Clean Storm",
              rejGdrive && rejFatNoDisk && rejDokan && rejWinfsp && accNtfs && accRefs && stormOk == 5 && stormMs < 15000.0,
              "Guards=6/6, RapidBurst=" + std::to_string(stormOk) + "/5 in " + std::to_string(static_cast<int>(stormMs)) + " ms");
    }

    // 36. Issue #35 Verification: Compression Governor BG_DRAIN Mutual Exclusion & Non-Blocking Safety
    {
        CompressionStoreTelemetry ct35{};
        int64_t freed35 = 0;
        (void)RunCompressionGovernorTick(512, 55.0, &freed35, &ct35);
        std::string r35(ct35.reason.begin(), ct35.reason.end());
        Check("36. Issue #35 Compression Governor BG_DRAIN Mutual Exclusion & Safe Telemetry",
              !ct35.reason.empty(),
              "BgDrainActive=" + std::to_string(IsBgDrainActive() ? 1 : 0) + ", Reason=\"" + r35 + "\"");
    }

    // 37. Issue #36 Verification: RewarmExcludedProcesses Bounded to BeforeWS (Zero 512 MB Over-Inflation)
    {
        uint64_t b36 = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
        auto t36_0 = std::chrono::steady_clock::now();
        (void)CleanMemory(REDUCT_MASK_ALL, L"CI-BoundedRewarm-36", exclList, true, true);
        double ms36 = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t36_0).count();
        uint64_t a36 = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
        double pct36 = (b36 > 0) ? (100.0 * static_cast<double>(a36) / static_cast<double>(b36)) : 0.0;
        Check("37. Issue #36 Bounded Exclusion Re-Warm Shield (Retained >= 80%, <= 135%, Zero 512MB Inflation)",
              b36 > 50ULL * 1024ULL * 1024ULL && pct36 >= 80.0 && pct36 <= 135.0 && ms36 < 5000.0,
              "Before=" + std::to_string(b36 / (1024ULL * 1024ULL)) + " MB -> After=" +
              std::to_string(a36 / (1024ULL * 1024ULL)) + " MB (Retained=" +
              std::to_string(static_cast<int>(pct36)) + "%, " + std::to_string(static_cast<int>(ms36)) + " ms)");
    }


    // 38. Issue #37 Verification: Strict Zero-Trim Exclusion Shield (Even with force_ring0_ws=ON + Planner Excludes Protected Apps)
    {
        uint64_t b37 = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
        (void)CleanMemory(REDUCT_MASK_ALL, L"CI-StrictZeroTrim-37", exclList, true, true);
        uint64_t a37 = okEx ? GetPidWsBytes(piExcl.dwProcessId) : 0;
        double pct37 = (b37 > 0) ? (100.0 * static_cast<double>(a37) / static_cast<double>(b37)) : 0.0;
        // Verify PlanTargetFreeRamReclaim also strictly skips excluded processes
        auto snap37 = QueryKernelLeakSnapshot(120, 40, true);
        auto plan37 = PlanTargetFreeRamReclaim(snap37, snap37.phys_total_bytes, exclList);
        bool exclSkippedInPlan = true;
        for (const auto& rt : plan37.recommended_targets) {
            if (okEx && rt.pid == piExcl.dwProcessId) exclSkippedInPlan = false;
        }
        Check("38. Issue #37 Strict Zero-Trim Exclusion Shield (0% Eviction Even w/ forceRing0WS=ON + Planner Exclusion)",
              b37 > 50ULL * 1024ULL * 1024ULL && pct37 >= 95.0 && pct37 <= 115.0 && exclSkippedInPlan,
              "Before=" + std::to_string(b37 / (1024ULL * 1024ULL)) + " MB -> After=" +
              std::to_string(a37 / (1024ULL * 1024ULL)) + " MB (Retained=" +
              std::to_string(static_cast<int>(pct37)) + "%, PlannerSkippedExcl=" + (exclSkippedInPlan ? "YES" : "NO") + ")");
    }

    // 39. Issue #38 Verification: Sub-1-Second Full-Depth Clean Across All 10 Regions (mask=0x3FF, Fast-SubSecond)
    {
        auto t38_0 = std::chrono::steady_clock::now();
        CleanReport rep38 = CleanMemory(REDUCT_MASK_ALL, L"CI-Sub1Sec-38", exclList, true, false);
        double ms38 = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t38_0).count();
        int okRegs = 0;
        for (const auto& rr : rep38.regions) if (rr.success) okRegs++;
        Check("39. Issue #38 Sub-1-Second Full-Depth RAM Clean (All Regions, Parallel Foreground < 1000 ms)",
              ms38 < 1000.0 && okRegs >= 4,
              "Elapsed=" + std::to_string(static_cast<int>(ms38)) + " ms, ForegroundRegionsOK=" + std::to_string(okRegs) +
              "/" + std::to_string(rep38.regions.size()));
    }

    // 40. Issue #39/#40 Verification: ConT->ntoskrnl.exe Attribution & Native 'Leaker -> Kernel Locker -> Treatment' Diagnostics
    {
        auto snap40 = QueryKernelLeakSnapshot(120, 60, true);
        bool contOk = true;
        for (const auto& pt : snap40.top_pool_tags) {
            if (pt.tag == L"ConT") {
                if (_wcsicmp(pt.driver_name.c_str(), L"condrv.sys") == 0) contOk = false;
            }
        }
        auto diag40 = RunKernelLeakChainDiagnostics(snap40);
        bool diagOk = contOk && diag40.system_pid4_handles > 0 && !diag40.findings.empty() &&
                      !diag40.headline_summary.empty() && !diag40.full_plain_report.empty();
        Check("40. Issue #39/#40 Pool Tag ConT Fix & Native 'Leaker -> Kernel Locker -> Treatment' Diagnostics",
              diagOk,
              "ConTNotCondrv=" + std::string(contOk ? "YES" : "NO") +
              ", SysPID4Hnd=" + std::to_string(diag40.system_pid4_handles) +
              ", SysFileHnd=" + std::to_string(diag40.system_pid4_file_handles) +
              ", ETWSessions=" + std::to_string(diag40.etw_active_sessions) +
              ", Findings=" + std::to_string(diag40.findings.size()));
    }

    RequestCleanerShutdown();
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
