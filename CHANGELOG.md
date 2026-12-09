## v9.4.1 — Critical System Hang/Crash & Repeated-Use Stability Release (Issues #34–#36)
- **Fixed System Hang/Crash After Repeated Usage (#34):** Added strict physical-backing volume validation (`IsSafeVolumeForKernelFlush` via `QueryDosDeviceW` + `IOCTL_STORAGE_GET_DEVICE_NUMBER`) to skip virtual/FUSE/cloud/Google DriveFS/Dokan/WinFsp/FAT32 mounts during `VOLFLUSH`, switched verified physical NTFS volume flushing to sequential execution with a `2500 ms` per-volume timeout + `CancelSynchronousIo`, raised the `BG_DRAIN` heavy disk-flush anti-thrash cooldown from `3s` to `30s`, and added a `BG_DRAIN` GUI watchdog so Clean buttons never stay permanently stuck.
- **Fixed Compression Governor UI-Thread Block & `BG_DRAIN` Race (#35):** Offloaded `RunCompressionGovernorTick` from the Win32 `WM_TIMER` GUI main thread onto a lightweight background worker thread and added mutual exclusion with `CleanMemory` / `BG_DRAIN` (eliminating `NTSTATUS=0xC0000476` races).
- **Fixed Exclusion Shield Working Set Over-Inflation & Foreground Stall (#36):** Bounded `CaptureExcludedHotRanges` and `RewarmExcludedProcesses` tightly to `BeforeWS` (prioritizing `MEM_PRIVATE` ranges and stopping once live WS reaches `>= 98%` of `BeforeWS`), eliminating 512 MB / 711% WS inflation and 4–14s foreground stalls while preserving Hard-WS Exclusion Shield retention.

## [v9.5.0] — 2026-12-09 (Strict Zero-Trim Exclusion Shield, Sub-1-Second Parallel Full-Depth Clean & Native Leak Chain Attribution Center)
- **Strict Zero-Trim Exclusion Shield ([#37](https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/issues/37)):**
  - Whenever any excluded or purge-protected application is running, `CleanMemory()` now unconditionally bypasses global Ring-0 `MemoryEmptyWorkingSets` (which ignores `HARDWS_MIN` and previously stripped excluded apps by 85–95% with progressive WS bleed) and routes through 16-worker Exclusion-Safe `ParallelTrimProcesses` (`0.0%` momentary eviction, `~100%` true retention, `0 ms` Re-Warm overhead).
  - Fixed `EvaluateWorkloadProfile()` so `Gaming` / `Recording` / `Gaming+Rec` profiles never override `effective_force_ring0 = true`.
  - Added empirical `BeforeWS -> AfterCleanWS (Retained %)` post-clean verification logging for every running excluded app, and updated `PlanTargetFreeRamReclaim()` so excluded/purge-protected apps are never auto-selected by the Reclaim Planner.
- **Sub-1-Second Full-Depth RAM Cleaning Across All 10 Regions ([#38](https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/issues/38)):**
  - Parallelized `Fast-SubSecond` foreground regions (`CompressionStore 0x100`, `SystemFileCache 0x002`, 16-worker Exclusion-Safe `WorkingSet 0x001`, and `VirtualRAM 0x200`) concurrently, followed immediately by `StandbyListAll 0x008` / `StandbyP0 0x004`, while eliminating 6 redundant intermediate `QueryMemoryStats()` calls and 740 redundant per-process `GetProcessMemoryInfo` syscalls.
  - Parallelized `BG_DRAIN` (`CombinePhysicalMemory 0x020`, `MemoryFlushModifiedList 0x010`, `RegistryReconciliation 0x040`, and physical-only `VolFlush 0x080` concurrently) and eliminated the 25-second `Draining Modified Pages...` UI button lockout.
- **Accurate Kernel Pool Tag Attribution ([#39](https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/issues/39)):**
  - Fixed `ConT` misattribution (`condrv.sys` -> `ntoskrnl.exe` Contiguous Driver Physical Memory DMA/GPU/NIC) and expanded driver & plain-language hints for `MPsc` (`WdFilter.sys`), `FIcs` (`fileinfo.sys`), `Fecf` (`netio.sys`), `NtxF`/`NtFU`/`NtfF` (`ntfs.sys`), `smNp`/`smCB`/`smBt` (`rdyboost.sys`), and `EtwB`/`EtwD` (`ntoskrnl.exe`).
- **Native Integrated "Leaker -> Kernel Locker -> Treatment" Diagnostics Center ([#40](https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/issues/40)):**
  - Built native Ring-0 `RunKernelLeakChainDiagnostics()` combining `System (PID 4)` handle-type breakdown (`SystemExtendedHandleInformation 0x40`), live ETW trace session auditing (`advapi32!QueryAllTracesW`), Kernel Pool Tag / `.sys` driver correlation, and live user-mode handle-leaker detection.
  - Integrated a live plain-language diagnosis banner + `Leak Chain Diag` button + custom dark-themed **Kernel Leak Attribution & Treatment Center** dialog in Tab 7 (Leak Hunter) with `Copy Treatment Cmd` and `Export Report (.txt)`.

## [v9.4.0] - 2026-12-08
### Added
- **Target Free Physical RAM Reclaim Planner (`Tab 7 — Leak Hunter`, Issue #31):**
  - Added interactive **Target Free RAM (GB)** input box, **`75% Free`** (`~25%` used) & **`80% Free`** (`~20%` used) one-click presets, **`Plan Reclaim`**, and **`Execute Plan`** buttons directly above the live RAM graphs.
  - Implemented `PlanTargetFreeRamReclaim()` in `ntapi_cleaner.cpp` to calculate the exact physical RAM deficit, rank non-protected RAM + high-handle aggressors, narrow down the minimum set of processes to restart/terminate to hit the user's target, auto-check them in `listLeakProcs`, render an emerald target-free marker line on the Physical RAM Breakdown bar, and transparently disclose any kernel-locked non-reclaimable floor.
- **Keypress / Macro-Recording Global Hotkey Capture (`Tab 5 — Settings`, Issue #32):**
  - Replaced rigid modifier/key dropdowns with a flexible **`Record Hotkey`** macro-capture control + **`Reset`** button.
  - Intercepts `WM_KEYDOWN`/`WM_SYSKEYDOWN`/`WM_KEYUP`/`WM_SYSKEYUP` in `wWinMain` during recording to capture arbitrary 0–4 modifier combinations (`Ctrl`, `Alt`, `Shift`, `Win`) with any virtual key (`F1–F24`, `A–Z`, `0–9`, `Numpad`, `Space`, `Navigation`, `OEM`), live real-time modifier preview, `Esc` cancel, live `RegisterHotKey` conflict detection, and `config.ini` persistence.
- **System-Mimicking Windows VM Stress & LBBDSA Verification (Issue #33):**
  - Upgraded `smm_memhog.cpp` to allocate both real committed Physical RAM and thousands of real Windows kernel handles (`CreateEventW`), verifying `34/34` Ring-0 & Planner tests, `15` live Windows GUI screenshots, and MP4 video recordings on `windows-latest` (`0` compiler warnings, `0` CI annotations).

## [v9.3.0] — 2026-12-08 (RAM Analyzer, Live Interactive Graphs, Terminate & Batch Restart)
### Added
- **Accurate Per-Process Physical RAM Analyzer & Sort Toggle (#27):** Tab 7 now analyzes and displays each process's exact Physical RAM (`WorkingSetSize`), Private Working Set, and `% of Total Physical RAM` alongside Handles and NonPaged Pool, with a one-click `Sort: Phys RAM` / `Sort: Handles` toggle.
- **Live 3-Card Interactive Graph Panel in Tab 7 (#28):** Added a live GDI+ visual dashboard directly above the Leak Hunter tables displaying (1) Physical RAM Composition stacked breakdown (Apps, NonPaged, Paged, Compression, Modified, Standby, Free), (2) Top 6 Physical RAM Consumers clickable horizontal bar chart (clicking any bar highlights that process in the table), and (3) Top 6 Kernel Pool Tags & `.sys` Drivers bar chart.
- **Single-Way `Terminate` Button (#29):** Added a dedicated `Terminate` action with confirmation and strict `IsProtectedSystemProcess` guards to immediately kill selected/checked bloated processes and reclaim their Physical RAM without restarting them.
- **Multi-Select Checkboxes & `Batch Restart` (#30):** Enabled `LVS_EX_CHECKBOXES` on the Tab 7 process table and added `Batch Restart` (`BatchRestartTargets`) so users can check multiple leaking/high-RAM apps and recycle all of them in one click (automatically performing safe service-aware restarts for `svchost.exe` hosts).

---

## [v9.2.0] — 2026-12-08 (Apex Toolkit Edition)
### Added
- **Per-Process Handle-Type Breakdown & Safe Orphan-Handle Closer (#22):** Extended Tab 7 (Leak Hunter) with `SystemExtendedHandleInformation (0x40)` + `NtQueryObject(ObjectTypeInformation)` to display exact per-process handle type counts (`File`, `Event`, `Section`, `Key`, `ALPC Port`, etc.), plus an opt-in surgical closer (`DUPLICATE_CLOSE_SOURCE`) for non-critical, non-inherited handles with strict protected-OS and critical-handle guards (`Inspect Handles` & `Close Stale Hnd` buttons).
- **Kernel Pool Tag -> Exact `.sys` Driver Attribution (#23):** Paired Ring-0 `SystemPoolTagInformation (0x16)` with `EnumDeviceDrivers`, cached PE `.rdata`/`.text` tag scanning, and `GetFileVersionInfoW` so leaking third-party and OS kernel drivers are named directly alongside their `.sys` file path and version in the Leak Hunter Pool Tags table.
- **Intelligent Game & Workload Profiles (#24):** Automatically detects active games (`GenshinImpact.exe`, `Client-Win64-Shipping.exe`, `Cyberpunk2077.exe`, `witcher3.exe`, `cs2.exe`) and recorders (`InstantReplay.exe`, `ffmpeg.exe`, `obs64.exe`, `WindowsInstantReplay.exe`) to switch cleaning masks, enable `ForceRing0WS` + Re-Warm Shield, and pause periodic auto-cleans mid-session so Modified Page Lists never balloon to 3 GB during gameplay. Configurable in Settings and displayed live in the status bar.
- **Windows Service-Aware Restart in Leak Hunter (#25):** Maps active Windows services hosted inside `svchost.exe` via `EnumServicesStatusExW` (`SC_ENUM_PROCESS_INFO`) and provides a safe `Restart Service` button (`ControlService` / `StartServiceW`) with a critical OS service blocklist (`RpcSs`, `DcomLaunch`, `LSM`, etc.).
- **Memory Compression Store Auto-Governor (#26):** Monitors `MemCompression` (`MemCompressionInfoRequest V2`) Working Set, `DataIn` growth, and compression ratio; triggers targeted `SystemStoreTrimRequest` only when WS > 512 MB or compression ratio degrades, with automatic 120s anti-reinflation backoff to prevent negative-freed thrash cycles.

---

## [9.0.0] - 2026-12-08

### Fixed
- **Explorer-Restart Tray Icon Recovery (#13):** Registered `TaskbarCreated` with UIPI bypass (`ChangeWindowMessageFilterEx(hwnd, g_wmTaskbarCreated, MSGFLT_ALLOW)`) and added automatic `NIM_MODIFY -> FALSE -> NIM_ADD` watchdog self-healing inside `UpdateTrayIcon`, ensuring the system tray icon immediately reappears whenever `explorer.exe` crashes or restarts.
- **Strict Zero-Trim Exclusion Guarantee (#8):** Defaulted `force_ring0_ws` to `false` (`ForceRing0WS_V3`) and bypassed global Ring-0 `MemoryEmptyWorkingSets` whenever any excluded process is actively running (Windows' kernel `MiEmptyAllWorkingSets` ignores `QUOTA_LIMITS_HARDWS_MIN_ENABLE`). Excluded apps now retain **~100% of their Working Set** while all other processes are trimmed via an upgraded 16-worker `ParallelTrimProcesses` engine. Also enforced strict Excluded-over-Monitored precedence inside `EvaluateMonitoredProcesses`.
- **Sub-Second Fast RAM Cleaning (#9):** Moved slow synchronous disk-I/O regions (`RegistryCache 0x9B` and `ModifiedFileCache / VolFlush 0x080`) into asynchronous `BG_DRAIN` in Fast Mode, eliminated the redundant double Working-Set sweep when Ring-0 succeeds with 0 running exclusions, chained `QueryMemoryStats()` snapshots, and parallelized `SystemFileCache + RegistryCache + VolFlush` in Deep Sync mode.

### Added
- **Deep Cleaning Enhancements (#10):** Added All-Heaps compaction (`GetProcessHeaps` -> `HeapCompact`) in `REDUCT_VIRTUAL_RAM` and a post-flush Residual `MemoryPurgeStandbyList` mop-up after `RegistryCache`, `VolFlush`, and `CombinePhysicalMemory`.
- **Crash-Resistance Hardening (#11):** Installed `SetUnhandledExceptionFilter` and `std::set_terminate` forensic handlers, wrapped all worker/`BG_DRAIN`/`ParallelTrim`/`VolFlush` threads in `try/catch(...)`, added atomic `RequestCleanerShutdown()` + `IsWindow()` guards to eliminate shutdown races, synchronized and bounded `GetCachedPeVersion` (`SRWLOCK`, max 2,048 entries), guarded `GetNtApi()` with `std::call_once`, and added automatic 10 MB log rotation.
- **Security & Anti-Stutter Hardening (#12):** Enforced `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32)`, added `IsProtectedSystemProcess` guards blocking `TerminateProcessForce`, `TerminateProcessTree`, `SuspendProcess`, and `RestartProcessByPid` from targeting critical OS processes (`smss`, `csrss`, `wininit`, `winlogon`, `services`, `lsass`, `dwm`, `Registry`, `MemCompression`, self), and added a 3-second Anti-Thrash disk-flush cooldown during rapid-fire cleaning bursts.
- **Windows VM Hard-Use Stress & MP4 Video LBBDSA:** Verified on `windows-latest` (Windows Server 2025) with 20/20 Ring-0/Security/16-Thread Concurrency tests, Live Heavy-Use GUI Stress Storm (`SendMessageTimeoutW` ping latency + Handle/GDI/USER leak gates), and H.264 MP4 video evidence.

# System Memory Manager v8.9.1 — Changelog (2026-12-06)

## Windows VM Full-Feature Tally, Issue #5 Responsive Fix & Control Division Compliance
- **Resolved Issue #5 (Narrow-Window `< 1100 px` Responsive Layout):**
  - Made top header 3-stage authority slider (`DrawAuthoritySliderCard`) and authority pill dynamically clamp so `Standard User — Administrator — TI` never overlaps `Auto-Clean` or `Quick Clean RAM` at `1024×768`.
  - Added proportional scaling for the 7-tab bar so `TRACE Log Console` never clips on narrow viewports.
  - Added automatic 2-row toolbar wrapping for Tab 1 (`Process Memory`) below `1395 px` width (zero button overlap).
  - Anchored Tab 2 CPU toggles cleanly from the right edge so `Show Kernel Times` never clips.
  - Compacted Tab 3 inputs and `DrawMonitoredSliderCard` below `1220 px` so `MONITORED RAM CLEAN` stays 100% inside the header card.
- **Expanded Native Windows VM LBBDSA Suite (18/18 Programmatic Feature & Mechanism Tests + 11 Live Native Windows GUI Screenshots):**
  - Verified all 3 Authority Stages (0/1/2), all 10 Ring-0 NTAPI memory regions (individual + combined + all 4 presets + Fast & Deep Sync), `CleanSingleProcess`, Hard-WS Exclusion Shield, `SuspendProcess`/`ResumeProcess`, `SetProcessPriority`, `RestartProcessByPid` (IP=OFF & IP=ON), `TerminateProcessForce`/`TerminateProcessTree`, Hardware Telemetry, Config round-trip, and TRACE logging.
- **Control Division CI/CD Alignment:**
  - Updated `smm_github_sync.py` to default to canonical `github_token - System-Memory-Manager.json` in `/working_dir/.shared_gdrive_vault/`.
  - Updated `.github/workflows/ci_build_and_release.yml` to automatically query & link GitHub Issues in Permanent Release notes with zero warning/deprecation annotations.

---

# System Memory Manager v8.9 — Changelog (2026-11-29)

## LBBDSA Loop 1 + Loop 2 Verified Fixes
1. **Fast RAM Clearance & Fast Combine Memory Lists (Zero 20–28s Lockout, Full Depth Preserved):**
   - Removed `THREAD_MODE_BACKGROUND_BEGIN` (`IoPriorityVeryLow`) from `ModifiedFileCache` volume flushes and `[BG_DRAIN]` (`MemoryFlushModifiedList`), replacing it with `THREAD_PRIORITY_BELOW_NORMAL` (CPU-only below normal, native full SSD/NVMe disk I/O throughput). Eliminates the 8,000 ms kernel flush timeout wall per pass (previously 20.77s) and 2.24s `C:` flush stalls without sacrificing cleaning depth or causing desktop stutter.
   - Reordered `[BG_DRAIN]` to execute `CombinePhysicalMemory (Class=0x82)` FIRST at `THREAD_PRIORITY_NORMAL` immediately after WorkingSet + Standby purge — before `MemoryFlushModifiedList` starts — eliminating PFN lock contention.
   - Decoupled UI button lockout from `[BG_DRAIN]`: `Quick Clean RAM` and `Clean Memory` re-enable immediately after foreground completes (~1.5–2.5s), while region progress bars continue updating live in-place.
   - Fixed region countdown progress bar freezing at `"0.1s left"` when elapsed time exceeded EMA; now displays live elapsed `"X.Xs..."` with smooth pulse animation.
2. **Monitored Auto-Clean — Active Cleaning Restored (Including `Memory Compression` PPL):**
   - Decoupled ListView selection checkboxes from `r.enabled` (eliminating the v8.8 bug where clicking the column header silently disabled all 40 monitored rules and logged `"No enabled running monitored processes found to clean."`).
   - Added automatic `SystemStoreTrimRequest` (`Class=0x6D`) fallback in `CleanSingleProcess` when targeting the `Memory Compression` Minimal/PPL process (PID 4088), so `Memory Compression` now trims and reports real freed MB instead of `0 proc(s), 0 B`.
   - Added live 1–2s telemetry refresh of Tab 3 (`Monitored Auto-Clean`) while preserving scroll position, checkboxes, and row selection highlights.
3. **Monitored Auto-Clean — Working Selection, Select All Tick Marks & Bulk Cooldown/Threshold Editing:**
   - Fixed `SelectAllListView` so `Select All (Ctrl+A)` and `Clear Selection` properly tick/untick checkboxes (`ListView_SetCheckState`) AND sync row selection on both Monitored and Excluded lists.
   - Upgraded `+ Add / Update` (`IDC_BTN_MON_ADD`) to bulk-apply `Threshold (MB)` and `Cooldown (s)` to ALL checked/selected monitored processes at once.
   - Updated `Remove Selected (Del)` and `Clean Monitored Now` to honor both checked boxes and highlighted rows.
4. **Monitored Auto-Clean — `Total RAM Used` (`%` and `Size`) & Exact 8-Column Order:**
   - Replaced `"Combined RAM"` with `"Total RAM Used"` formatted as `X.XX% (YYY.YY MB)`.
   - Reordered columns to exact specification: (1) `[x] Process Name` (with process icon), (2) `Instances`, (3) `State` (`Running` / `Not Running`), (4) `Full Path (Path+Filename)`, (5) `Total RAM Used`, (6) `Threshold (MB)`, (7) `Cooldown (s)`, (8) `Times Cleaned`.

---

# System Memory Manager v8.8 — LBBDSA Stability, Zero-Lag, Fast Combine & Tabbed Memory Regions

## Release Highlights (v8.8)
1. **Zero-Lag RAM Cleaning (Zero Potency Loss)**:
   - Elevated `ParallelTrimProcesses` worker threads to `THREAD_PRIORITY_BELOW_NORMAL` and protected critical desktop compositor/audio/session processes (`dwm.exe`, `csrss.exe`, `wininit.exe`, `winlogon.exe`, `lsass.exe`, `fontdrvhost.exe`, `sihost.exe`, `audiodg.exe`) from destructive hard-quota stripping while keeping full Ring-0 `MemoryEmptyWorkingSets` + full 400+ process trim depth.
   - `REDUCT_MODIFIED_FILE_CACHE` (`VOLFLUSH`) now skips unmounted/RAW/inaccessible volumes (`GetVolumeInformationW` failure, eliminating 132 `GLE=5` stalls on `\.\E:`) and executes volume flushes at low I/O priority (`THREAD_MODE_BACKGROUND_BEGIN`).
   - `BG_DRAIN` runs its 3-pass `MemoryFlushModifiedList` ceiling drain at `THREAD_MODE_BACKGROUND_BEGIN` with 120ms inter-pass I/O yields so foreground apps stay responsive.
   - Eliminated double `EnumerateProcessesHierarchical()` per telemetry tick on the GUI thread and cached `dxgi.dll` / `iphlpapi.dll` module handles instead of per-second `LoadLibrary`/`FreeLibrary`.
   - Added a 30-second post-clean cooldown on Physical/Virtual RAM threshold Auto-Clean triggers to prevent continuous 10-second loop storms.

2. **Monitored Auto-Clean Fix + Tabbed Memory Region Selector (`All` | `Monitored Process` | `Auto-clean`)**:
   - Fixed critical `LVN_ITEMCHANGED` re-entrancy bug in `PopulateMonitoredList()` that silently set `r.enabled = false` during list population and fired burst `config.ini` saves.
   - Fixed `EvaluateMonitoredProcesses()` to evaluate **Combined Working Set** across all running instances of a rule (matching the UI `"Combined RAM"` column), added `ScopedThreadAuthority` inside `CleanSingleProcess()` for elevated/system processes, and made `"Clean Monitored Now"` force an immediate clean regardless of cooldown/threshold.
   - Added 3 independent **Memory Region** sub-tabs inside Tab 0 (**All**, **Monitored Process**, **Auto-clean**), persisted as `Mask`, `MaskMonitored`, and `MaskAutoClean` in `config.ini`, so each cleaning mode cleans strictly its own configured areas.

3. **Fast Combined Memory List (`CombinePhysicalMemory`)**:
   - Decoupled `BG_DRAIN` launch from `REDUCT_VIRTUAL_RAM` (fixing silent skip of Modified/Combine when Virtual RAM was unchecked in Fast 1s Mode).
   - Launched `CombinePhysicalMemory` concurrently on its own low-priority Win32 thread at the start of `BG_DRAIN` instead of blocking 24–28 seconds behind 3 passes of `MemoryFlushModifiedList`, and moved Deep Sync Combine after Standby purge so only compact post-trim RAM is scanned.

4. **Eliminated System Freezes & Permanently Stuck Screen Areas**:
   - Fixed `EXCLUSION_SHIELD` Hard-WS pinning: capped hard-pinning at 25% of total physical RAM and added multi-fallback quota restoration (`QUOTA_LIMITS_HARDWS_MIN_DISABLE | QUOTA_LIMITS_HARDWS_MAX_DISABLE`) so `restoreOk=0` never leaves 2+ GB permanently locked starving DWM/GPU.
   - Removed `DWMWA_CLOAK` toggling from `ToggleWindowShowHide()` to prevent DWM compositor ghost/stuck rectangles.
   - Added `WM_ACTIVATE`, `WM_ACTIVATEAPP`, `WM_KILLFOCUS`, `SIZE_MINIMIZED`, and cursor-bounds watchdog auto-hide for `hwndIpPopup` (`WS_EX_TOPMOST`).
   - Fixed `ActivateAbsoluteAuthority()` to call `RevertToSelf()` after duplicating TI/SYSTEM tokens so the main GUI thread never remains permanently impersonating `TrustedInstaller`.

5. **Full-Codebase LBBDSA Bug Fixes**:
   - Fixed duplicate control ID `1312` (`IDC_BTN_PROC_RESTART` vs `IDC_BTN_PROC_SNAPDIFF` -> reassigned `IDC_BTN_PROC_RESTART = 1313`) where clicking "Restart Process" triggered "Snap / Diff".
   - Registered missing PDH counter `\GPU Process Memory(*)\Dedicated Usage` (`hProcDedMem`) in `PdhGpuTracker::Init()` so Process `GPU VRAM` populates.
   - Added `SRWLOCK` thread-safety to `QueryCpuPercents()` and cleaned up all leaked `HIMAGELIST`, `HBITMAP`, `HWND`, and timer handles in `WM_DESTROY`.

---

## v8.7
- Upgraded top-bar permission control to a 3-stage animated slider (**Standard User** -- **Administrator** -- **TI**) with distinct stage colors, custom vector icons, clickable node stops, and persisted `PermissionStage` state.
- Added **`IP`** (Inherit Privileges) toggle box beside **Restart Process** in Tab 1: flat slate when disabled (default — safely de-elevates restarted apps to Standard User via `CreateProcessWithTokenW` using `explorer.exe`'s shell token) and luminous golden-amber glow when enabled (restarted apps inherit System Memory Manager's active permission stage).
- Added a dark-themed floating description pop-up for the **`IP`** box that appears after hovering stationary for 1.0 second and remains visible until the mouse moves.

## v8.6
- Fixed `Pagefile Owned` column to compute true non-resident (paged-out) private bytes (`PrivateUsage - PrivateWorkingSetSize` via `PROCESS_MEMORY_COUNTERS_EX2`) so it shows only the portion pushed out of physical RAM instead of duplicating `Private bytes`.
- Added teal/cyan **Restart Process** button with custom GDI+ reload arrow icon beside `End Task (Del)` in Tab 1 (`Process Memory`) and in the right-click context menu.

## v8.5
- Added customizable `Pagefile Owned` column in Tab 1 (Process Memory) via Choose Columns, displaying each process's owned pagefile size in MB/GB alongside its percentage share of `pagefile.sys` (e.g., `7.00 GB (23.3%)`) backed by NTAPI `SystemPageFileInformation` (class 18) and `PROCESS_MEMORY_COUNTERS_EX::PagefileUsage`, with numeric Tri-State sorting and threshold highlighting.
- Added animated `MONITORED RAM CLEAN: ON / OFF` toggle slider card with custom radar-eye icon, emerald/slate status colors, and persisted config state (`[Monitored] Enabled=1/0`) in Tab 3 (Monitored Auto-Clean).

## v8.4
- Locked all Performance tab background gridlines permanently fixed (removed sub-tick horizontal grid shift so only the 60 FPS flowing spline curves glide smoothly across a stationary grid).

## v8.3 — 60 FPS GlassWire-Style Flowing Spline Performance Graphs
- **True 60 FPS Continuous Sub-Tick Flow (`TIMER_PERF_60FPS`, 16 ms)**: Replaced tick-jumping straight polylines in Tab 2 (`Performance`) with C0-continuous sub-tick scrolling Cardinal Splines (`AddCurve`, tension `0.30`) across all views (CPU Overall, 16-Core Logical Grid, Memory, Disk R/W, Network Send/Recv, GPU 4-Engine Grid, Kernel/Pagefile, and all 6 sidebar sparklines), complete with soft neon glow strokes, vertical gradient fills, glowing live right-edge beacon dots, and scrolling gridlines (0% idle CPU when not on Tab 2).

## v8.2 — Chronological Top-to-Bottom Memory Region Execution Ordering
- **Sequential Waterfall Ordering (1 -> 10)**: Reordered the 10 Parent Memory Region rows, live fill meters, EMA timers, and `WM_REGION_PROGRESS` notifications to match the exact execution pipeline order (`1. Compression store` -> `2. System file cache` -> `3. Registry cache` -> `4. Working set` -> `5. Modified file cache` -> `6. Standby list (0-7)` -> `7. Standby P0` -> `8. Virtual RAM` -> `9. Modified page list` -> `10. Combine memory lists`), so progress bars cascade smoothly top-to-bottom from start to finish.

## v8.1 — Strict Clean Button Locking Until Full Drain + Per-Region Live Fill & Backward Countdown Bars
- **Fixed Premature `Quick Clean` / `Clean Memory` Button Re-Enable Defect**: Buttons stay disabled (`Cleaning RAM...` -> `Draining RAM...`) until `WM_BG_DRAIN_DONE` confirms completion.
- **Per-Region Live Fill Bars + Backward-Counting ETA Timers**: Added live fill bars (`bytes (%)`) to all 10 memory regions; during cleaning they switch to 10 FPS backward-counting countdowns (`Xs left` -> `0.0s Cleaned`).

## v8.0 — Mechanistic Ceiling Maximization (1-Click Adaptive BG_DRAIN, Parallel Volume Flush, <2ms Exclusion Resolver & Re-Entrancy Guard)
- **Adaptive 1-Click Ceiling Drain (`[BG_DRAIN]`)**:
  - Runs an adaptive multi-pass loop (up to 3 passes, early-exit when `Modified < 128 MB` or drop `< 32 MB`) executing `TrimCompressionStore` -> `MemoryFlushModifiedList` -> `MemoryPurgeStandbyList`, followed by `CombinePhysicalMemory` + final `MemoryPurgeStandbyList`. Drains the second wave of newly compressed + modified pages automatically in a single click instead of requiring 2-3 manual clicks.
- **Ultra-Fast `< 2 ms` Exclusion Resolver (`FindRunningExcludedPids`)**:
  - Replaced the heavy 450-process `EnumerateProcessesHierarchical()` call inside `CleanMemory()` (which queried PE version info, command lines, SIDs, GDI/USER handles, and PDH GPU counters on every clean when exclusions existed) with a lightweight `CreateToolhelp32Snapshot` Path+Filename matcher, plus explicit `[EXCLUSION_SHIELD]` TRACE reporting.
- **Parallel Multi-Volume NTFS Flush (`VOLFLUSH`)**:
  - Flushes all fixed NTFS volumes concurrently on worker threads (with SYSTEM + Admin token fallback), cutting multi-drive `ModifiedFileCache` wall time by ~30-60%.
- **Atomic `CleanMemory()` Re-Entrancy Guard**:
  - Prevents overlapping manual cleans from fighting over the same Ring-0 kernel memory manager locks on rapid clicks.

## v7.9 — System Informer Tri-State Flat/Tree Sorting, Dual-Box "Choose Columns" Dialog & PE Description Fix
- **Exact System Informer Tri-State Sorting (`TreeNew_SetTriState`)**:
  - Clicking any numeric column header (e.g., `Working set`, `Private bytes`, `CPU`) switches to a **Flat Descending** list sorted globally across all processes (so the largest process is always Row 1, never trapped inside parent-child tree nesting).
  - Clicking a 2nd time sorts **Flat Ascending**, and clicking a 3rd time returns to **Inherited Parent-Child Tree View** (no sort arrow).
- **Exact System Informer Dual-Box "Choose Columns" Modal Dialog (`IDD_CHOOSECOLUMNS`)**:
  - Right-clicking any Process Memory column header opens a compact System Informer menu (`Choose columns...`, `Auto-size columns`, `Reset Default Columns`).
  - Clicking `Choose columns...` opens a dark-themed dual-ListBox dialog with `Inactive columns:` + search box, `Show >` / `< Hide` buttons, `Active columns:` + search box, `Move up` / `Move down` reordering, and `Reset` / `OK` / `Cancel`.
- **Fixed Blank `Description` / `Company name` / `Version` Columns**:
  - Fixed escaped backslash paths in `GetCachedPeVersion()` (`\VarFileInfo\Translation` and `\StringFileInfo\...`) so PE version metadata populates for all processes.
- **Fixed Tab Bar Label Truncation**:
  - Widened Tabs 3 and 4 so `Monitored Auto-Clean (N)` and `Process(es) Excluded (N)` display cleanly with their vector icons and zero ellipsis.

## v7.8 — System Informer Processes Tab Replication, Excluded/Monitored Vector Icons & Path+Filename Deduplication
- **100% System Informer Processes Tab Replication in Process Memory Tab**:
  - Renamed Tab 1 to **Process Memory (N)** and replicated System Informer's `proctree.c` Processes tab with **38 sortable, draggable, persistent columns** (64-bit column mask `ProcColMask64`, `ProcColOrder_V2`, `ProcColWidths_V2`).
  - Default visible columns match System Informer's layout: `Name` (tree + `.exe` icons), `PID`, `CPU`, `I/O total rate`, `Private bytes`, `Working set`, `User name`, `Description`, plus 30 customizable columns (`Company name`, `Version`, `File name`, `Command line`, `Peak working set`, `Virtual size`, `Page faults`, `Session ID`, `Priority class`, `Base priority`, `Threads`, `Handles`, `GDI handles`, `USER handles`, `I/O read+other rate`, `I/O write rate`, `I/O read/write bytes`, `Integrity`, `Elevation`, `Architecture`, `Start time`, `Total CPU time`, `Paged/Non-paged pool`, `Parent PID`, `GPU %`, `GPU VRAM`, `Leak Trend`, `Status`).
  - Added System Informer semantic row color highlighting (newly created, Excluded, Monitored, SYSTEM/Service, Elevated, Leaking), multi-field search (Name, PID, File name, Command line, User name, Description, Company name), and full context menu (all 6 Priority levels, Copy Path/Command Line, Windows File Properties).
- **Custom Vector Icons for Excluded & Monitored Functions**:
  - Added anti-aliased GDI+ vector icons: **Excluded** (Emerald Shield with checkmark) and **Monitored** (Amber/Cyan Radar-Eye).
  - Rendered across Tab bar buttons (`Monitored Auto-Clean`, `Process(es) Excluded`), Process Memory toolbar buttons (`Send to Monitored Clean`, `Send to Excluded`), right-click context menu bitmaps, and Tab 3/4 ListView rows.
- **Smart Path+Filename Deduplication & Multi-Instance Aggregation**:
  - Upgraded both **Excluded** and **Monitored** tabs, `config.ini` persistence, `IsProcessExcluded()`, `CollectTrimmablePids()`, and `EvaluateMonitoredProcesses()` to identify processes canonically by normalized `Path+Filename`.
  - Selecting multiple instances of the same executable (e.g., 19 `brave.exe` processes) or adding an already-listed path automatically deduplicates into a single `Path+Filename` entry and aggregates live instance count + combined Working Set.

## v7.7 — Hard-WS Exclusion Shield During Ring-0 `MemoryEmptyWorkingSets`
- **True Per-Process Exclusion + Full Ring-0 Kernel Sweep**:
  - Added `[EXCLUSION_SHIELD]` right around Ring-0 `NtSetSystemInformation(SystemMemoryListInformation, MemoryEmptyWorkingSets=2)`.
  - Immediately before the kernel sweep, each running excluded process gets its **Hard Working Set Minimum** (`SetProcessWorkingSetSizeEx` with `QUOTA_LIMITS_HARDWS_MIN_ENABLE`) pinned to `CurrentWS + 4 MB` so Windows' Memory Manager keeps its resident pages in RAM untouched (zero page-out, zero lag) while PPL, System, Session, and all other processes receive the full Ring-0 sweep.
  - Immediately after `MemoryEmptyWorkingSets` returns, the original quota flags are restored (without trimming) and `BeforeWS`, `AfterWS`, and `Retained%` are logged at `TRACE` level under `[EXCLUSION_SHIELD]`.

## v7.6 — Restored Full Ring-0 `MemoryEmptyWorkingSets` Cleaning With Active Exclusions
- **Fixed 10% RAM Cleaning Gap vs. System Informer (`55% -> 45%`)**:
  - Diagnosed from v7.5 TRACE log: having any running excluded process (e.g., `qbittorrent.exe`) bypassed Ring-0 `NtSetSystemInformation(SystemMemoryListInformation, MemoryEmptyWorkingSets=2)` completely (`Ring-0=0xFFFFFFFF`), leaving 15–17 PPL/Protected/System processes (`MsMpEng.exe`, `Registry`, `System`, `csrss.exe`) plus kernel session & system working sets untrimmed (~1.5 GB / ~10% RAM).
  - Enabled Ring-0 `MemoryEmptyWorkingSets` by default (`ForceRing0WS_V2=1`, overriding stale `ForceRing0WS=0` in existing `config.ini` files) so kernel/PPL/session working sets always clean to full System Informer depth while user-mode `ParallelTrimProcesses` still skips excluded processes.
- **Post-Combine Standby Sweep in `[BG_DRAIN]`**:
  - Added a fast final `MemoryPurgeStandbyList` pass right after `CombinePhysicalMemory` inside `[BG_DRAIN]` to clear the trailing ~150–250 MB of Standby pages accumulated during memory combining.

## v7.5 — Fast-Mode Modified-List Drain Fix & Windows 11 Process Monitor Action Fix
- **Fixed Fast-Mode `[BG_DRAIN]` Delayed RAM Drop & Dropped Reruns**:
  - Added atomic `bg_rerun` queueing in `ntapi_cleaner.cpp` so clicking **Quick Clean RAM** while a background `MemoryFlushModifiedList` drain is running automatically queues a follow-up drain instead of silently dropping it.
  - Added `WM_BG_DRAIN_DONE` UI callback so top RAM cards, Tab 0 memory lists, and the bottom status bar refresh immediately when `[BG_DRAIN]` completes.
  - Added explicit status-bar progress text (`Foreground clean done; draining X.XX GB Modified Pages in background...`) and clarified the Settings toggle (`Fast ~1.5s Mode (Flush Modified Pages in background; uncheck for Deep Sync Clean)`).
- **Fixed Windows 11 Virtual ListView Checkboxes, `Clear Sel`, & Process Monitor Buttons**:
  - Added mandatory `ListView_SetCallbackMask(g.listProcs, LVIS_STATEIMAGEMASK)` on the `LVS_OWNERDATA` Process Monitor so real Windows 11 `comctl32.dll` v6 renders and tracks custom dark-mode checkboxes.
  - Replaced single-call bulk deselection in `Clear Sel` with explicit per-item `LVNI_SELECTED` + `LVNI_FOCUSED` clearing, `ListView_SetSelectionMark(-1)`, `ListView_RedrawItems`, and `UpdateWindow`.
  - Fixed checkbox hit-testing when columns are reordered (e.g., `PID` dragged before `Process Name`) using `ListView_SubItemHitTest` + `LVIR_ICON` geometry, and added `Spacebar` checkbox toggle in `LVN_KEYDOWN`.
  - Added immediate status-bar confirmation toasts and `[PROCUI]` TRACE log entries for `Select All`, `Clear Sel`, `Clean Selected`, `Send to Monitored Clean`, and `Send to Excluded`.

## v7.4 (Pure Native C++23 x64 — Dark Checkboxes, Working Clear Sel / Multi-Select, Persistent Column Widths & Order, Settings Card 4 Layout Fix)
- **Custom Dark-Mode Checkboxes in Process Monitor (`LVS_OWNERDATA`)**:
  - Added a custom 16x16 dark-themed state `HIMAGELIST` (dark rounded box unchecked, cobalt blue with white checkmark checked) backed by `checked_pids` so checked processes survive live refreshes, sorting, filtering, and expand/collapse.
  - Added deep cobalt-blue (`RGB(24, 52, 92)`) custom-draw selection tinting in `NM_CUSTOMDRAW` so selected/checked rows never turn stark white/grey when focus leaves the list.
- **Fixed `Select All (Ctrl+A)` & `Clear Sel` Buttons**:
  - `Select All` checks and selects all visible rows instantly (`ListView_SetItemState(..., -1, ...)` + `checked_pids`).
  - `Clear Sel` clears both `checked_pids` and `LVIS_SELECTED | LVIS_FOCUSED` with immediate repaint.
  - `GetSelectedPids()` honors checked PIDs if any are checked, or falls back seamlessly to mouse-selected rows.
- **Persistent Column Widths & Dragged Order (`config.ini`)**:
  - Persists `ProcColOrder` and `ProcColWidths` in `config.ini` on every column drag (`HDN_ENDDRAG`), divider resize (`HDN_ENDTRACKW`), column chooser toggle, and app exit.
  - Adding or removing columns preserves existing column widths and custom display order; only `Reset Default Columns` or first launch resets to proportional auto-sizing.
- **Settings Tab Card 4 Path Layout Fix**:
  - Replaced multi-line wrapping with single-line `DT_PATH_ELLIPSIS` rows for `Config:` and `Log:`, separated `Lifetime RAM Freed:` onto its own green status line, and anchored `Open Root Folder` / `Save All Settings` to the card bottom (`bot - 46`) so text can never be cut off at any path length.

## v7.3 (Pure Native C++23 x64 — Draggable Column Reordering, Per-Process GPU & Leak Watchdog, Standby P0-P7 Stacked Bar & CSV/JSON Snapshot Diff)
- **Draggable Column Reordering**:
  - Enabled `LVS_EX_HEADERDRAGDROP` across Process Monitor, Monitored Auto-Clean, and Process(es) Excluded tables.
  - Added drag-distance detection (`<= 4 px`) in `DarkHeaderProc` so left-click dragging a column header smoothly reorders columns without triggering an accidental sort.
- **Per-Process GPU % & Dedicated VRAM Columns**:
  - Extended `PdhGpuTracker` to aggregate per-process `\GPU Engine(pid_*)\Utilization Percentage` and `\GPU Process Memory(pid_*)\Dedicated Usage` with zero extra PDH queries, exposing `GPU %` and `GPU VRAM` in the 22-column Process Monitor right-click chooser.
- **Per-Process Memory Leak Watchdog**:
  - Tracks a rolling 60-sample working-set history per PID, computes live growth slope (`MB/m`), exposes the `Leak Trend (MB/m)` column, and highlights sustained leaks (`> +15 MB/min` over `>= 20 s` and `+15 MB` net growth) in amber/red with a `[LEAK]` badge.
- **Standby Priority Distribution (P0–P7) Stacked Bar & Quick Purge**:
  - Added a color-coded P0–P7 stacked horizontal bar chart + legend and one-click `Purge Standby P0 Only` / `Purge All Standby (P0-P7)` buttons to Tab 0's Live Memory Lists panel.
- **CSV / JSON Telemetry Export & Memory Snapshot Diffing**:
  - Added `Export CSV/JSON` (writes timestamped `.csv` and `.json` snapshots) and `Snap / Diff` (captures baseline, then computes and saves System + Top-15 process Working Set / Private Bytes / Handle growth diffs) to Tab 1's toolbar.
- **Streamlined Volume Flush**: Removed redundant second Admin retry pass on `0xC0000022` to reduce log noise and save ~15 ms per clean.

## v7.2 (Pure Native C++23 x64 — ~900 ms Faster Clean, Max-Density Forensic TRACE Logging, Configurable Refresh Rate & Column Header Sorting)
- **RAM Cleaning Engine Optimizations (From v7.1 Log Forensics)**:
  - **Eliminated ~900 ms `POST-SNAPSHOT` Lock Stall**: Captures `POST-SNAPSHOT` (`QueryMemoryStats()`) immediately *before* spawning the async `[BG_DRAIN]` thread so foreground clean finishes in ~1.1–1.6 s instead of stalling on `MemoryFlushModifiedList`.
  - **Dual-Token Volume Flush with `FILE_FLAG_BACKUP_SEMANTICS`**: Attempts mounted NTFS volume flush under elevated `SYSTEM/TrustedInstaller` first (`GENERIC_WRITE | FILE_FLAG_BACKUP_SEMANTICS`), then retries under reverted `ADMIN` token (`GENERIC_WRITE` and `GENERIC_READ | GENERIC_WRITE`) with per-volume filesystem and access-mask TRACE diagnostics.
  - **Async `[BG_DRAIN]` Post-Drain Snapshot**: Logs a full `POST-DRAIN SNAPSHOT` (with total async ms and combined page bytes) after background `MemoryFlushModifiedList` + `MemoryPurgeStandbyList` + `CombinePhysicalMemory` completes.
- **Maximum-Density Forensic TRACE Logging**:
  - Added Thread ID (`Txxxxx`) on every log line and automatic 20 MB log rotation (`system_memory_manager.log` -> `.log.old`).
  - Enriched `PRE-SNAPSHOT` / `POST-SNAPSHOT` with `BadPages`, `CommitPeak`, `KernelPaged`, `KernelNonpaged`, `Procs`, `Threads`, `Handles`, and all 8 `Repurposed[P0..P7]` priority buckets.
  - Added `MemCompressionInfo V2` forensic telemetry (`WorkingSetSize`, `TotalDataCompressed`, `TotalCompressedSize`, `TotalUniqueDataCompressed`, compression ratio %).
  - Added `ParallelTrimProcesses` forensic breakdown logging total scanned/trimmed/denied counts, elapsed ms, Top-5 biggest RAM-freed processes, and Top-5 largest remaining working sets post-trim.
- **Configurable Overall Data Refresh Rate (Settings Tab)**:
  - Added `Overall Data Refresh Rate` dropdown in Settings Card 2 (`250 ms`, `500 ms`, `1000 ms`, `2000 ms`, `5000 ms`), persisted in `config.ini` (`RefreshMs`) and applied live to `TIMER_TELEMETRY` + Process Monitor refresh cadence.
  - Switched periodic Auto-Clean countdown to wall-clock `GetTickCount64()` so faster UI refresh rates never accelerate Auto-Clean triggers.
- **Process Monitor Left-Click Column Header Sorting (Ascending / Descending)**:
  - Left-clicking any of the 19 Process Monitor column headers toggles Ascending/Descending tree-preserving sort across roots and children (`< 0.5 ms`), renders a crisp filled cyan sort triangle (`▲` / `▼`) in `DarkHeaderProc`, and persists `ProcSortCol` / `ProcSortAsc` in `config.ini`.

## v7.1 (Pure Native C++23 x64 — RAM Cleaning Parity, Instant Virtual Process Tree & Zero-Ghost Resize)
- **RAM Cleaning Parity vs. System Informer**:
  - **Hard-Minimum Working Set Lock Breaker in Fast Mode**: Always runs the 8-thread `ParallelTrimProcesses()` (`SetProcessWorkingSetSizeEx` with `QUOTA_LIMITS_HARDWS_MIN_DISABLE | QUOTA_LIMITS_HARDWS_MAX_DISABLE`) right after Ring-0 `MemoryEmptyWorkingSets` using a lightweight `< 1 ms` `CollectTrimmablePids()` snapshot — reclaiming locked working sets (e.g., Everything, qBittorrent, Explorer) in ~200 ms.
  - **Multi-Pass Compression Store Trim**: Loops `NtSetSystemInformation(SystemStoreInformation, SystemStoreTrimRequest=21)` up to 4 fast iterations (re-querying `MemCompressionInfoRequest=22` and stopping early when delta < 4 MB or > 350 ms) to drain `MemCompression` as deeply as user-mode allows.
  - **Mounted NTFS Volume Flush Access Fix**: Opens fixed volumes with `FILE_WRITE_DATA | FILE_APPEND_DATA | SYNCHRONIZE` first (avoiding `GENERIC_READ` raw-volume filter `GLE=5` blocks) before falling back to `GENERIC_WRITE` and `GENERIC_READ | GENERIC_WRITE`.
- **Instant Process Monitor Expand/Collapse & Live 2-Second Refresh**:
  - Converted `Process Monitor` to a **Virtual ListView (`LVS_OWNERDATA`)** backed by `visible_proc_rows` + `LVN_GETDISPINFOW`. Expanding/collapsing (single-click chevron zone, double-click row, Expand All, Collapse All, or search filtering) now executes in `< 1 ms` with zero flicker and preserved scroll position.
  - Added live 2-second in-place Process Monitor telemetry refresh in `WM_TIMER` (`LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL`) so CPU %, RAM %, Private Bytes, and Threads update continuously.
- **Instant Window Resize Alignment (Zero Double-Vision / Ghost Frames)**:
  - Removed `SWP_NOREDRAW` from `DeferWindowPos` in `LayoutControls()`, replaced synchronous per-pixel `RedrawWindow(..., RDW_UPDATENOW)` with DWM-coalesced `InvalidateRect(hwnd, nullptr, FALSE)`, and guarded `AutoSizeListViewColumns()` with `WM_SETREDRAW` + width-change threshold (`>= 2 px`).

## v7.0 (Pure C++23 Native — ~1s Non-Blocking Fast Clean & Full Process Monitor Overhaul)
- **Restored ~1-Second RAM Cleaning + Background Modified Pagefile Drain**:
  - Diagnosed from the v6.9 TRACE log: `MemoryFlushModifiedList` hit Windows' 8-second kernel timeout twice (16.8 s total) and `CombinePhysicalMemory` took 3-6 s, stretching total clean time to ~24 s while 3.2 GB of dirty private pages waited to write to `pagefile.sys`.
  - In `Fast Single-Pass Mode` (default), v7.0 now runs the instant Ring-0 stages synchronously in ~1.0-1.5 s (`CompressionStore` -> `SystemFileCache` -> `RegistryCache` -> Ring-0 `MemoryEmptyWorkingSets` -> `StandbyList (0-7)` -> `ModifiedFileCache` on mounted drive letters `\\.\C:`, `\\.\D:`) and dispatches the slow disk-bound `ModifiedPageList` + `StandbyList` + `CombinePhysicalMemory` drain asynchronously on a background worker thread (`[BG_DRAIN]`) so the UI never blocks for 24 s while `ModPF` finishes draining into Free RAM.
- **Process Monitor Overhaul (System Informer + Windows Task Manager Parity)**:
  - **Real 16x16 Process Icons**: Extracts and caches each process executable's shell icon via `SHGetFileInfoW(SHGFI_ICON | SHGFI_SMALLICON)` into a native `HIMAGELIST`.
  - **Interactive Per-Parent Expand/Collapse Tree**: Every parent process at any depth displays `[-] Name (N)` / `[+] Name (N)` with recursive descendant counts; double-clicking any parent toggles its subtree independently alongside `Expand All` / `Collapse All`.
  - **Right-Click Column Header Chooser (19 Deduplicated Columns)**: Right-clicking the Process Monitor header opens a persisted column picker covering all System Informer + Task Manager columns (`PID`, `Status`, `Command Line / Path`, `CPU %`, `RAM % (Working Set)`, `Private Bytes`, `Peak Working Set`, `Paged Pool`, `Non-Paged Pool`, `Page Faults`, `Threads`, `Handles`, `Base Priority`, `Session ID`, `Architecture`, `I/O Read Bytes`, `I/O Write Bytes`, `Parent PID`) plus `Reset Default Columns` and `Show All Columns`, with automatic edge-to-edge column sizing.
  - **Polished Dark Table Styling**: Removed stark white Win32 `LVS_EX_CHECKBOXES` squares and added semantic color coding across all 19 columns.

## v6.9 (Pure C++23 Native — Self-Exclusion Ring-0 Fix & GENERIC_WRITE Volume Flush Fix)
- **Fixed Ring-0 `MemoryEmptyWorkingSets` Bypass Caused by Self-Exclusion**: The v6.8 TRACE log revealed `Bypassed Ring-0 MemoryEmptyWorkingSets to protect running excluded process(es): SystemMemoryManager.exe`, which prevented Windows from trimming Protected Processes (`MsMpEng.exe`, `MemCompression`, `Registry`, `dwm.exe`) and Kernel/Session Working Sets whenever `SystemMemoryManager.exe` was in the excluded list. v6.9 always ignores its own PID / `SystemMemoryManager.exe` during active-exclusion checks so Ring-0 `MemoryEmptyWorkingSets` executes reliably.
- **Fixed `ModifiedFileCache` `0xC0000022` / `GLE=5` Volume Flush Error**: The v6.8 TRACE log showed `CreateFileW(FILE_WRITE_DATA | SYNCHRONIZE)` opened volume handles without `GENERIC_WRITE`, causing `NtFlushBuffersFile` (`0xC0000022`) and `FlushFileBuffers` (`GLE=5`) to fail on all 6 volumes. v6.9 now opens volumes with `GENERIC_READ | GENERIC_WRITE` first (per Microsoft's `FlushFileBuffers` volume requirement).
- **Complete VirtualRAM Sweep TRACE Logging**: Added `>> TX` / `<< RX` TRACE logging for the post-settle straggler `MemoryFlushModifiedList` and final `MemoryPurgeStandbyList` calls inside `[VirtualRAM]`.

## v6.8 (Pure C++23 Native — Zero-Flash Tray Restore, Full Byte-Level TRACE Logger, GDI+ Anti-Aliasing, Auto-Scaling Network & Task Manager 4-Engine GPU)
- **Zero-White-Flash Tray Restore**: Wrapped `ToggleWindowShowHide()` in DWM cloak (`DWMWA_CLOAK = 13`) -> `ShowWindow` -> synchronous `RedrawWindow(..., RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_ERASE)` -> uncloak so the window never flashes a white frame when restored from the System Tray.
- **RAM Cleaning Remaining Blockers Fixed**:
  - **Native `NtFlushBuffersFile` Volume Cache Flush**: Switched `ModifiedFileCache` from Win32 `FlushFileBuffers` to native `ntdll!NtFlushBuffersFile` (matching System Informer `PhFlushVolumeCache`), with full per-volume `TRACE` `NTSTATUS` / `GetLastError()` diagnostics.
  - **Running-Exclusion Ring-0 Override**: Logs the exact running excluded process (`Name + PID`) whenever Ring-0 `MemoryEmptyWorkingSets` is bypassed, and adds `Force Ring-0 EmptyWorkingSets even with running exclusions (Max RAM Clean)` in Settings Card 3 for full System Informer parity even when an excluded process is running.
- **Centralized Byte-Accurate TRACE Logging (`LogEvent` + `HexDumpBytes`)**:
  - Unified `YYYY-MM-DD HH:MM:SS.mmm | LEVEL | [ENTITY      ] | ...` log format synced with the TRACE Log Console `Log Level` dropdown (`TRACE`/`INFO`/`WARN`).
  - Records every `>> TX` syscall, info class hex, input buffer length & hex dump, `<< RX` `NTSTATUS` / `GetLastError()`, output struct bytes, per-volume flush results, config I/O, and complete pre/post byte snapshots of all memory lists (Zero, Free, Modified, ModNoWrite, ModPagefile, Standby P0-P7, SystemCache, Commit, Physical, Pagefile).
- **Permanent A-Z Ascending Network Adapters & Dynamic Auto-Scaling Graph**:
  - Permanently sorts all `GetIfTable2` adapters alphabetically A-Z (case-insensitive) and tracks selection by stable `if_index` so pills never jump positions.
  - Replaced flat 0-100% link-capacity plot with a dynamic auto-scaling bytes/sec graph (solid cyan Receive + dashed orange Send + live `Scale: ...` indicator).
- **Task Manager & System Informer Multi-GPU + 4-Engine Telemetry (`pdh.dll` + `dxgi.dll`)**:
  - Enumerates all hardware GPUs via DXGI and binds each adapter LUID to native Windows PDH counters (`\GPU Engine(*)\Utilization Percentage` and `\GPU Adapter Memory(*)\Dedicated Usage` / `Shared Usage`).
  - Renders a 2x2 live GPU engine grid (`3D`, `Copy`, `Video Decode`, `Video Encode`) plus multi-GPU selector pills and true system-wide Dedicated/Shared VRAM usage across all processes.
- **GDI+ Anti-Aliased Visuals, Auto-Sized Columns & Persisted Window Dimensions**:
  - Upgraded `DrawRoundBox()` and `DrawFilledSeries()` to hardware-smoothed GDI+ (`-lgdiplus`, `SmoothingModeHighQuality`) with anti-aliased rounded contours and vertical translucent gradient graph fills.
  - Added `AutoSizeListViewColumns()` on launch and every `WM_SIZE` across `Process Monitor`, `Monitored Auto-Clean`, and `Process(es) Excluded` (eliminating blank right-hand space), and persisted `win_x`, `win_y`, `win_w`, `win_h`, `win_maximized` in `config.ini`.

## v6.7 (Pure C++23 Native — System Informer RAM Cleaning Parity & Full GetIfTable2 Network Adapters)
- **RAM Cleaning Root-Cause Fixes (System Informer `memlists.c` & `native.c` Parity)**:
  - **Smart Active-Exclusion Detection**: Previously, having even 1 saved/offline entry in `Process(es) Excluded` caused `CleanMemory` to skip Ring-0 `MemoryEmptyWorkingSets` (`Ring-0=0xFFFFFFFF`), leaving Protected Processes (`MsMpEng.exe`, `MemCompression`, `Registry`, `dwm.exe`) and System/Session Working Sets untrimmed. Now Ring-0 `MemoryEmptyWorkingSets` runs automatically whenever no excluded process is currently running.
  - **Two-Stage Modified + Standby Settlement**: Added a 120 ms settle window for Windows' asynchronous Modified Page Writer after `WorkingSet` -> `ModifiedPageList` -> `ModifiedFileCache` -> `StandbyList (0-7)`, followed by a straggler `MemoryFlushModifiedList` (if >16 MB remains) and final `MemoryPurgeStandbyList` sweep.
  - **Mounted Volume Cache Flush (`PhFlushVolumeCache` Parity)**: Enumerates all fixed volumes via `FindFirstVolumeW`/`FindNextVolumeW` (`\\?\Volume{...}`) plus fixed drive-letter fallback under the reverted Administrator token (`RevertToSelf()`) so `ModifiedFileCache` flushes volumes cleanly instead of returning `0/5`.
  - **Clear Compression Store Diagnostics**: Attempts `NtSetSystemInformation(SystemStoreInformation, SystemStoreTrimRequest=21)` (V2 & V1) + `MemCompression` working-set trim, and reports clearly when Windows restricts user-mode store trim to signed kernel drivers.
- **Full Per-Adapter Network Discovery (`GetIfTable2` 64-bit Upgrade)**:
  - Replaced legacy 32-bit `GetIfTable` with 64-bit `GetIfTable2` + `FreeMibTable` (`MIB_IF_ROW2`).
  - Filters out `InterfaceAndOperStatusFlags.FilterInterface` (eliminating duplicate `-WFP 802.3 MAC Layer Lightweight Filter`, `-QoS Packet Scheduler`, `-Native WiFi Filter`, and `-Virtual WiFi Filter` pseudo-interfaces and fixing 6x aggregate throughput double-counting).
  - Displays **all** real physical, virtual, VPN, Ethernet, Wi-Fi, Bluetooth, and USB-tethering (RNDIS) adapters—both Connected and Disconnected/Standby—with no 8-adapter truncation, friendly Windows `Alias` + `Description`, and auto-wrapping 2-row adapter pills (up to 12 clickable pills).

## v6.6 (Pure C++23 Native — 1:1 Visual Replication & Zero-Artifact Resize)
- **Zero-White-Artifact Window Resizing**: Subclassed all owner-drawn buttons (`DarkBtnSubclassProc`) to suppress default `WM_ERASEBKGND` white fills, set `WNDCLASSEXW.hbrBackground` to `#090C10`, switched `LayoutControls()` to atomic `BeginDeferWindowPos` / `DeferWindowPos(..., SWP_NOREDRAW)` / `EndDeferWindowPos` + single `RedrawWindow(..., RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW)`, and replaced white `WS_EX_CLIENTEDGE` borders with dark `WS_BORDER` + `DarkMode_Explorer`.
- **Colorful & Professional GitHub-Dark Obsidian Theme**: Added `NM_CUSTOMDRAW` color-coded table rendering across all ListViews (alternating `#0D1117`/`#11161F` rows, emerald `Active` status `#3FB950`, cyan command lines `#79C0FF`, blue `RAM %` `#58A6FF`, orange `Threshold (MB)` `#F0883E`, purple excluded working sets `#D2A8FF`) plus custom dark column headers (`DarkHeaderProc`).
- **Complete 1:1 Visual & Functional Replication Across All 7 Tabs**:
  - **Process Monitor**: Added collapsible parent-child process tree (`Expand All` / `Collapse All`, `v`/`>` toggles), per-row checkboxes (`LVS_EX_CHECKBOXES`), `PID`, `Status`, `Command Line / Path`, `RAM % (Working Set)`, `Virtual / Commit`, and `Threads`, alongside System Informer right-click actions (`Suspend`, `Resume`, `Set Priority`, `Open File Location`, `Terminate Process Tree`).
  - **Performance**: Added translucent `AlphaBlend` (`msimg32`) area shading under live waveforms, `Overall Utilization` / `Logical Processors Grid` toggle buttons + `Show Kernel Times` checkbox in CPU view, and the clickable Per-Adapter Network subsection.
  - **Monitored Auto-Clean**: Added live running-process dropdown ComboBox, 7-column dark table (`[x] PID / Scope`, `Process Name`, `Command Line / Lineage`, `Current RAM`, `Threshold (MB)`, `Cooldown (s)`, `Times Cleaned`), and 1-click row-to-editor loading.
  - **Process(es) Excluded**: Full 5-column dark table (`[x] PID / Scope`, `Process Name`, `Command Line / Inherited Parent Lineage`, `Current / Excluded Working Set`, `Excluded Timestamp`).
  - **Settings**: 2x2 4-card dark grid with all 24 settings controls and live dynamic-color Tray Preview badge.
  - **TRACE Log Console**: Added `Log Level` dropdown (`TRACE`/`INFO`/`WARN`), `Entity Filter` dropdown, and `Auto-Scroll` checkbox.
- **Preserved v6.5 Native Ring-0 Engine**: Retains the fast 1-pass Ring-0 cleaning pipeline (`WorkingSet` -> `ModifiedPageList` -> `ModifiedFileCache` with `RevertToSelf()` Admin token -> `StandbyList 0-7`, `CompressionStore` via `NtSetSystemInformation` `SystemStoreTrimRequest=21`), animated `ABSOLUTE AUTHORITY` slider (`TrustedInstaller + SYSTEM`), single-click tray toggle, Close-to-Tray, Global Hotkey (`Ctrl+F1`), and Fullscreen/D3D Game Guard.

# Changelog — System Memory Manager

## [v6.5] — 2026-11-21 (Pure C++23 — Exact 1-Pass System Informer Cleaning Parity Fix)
### Fixed
- **Single-Pass RAM Cleaning Parity (`src/ntapi_cleaner.cpp`)**:
  - **Root Cause 1 (Modified Page List Ordering)**: Running `ModifiedPageList` *before* `WorkingSet` caused `WorkingSet` to leave 2-3 GB of newly-evicted dirty pages stuck in the Modified Page List (still counted as In-Use RAM) until the *next* manual clean. Restored exact System Informer order (`CombineMemoryLists` -> `CompressionStore` -> `SystemFileCache` -> `RegistryCache` -> `WorkingSets [Ring-0]` -> `ModifiedPageList` -> `ModifiedFileCache` -> `StandbyList 0-7` -> `StandbyP0` -> `VirtualRAM`) so all dirty pages are flushed and purged to Free RAM in a single pass.
  - **Root Cause 2 (`CompressionStore` `0xC0000003`)**: Per `ntexapi.h` line 5523, `SystemStoreTrimRequest (21)` is a SET class (`NtSetSystemInformation`), not QUERY (`NtQuerySystemInformation`). Switched `SystemStoreTrimRequest` to `NtSetSystemInformation(SystemStoreInformation, ...)` so Windows Memory Compression is trimmed directly.
  - **Root Cause 3 (`ModifiedFileCache` `0/5` under TrustedInstaller)**: Temporarily reverts thread impersonation (`RevertToSelf()`) to the elevated Administrator process token (`SeManageVolumePrivilege`) during `FlushFileBuffers` on `\\.\X:` fixed volumes, then re-applies `TrustedInstaller`/`SYSTEM` authority.
  - **Speed Optimization**: Skips the redundant 440-process user-mode loop when Ring-0 `MemoryEmptyWorkingSets` succeeds and no processes are excluded, cutting working-set trim overhead from ~2s down to ~150 ms.

---

## [v6.4] — 2026-11-21 (Pure C++23 — Full 1:1 Settings, Single-Click Tray Toggle, Per-Adapter Network & Imported System Utilities)
### Added & Fixed
- **Single-Click Tray Icon Toggle (`WM_LBUTTONUP`) + Close to Tray**:
  - Clicking the tray icon once displays the window immediately; clicking it again tucks it away to the system tray immediately. Middle-click triggers Quick Clean RAM.
  - `Close to System Tray when clicking Window Close (X)` is now enabled by default and immediately persisted on toggle.
- **Per-Adapter Network Subsection (`src/telemetry_hw.cpp`, `src/main_gui.cpp`)**:
  - Enumerates every active non-loopback network adapter individually (`GetIfTable` + `GetIpAddrTable`) with per-adapter Name, Type (`Ethernet`/`Wi-Fi`/`Tunnel`), State, IPv4, MAC, Link Speed (Mbps), live Send/Recv B/s, Total Sent/Recv, and per-adapter 60-sample waveform history.
  - Added clickable **Per-Adapter Selector Pills** above the Network waveform and a live **Per-Adapter Breakdown Table** below it.
- **Complete 1:1 4-Card Settings Tab & Highlighted Tabs Polish**:
  - Replicated all 24 Settings controls across the 4-card grid (Close/Minimize/Start-Minimized to Tray, Always on Top, Clean on Startup, Tray Balloon Notifications, Post-Clean Popup, Manual Clean Confirmation, Dynamic Status Tray Preset + Warning/Danger % Thresholds, Periodic Interval + Physical & Virtual RAM Threshold Auto-Clean, Fast ~1s Mode, Fullscreen Game Guard, and Global Hotkey `Ctrl+F1`).
  - Fixed `Monitored Auto-Clean` input spacing and added 1-click row-to-editor loading; added `Excluded Timestamp` column and checkboxes to `Process(es) Excluded`; added `RAM % (Working Set)` to `Process Monitor`.
- **Imported Remaining Mem Reduct & System Informer Utilities**:
  - Global Hotkey (`RegisterHotKey` `Ctrl+F1`), Tray Balloon Notifications (`NIF_INFO`), Fullscreen/D3D Game Guard (`SHQueryUserNotificationState`), Lifetime RAM Freed tracking, plus `Process Monitor` right-click utilities: `Suspend Process` (`NtSuspendProcess`), `Resume Process` (`NtResumeProcess`), `Set Priority` (`High`/`Normal`/`Below Normal`/`Idle`), `Open File Location`, and `Terminate Process Tree`.

---

## [v6.3] — 2026-11-21 (Pure C++23 — ~1s Fast Pipeline, Full 7-Tab 1:1 Parity & Hardware Telemetry)
### Added & Fixed
- **Upgraded to ISO C++23 (`-std=c++23`)**: Recompiled the entire native Win32/NTAPI codebase under `-std=c++23` with zero warnings (`-Wall -Wextra`).
- **Blazing-Fast ~1s Cleaning Pipeline (`src/ntapi_cleaner.cpp`)**:
  - Diagnosed from execution log that `ModifiedPageList` (8.0s) + duplicate `MemoryFlushModifiedList` in Stage 10 (9.0s) accounted for 17s of the 23s runtime.
  - Added **Fast ~1s Clean Mode** (default ON in Settings Card 3): pre-flushes pre-existing dirty pages before WorkingSet trim, eliminates the duplicate 8-second Modified flush, runs an **8-thread parallel** `SetProcessWorkingSetSizeEx(..., QUOTA_LIMITS_HARDWS_MIN_DISABLE | QUOTA_LIMITS_HARDWS_MAX_DISABLE)` sweep to break hard-minimum working-set locks, fixes volume flushing via `FlushFileBuffers` across all fixed NTFS drives, and cleanly detects disabled Windows Memory Compression.
- **Dynamic Top-Left Authority Status Pill (`src/main_gui.cpp`)**:
  - Fixed the static `"Ring-0 Admin"` label — now updates live to `"TrustedInstaller + SYSTEM"` (crimson pill), `"NT AUTHORITY\SYSTEM"` (amber pill), `"Administrator (Ring-0)"` (green pill), or `"Standard User"` when the **ABSOLUTE AUTHORITY** slider is toggled.
- **Full 6-Section Hardware & Kernel Performance Tab (`src/telemetry_hw.h`, `src/telemetry_hw.cpp`)**:
  - Added live native Windows telemetry for **`CPU`** (`__cpuid` brand string, Total/Kernel %, Context Switches/s, System Calls/s), **`Memory`**, **`Disk (I/O + Volumes)`** (Read/Write B/s, IOPS, mounted drive capacities), **`Network (Internet)`** (Send/Receive B/s, adapter name, link speed via `iphlpapi.dll`), **`GPU (Engines + VRAM)`** (adapter name, Dedicated & Shared VRAM via `dxgi.dll`), and **`Kernel, Pools + Pagefile`**.
- **100% 1:1 Replication of All 4 Highlighted Tabs (`Process Monitor`, `Monitored Auto-Clean`, `Process(es) Excluded`, `Settings`)**:
  - Subclassed ListView headers (`DarkHeaderProc`) for dark `#161B22` headers with `#58A6FF` blue bold titles across all tables.
  - Replicated the 2-row `Process Monitor` toolbar, rounded `Monitored Auto-Clean` add/configure card, orange warning banner on `Process(es) Excluded`, and 2x2 4-card `Settings` grid with live tray icon preview badge.

---

## [v6.2] — 2026-11-21 (1:1 Visual Clone + Full System Informer Cleaning Parity)
### Fixed
- **Programmatic RAM-Cleaning Parity (Closing the 80%->70% vs 80%->38% Gap in `src/ntapi_cleaner.cpp`, `src/authority.cpp`)**:
  - Fixed `SM_STORE_COMPRESSION_INFORMATION_REQUEST` struct layout to match `ntexapi.h` lines 6112-6140 (`Version = 3` 40-byte V1 and `Version = 4` 48-byte V2 with `ULONG WorkingSetSize`, plus direct working-set trim on `CompressionPid`).
  - Aligned execution order 1:1 with System Informer (`CombineMemoryLists` -> `CompressionStore` -> `SystemFileCache + PagedPool + SystemPTEs` -> `RegistryCache` -> `WorkingSets [Ring-0 + Per-Process Sweep]` -> `ModifiedPageList` -> `ModifiedFileCache` -> `StandbyList 0-7` -> `StandbyList P0` -> `VirtualRAM Final Post-Flush Sweep`).
  - Enabled all 19 privileges on BOTH the process token (`CurrentThread = FALSE`) and the impersonated thread token (`CurrentThread = TRUE`) inside `ScopedThreadAuthority`.
  - Defaulted cleaning mask to `REDUCT_MASK_ALL (0x3FF)` (all 10/10 regions).
- **100% 1:1 GitHub-Dark Obsidian Visual Replication & Legibility Fixes (`src/main_gui.cpp`)**:
  - Fixed MinGW `msvcrt.dll` `swprintf` `%s` truncation bug (`12.8% (1 / 7)` -> `12.8% (1.07 GB / 7.76 GB)`) by switching all string formatting to `std::wostringstream`.
  - Replaced all standard Win32 buttons, tabs, and checkboxes with 100% owner-drawn (`BS_OWNERDRAW`) dark controls matching the exact Python v6.0 GitHub-Dark palette (`#090C10`, `#0D1117`, `#161B22`, `#21262D`, `#30363D`, `#1F6FEB`, `#238636`, `#DA3633`, `#E6EDF3`) with crisp ClearType text and drawn white checkmarks.
  - Eliminated flickering by replacing `WS_EX_COMPOSITED` with `WS_CLIPCHILDREN`, offscreen `BitBlt` double-buffering, targeted per-region invalidation, and a 60 FPS smooth glide animation for the **ABSOLUTE AUTHORITY** pill slider.
  - Added the 18-row **Live Memory Lists, System Cache + Virtual RAM** panel on Tab 0 and the 6-card clickable **Resource Telemetry Views** sidebar with live sparklines on Tab 2.
  - Verified live via Wine + Xvfb screenshots and `.mp4` video capture before and after the overhaul.

---

## [v6.1] — 2026-11-21 (Pure Native C++17 Edition — Zero Python)
### Added
- **100% Pure Native C++17 Codebase & Win32 GUI (`SystemMemoryManager.exe`)**:
  - Removed Python completely — both the Ring-0 NTAPI cleaning engine and the entire 7-tab dark-mode GUI are written in pure C++17 and statically compiled into a standalone 2.6 MB 64-bit Windows PE32+ executable (`SystemMemoryManager.exe`) requiring zero external runtime DLLs.
  - Full 7-tab native UI parity: `RAM Cleaner`, `Process Monitor` (hierarchical parent-child process tree with `Ctrl+A`, `Shift+Click`, `Ctrl+Click`, `Delete` forceful termination, and right-click context menu), `Performance` (double-buffered CPU/RAM/Commit graphs + System Informer/Task Manager kernel counters), `Monitored Clean` (always-visible checkboxes, column-0 Select/Unselect All, editable MB threshold, isolated per-process auto-cleaning), `Excluded`, `Settings`, and live `Logs`.
- **Prominent Absolute Authority Slider (`src/authority.h`, `src/authority.cpp`, `src/main_gui.cpp`)**:
  - Added a dedicated, custom-drawn **ABSOLUTE AUTHORITY SLIDER** security panel in the top header bar (and tray context menu).
  - Sliding it ON enables all 19 Windows privileges via `RtlAdjustPrivilege`, acquires and impersonates an `NT AUTHORITY\SYSTEM` token (`winlogon.exe`/`lsass.exe`), starts the `TrustedInstaller` service via SCM if stopped, duplicates and elevates the `NT SERVICE\TrustedInstaller` token, and automatically applies it across all Ring-0 cleaning, volume-flushing, and process-termination worker threads (`ScopedThreadAuthority`).
  - Sliding it OFF cleanly reverts impersonation (`RevertToSelf`) and closes elevated token handles.
- **Full Native Build Scripts**: Included `build_mingw.bat` and `CMakeLists.txt` (MSVC + MinGW-w64) alongside all C++ sources and Win32 resources.

---

## [v6.0] — 2026-11-21
### Added
- **Compiled Native 64-Bit Windows Executable (`SystemMemoryManager.exe`)**:
  - Standalone portable C++17 Win32/NTAPI 64-bit PE32+ executable (`cpp_native/` source + `build_cpp.bat` included) with zero external runtime DLL dependencies, embedded UAC `requireAdministrator` manifest, PerMonitorV2 DPI awareness, and embedded `system_memory_manager.ico`.
  - Double-buffered (`WS_EX_COMPOSITED` + offscreen memory DC `BitBlt`) dark-mode GUI with zero flickering across all 4 tabs (`RAM Cleaner`, `Process Monitor`, `Performance`, `Settings`), live dynamic System Tray RAM % icon with 5 high-contrast presets, and `--clean` / `--self-test` CLI flags.

### Fixed
- **100% 1:1 Synchronous Ring-0 RAM Cleaning Engine (`smm_engine_cleaner.py`, `smm_ntapi_structs.py`, `cpp_native/ntapi_cleaner.cpp`)**:
  - Removed all artificial daemon-thread timeouts (`35 ms`–`140 ms`) that were abandoning `NtSetSystemInformation` / `NtFlushBuffersFile` kernel calls mid-flight before Windows finished freeing RAM; all 10 memory regions now execute synchronously in exact kernel order (`Working Sets` -> `System File Cache + Paged Pool + System PTEs` -> `Compression Store` -> `Modified File Cache / Volumes` -> `Modified Page List` -> `Standby List 0-7` -> `Standby Priority-0` -> `Registry Cache` -> `Combine Memory Lists` -> `Virtual RAM / pagefile.sys`).
  - Implemented `SystemStoreInformation (0x6D)` Compression Store trim (`MemCompressionInfoRequest = 22` -> `SystemStoreTrimRequest = 21`, supporting both Win11 24H2+ V2 24-byte and Win10/11 V1 16-byte `SM_SYSTEM_STORE_TRIM_REQUEST` structs).
  - Restored `NtSetSystemInformation` calls for `SystemPagedPoolInformationEx (0x77)` and `SystemSystemPtesInformationEx (0x78)` alongside `SystemFileCacheInformationEx (0x51)` and `SetSystemFileCacheSize`.
  - Switched `Combine Memory Lists (0x82)` to synchronous zero-initialized `MEMORY_COMBINE_INFORMATION_EX` (`Flags = 0`) and `Modified File Cache` to full synchronous `NtFlushBuffersFile` across all mounted volumes.
- **Live GUI Audit & Zero-Flicker Fixes (`smm_main_window.py`, `smm_window_tabs.py`, `smm_widgets_explorer.py`, `smm_widgets_perf.py`)**:
  - Launched and visually audited all 7 tabs of the live PySide6 GUI.
  - Added crisp white SVG checkmarks to all checked checkboxes across all tabs.
  - Refactored `Process Monitor`, `Monitored Auto-Clean`, and `Process(es) Excluded` toolbars into clean 2-row non-clipping layouts and widened table column headers so zero text is truncated.
  - Widened the `Performance` sidebar to `268px`, enabled `Qt.WA_OpaquePaintEvent` on all 4 custom Performance widgets, and removed full-window QSS re-application on CPU mode toggle.
  - Fixed horizontal overflow in `Settings` Card 4 (`Configuration Directory`) so `Browse...`, `Reset to Root Folder`, and wrapped path text fit with zero horizontal scrollbar.
  - Eliminated table/tree flickering during live telemetry refreshes by removing `setUpdatesEnabled(False/True)` toggles and forced `viewport().update()` repaints on in-place updates.

---

# System Memory Manager — Changelog

All notable changes, kernel/NTAPI optimizations, bug fixes, and modular architecture updates across releases of **System Memory Manager** are documented in this file.

## [v5.9] — 2026-11-11

### 1. Fixed `RuntimeError: libshiboken: Internal C++ object (ProcessTreeWidgetItem) already deleted`
- **Root Cause (`ExplorerProcessTreeView` in `smm_widgets_explorer.py`)**:
  - When a process row was clicked in **Process Monitor**, `self._anchor_item` stored a Python wrapper to that row's `ProcessTreeWidgetItem`.
  - On a subsequent telemetry refresh (`update_processes()`), when the process tree topology changed and `self.clear()` was called, Qt destroyed all underlying C++ `ProcessTreeWidgetItem` objects. If the previously clicked process had exited (`anchor_pid not in self._pid_to_item`), `self._anchor_item` was not reset to `None`, leaving a dangling reference to a deleted C++ object.
  - Every subsequent call to `_on_telemetry_snapshot()` and `_on_main_tab_changed()` called `_pid_of_item(self._anchor_item)` -> `item.data(1, Qt.UserRole)`, raising `RuntimeError: libshiboken: Internal C++ object (ProcessTreeWidgetItem) already deleted` and aborting the rest of `_on_telemetry_snapshot()`.
- **Fix**:
  - Reset `self._anchor_item = None` and `self._drag_vis_items.clear()` immediately before `self.clear()`, and explicitly set `self._anchor_item = None` whenever `anchor_pid` is no longer present in `self._pid_to_item` or fails validation on `same_topology` passes.
  - Wrapped `_pid_of_item()` in a `try ... except (RuntimeError, ReferenceError, Exception): return 0` guard so any stale `QTreeWidgetItem` reference safely returns `0`.
  - Wrapped `self.proc_table.update_processes(...)` in `_on_telemetry_snapshot()` and `_on_main_tab_changed()` in protective `try ... except` blocks so UI table updates can never interrupt telemetry, Auto-Clean, or status bar execution.

### 2. Fixed `QBackingStore::flush() called for QWidgetWindow(...) which does not have a handle`
- **Root Cause**: Pressing `Ctrl+C` (`SIGINT`) in the console triggered `win.force_shutdown_and_exit()` synchronously inside the signal timer callback while Qt still had queued `UpdateRequest` / `Paint` events for the closing window.
- **Fix (`smm_selftest.py` & `smm_main_window.py`)**:
  - Deferred signal-triggered shutdown via `QTimer.singleShot(0, win.force_shutdown_and_exit)`.
  - Updated `force_shutdown_and_exit()` to purge `QEvent.UpdateRequest` and `QEvent.Paint` across all application widgets (`app.removePostedEvents(None, ...)`).
  - Installed a Qt message handler (`qInstallMessageHandler`) that filters out benign `QBackingStore::flush()` teardown messages during process exit.

### 3. Fixed All 4 Root Causes Preventing "Auto-Clean" from Cleaning RAM When Enabled
- **Fix A — Periodic Interval Auto-Clean Scope Bug (`_on_auto_clean_countdown_tick` in `smm_main_window.py`)**:
  - Previously, `_on_auto_clean_countdown_tick()` checked `if "Monitored" in scope:` and ended that block with an unconditional `return`. Because the default `auto_clean_scope` is `"Both System-Wide and Monitored Processes"` (which contains `"Monitored"`), the function always returned early and **never** called `self._trigger_system_clean(is_auto=True, trigger_source="Periodic Timer Auto-Clean")`.
  - Fixed `_on_auto_clean_countdown_tick()` so:
    1. When `scope` is `"Both System-Wide and Monitored Processes"` or `"Monitored Processes Only"`, it trims active monitored processes and updates their per-rule statistics and UI table.
    2. When `scope` is `"Both System-Wide and Monitored Processes"` or `"System-Wide (All Checked Parent Regions)"`, it **always** executes `self._trigger_system_clean(is_auto=True, trigger_source="Periodic Timer Auto-Clean")` across all checked Parent Memory Regions.
- **Fix B — PEB Process Identity Cache Poisoning (`enumerate_processes` in `smm_engine_telemetry.py`)**:
  - Previously, startup pre-show and Performance-tab `enumerate_processes(..., fast_only=True)` passes wrote `(ctime, "", "")` (empty `exe_path` and `cmdline`) into `self._proc_identity_cache[pid]` for all processes. Subsequent `fast_only=False` cycles saw `cached_id is not None` and reused those empty strings forever.
  - Upgraded `_proc_identity_cache` to track `(ctime, exe_path, cmdline_str, peb_queried: bool)` so `fast_only=True` passes never poison subsequent PEB lookups.
- **Fix C — Monitored Process Rule Re-Binding Across Restarts & `mon_names` Lookup (`smm_models.py` & `smm_workers.py`)**:
  - Updated `TelemetryWorker` to pass all enabled monitored and excluded process names into `enumerate_processes()` (not only `match_all_same_name=True` rules).
  - Updated `MonitoredProcessRule.matches_process()` and `ExcludedProcessEntry.matches_process()` so non-interpreter applications (e.g., `everything.exe`, `brave.exe`) whose original PID is no longer active automatically re-bind by executable name when `cmdline`/`exe_path` has not yet been populated.
- **Fix D — Busy-Cleaner Guard & Top-Banner Auto-Clean Quick Toggle (`smm_main_window.py` & `smm_window_tabs.py`)**:
  - Added `_is_cleaner_busy()` check at the start of `_evaluate_threshold_auto_clean()` and `_on_auto_clean_countdown_tick()` so cooldown/timer epochs are never consumed while another clean is still running.
  - Added a synced `⏱️ Auto-Clean` quick-toggle checkbox directly in the top banner (`tier1`) next to the countdown badge so Periodic Auto-Clean can be toggled with one click from any tab.

### 4. Modular Multi-Script Architecture (Nuitka & PyInstaller Ready)
- Refactored the 13,000+ line monolithic script into 14 focused modules plus entry points and build scripts:
  - `smm_constants.py` — Version (`5.9`), root paths, OS/Qt imports, NTSTATUS & privilege constants, region bitmasks, tray metrics & color presets, icon generator, formatting helpers.
  - `smm_logger.py` — `TraceLogRecord`, `CentralTraceLogger`, `LOGGER()`.
  - `smm_ntapi_structs.py` — Native Windows NTAPI, Win32, PSAPI & PDH ctypes structures and `serialize_ctypes_io()`.
  - `smm_models.py` — `EmptyOptionSpec`, `EMPTY_MENU_OPTIONS`, `MemoryListsSnapshot`, `PerformanceTelemetrySnapshot`, `CleanExecutionReport`, `ProcessMetrics`, `ExcludedProcessEntry`, `MonitoredProcessRule`, `AppSettings`.
  - `smm_engine_core.py` — `EngineCoreMixin` (NTAPI DLL initialization, traced/capped syscalls, privilege escalation, `SYSTEM`/`TrustedInstaller` token impersonation, memory list queries, process hierarchy tree).
  - `smm_engine_cleaner.py` — `EngineCleanerMixin` (All 10 memory cleaning regions, `execute_selected_options`, per-process memory cleaning, forceful task termination).
  - `smm_engine_telemetry.py` — `EngineTelemetryMixin` & unified `SystemMemoryManagerEngine` (Hardware info, Performance tab telemetry, GPU PDH counters, process enumeration).
  - `smm_state.py` — `ApplicationStateManager` (`config.json` persistence, instance-aware exclusions & monitored process evaluation).
  - `smm_workers.py` — `TelemetryWorker`, `CleanerWorker`, `ProcessTableModel`.
  - `smm_widgets_explorer.py` — `ModifiableCellInlineDelegate`, `ProcessTreeCheckboxDelegate`, `ProcessTreeWidgetItem`, `ExplorerProcessTreeView`, `ExplorerTableWidget`, `build_dynamic_qss()`.
  - `smm_widgets_perf.py` — 60 FPS `PerformanceHistoryGraph`, `PerformanceSidebarCard`, `CpuLogicalCoresGridWidget`, `MemoryCompositionBarWidget`.
  - `smm_window_tabs.py` — `WindowTabsBuilderMixin` (UI builders for all 7 tabs, system tray, and Performance tab updaters).
  - `smm_main_window.py` — `SystemMemoryManagerWindow` (main window lifecycle, telemetry & Auto-Clean controllers, process/monitored/excluded actions).
  - `smm_selftest.py` — `run_self_test()`, CLI `--clean` runner, Qt message filter, and `main()`.
  - `system_memory_manager.py` & `system_memory_manager_v5_9.py` — Main entry-point scripts.
  - `build_nuitka.py`, `build_nuitka.bat`, `build_pyinstaller.py`, `build_pyinstaller.bat`, `system_memory_manager.spec` — Updated to verify and bundle all 14 modular scripts (`--follow-imports` + `--include-module=smm_*` for Nuitka; `--paths` + `--hidden-import=smm_*` for PyInstaller).

---

## [v5.8] — 2026-11-10
- Upgraded Performance tab waveforms to 60 FPS (`16 ms`, `Qt.PreciseTimer`) phase-locked rendering (`_render_head`) with hardware-cached waveform layers (`_waveform_pixmap`), sub-pixel crosshair hover, and async background PDH GPU polling.
- Isolated `Monitored Auto-Clean` per-process threshold triggers to clean only the exceeding monitored process without triggering a global system-wide purge.
- Added custom high-contrast `QPainter` checkbox delegates (`ModifiableCellInlineDelegate` and `ProcessTreeCheckboxDelegate`) so checkboxes are always visible across all tables and trees.
- Enabled clicking the `✓` checkbox column header (Column 0) in `Monitored Auto-Clean` and `Process(es) Excluded` to toggle Select All / Unselect All.
- Deferred donor token scanning and PDH initialization off the startup path and added synchronous Frame-1 pre-show telemetry population.
- Reduced full 10-region memory cleaning latency to `~220–650 ms` (`< 1s`) via capped registry hive reconciliation (`35 ms`) and uncontested Ring-0 `MemoryEmptyWorkingSets`.

## [v5.7] — 2026-11-10
- Added customizable System Tray icon metrics (14 live parameters, defaulting to Physical RAM % as a clean digit) and 10 high-contrast attuned color presets (`TRAY_COLOR_PRESETS`).
- Added multi-resolution `.ico` generation (`system_memory_manager.ico`) and application brand icon.
- Synchronized `Parent Memory Regions Selector` bitmask (`0x001`–`0x3FF`) across Manual Clean, Quick Clean RAM, and Auto-Clean.

## [v5.6] — 2026-11-10
- Added `NT AUTHORITY\SYSTEM` and `NT SERVICE\TrustedInstaller` token duplication and impersonation (`_acquire_system_or_trustedinstaller_token`) plus all 15 NT privileges.
- Added forceful `"🛑 End Task (Del)"` in `"Process Monitor"` (top toolbar button, right-click context menu `"End Task"` / `"End Task Tree"`, and `Delete` key shortcut scaling with multi-selection).
- Added the unified `"📈 Performance"` tab combining Windows Task Manager and System Informer (`sysinfo.c`, `memprv.c`, `gpumon.c`, `etwstat.c`, `netprv.c`) across 6 resource views (`CPU`, `Memory`, `Disk`, `Network`, `GPU`, and `Kernel, Pools + Pagefile`) with deduplicated telemetry fields.

## [v5.5] — 2026-11-10
- Removed `"status"` from `psutil.process_iter` on Windows to eliminate per-process `NtQuerySystemInformation(SystemProcessInformation)` stalls.
- Paused `TelemetryWorker` while `CleanerWorker` holds `_clean_lock`.

## [v5.4] — 2026-11-10
- Fixed mouse-drag selection lag in `ExplorerProcessTreeView` and `ExplorerTableWidget` via delta-row updates and Qt6 `event.position().toPoint()`.
- Restricted `Ctrl + A` (`Select All`) in `"Monitored Auto-Clean"` and `"Process(es) Excluded"` to require clicking inside the `"Checkbox"` (`✓`) column first, and cleared selection when clicking empty table areas.
- Added single-click inline cell editing (`ModifiableCellInlineDelegate`) for `"Threshold (MB)"` in `"Monitored Auto-Clean"`.

## [v5.3] — 2026-03-31
- Implemented Windows Task Manager-style inherited process tree view (`ExplorerProcessTreeView`) in `"Process Monitor"`.
- Added instance-aware process & child disambiguation (`MULTI_INSTANCE_HOST_EXECUTABLES`) so selecting one `python.exe` script never excludes or monitors a separate `python.exe` GUI application.
- Added Windows File Explorer multi-selection (`Ctrl+A`, mouse-drag, `Shift+Click`, `Ctrl+Click`, and `Delete` key removal).

## [v5.2] — 2026-03-30
- Enabled Ring-0 `MemoryEmptyWorkingSets (2)` with excluded-process `QUOTA_LIMITS_HARDWS_MIN_ENABLE` pinning to clean Protected Process Light (`PPL`) and Windows Defender (`MsMpEng.exe`) working sets.
- Added 3-Tier Kernel System Working Set cleaning (`SystemFileCacheInformationEx 0x51`, `SystemPagedPoolInformationEx 0x77`, `SystemSystemPtesInformationEx 0x78`).
- Fixed `QFont::setPointSize: Point size <= 0 (-1)` crash on right-click context menus by enforcing point-sized (`pt`) typography across all QSS rules and `QMenu` instances.

## [v5.1] — 2026-03-29
- Added `[VM_DIAG]` kernel paging telemetry (`SystemPerformanceInformation 0x02`), `[COMMIT_BREAKDOWN]`, `[TOP_PAGEFILE_PROCS]`, `[COMPRESSION_STORE_QUERY]` (`SystemStoreInformation 0x6D`), and `[PAGEFILE_FLOW_ANALYSIS]`.

## [v5.0] — 2026-03-28
- Added full-depth `TRACE` I/O logging (`>> TX`, `<< RX`, raw hex buffers, decoded C structs, `NTSTATUS`/Win32 error codes, and microsecond `ms` latency) across all 10 memory cleaning regions.
- Removed all external third-party branding strings, redesigned the 2-tier responsive top banner with progressive DPI scaling, and styled modern pill scrollbars.

## [v4.0] — 2026-03-27
- Initial release with root-folder `config.json` and `system_memory_manager.log` persistence, 10-region NTAPI bitmask cleaning engine, Virtual RAM (`pagefile.sys`) cleaner, and Nuitka/PyInstaller build scripts.
