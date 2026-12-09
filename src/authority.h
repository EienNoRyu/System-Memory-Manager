#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <string>

namespace smm {

struct AuthorityStatus {
    bool  is_admin              = false;
    bool  has_system_token      = false;
    bool  has_trusted_installer = false;
    bool  absolute_mode_active  = false;
    int   permission_stage      = 0; // 0=Standard User, 1=Administrator, 2=TI
    int   privileges_enabled    = 0;
    int   privileges_total      = 19;
    DWORD trusted_installer_pid = 0;
    std::wstring summary;
};

int EnableAllPrivileges(bool current_thread = false);
bool IsProcessElevated();
AuthorityStatus ActivateAbsoluteAuthority();
AuthorityStatus DeactivateAbsoluteAuthority();
AuthorityStatus GetAuthorityStatus();
AuthorityStatus SetPermissionStage(int stage);
HANDLE DuplicatePrimaryTokenForStage(int stage);

class ScopedThreadAuthority {
public:
    ScopedThreadAuthority();
    ~ScopedThreadAuthority();
    ScopedThreadAuthority(const ScopedThreadAuthority&) = delete;
    ScopedThreadAuthority& operator=(const ScopedThreadAuthority&) = delete;
private:
    bool applied_ = false;
};

} // namespace smm
