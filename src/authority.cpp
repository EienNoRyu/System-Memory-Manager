#include "authority.h"
#include "ntapi_cleaner.h"

#include <tlhelp32.h>

namespace smm {

namespace {

using NTSTATUS_T = LONG;
using PFN_RtlAdjustPrivilege = NTSTATUS_T(NTAPI*)(ULONG, BOOLEAN, BOOLEAN, PBOOLEAN);

SRWLOCK g_auth_lock = SRWLOCK_INIT;
HANDLE  g_hSystemToken = nullptr;
HANDLE  g_hTrustedInstallerToken = nullptr;
AuthorityStatus g_status{};

static const ULONG kAllPrivileges[19] = {
    2, 3, 4, 5, 7, 8, 9, 10, 13, 14, 17, 18, 19, 20, 21, 22, 23, 28, 29
};

DWORD FindProcessPidByName(const wchar_t* targetName) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, targetName) == 0) {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

void EnableAllTokenPrivileges(HANDLE hToken) {
    if (!hToken) return;
    static const wchar_t* kPrivNames[] = {
        SE_DEBUG_NAME, SE_TCB_NAME, SE_TAKE_OWNERSHIP_NAME, SE_BACKUP_NAME,
        SE_RESTORE_NAME, SE_SECURITY_NAME, SE_INCREASE_QUOTA_NAME,
        SE_PROF_SINGLE_PROCESS_NAME, SE_INC_BASE_PRIORITY_NAME,
        SE_LOAD_DRIVER_NAME, SE_SYSTEM_ENVIRONMENT_NAME, SE_SHUTDOWN_NAME,
        SE_MANAGE_VOLUME_NAME, SE_IMPERSONATE_NAME, SE_ASSIGNPRIMARYTOKEN_NAME,
        SE_CREATE_TOKEN_NAME, SE_AUDIT_NAME, SE_LOCK_MEMORY_NAME, SE_CHANGE_NOTIFY_NAME
    };
    for (const wchar_t* name : kPrivNames) {
        LUID luid{};
        if (LookupPrivilegeValueW(nullptr, name, &luid)) {
            TOKEN_PRIVILEGES tp{};
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Luid = luid;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr);
        }
    }
}

HANDLE DuplicateImpersonationTokenFromPid(DWORD pid) {
    if (!pid) return nullptr;
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) hProc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hProc) return nullptr;

    HANDLE hTok = nullptr;
    HANDLE hDup = nullptr;
    if (OpenProcessToken(hProc, TOKEN_DUPLICATE | TOKEN_QUERY, &hTok)) {
        if (DuplicateTokenEx(hTok, MAXIMUM_ALLOWED, nullptr,
                             SecurityImpersonation, TokenImpersonation, &hDup)) {
            EnableAllTokenPrivileges(hDup);
        }
        CloseHandle(hTok);
    }
    CloseHandle(hProc);
    return hDup;
}

DWORD EnsureTrustedInstallerServiceRunning() {
    DWORD pid = FindProcessPidByName(L"TrustedInstaller.exe");
    if (pid) return pid;

    SC_HANDLE hScm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!hScm) return 0;

    SC_HANDLE hSvc = OpenServiceW(hScm, L"TrustedInstaller", SERVICE_START | SERVICE_QUERY_STATUS);
    if (hSvc) {
        SERVICE_STATUS_PROCESS ssp{};
        DWORD bytesNeeded = 0;
        if (QueryServiceStatusEx(hSvc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &bytesNeeded)) {
            if (ssp.dwCurrentState == SERVICE_RUNNING && ssp.dwProcessId != 0) {
                pid = ssp.dwProcessId;
            } else {
                StartServiceW(hSvc, 0, nullptr);
                for (int i = 0; i < 30; ++i) {
                    Sleep(100);
                    if (QueryServiceStatusEx(hSvc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &bytesNeeded)) {
                        if (ssp.dwCurrentState == SERVICE_RUNNING && ssp.dwProcessId != 0) {
                            pid = ssp.dwProcessId;
                            break;
                        }
                    }
                }
            }
        }
        CloseServiceHandle(hSvc);
    }
    CloseServiceHandle(hScm);
    if (!pid) pid = FindProcessPidByName(L"TrustedInstaller.exe");
    return pid;
}

} // namespace

int EnableAllPrivileges(bool current_thread) {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return 0;
    auto fn = reinterpret_cast<PFN_RtlAdjustPrivilege>(GetProcAddress(ntdll, "RtlAdjustPrivilege"));
    if (!fn) return 0;

    int count = 0;
    for (ULONG p : kAllPrivileges) {
        BOOLEAN prev = FALSE;
        if (fn(p, TRUE, current_thread ? TRUE : FALSE, &prev) == 0) {
            count++;
        }
    }
    return count;
}

