<div align="center">
  <img src="docs/assets/hero-banner.webp" alt="System Memory Manager" width="100%" />
  <br /><br />
  <a href="https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/releases/latest"><img src="https://img.shields.io/github/v/release/ShinraBanshouNoRyuushin/System-Memory-Manager?style=flat-square&color=3B82F6" alt="Release" /></a>
  <img src="https://img.shields.io/badge/C%2B%2B-23-00599C?style=flat-square" alt="C++23" />
  <img src="https://img.shields.io/badge/Clean_Latency-46.7_ms-10B981?style=flat-square" alt="46.7 ms" />
  <a href="LICENSE"><img src="https://img.shields.io/github/license/ShinraBanshouNoRyuushin/System-Memory-Manager?style=flat-square" alt="License" /></a>
  <br /><br />
  <p><b>Sub-second Ring-0 NTAPI RAM cleaning, zero-eviction app exclusions, and native kernel pool leak attribution.</b></p>
  <p><a href="https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/releases/latest">Download Latest</a> · <a href="https://shinrabanshounoryuushin.github.io/projects/System-Memory-Manager/">Project Page</a> · <a href="https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/tree/old-versions">Archive</a></p>
</div>

<div align="center">
  <img src="docs/assets/demo.gif" alt="System Memory Manager Live Showcase" width="84%" />
</div>

## Why this exists

Standard RAM cleaners freeze the UI, trim your active game or browser along with everything else, and can't tell you why NonPaged Pool is silently eating 6 GB until reboot. System Memory Manager runs 16 parallel exclusion-safe worker threads (`46.7–62 ms` full clean), locks excluded apps against passive aging (`QUOTA_LIMITS_HARDWS_MIN_ENABLE`), and pinpoints kernel pool leaks with plain-language remediation steps.

## Quick Install

```powershell
$r = Invoke-RestMethod "https://api.github.com/repos/ShinraBanshouNoRyuushin/System-Memory-Manager/releases/latest"
$a = $r.assets | Where-Object { $_.name -like "*Win64.zip" } | Select-Object -First 1
Invoke-WebRequest $a.browser_download_url -OutFile "$env:TEMP\smm.zip"
Expand-Archive "$env:TEMP\smm.zip" "$env:LOCALAPPDATA\SystemMemoryManager" -Force
```

## Verified Benchmarks (Windows Server 2025 16 GB VM)

| Metric | Measured Result |
| --- | --- |
| Full-depth parallel trim | `46.7–62 ms` (`16` worker threads) |
| Cold GUI startup | `924 ms` |
| Excluded-app momentary eviction | `0%` (`0 ms` re-warm penalty) |
| Privilege escalation | `Admin` / `SYSTEM` / `TrustedInstaller` slider |
| Kernel leak hunter | `SystemPoolTagInformation` + `NtQueryObject` + `QueryAllTracesW` ETW |
| Automated verification | `40/40` checks + `48/48` stress pings · `0` CI warnings |

## Screenshots

| Overview & One-Click Clean | Process Inspector |
| :---: | :---: |
| ![Overview](docs/assets/screenshots/01_overview_clean.png) | ![Processes](docs/assets/screenshots/02_processes_inspector.png) |
| **Hardware Memory Telemetry** | **Kernel Leak Hunter** |
| ![Memory Telemetry](docs/assets/screenshots/03_memory_telemetry.png) | ![Leak Hunter](docs/assets/screenshots/04_kernel_leak_hunter.png) |

<details>
<summary><b>Build from Source & Version History</b></summary>

```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

- [CHANGELOG.md](CHANGELOG.md) · [Old Versions](https://github.com/ShinraBanshouNoRyuushin/System-Memory-Manager/tree/old-versions) · Licensed under [MIT](LICENSE).
</details>
