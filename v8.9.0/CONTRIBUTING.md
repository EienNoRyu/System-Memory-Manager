# Contributing to System Memory Manager

Thank you for your interest in contributing to **System Memory Manager (Pure C++23 Native Ring-0 Engine)**.

## Development Standards
1. **Zero External Dependencies:** Keep the application 100% standalone using native Win32, GDI+, DXGI, PDH, and undocumented NTAPI (`ntdll.dll`) — no runtime DLLs or frameworks.
2. **Strict Compiler Hygiene:** All code must compile cleanly with zero warnings under:
   ```bat
   g++ -O2 -std=c++23 -Wall -Wextra -Wshadow -Wformat=2 -Wunused -Wno-cast-function-type
   ```
3. **LBBDSA Verification:** Every PR automatically triggers our native `windows-latest` GitHub Actions LBBDSA suite:
   - Live Ring-0 NTAPI verification (`tests/test_smm_ring0_lbbdsa.cpp`)
   - Live native Windows GUI screenshot capture across all 7 tabs (`tests/run_ci_lbbdsa_win64.py`)
   - Zero-lingering-process teardown enforcement (`taskkill /F /T`)

## Submitting Changes
1. Fork the repository and create a feature branch.
2. Ensure all native Windows tests pass in CI.
3. Open a Pull Request describing the root cause, changes, and verification results.