bool IsProcessElevated() {
    HANDLE hTok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hTok)) return false;
    TOKEN_ELEVATION elev{};
    DWORD cb = sizeof(elev);
    bool elevated = false;
    if (GetTokenInformation(hTok, TokenElevation, &elev, sizeof(elev), &cb)) {
        elevated = (elev.TokenIsElevated != 0);
    }
    CloseHandle(hTok);
    return elevated;
}

AuthorityStatus ActivateAbsoluteAuthority() {
    AcquireSRWLockExclusive(&g_auth_lock);

    AuthorityStatus st{};
    st.is_admin = IsProcessElevated();
    st.privileges_enabled = EnableAllPrivileges(false);
    st.privileges_total = 19;

    if (g_hTrustedInstallerToken) { CloseHandle(g_hTrustedInstallerToken); g_hTrustedInstallerToken = nullptr; }
    if (g_hSystemToken)           { CloseHandle(g_hSystemToken);           g_hSystemToken = nullptr; }

    if (st.is_admin) {
        DWORD sysPid = FindProcessPidByName(L"winlogon.exe");
        if (!sysPid) sysPid = FindProcessPidByName(L"lsass.exe");
        g_hSystemToken = DuplicateImpersonationTokenFromPid(sysPid);
        if (g_hSystemToken) {
            st.has_system_token = true;
            // Briefly impersonate SYSTEM strictly to open/duplicate TrustedInstaller's token
            ImpersonateLoggedOnUser(g_hSystemToken);
            EnableAllPrivileges(true);
        }

        DWORD tiPid = EnsureTrustedInstallerServiceRunning();
        st.trusted_installer_pid = tiPid;
        if (tiPid) {
            g_hTrustedInstallerToken = DuplicateImpersonationTokenFromPid(tiPid);
            if (g_hTrustedInstallerToken) {
                st.has_trusted_installer = true;
            }
        }
        // v8.8 CRITICAL FIX: Always revert the calling (GUI) thread back to the normal Admin token!
        // Keeping TrustedInstaller impersonation active on the Win32 GUI/DWM/Shell message loop thread
        // causes DWM/Shell_NotifyIconW/Explorer RPC deadlocks and wrong file ACLs.
        // Worker threads & kernel APIs acquire TI on-demand via ScopedThreadAuthority and revert immediately.
        RevertToSelf();
    }

    st.absolute_mode_active = (st.has_trusted_installer || st.has_system_token || st.is_admin);
    st.permission_stage = st.has_trusted_installer ? 2 : (st.is_admin ? 1 : 0);
    if (st.has_trusted_installer) {
        st.summary = L"TRUSTEDINSTALLER + SYSTEM + ADMIN (" + std::to_wstring(st.privileges_enabled) +
                     L"/19 Privs, TI PID " + std::to_wstring(st.trusted_installer_pid) + L")";
    } else if (st.has_system_token) {
        st.summary = L"NT AUTHORITY\\SYSTEM + ADMIN (" + std::to_wstring(st.privileges_enabled) + L"/19 Privs)";
    } else if (st.is_admin) {
        st.summary = L"ADMINISTRATOR (" + std::to_wstring(st.privileges_enabled) + L"/19 Privs)";
    } else {
        st.summary = L"STANDARD USER (Run as Administrator)";
    }

    g_status = st;
    ReleaseSRWLockExclusive(&g_auth_lock);

    AppendLog(L"[Authority] Absolute Authority ACTIVATED -> " + st.summary);
    return st;
}

AuthorityStatus DeactivateAbsoluteAuthority() {
    AcquireSRWLockExclusive(&g_auth_lock);
    RevertToSelf();
    if (g_hTrustedInstallerToken) { CloseHandle(g_hTrustedInstallerToken); g_hTrustedInstallerToken = nullptr; }
    if (g_hSystemToken)           { CloseHandle(g_hSystemToken);           g_hSystemToken = nullptr; }

    AuthorityStatus st{};
    st.is_admin = IsProcessElevated();
    st.privileges_enabled = EnableAllPrivileges(false);
    st.privileges_total = 19;
    st.absolute_mode_active = false;
    st.permission_stage = st.is_admin ? 1 : 0;
    st.summary = st.is_admin
        ? (L"Kernel Mode: Administrator (" + std::to_wstring(st.privileges_enabled) + L"/19 Privs)")
        : L"Standard User";

    g_status = st;
    ReleaseSRWLockExclusive(&g_auth_lock);

    AppendLog(L"[Authority] Absolute Authority DEACTIVATED -> " + st.summary);
    return st;
}

