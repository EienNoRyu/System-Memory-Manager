#include "config.h"

#include <algorithm>
#include <sstream>
#include <unordered_set>

namespace smm {

namespace {
std::wstring ConfigFilePath() { return GetAppDirectory() + L"config.ini"; }
}

AppConfig LoadAppConfig() {
    AppConfig c{};
    std::wstring path = ConfigFilePath();
    c.mask                     = GetPrivateProfileIntW(L"General", L"Mask", REDUCT_MASK_ALL, path.c_str()) & REDUCT_MASK_ALL;
    c.mask_monitored           = GetPrivateProfileIntW(L"General", L"MaskMonitored", REDUCT_WORKING_SET, path.c_str()) & REDUCT_MASK_ALL;
    c.mask_autoclean           = GetPrivateProfileIntW(L"General", L"MaskAutoClean", c.mask, path.c_str()) & REDUCT_MASK_ALL;
    c.auto_clean_enabled       = GetPrivateProfileIntW(L"General", L"AutoClean", 0, path.c_str()) != 0;
    c.auto_clean_interval_sec  = std::max(10, static_cast<int>(GetPrivateProfileIntW(L"General", L"IntervalSec", 300, path.c_str())));
    c.phys_threshold_enabled   = GetPrivateProfileIntW(L"General", L"PhysThreshOn", 1, path.c_str()) != 0;
    c.auto_clean_threshold_pct = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"ThresholdPct", 85, path.c_str())), 30, 99);
    c.virt_threshold_enabled   = GetPrivateProfileIntW(L"General", L"VirtThreshOn", 0, path.c_str()) != 0;
    c.virt_threshold_pct       = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"VirtThreshPct", 85, path.c_str())), 30, 99);
    c.auto_clean_scope         = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"AutoCleanScope", 0, path.c_str())), 0, 2);

    c.tray_metric              = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"TrayMetric", 0, path.c_str())), 0, 2);
    c.tray_preset              = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"TrayPreset", 0, path.c_str())), 0, 5);
    c.warn_pct                 = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"WarnPct", 70, path.c_str())), 30, 95);
    c.danger_pct               = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"DangerPct", 90, path.c_str())), 50, 99);

    c.close_to_tray            = GetPrivateProfileIntW(L"General", L"CloseToTray", 1, path.c_str()) != 0;
    c.minimize_to_tray         = GetPrivateProfileIntW(L"General", L"MinimizeToTray", 1, path.c_str()) != 0;
    c.start_minimized          = GetPrivateProfileIntW(L"General", L"StartMinimized", 0, path.c_str()) != 0;
    c.always_on_top            = GetPrivateProfileIntW(L"General", L"AlwaysOnTop", 0, path.c_str()) != 0;
    c.clean_on_startup         = GetPrivateProfileIntW(L"General", L"CleanOnStartup", 0, path.c_str()) != 0;
    c.show_tray_balloon        = GetPrivateProfileIntW(L"General", L"ShowTrayBalloon", 1, path.c_str()) != 0;
    c.show_manual_popup        = GetPrivateProfileIntW(L"General", L"ShowManualPopup", 0, path.c_str()) != 0;
    c.ask_confirm_clean        = GetPrivateProfileIntW(L"General", L"AskConfirmClean", 0, path.c_str()) != 0;

    c.fast_1s_mode             = GetPrivateProfileIntW(L"General", L"Fast1sMode", 1, path.c_str()) != 0;
    c.skip_fullscreen_game     = GetPrivateProfileIntW(L"General", L"SkipFullscreen", 0, path.c_str()) != 0;
    c.global_hotkey_enabled    = GetPrivateProfileIntW(L"General", L"GlobalHotkey", 1, path.c_str()) != 0;
    c.global_hotkey_mods       = static_cast<uint32_t>(GetPrivateProfileIntW(L"General", L"GlobalHotkeyMods", MOD_CONTROL, path.c_str())) & (MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_WIN);
    c.global_hotkey_vk         = static_cast<uint32_t>(GetPrivateProfileIntW(L"General", L"GlobalHotkeyVK", VK_F1, path.c_str()));
    if (c.global_hotkey_vk < 0x08 || c.global_hotkey_vk > 0xFE) c.global_hotkey_vk = VK_F1;
    bool bareAllowed = (c.global_hotkey_vk >= VK_F1 && c.global_hotkey_vk <= VK_F24) ||
                       (c.global_hotkey_vk >= VK_NUMPAD0 && c.global_hotkey_vk <= VK_DIVIDE) ||
                       c.global_hotkey_vk == VK_PAUSE || c.global_hotkey_vk == VK_SNAPSHOT || c.global_hotkey_vk == VK_INSERT;
    if (c.global_hotkey_mods == 0 && !bareAllowed) c.global_hotkey_mods = MOD_CONTROL;
    c.absolute_authority_on    = GetPrivateProfileIntW(L"General", L"AbsoluteAuthority", 0, path.c_str()) != 0;
    c.permission_stage         = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"PermissionStage", c.absolute_authority_on ? 2 : 1, path.c_str())), 0, 2);
    c.restart_inherit_privs    = GetPrivateProfileIntW(L"General", L"RestartInheritPrivs", 0, path.c_str()) != 0;
    c.force_ring0_ws           = GetPrivateProfileIntW(L"General", L"ForceRing0WS_V3", 0, path.c_str()) != 0;
    c.leak_watchdog_enabled     = GetPrivateProfileIntW(L"General", L"LeakWatchdogEnabled", 0, path.c_str()) != 0;
    c.leak_handle_threshold     = static_cast<uint32_t>(std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"LeakHandleThreshold", 10000, path.c_str())), 1000, 500000));
    c.workload_profiles_enabled = GetPrivateProfileIntW(L"General", L"WorkloadProfilesEnabled", 1, path.c_str()) != 0;
    {
        wchar_t gpBuf[1024] = {}, rpBuf[1024] = {};
        GetPrivateProfileStringW(L"General", L"GameProfileProcs",
            L"GenshinImpact.exe;Client-Win64-Shipping.exe;Cyberpunk2077.exe;witcher3.exe;cs2.exe",
            gpBuf, 1023, path.c_str());
        GetPrivateProfileStringW(L"General", L"RecorderProfileProcs",
            L"InstantReplay.exe;ffmpeg.exe;obs64.exe;WindowsInstantReplay.exe",
            rpBuf, 1023, path.c_str());
        c.game_profile_procs     = gpBuf;
        c.recorder_profile_procs = rpBuf;
    }
    c.comp_governor_enabled     = GetPrivateProfileIntW(L"General", L"CompGovernorEnabled", 1, path.c_str()) != 0;
    c.comp_governor_ws_mb       = static_cast<uint32_t>(std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"CompGovernorWsMB", 512, path.c_str())), 64, 8192));
    c.comp_governor_ratio_pct   = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"CompGovernorRatioPct", 55, path.c_str())), 30, 95);
    c.log_level                = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"LogLevel", 0, path.c_str())), 0, 2);
    c.refresh_interval_ms      = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", L"RefreshMs", 1000, path.c_str())), 250, 10000);

    c.win_x                    = static_cast<int>(GetPrivateProfileIntW(L"Window", L"X", -1, path.c_str()));
    c.win_y                    = static_cast<int>(GetPrivateProfileIntW(L"Window", L"Y", -1, path.c_str()));
    c.win_w                    = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Window", L"W", 1380, path.c_str())), 960, 7680);
    c.win_h                    = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Window", L"H", 840, path.c_str())), 620, 4320);
    c.win_maximized            = GetPrivateProfileIntW(L"Window", L"Maximized", 0, path.c_str()) != 0;
    {
        wchar_t maskBuf[64] = {};
        GetPrivateProfileStringW(L"Window", L"ProcColMask64", L"", maskBuf, 63, path.c_str());
        if (maskBuf[0] != L'\0') {
            c.proc_col_mask = _wcstoui64(maskBuf, nullptr, 10) | 1ULL;
        } else {
            c.proc_col_mask = DEFAULT_SI_PROC_COL_MASK;
        }
        c.proc_sort_col_id = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Window", L"ProcSortCol_V2", 5, path.c_str())), 0, MAX_PROC_COL_SLOTS - 1);
        c.proc_sort_asc    = GetPrivateProfileIntW(L"Window", L"ProcSortAsc_V2", 0, path.c_str()) != 0;
        c.proc_sort_mode   = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Window", L"ProcSortMode_V2", 0, path.c_str())), 0, 2);

        wchar_t ordBuf[512] = {};
        GetPrivateProfileStringW(L"Window", L"ProcColOrder_V2", L"", ordBuf, 511, path.c_str());
        c.proc_col_order = ordBuf;

        wchar_t wBuf[1024] = {};
        GetPrivateProfileStringW(L"Window", L"ProcColWidths_V2", L"", wBuf, 1023, path.c_str());
        std::wstringstream wss(wBuf); std::wstring tok; int idx = 0;
        while (std::getline(wss, tok, L',') && idx < MAX_PROC_COL_SLOTS) {
            c.proc_col_widths[idx++] = std::clamp(_wtoi(tok.c_str()), 0, 2000);
        }
    }

    // Load Monitored rules (v7.8 Path+Filename format + backward-compatible legacy migration + deduplication)
    {
        c.monitored_clean_enabled = GetPrivateProfileIntW(L"Monitored", L"Enabled", 1, path.c_str()) != 0;
        std::unordered_set<std::wstring> seenMon;
        int monCount = static_cast<int>(GetPrivateProfileIntW(L"Monitored", L"Count", 0, path.c_str()));
        for (int i = 0; i < monCount && i < 512; ++i) {
            wchar_t buf[1024] = {};
            GetPrivateProfileStringW(L"Monitored", (L"Item" + std::to_wstring(i)).c_str(), L"", buf, 1023, path.c_str());
            std::wstring line(buf);
            if (line.empty()) continue;
            std::vector<std::wstring> parts;
            std::wstringstream ss(line); std::wstring tok;
            while (std::getline(ss, tok, L'|')) parts.push_back(tok);
            if (parts.size() < 4) continue;

            MonitoredRule r{};
            // v8.9 FIX: Checkboxes in Monitored Auto-Clean are Selection tick marks (not per-row disable switches),
            // and the master MONITORED RAM CLEAN toggle controls auto-cleaning. Always load rules active so
            // existing config.ini rules disabled by v8.8's header-click bug resume cleaning immediately!
            r.enabled = true;
            if (parts.size() >= 5 && (parts[2].find(L'\\') != std::wstring::npos || parts[2].find(L'/') != std::wstring::npos || parts[2].empty())) {
                r.name         = parts[1];
                r.exe_path     = parts[2];
                r.threshold_mb = static_cast<uint32_t>(std::max(1, _wtoi(parts[3].c_str())));
                r.cooldown_sec = static_cast<uint32_t>(std::max(5, _wtoi(parts[4].c_str())));
            } else {
                r.name         = ExtractFileNameFromPath(parts[1]);
                if (parts[1].find(L'\\') != std::wstring::npos || parts[1].find(L'/') != std::wstring::npos) r.exe_path = parts[1];
                r.threshold_mb = static_cast<uint32_t>(std::max(1, _wtoi(parts[2].c_str())));
                r.cooldown_sec = static_cast<uint32_t>(std::max(5, _wtoi(parts[3].c_str())));
            }
            if (r.name.empty() && !r.exe_path.empty()) r.name = ExtractFileNameFromPath(r.exe_path);
            std::wstring key = NormalizeProcessPathKey(r.exe_path, r.name);
            if (!key.empty() && seenMon.insert(key).second) {
                c.monitored.push_back(std::move(r));
            }
        }
    }

    // Load Excluded entries (v7.8 Path+Filename format + backward-compatible legacy migration + deduplication)
    {
        std::unordered_set<std::wstring> seenEx;
        int exCount = static_cast<int>(GetPrivateProfileIntW(L"Excluded", L"Count", 0, path.c_str()));
        for (int i = 0; i < exCount && i < 512; ++i) {
            wchar_t buf[1024] = {};
            GetPrivateProfileStringW(L"Excluded", (L"Item" + std::to_wstring(i)).c_str(), L"", buf, 1023, path.c_str());
            std::wstring line(buf);
            if (line.empty()) continue;
            std::vector<std::wstring> parts;
            std::wstringstream ss(line); std::wstring tok;
            while (std::getline(ss, tok, L'|')) parts.push_back(tok);
            if (parts.empty()) continue;

            ExcludedEntry e{};
            e.name = ExtractFileNameFromPath(parts[0]);
            if (parts.size() >= 2 && (parts[1].find(L'\\') != std::wstring::npos || parts[1].find(L'/') != std::wstring::npos)) {
                e.exe_path  = parts[1];
                e.timestamp = (parts.size() >= 3) ? parts[2] : L"";
            } else {
                if (parts[0].find(L'\\') != std::wstring::npos || parts[0].find(L'/') != std::wstring::npos) e.exe_path = parts[0];
                e.timestamp = (parts.size() >= 3) ? parts[2] : L"";
            }
            if (e.name.empty() && !e.exe_path.empty()) e.name = ExtractFileNameFromPath(e.exe_path);
            std::wstring key = NormalizeProcessPathKey(e.exe_path, e.name);
            if (!key.empty() && seenEx.insert(key).second) {
                c.excluded.push_back(std::move(e));
            }
        }
    }

    SetActiveLogLevel(static_cast<LogLevel>(c.log_level));
    LogEvent(LogLevel::TRACE, L"CONFIG",
             L"Loaded config from " + path +
             L" | MaskAll=" + std::to_wstring(c.mask) +
             L" MaskMon=" + std::to_wstring(c.mask_monitored) +
             L" MaskAuto=" + std::to_wstring(c.mask_autoclean) +
             L" Win=" + std::to_wstring(c.win_w) + L"x" + std::to_wstring(c.win_h) +
             L" Max=" + (c.win_maximized ? L"1" : L"0") +
             L" Monitored=" + std::to_wstring(c.monitored.size()) +
             L" Excluded=" + std::to_wstring(c.excluded.size()));
    return c;
}

