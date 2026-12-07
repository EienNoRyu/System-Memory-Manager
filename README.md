<p align="center">
  <img src="docs/assets/hero-banner.svg" alt="System Memory Manager Banner" width="100%"/>
</p>

<p align="center">
  <a href="https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/releases/latest"><img src="https://img.shields.io/github/v/release/ShinraBanshouNoRyuushin/System-Memory-Manager?style=for-the-badge&color=22c55e" alt="Latest Release"/></a>
  <a href="https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/actions/workflows/ci_build_and_release.yml"><img src="https://img.shields.io/github/actions/workflow/status/ShinraBanshouNoRyuushin/System-Memory-Manager/ci_build_and_release.yml?style=for-the-badge&label=Windows%20Ring-0%20LBBDSA" alt="CI Status"/></a>
  <img src="https://img.shields.io/badge/C%2B%2B-23-38bdf8?style=for-the-badge" alt="C++23"/>
  <img src="https://img.shields.io/badge/Platform-Windows%2010%2F11%20x64-0ea5e9?style=for-the-badge" alt="Windows x64"/>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-f59e0b?style=for-the-badge" alt="MIT License"/></a>
</p>

**System Memory Manager** is a standalone, zero-dependency **Pure C++23** native Win64 memory optimization, process management, and hardware telemetry suite powered directly by Windows Ring-0 `NtSetSystemInformation` NTAPI calls.

---

## Perpetual One-Liner Windows Download

Paste this into **Windows PowerShell** to automatically fetch the latest LBBDSA-verified release and extract it to `SystemMemoryManager_Latest`:

```powershell
$r = Invoke-RestMethod 'https://api.github.com/repos/ShinraBanshouNoRyuushin/System-Memory-Manager/releases/latest'; $a = $r.assets | Where-Object { $_.name -like 'SystemMemoryManager_*_Win64.zip' } | Select-Object -First 1; $z = Join-Path $env:TEMP $a.name; Invoke-WebRequest -Uri $a.browser_download_url -OutFile $z; Expand-Archive -Path $z -DestinationPath "$PWD\SystemMemoryManager_Latest" -Force; Remove-Item $z -Force; Write-Host "Ready ($($r.tag_name)): $PWD\SystemMemoryManager_Latest\SystemMemoryManager.exe" -ForegroundColor Green
```

---

## Core Architecture & Features

### 10-Stage Ring-0 NTAPI Memory Cleaning Pipeline
| # | Region | Mask | Underlying Windows Kernel API |
| :-: | :--- | :---: | :--- |
| 1 | **Compression Store Cache** | `0x100` | `NtSetSystemInformation(Class=0x6D, SystemStoreTrimRequest=21)` |
| 2 | **System File Cache** | `0x002` | `NtSetSystemInformation(Class=0x51, SystemFileCacheInformationEx)` |
| 3 | **Registry Cache** | `0x040` | `NtSetSystemInformation(Class=0x9B, RegistryReconciliation)` |
| 4 | **Working Sets (Ring-0 + Hard-WS Shield)** | `0x001` | `NtSetSystemInformation(Class=0x50, MemoryEmptyWorkingSets=2)` + Parallel Trim |
| 5 | **Modified File Cache** | `0x080` | Parallel multi-volume `NtFlushBuffersFile` across fixed volumes |
| 6 | **Standby List (All Priorities 0–7)** | `0x008` | `NtSetSystemInformation(Class=0x50, MemoryPurgeStandbyList=4)` |
| 7 | **Standby List (Priority 0)** | `0x004` | `NtSetSystemInformation(Class=0x50, MemoryPurgeLowPriorityStandbyList=5)` |
| 8 | **Virtual RAM Final Sweep** | `0x200` | Process `HeapCompact` + Final Standby Sweep |
| 9 | **Modified Page List** | `0x010` | `NtSetSystemInformation(Class=0x50, MemoryFlushModifiedList=3)` |
| 10 | **Combine Memory Lists** | `0x020` | `NtSetSystemInformation(Class=0x82, CombinePhysicalMemory)` |

### Key Capabilities
- **3-Stage Authority Slider (`Standard User` — `Administrator` — `TI`):** Escalates on-demand to `TrustedInstaller + SYSTEM` for protected working sets and kernel memory lists, or drops cleanly to Standard User.
- **Opt-In `IP` (Inherit Privileges) Restart:** Located beside `Restart Process`; OFF by default so relaunched apps safely start as Standard User, with a 1-second hover explanation popup and glowing active indicator when enabled.
- **Dedicated Region Profiles (`All` | `Monitored Process` | `Auto-clean`):** Independent 10-region bitmasks persisted in `config.ini` for manual cleans, monitored process triggers, and periodic/threshold auto-cleans.
- **Monitored Auto-Clean with Bulk Editing:** Path+Filename canonical matching, `Total RAM Used` in `% (Size)`, `Process Name` (with icon) -> `Instances` -> `State` column order, `Select All (Ctrl+A)` tick marks, bulk Threshold/Cooldown updates, and direct PPL `Memory Compression` trimming.
- **Hard-WS Exclusion Shield:** Protects excluded processes (e.g., screen recorders, FFmpeg) from working-set eviction during Ring-0 trims.
- **Real-Time Telemetry & TRACE Log Console:** Live CPU/RAM/Disk/Network/GPU/Pool graphs, System Informer-inspired hierarchical process tree, Snapshot Diff export, and microsecond NTAPI TRACE logging.

---

## Building From Source (Windows MinGW64 / MSYS2 UCRT64)

```bat
build_mingw.bat
```

Or via CMake:
```bat
cmake -B build -G Ninja
cmake --build build --config Release
```

---

## Automated Native Windows LBBDSA CI/CD
Every push runs on a real **`windows-latest`** runner in [GitHub Actions](https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/actions):
1. Compiles `SystemMemoryManager.exe` with `-O2 -std=c++23 -Wall -Wextra -Wshadow -Wformat=2 -Wunused` (0 warnings).
2. Executes `test_smm_ring0_lbbdsa.exe` against real Windows kernel memory lists, `TrustedInstaller` escalation, and synthetic 320 MB / 256 MB test processes.
3. Launches `SystemMemoryManager.exe` live, automates all 7 tabs + hover/selection/bulk-cooldown interactions, captures native Windows screenshots, enforces `taskkill /F /T` (0 lingering processes), and publishes a Permanent GitHub Release with `SHA256SUMS.txt`.