AuthorityStatus GetAuthorityStatus() {
    AcquireSRWLockShared(&g_auth_lock);
    AuthorityStatus st = g_status;
    ReleaseSRWLockShared(&g_auth_lock);
    if (st.summary.empty()) {
        st.is_admin = IsProcessElevated();
        st.permission_stage = st.is_admin ? 1 : 0;
        st.privileges_enabled = EnableAllPrivileges(false);
        st.summary = st.is_admin ? L"Administrator (Ring-0)" : L"Standard User";
    }
    return st;
}

AuthorityStatus SetPermissionStage(int stage) {
    stage = (stage < 0) ? 0 : ((stage > 2) ? 2 : stage);
    if (stage == 2) {
        return ActivateAbsoluteAuthority();
    }
    AcquireSRWLockExclusive(&g_auth_lock);
    RevertToSelf();
    if (g_hTrustedInstallerToken) { CloseHandle(g_hTrustedInstallerToken); g_hTrustedInstallerToken = nullptr; }
    if (g_hSystemToken)           { CloseHandle(g_hSystemToken);           g_hSystemToken = nullptr; }

    AuthorityStatus st{};
    st.is_admin = IsProcessElevated();
    st.privileges_total = 19;
    st.absolute_mode_active = false;
    if (stage == 0) {
        st.permission_stage = 0;
        st.privileges_enabled = 0;
        st.summary = L"Standard User";
    } else {
        st.privileges_enabled = EnableAllPrivileges(false);
        st.permission_stage = st.is_admin ? 1 : 0;
        st.summary = st.is_admin
            ? (L"Administrator (" + std::to_wstring(st.privileges_enabled) + L"/19 Privs)")
            : L"Standard User";
    }
    g_status = st;
    ReleaseSRWLockExclusive(&g_auth_lock);
    AppendLog(L"[Authority] Permission Stage -> " + std::to_wstring(st.permission_stage) + L" (" + st.summary + L")");
    return st;
}

HANDLE DuplicatePrimaryTokenForStage(int stage) {
    if (stage == 0) {
        DWORD expPid = 0;
        if (HWND hShell = GetShellWindow()) GetWindowThreadProcessId(hShell, &expPid);
        if (!expPid) expPid = FindProcessPidByName(L"explorer.exe");
        if (!expPid) return nullptr;
        HANDLE hProc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, expPid);
        if (!hProc) hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, expPid);
        if (!hProc) return nullptr;
        HANDLE hTok = nullptr, hPrim = nullptr;
        if (OpenProcessToken(hProc, TOKEN_DUPLICATE | TOKEN_QUERY, &hTok)) {
            DuplicateTokenEx(hTok, MAXIMUM_ALLOWED, nullptr, SecurityImpersonation, TokenPrimary, &hPrim);
            CloseHandle(hTok);
        }
        CloseHandle(hProc);
        return hPrim;
    }
    if (stage == 2) {
        AcquireSRWLockShared(&g_auth_lock);
        HANDLE src = g_hTrustedInstallerToken ? g_hTrustedInstallerToken : g_hSystemToken;
        HANDLE hPrim = nullptr;
        if (src) {
            DuplicateTokenEx(src, MAXIMUM_ALLOWED, nullptr, SecurityImpersonation, TokenPrimary, &hPrim);
        }
        ReleaseSRWLockShared(&g_auth_lock);
        return hPrim;
    }
    HANDLE hTok = nullptr, hPrim = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_QUERY, &hTok)) {
        DuplicateTokenEx(hTok, MAXIMUM_ALLOWED, nullptr, SecurityImpersonation, TokenPrimary, &hPrim);
        CloseHandle(hTok);
    }
    return hPrim;
}

ScopedThreadAuthority::ScopedThreadAuthority() {
    EnableAllPrivileges(false);
    AcquireSRWLockShared(&g_auth_lock);
    HANDLE hTok = g_hTrustedInstallerToken ? g_hTrustedInstallerToken : g_hSystemToken;
    bool active = g_status.absolute_mode_active;
    if (active && hTok) {
        if (SetThreadToken(nullptr, hTok)) {
            applied_ = true;
            EnableAllPrivileges(true);
        }
    }
    ReleaseSRWLockShared(&g_auth_lock);
}

ScopedThreadAuthority::~ScopedThreadAuthority() {
    if (applied_) {
        RevertToSelf();
    }
}

} // namespace smm