void SaveAppConfig(const AppConfig& c) {
    std::wstring path = ConfigFilePath();
    auto putB = [&](const wchar_t* sec, const wchar_t* k, bool v) { WritePrivateProfileStringW(sec, k, v ? L"1" : L"0", path.c_str()); };
    auto putI = [&](const wchar_t* sec, const wchar_t* k, int v)  { WritePrivateProfileStringW(sec, k, std::to_wstring(v).c_str(), path.c_str()); };

    WritePrivateProfileStringW(L"General", L"Mask", std::to_wstring(c.mask).c_str(), path.c_str());
    WritePrivateProfileStringW(L"General", L"MaskMonitored", std::to_wstring(c.mask_monitored).c_str(), path.c_str());
    WritePrivateProfileStringW(L"General", L"MaskAutoClean", std::to_wstring(c.mask_autoclean).c_str(), path.c_str());
    putB(L"General", L"AutoClean", c.auto_clean_enabled);
    putI(L"General", L"IntervalSec", c.auto_clean_interval_sec);
    putB(L"General", L"PhysThreshOn", c.phys_threshold_enabled);
    putI(L"General", L"ThresholdPct", c.auto_clean_threshold_pct);
    putB(L"General", L"VirtThreshOn", c.virt_threshold_enabled);
    putI(L"General", L"VirtThreshPct", c.virt_threshold_pct);
    putI(L"General", L"AutoCleanScope", c.auto_clean_scope);

    putI(L"General", L"TrayMetric", c.tray_metric);
    putI(L"General", L"TrayPreset", c.tray_preset);
    putI(L"General", L"WarnPct", c.warn_pct);
    putI(L"General", L"DangerPct", c.danger_pct);

    putB(L"General", L"CloseToTray", c.close_to_tray);
    putB(L"General", L"MinimizeToTray", c.minimize_to_tray);
    putB(L"General", L"StartMinimized", c.start_minimized);
    putB(L"General", L"AlwaysOnTop", c.always_on_top);
    putB(L"General", L"CleanOnStartup", c.clean_on_startup);
    putB(L"General", L"ShowTrayBalloon", c.show_tray_balloon);
    putB(L"General", L"ShowManualPopup", c.show_manual_popup);
    putB(L"General", L"AskConfirmClean", c.ask_confirm_clean);

    putB(L"General", L"Fast1sMode", c.fast_1s_mode);
    putB(L"General", L"SkipFullscreen", c.skip_fullscreen_game);
    putB(L"General", L"GlobalHotkey", c.global_hotkey_enabled);
    putI(L"General", L"GlobalHotkeyMods", static_cast<int>(c.global_hotkey_mods));
    putI(L"General", L"GlobalHotkeyVK", static_cast<int>(c.global_hotkey_vk));
    putB(L"General", L"AbsoluteAuthority", c.absolute_authority_on);
    putI(L"General", L"PermissionStage", c.permission_stage);
    putB(L"General", L"RestartInheritPrivs", c.restart_inherit_privs);
    putB(L"General", L"ForceRing0WS_V3", c.force_ring0_ws);
    putB(L"General", L"LeakWatchdogEnabled", c.leak_watchdog_enabled);
    putI(L"General", L"LeakHandleThreshold", static_cast<int>(c.leak_handle_threshold));
    putB(L"General", L"WorkloadProfilesEnabled", c.workload_profiles_enabled);
    WritePrivateProfileStringW(L"General", L"GameProfileProcs", c.game_profile_procs.c_str(), path.c_str());
    WritePrivateProfileStringW(L"General", L"RecorderProfileProcs", c.recorder_profile_procs.c_str(), path.c_str());
    putB(L"General", L"CompGovernorEnabled", c.comp_governor_enabled);
    putI(L"General", L"CompGovernorWsMB", static_cast<int>(c.comp_governor_ws_mb));
    putI(L"General", L"CompGovernorRatioPct", c.comp_governor_ratio_pct);
    putI(L"General", L"LogLevel", c.log_level);
    putI(L"General", L"RefreshMs", c.refresh_interval_ms);

    putI(L"Window", L"X", c.win_x);
    putI(L"Window", L"Y", c.win_y);
    putI(L"Window", L"W", c.win_w);
    putI(L"Window", L"H", c.win_h);
    putB(L"Window", L"Maximized", c.win_maximized);
    WritePrivateProfileStringW(L"Window", L"ProcColMask64", std::to_wstring(c.proc_col_mask).c_str(), path.c_str());
    putI(L"Window", L"ProcSortCol_V2", c.proc_sort_col_id);
    putB(L"Window", L"ProcSortAsc_V2", c.proc_sort_asc);
    putI(L"Window", L"ProcSortMode_V2", c.proc_sort_mode);
    WritePrivateProfileStringW(L"Window", L"ProcColOrder_V2", c.proc_col_order.c_str(), path.c_str());
    {
        std::wostringstream wss;
        for (int i = 0; i < MAX_PROC_COL_SLOTS; ++i) { if (i) wss << L","; wss << c.proc_col_widths[i]; }
        WritePrivateProfileStringW(L"Window", L"ProcColWidths_V2", wss.str().c_str(), path.c_str());
    }

    WritePrivateProfileSectionW(L"Monitored", L"\0\0", path.c_str());
    putB(L"Monitored", L"Enabled", c.monitored_clean_enabled);
    WritePrivateProfileStringW(L"Monitored", L"Count", std::to_wstring(c.monitored.size()).c_str(), path.c_str());
    for (size_t i = 0; i < c.monitored.size(); ++i) {
        const auto& r = c.monitored[i];
        std::wstring val = (r.enabled ? L"1|" : L"0|") + r.name + L"|" + r.exe_path + L"|" +
                           std::to_wstring(r.threshold_mb) + L"|" +
                           std::to_wstring(r.cooldown_sec);
        WritePrivateProfileStringW(L"Monitored", (L"Item" + std::to_wstring(i)).c_str(), val.c_str(), path.c_str());
    }

    WritePrivateProfileSectionW(L"Excluded", L"\0\0", path.c_str());
    WritePrivateProfileStringW(L"Excluded", L"Count", std::to_wstring(c.excluded.size()).c_str(), path.c_str());
    for (size_t i = 0; i < c.excluded.size(); ++i) {
        const auto& e = c.excluded[i];
        std::wstring val = e.name + L"|" + e.exe_path + L"|" + e.timestamp;
        WritePrivateProfileStringW(L"Excluded", (L"Item" + std::to_wstring(i)).c_str(), val.c_str(), path.c_str());
    }

    LogEvent(LogLevel::TRACE, L"CONFIG",
             L"Saved config to " + path +
             L" | MaskAll=" + std::to_wstring(c.mask) +
             L" MaskMon=" + std::to_wstring(c.mask_monitored) +
             L" MaskAuto=" + std::to_wstring(c.mask_autoclean) +
             L" Win=" + std::to_wstring(c.win_w) + L"x" + std::to_wstring(c.win_h) +
             L" Max=" + (c.win_maximized ? L"1" : L"0") +
             L" Monitored=" + std::to_wstring(c.monitored.size()) +
             L" Excluded=" + std::to_wstring(c.excluded.size()));
}

} // namespace smm
