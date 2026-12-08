#pragma once

#include "ntapi_cleaner.h"
#include <vector>
#include <string>

namespace smm {

constexpr int MAX_PROC_COL_SLOTS = 40;
// Default System Informer Processes Tab columns:
// 0=Name, 1=PID, 2=CPU, 3=I/O total rate, 4=Private bytes, 5=Working set, 6=User name, 7=Description
constexpr uint64_t DEFAULT_SI_PROC_COL_MASK = 0x00000000000000FFULL;

struct AppConfig {
    uint32_t mask                     = REDUCT_MASK_ALL;          // Memory Region Tab 0: "All" (Manual / Quick Clean / Hotkey / Tray)
    uint32_t mask_monitored           = REDUCT_WORKING_SET;       // Memory Region Tab 1: "Monitored Process"
    uint32_t mask_autoclean           = REDUCT_MASK_ALL;          // Memory Region Tab 2: "Auto-clean" (Periodic & Threshold)
    bool     auto_clean_enabled       = false;
    bool     monitored_clean_enabled  = true;
    int      auto_clean_interval_sec  = 300;
    bool     phys_threshold_enabled   = true;
    int      auto_clean_threshold_pct = 85;
    bool     virt_threshold_enabled   = false;
    int      virt_threshold_pct       = 85;
    int      auto_clean_scope         = 0; // 0=Both, 1=System-Wide Only, 2=Monitored Only

    int      tray_metric              = 0; // 0=Phys%, 1=Virt%, 2=FreeGB
    int      tray_preset              = 0; // 0=Dynamic Status, 1=Emerald, 2=Cobalt, 3=Amber, 4=Crimson, 5=Slate
    int      warn_pct                 = 70;
    int      danger_pct               = 90;

    bool     close_to_tray            = true;
    bool     minimize_to_tray         = true;
    bool     start_minimized          = false;
    bool     always_on_top            = false;
    bool     clean_on_startup         = false;
    bool     show_tray_balloon        = true;
    bool     show_manual_popup        = false;
    bool     ask_confirm_clean        = false;

    bool     fast_1s_mode             = true;
    bool     skip_fullscreen_game     = false;
    bool     global_hotkey_enabled    = true;  // Default Ctrl+F1 (user-modifiable in Settings)
    uint32_t global_hotkey_mods       = MOD_CONTROL;
    uint32_t global_hotkey_vk         = VK_F1;
    bool     absolute_authority_on    = false;
    int      permission_stage         = 1;     // 0=Standard User, 1=Administrator, 2=TI
    bool     restart_inherit_privs    = false; // IP toggle (default OFF = safe Standard User restart)
    bool     force_ring0_ws           = false;
    bool     leak_watchdog_enabled    = false;
    uint32_t leak_handle_threshold    = 10000;
    bool     workload_profiles_enabled = true;
    std::wstring game_profile_procs     = L"GenshinImpact.exe;Client-Win64-Shipping.exe;Cyberpunk2077.exe;witcher3.exe;cs2.exe";
    std::wstring recorder_profile_procs = L"InstantReplay.exe;ffmpeg.exe;obs64.exe;WindowsInstantReplay.exe";
    bool     comp_governor_enabled    = true;
    uint32_t comp_governor_ws_mb      = 512;
    int      comp_governor_ratio_pct  = 55;

    int      log_level                = 0; // 0=TRACE, 1=INFO, 2=WARN
    int      refresh_interval_ms      = 1000;

    // Persisted window geometry & System Informer Processes column layout
    int      win_x                    = -1;
    int      win_y                    = -1;
    int      win_w                    = 1380;
    int      win_h                    = 840;
    bool     win_maximized            = false;
    uint64_t proc_col_mask            = DEFAULT_SI_PROC_COL_MASK;
    int      proc_sort_col_id         = 5;          // Sort column ID
    bool     proc_sort_asc            = false;      // Legacy/derived ascending flag
    int      proc_sort_mode           = 0;          // System Informer Tri-State: 0=Tree View, 1=Flat Desc, 2=Flat Asc
    std::wstring proc_col_order;                    // Comma-separated col IDs in user display order
    int      proc_col_widths[MAX_PROC_COL_SLOTS] = {};

    std::vector<MonitoredRule> monitored;
    std::vector<ExcludedEntry> excluded;
};

AppConfig LoadAppConfig();
void SaveAppConfig(const AppConfig& cfg);

} // namespace smm
