#include "ntapi_cleaner.h"
#include "authority.h"
#include "config.h"
#include "telemetry_hw.h"
#include <objidl.h>
#include <gdiplus.h>

#include <commctrl.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <wingdi.h>
#include <windowsx.h>
#include <string>
#include <vector>
#include <deque>
#include <sstream>
#include <iomanip>
#include <fstream>
#include <atomic>
#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <cmath>

using namespace smm;

namespace {

constexpr UINT WM_TRAYICON       = WM_APP + 1;
constexpr UINT WM_CLEAN_COMPLETE = WM_APP + 2;
constexpr UINT WM_BG_DRAIN_DONE      = WM_APP + 3;
constexpr UINT WM_STARTUP_DATA_READY = WM_APP + 5;
constexpr UINT WM_REGION_PROGRESS = WM_APP + 4;
constexpr UINT TIMER_CLEAN_COUNTDOWN = 109;
constexpr UINT TIMER_PERF_60FPS      = 110;
constexpr UINT TIMER_IP_HOVER        = 111;

constexpr UINT_PTR TIMER_TELEMETRY    = 1;
constexpr UINT_PTR TIMER_ANIM         = 2;
constexpr int      HOTKEY_QUICK_CLEAN = 0x5151;

// Colorful & Professional GitHub-Dark Obsidian Palette (1:1 Python v5.9/v6.0)
constexpr COLORREF COL_ROOT      = RGB(9, 12, 16);     // #090C10
constexpr COLORREF COL_PANEL     = RGB(13, 17, 23);    // #0D1117
constexpr COLORREF COL_ROW_ALT   = RGB(17, 22, 31);    // #11161F
constexpr COLORREF COL_CARD      = RGB(22, 27, 34);    // #161B22
constexpr COLORREF COL_BTN       = RGB(33, 38, 45);    // #21262D
constexpr COLORREF COL_BTN_HOV   = RGB(48, 54, 61);    // #30363D
constexpr COLORREF COL_BORDER    = RGB(48, 54, 61);    // #30363D
constexpr COLORREF COL_TEXT      = RGB(230, 237, 243); // #E6EDF3
constexpr COLORREF COL_MUTED     = RGB(139, 148, 158); // #8B949E
constexpr COLORREF COL_BLUE      = RGB(31, 111, 235);  // #1F6FEB
constexpr COLORREF COL_BLUE_LT   = RGB(88, 166, 255);  // #58A6FF
constexpr COLORREF COL_GREEN     = RGB(35, 134, 54);   // #238636
constexpr COLORREF COL_GREEN_LT  = RGB(63, 185, 80);   // #3FB950
constexpr COLORREF COL_PURPLE    = RGB(210, 168, 255); // #D2A8FF
constexpr COLORREF COL_CYAN      = RGB(121, 192, 255); // #79C0FF
constexpr COLORREF COL_TEAL      = RGB(57, 197, 207);  // #39C5CF
constexpr COLORREF COL_AMBER     = RGB(210, 153, 34);  // #D29922
constexpr COLORREF COL_ORANGE    = RGB(240, 136, 62);  // #F0883E
constexpr COLORREF COL_RED       = RGB(218, 54, 51);   // #DA3633
constexpr COLORREF COL_RED_LT    = RGB(255, 123, 114); // #FF7B72

constexpr int NUM_TABS            = 8;
constexpr int IDC_TAB_BASE        = 1000;
constexpr int IDC_BTN_QUICK_CLEAN = 1101;
constexpr int IDC_CHK_AUTOCLEAN   = 1102;

// Tab 0
constexpr int IDC_CHK_REG_BASE    = 1200;
constexpr int IDC_CHK_EMPTY_ALL   = 1210;
constexpr int IDC_BTN_PRESET_ALL  = 1220;
constexpr int IDC_BTN_PRESET_BAL  = 1221;
constexpr int IDC_BTN_PRESET_GAME = 1222;
constexpr int IDC_BTN_PRESET_PF   = 1223;
constexpr int IDC_BTN_PRESET_NONE = 1224;
constexpr int IDC_BTN_RUN_CLEAN   = 1225;
constexpr int IDC_EDIT_REPORT     = 1226;
constexpr int IDC_BTN_PURGE_P0      = 1227;
constexpr int IDC_BTN_PURGE_SBALL   = 1228;
constexpr int IDC_BTN_REGTAB_ALL    = 1230;
constexpr int IDC_BTN_REGTAB_MON    = 1231;
constexpr int IDC_BTN_REGTAB_AUTO   = 1232;

// Tab 1: Process Monitor
constexpr int IDC_EDIT_PROC_SEARCH  = 1301;
constexpr int IDC_BTN_PROC_EXPAND   = 1302;
constexpr int IDC_BTN_PROC_COLLAPSE = 1303;
constexpr int IDC_BTN_PROC_SELALL   = 1304;
constexpr int IDC_BTN_PROC_CLEAR    = 1305;
constexpr int IDC_BTN_PROC_CLEAN    = 1306;
constexpr int IDC_BTN_PROC_MONITOR  = 1307;
constexpr int IDC_BTN_PROC_EXCLUDE  = 1308;
constexpr int IDC_BTN_PROC_KILL     = 1309;
constexpr int IDC_LIST_PROCESSES    = 1310;
constexpr int IDC_BTN_PROC_EXPORT   = 1311;
constexpr int IDC_BTN_PROC_SNAPDIFF = 1312;
constexpr int IDC_BTN_PROC_RESTART  = 1313;

// Tab 2: Performance CPU toggles
constexpr int IDC_BTN_PERF_OVERALL  = 1350;
constexpr int IDC_BTN_PERF_LOGICAL  = 1351;
constexpr int IDC_CHK_PERF_KERNEL   = 1352;

// Tab 3: Monitored Auto-Clean
constexpr int IDC_COMBO_MON_PROC    = 1401;
constexpr int IDC_EDIT_MON_THRESH   = 1402;
constexpr int IDC_EDIT_MON_COOLDOWN = 1403;
constexpr int IDC_BTN_MON_ADD       = 1404;
constexpr int IDC_BTN_MON_SELALL    = 1405;
constexpr int IDC_BTN_MON_CLEAR     = 1406;
constexpr int IDC_BTN_MON_REMOVE    = 1407;
constexpr int IDC_BTN_MON_CLEAN_NOW = 1408;
constexpr int IDC_LIST_MONITORED    = 1409;

// Tab 4: Process(es) Excluded
constexpr int IDC_BTN_EX_SELALL     = 1501;
constexpr int IDC_BTN_EX_CLEARSEL   = 1502;
constexpr int IDC_BTN_EX_REMOVE     = 1503;
constexpr int IDC_BTN_EX_CLEARALL   = 1504;
constexpr int IDC_LIST_EXCLUDED     = 1505;

// Tab 5: Settings
constexpr int IDC_CHK_CLOSE_TRAY    = 1601;
constexpr int IDC_CHK_MIN_TRAY      = 1602;
constexpr int IDC_CHK_START_MIN     = 1603;
constexpr int IDC_CHK_ALWAYS_TOP    = 1604;
constexpr int IDC_CHK_CLEAN_START   = 1605;
constexpr int IDC_CHK_TRAY_BALLOON  = 1606;
constexpr int IDC_CHK_MANUAL_POPUP  = 1607;
constexpr int IDC_CHK_CONFIRM_CLEAN = 1608;
constexpr int IDC_COMBO_TRAY_METRIC = 1609;
constexpr int IDC_COMBO_TRAY_PRESET = 1610;
constexpr int IDC_EDIT_WARN_PCT     = 1611;
constexpr int IDC_EDIT_DANGER_PCT   = 1612;

constexpr int IDC_CHK_AUTO_ENABLE   = 1620;
constexpr int IDC_EDIT_INTERVAL     = 1621;
constexpr int IDC_COMBO_SCOPE       = 1622;
constexpr int IDC_CHK_PHYS_THRESH   = 1623;
constexpr int IDC_EDIT_THRESHOLD    = 1624;
constexpr int IDC_CHK_VIRT_THRESH   = 1625;
constexpr int IDC_EDIT_VIRT_THRESH  = 1626;
constexpr int IDC_COMBO_REFRESH_RATE  = 1627;

constexpr int IDC_CHK_FAST_1S       = 1630;
constexpr int IDC_CHK_AUTH_STARTUP  = 1631;
constexpr int IDC_CHK_SKIP_FULLSCR  = 1632;
constexpr int IDC_CHK_GLOBAL_HOTKEY = 1633;
constexpr int IDC_CHK_FORCE_RING0_WS   = IDC_CHK_GLOBAL_HOTKEY + 1;
constexpr int IDC_BTN_RECORD_HOTKEY    = 1635;
constexpr int IDC_BTN_RESET_HOTKEY     = 1636;

constexpr int IDC_BTN_OPEN_ROOT           = 1640;
constexpr int IDC_BTN_SAVE_SETTINGS       = 1641;
constexpr int IDC_CHK_WORKLOAD_PROFILES   = 1642;
constexpr int IDC_CHK_COMP_GOVERNOR       = 1643;

// Tab 6: TRACE Log Console (1:1 with image_f3e085.png!)
constexpr int IDC_COMBO_LOG_LEVEL   = 1701;
constexpr int IDC_COMBO_LOG_ENTITY  = 1702;
constexpr int IDC_CHK_LOG_AUTOSCR   = 1703;
constexpr int IDC_BTN_LOG_REFRESH   = 1704;
constexpr int IDC_BTN_LOG_CLEAR     = 1705;
constexpr int IDC_BTN_LOG_FOLDER    = 1706;
constexpr int IDC_EDIT_LOGS         = 1707;

// Tab 7: Kernel Pool & Handle Leak Hunter + Apex Toolkit (v9.5.0)
constexpr int IDC_BTN_LEAK_SCAN        = 1801;
constexpr int IDC_BTN_LEAK_RESET       = 1802;
constexpr int IDC_BTN_LEAK_RESTART     = 1803;
constexpr int IDC_BTN_LEAK_TRIMCACHE   = 1804;
constexpr int IDC_CHK_LEAK_WATCHDOG    = 1805;
constexpr int IDC_LIST_LEAK_PROCS      = 1806;
constexpr int IDC_LIST_LEAK_POOLS      = 1807;
constexpr int IDC_BTN_LEAK_HANDLES       = 1808;
constexpr int IDC_BTN_LEAK_CLOSE_HND     = 1809;
constexpr int IDC_BTN_LEAK_RESTART_SVC   = 1810;
constexpr int IDC_BTN_LEAK_SORT          = 1811;
constexpr int IDC_BTN_LEAK_TERMINATE     = 1812;
constexpr int IDC_BTN_LEAK_BATCH_RESTART = 1813;
constexpr int IDC_EDIT_LEAK_TARGET_GB    = 1814;
constexpr int IDC_BTN_LEAK_PLAN          = 1815;
constexpr int IDC_BTN_LEAK_PRESET_75     = 1816;
constexpr int IDC_BTN_LEAK_PRESET_80     = 1817;
constexpr int IDC_BTN_LEAK_EXEC_PLAN     = 1818;
constexpr int IDC_BTN_LEAK_DIAG          = 1819;
constexpr int IDC_DIAG_EDIT              = 1851;
constexpr int IDC_DIAG_BTN_COPY          = 1852;
constexpr int IDC_DIAG_BTN_EXPORT        = 1853;
constexpr int IDC_DIAG_BTN_CLOSE         = 1854;

// Context Menus
constexpr int IDM_TRAY_SHOW         = 2001;
constexpr int IDM_TRAY_CLEAN        = 2002;
constexpr int IDM_TRAY_AUTH         = 2003;
constexpr int IDM_TRAY_EXIT         = 2004;

constexpr int IDM_PROC_CLEAN        = 2010;
constexpr int IDM_PROC_MONITOR      = 2011;
constexpr int IDM_PROC_EXCLUDE      = 2012;
constexpr int IDM_PROC_SUSPEND      = 2013;
constexpr int IDM_PROC_RESUME       = 2014;
constexpr int IDM_PROC_PRIO_HIGH    = 2015;
constexpr int IDM_PROC_PRIO_NORM    = 2016;
constexpr int IDM_PROC_PRIO_BELOW   = 2017;
constexpr int IDM_PROC_PRIO_IDLE    = 2018;
constexpr int IDM_PROC_OPEN_LOC     = 2019;
constexpr int IDM_PROC_KILL         = 2020;
constexpr int IDM_PROC_KILL_TREE    = 2021;
constexpr int IDM_PROC_RESTART      = 2027;
constexpr int IDM_PROC_PRIO_RT      = 2022;
constexpr int IDM_PROC_PRIO_ABOVE   = 2023;
constexpr int IDM_PROC_COPY_PATH    = 2024;
constexpr int IDM_PROC_COPY_CMD     = 2025;
constexpr int IDM_PROC_PROPERTIES   = 2026;

struct RegionMeta {
    uint32_t       mask;
    const wchar_t* label;
    const wchar_t* tag;
    const wchar_t* api;
    COLORREF       tag_col;
};

static const RegionMeta kRegions[10] = {
    // Ordered strictly in exact chronological execution sequence (1 -> 10 top-to-bottom waterfall)
    { REDUCT_COMPRESSION_STORE,      L"1. Compression store cache (Store Manager)",            L"[Compression]",  L"0x100 | SystemStoreInfo (0x6D)",        COL_GREEN_LT }, // 0
    { REDUCT_SYSTEM_FILE_CACHE,      L"2. System file cache (System working set)",             L"[File Cache]",   L"0x002 | SystemFileCacheInfoEx (0x51)",  COL_GREEN_LT }, // 1
    { REDUCT_REGISTRY_CACHE,         L"3. Registry cache (Flush in-memory hives)",             L"[Registry]",     L"0x040 | RegistryReconciliation (0x9B)", COL_GREEN_LT }, // 2
    { REDUCT_WORKING_SET,            L"4. Working set (Empty process + system working sets)",  L"[Working Set]",  L"0x001 | MemoryEmptyWorkingSets (2)",    COL_GREEN_LT }, // 3
    { REDUCT_MODIFIED_FILE_CACHE,    L"5. Modified file cache (Flush volume buffers)",         L"[Volume Flush]", L"0x080 | FlushFileBuffers",              COL_GREEN_LT }, // 4
    { REDUCT_STANDBY_LIST,           L"6. Standby list* (All Priorities 0-7)",                 L"[Standby All]",  L"0x008 | MemoryPurgeStandbyList (4)",    COL_GREEN_LT }, // 5
    { REDUCT_STANDBY_PRIORITY0_LIST, L"7. Standby list (Priority 0 / Low-priority only)",      L"[Standby P0]",   L"0x004 | PurgeLowPriorityStandby (5)",   COL_GREEN_LT }, // 6
    { REDUCT_VIRTUAL_RAM,            L"8. Virtual RAM (pagefile.sys - Final Fast Sweep)",      L"[Virtual RAM]",  L"0x200 | Standby + Heap Sweep",          COL_PURPLE   }, // 7
    { REDUCT_MODIFIED_LIST,          L"9. Modified page list* (Flush dirty pages)",            L"[Modified List]",L"0x010 | MemoryFlushModifiedList (3)",   COL_GREEN_LT }, // 8
    { REDUCT_COMBINE_MEMORY_LISTS,   L"10. Combine memory lists (Deduplicate identical pages)",L"[Page Combine]", L"0x020 | CombinePhysicalMemory (0x82)",  COL_GREEN_LT }  // 9
};

struct TrayPreset {
    const wchar_t* name;
    COLORREF bg;
    COLORREF border;
    COLORREF fg;
};

static const TrayPreset kTrayPresets[6] = {
    { L"Dynamic Status (Auto Emerald / Amber / Crimson)", RGB(16, 130, 86),  RGB(52, 211, 153), RGB(255, 255, 255) },
    { L"Emerald (High Contrast)",                         RGB(16, 130, 86),  RGB(52, 211, 153), RGB(255, 255, 255) },
    { L"Cobalt Blue",                                     RGB(30, 64, 175),  RGB(96, 165, 250), RGB(255, 255, 255) },
    { L"Amber Gold",                                      RGB(180, 83, 9),   RGB(251, 191, 36), RGB(255, 255, 255) },
    { L"Crimson Alert",                                   RGB(153, 27, 27),  RGB(248, 113, 113),RGB(255, 255, 255) },
    { L"Slate Dark",                                      RGB(30, 41, 59),   RGB(148, 163, 184),RGB(241, 245, 249) }
};

struct AppState {
    HWND   hwnd        = nullptr;
    HFONT  hFontTitle  = nullptr;
    HFONT  hFontBold   = nullptr;
    HFONT  hFontNorm   = nullptr;
    HFONT  hFontSmall  = nullptr;
    HFONT  hFontMono   = nullptr;
    HFONT  hFontMonoB  = nullptr;
    HBRUSH hBrushRoot  = nullptr;
    HBRUSH hBrushPanel = nullptr;
    HBRUSH hBrushCard  = nullptr;

    AppConfig         cfg{};
    AuthorityStatus   auth{};
    MemoryStats       stats{};
    HardwareTelemetry hw{};

    int   active_tab           = 0;
    int   active_region_tab    = 0; // 0=All, 1=Monitored Process, 2=Auto-clean
    int   active_perf          = 0;
    int   active_net_adapter   = -1;
    DWORD active_net_ifindex   = 0;
    int   active_gpu_idx       = 0;
    std::vector<RECT> rcGpuPills;
    HWND  chkForceRing0Ws      = nullptr;
    bool  perf_logical_grid    = false;
    bool  perf_show_kernel     = true;
    bool  proc_tree_expanded   = true;
    std::unordered_set<DWORD> collapsed_pids;
    std::unordered_set<DWORD> checked_pids;
    std::unordered_set<std::wstring> mon_checked_keys;
    std::unordered_set<std::wstring> excl_checked_keys;
    std::vector<size_t> visible_proc_rows;
    HIMAGELIST hProcIcons      = nullptr;
    HIMAGELIST hProcChkIcons   = nullptr;
    std::unordered_map<std::wstring, int> icon_cache;
    int   default_proc_icon    = 0;
    int   mon_badge_icon       = 0;
    int   excl_badge_icon      = 0;
    HBITMAP hBmpMonMenu        = nullptr;
    HBITMAP hBmpExclMenu       = nullptr;
    std::vector<int> visible_proc_cols;
    int   proc_refresh_tick    = 0;
    int   last_layout_w        = 0;
    uint64_t last_autoclean_ms = 0;
    uint64_t last_threshold_clean_ms = 0;
    uint64_t last_proc_enum_ms = 0;
    bool  populating_monitored = false;
    bool  log_auto_scroll      = true;
    int   auto_clean_countdown = 300;
    bool  mon_all_checked      = true;
    float auth_anim_pos        = 0.0f;
    RECT  rcAuthCard{};
    float mon_anim_pos         = 1.0f;
    RECT  rcMonSliderCard{};
    RECT  rcIpBox{};
    HWND  hwndIpPopup          = nullptr;
    bool  ip_hover_tracking    = false;
    bool  ip_popup_visible     = false;
    POINT ip_hover_pt{};
    RECT  rcAuthPill{};
    RECT  rcPerfSidebar[6]     = {};
    std::vector<RECT> rcAdapterPills;

    std::atomic<bool> cleaning{false};
    bool     bg_drain_active          = false;
    uint64_t bg_drain_start_ms        = 0;
    std::atomic<bool> comp_gov_busy{false};
    bool     clean_ui_active          = false;
    uint32_t active_clean_mask        = 0;
    int      reg_clean_state[10]      = {};
    ULONGLONG reg_start_ms[10]        = {};
    double   reg_ema_ms[10]           = { 280.0, 80.0, 180.0, 1100.0, 650.0, 950.0, 250.0, 100.0, 6500.0, 1200.0 };
    SRWLOCK     report_lock = SRWLOCK_INIT;
    CleanReport last_report{};
    bool        has_report = false;
    bool        last_clean_was_manual = false;
    int64_t     lifetime_freed_bytes  = 0;
    std::wstring status_toast;

    ULONGLONG perf_last_sample_ms = 0;
    std::deque<double> hist_cpu;
    std::deque<double> hist_kern;
    std::deque<double> hist_phys;
    std::deque<double> hist_disk;
    std::deque<double> hist_net;
    std::deque<double> hist_gpu;
    std::deque<double> hist_page;
    std::vector<ProcessItem> processes;

    HWND btnTabs[NUM_TABS] = {};
    HWND btnQuickClean = nullptr;
    HWND chkAutoClean  = nullptr;

    // Tab 0
    HWND btnRegTabs[3]  = {}; // 0=All, 1=Monitored Process, 2=Auto-clean
    HWND chkRegions[10] = {};
    HWND chkEmptyAll    = nullptr;
    HWND btnPresetAll   = nullptr;
    HWND btnPresetBal   = nullptr;
    HWND btnPresetGame  = nullptr;
    HWND btnPresetPf    = nullptr;
    HWND btnPresetNone  = nullptr;
    HWND btnRunClean    = nullptr;
    HWND editReport     = nullptr;
    HWND btnPurgeP0      = nullptr;
    HWND btnPurgeSbAll   = nullptr;

    // Tab 1
    HWND editProcSearch  = nullptr;
    HWND btnProcExpand   = nullptr;
    HWND btnProcCollapse = nullptr;
    HWND btnProcSelAll   = nullptr;
    HWND btnProcClear    = nullptr;
    HWND btnProcClean    = nullptr;
    HWND btnProcMonitor  = nullptr;
    HWND btnProcExclude  = nullptr;
    HWND btnProcKill     = nullptr;
    HWND btnProcRestart  = nullptr;
    HWND listProcs       = nullptr;
    HWND btnProcExport   = nullptr;
    HWND btnProcSnapDiff = nullptr;
    bool has_snap_base   = false;
    MemoryStats snap_base_stats{};
    std::vector<ProcessItem> snap_base_procs;
    std::wstring snap_base_ts;

    // Tab 2
    HWND btnPerfOverall = nullptr;
    HWND btnPerfLogical = nullptr;
    HWND chkPerfKernel  = nullptr;

    // Tab 3
    HWND comboMonProc    = nullptr;
    HWND editMonThresh   = nullptr;
    HWND editMonCooldown = nullptr;
    HWND btnMonAdd       = nullptr;
    HWND btnMonSelAll    = nullptr;
    HWND btnMonClear     = nullptr;
    HWND btnMonRemove    = nullptr;
    HWND btnMonCleanNow  = nullptr;
    HWND listMonitored   = nullptr;

    // Tab 4
    HWND btnExSelAll   = nullptr;
    HWND btnExClearSel = nullptr;
    HWND btnExRemove   = nullptr;
    HWND btnExClearAll = nullptr;
    HWND listExcluded  = nullptr;

    // Tab 5
    HWND chkCloseTray    = nullptr;
    HWND chkMinTray      = nullptr;
    HWND chkStartMin     = nullptr;
    HWND chkAlwaysTop    = nullptr;
    HWND chkCleanStart   = nullptr;
    HWND chkTrayBalloon  = nullptr;
    HWND chkManualPopup  = nullptr;
    HWND chkConfirmClean = nullptr;
    HWND comboTrayMetric = nullptr;
    HWND comboTrayPreset = nullptr;
    HWND editWarnPct     = nullptr;
    HWND editDangerPct   = nullptr;

    HWND chkAutoEnable   = nullptr;
    HWND editInterval    = nullptr;
    HWND comboScope      = nullptr;
    HWND chkPhysThresh   = nullptr;
    HWND editThreshold   = nullptr;
    HWND chkVirtThresh   = nullptr;
    HWND editVirtThresh  = nullptr;
    HWND comboRefreshRate = nullptr;

    HWND chkFast1s       = nullptr;
    HWND chkAuthStartup  = nullptr;
    HWND chkSkipFullscr  = nullptr;
    HWND chkGlobalHotkey = nullptr;
    HWND btnRecordHotkey = nullptr;
    HWND btnResetHotkey  = nullptr;
    bool hotkey_recording = false;
    uint32_t hotkey_live_mods = 0;

    HWND btnOpenRoot         = nullptr;
    HWND btnSaveSettings     = nullptr;
    HWND chkWorkloadProfiles = nullptr;
    HWND chkCompGovernor     = nullptr;

    // Tab 6
    HWND comboLogLevel   = nullptr;
    HWND comboLogEntity  = nullptr;
    HWND chkLogAutoScr   = nullptr;
    HWND btnLogRefresh   = nullptr;
    HWND btnLogClear     = nullptr;
    HWND btnLogFolder    = nullptr;
    HWND editLogs        = nullptr;

    // Tab 7: Kernel Pool & Handle Leak Hunter + Apex Toolkit
    HWND btnLeakScan         = nullptr;
    HWND btnLeakSort         = nullptr;
    HWND btnLeakReset        = nullptr;
    HWND btnLeakRestart      = nullptr;
    HWND btnLeakBatchRestart = nullptr;
    HWND btnLeakTerminate    = nullptr;
    HWND btnLeakRestartSvc   = nullptr;
    HWND btnLeakHandles      = nullptr;
    HWND btnLeakCloseHnd     = nullptr;
    HWND btnLeakTrimCache    = nullptr;
    HWND chkLeakWatchdog     = nullptr;
    HWND editLeakTargetGb    = nullptr;
    HWND btnLeakPlan         = nullptr;
    HWND btnLeakPreset75     = nullptr;
    HWND btnLeakPreset80     = nullptr;
    HWND btnLeakExecPlan     = nullptr;
    HWND btnLeakDiag         = nullptr;
    HWND hwndLeakDiag        = nullptr;
    LeakChainDiagnosticsReport leak_diag;
    HWND listLeakProcs       = nullptr;
    HWND listLeakPools       = nullptr;
    KernelLeakSnapshot leak_snap{};
    TargetReclaimPlan  leak_plan{};
    bool  leak_plan_active   = false;
    bool  leak_sort_by_phys_ram    = true;
    RECT  leak_bar_rects[6]        = {};
    DWORD leak_bar_pids[6]         = {};
    WorkloadProfileState active_profile{};
    uint64_t last_profile_eval_ms = 0;
    uint64_t last_comp_gov_ms     = 0;

    NOTIFYICONDATAW nid{};
    HICON hTrayIcon = nullptr;
    bool tray_added = false;
};

AppState g;

// ============================================================================
// ZERO-WHITE-ARTIFACT BUTTON SUBCLASS (Eliminates resize white rectangles 100%!)
// ============================================================================
WNDPROC g_origBtnProc = nullptr;
LRESULT CALLBACK DarkBtnSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_ERASEBKGND) {
        return 1; // NEVER let Win32 erase BS_OWNERDRAW buttons with white COLOR_BTNFACE!
    }
    return CallWindowProcW(g_origBtnProc, hwnd, msg, wParam, lParam);
}

WNDPROC g_origHeaderProc = nullptr;
constexpr UINT WM_PROC_HEADER_MENU = WM_APP + 50;
constexpr UINT WM_PROC_HEADER_SORT = WM_APP + 51;
constexpr UINT WM_PROC_COL_CHANGED = WM_APP + 52;

int g_hdrDownX = -9999;
LRESULT CALLBACK DarkHeaderProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_RBUTTONUP && GetParent(hwnd) == g.listProcs) {
        PostMessageW(g.hwnd, WM_PROC_HEADER_MENU, 0, 0);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN && GetParent(hwnd) == g.listProcs) {
        g_hdrDownX = GET_X_LPARAM(lParam);
    }
    if (msg == WM_LBUTTONUP && GetParent(hwnd) == g.listProcs) {
        int curX = GET_X_LPARAM(lParam);
        bool wasClick = (std::abs(curX - g_hdrDownX) <= 4);
        g_hdrDownX = -9999;
        if (wasClick) {
            HDHITTESTINFO hti{};
            hti.pt.x = curX;
            hti.pt.y = GET_Y_LPARAM(lParam);
            int hit = static_cast<int>(SendMessageW(hwnd, HDM_HITTEST, 0, reinterpret_cast<LPARAM>(&hti)));
            if (hit >= 0 && !(hti.flags & (HHT_ONDIVIDER | HHT_ONDIVOPEN))) {
                PostMessageW(g.hwnd, WM_PROC_HEADER_SORT, static_cast<WPARAM>(hit), 0);
            }
        }
    }
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ obmp = SelectObject(mem, bmp);

        HBRUSH hBg = CreateSolidBrush(COL_CARD);
        FillRect(mem, &rc, hBg);
        DeleteObject(hBg);

        HPEN hPen = CreatePen(PS_SOLID, 1, COL_BORDER);
        HGDIOBJ op = SelectObject(mem, hPen);
        MoveToEx(mem, 0, rc.bottom - 1, nullptr);
        LineTo(mem, rc.right, rc.bottom - 1);

        int count = Header_GetItemCount(hwnd);
        SetBkMode(mem, TRANSPARENT);
        HGDIOBJ of = SelectObject(mem, g.hFontBold);
        SetTextColor(mem, COL_BLUE_LT);
        for (int i = 0; i < count; ++i) {
            RECT ir{}; Header_GetItemRect(hwnd, i, &ir);
            wchar_t txt[128] = {};
            HDITEMW hdi{}; hdi.mask = HDI_TEXT; hdi.pszText = txt; hdi.cchTextMax = 127;
            Header_GetItem(hwnd, i, &hdi);
            bool isSorted = (GetParent(hwnd) == g.listProcs && g.cfg.proc_sort_mode != 0 && i >= 0 &&
                             static_cast<size_t>(i) < g.visible_proc_cols.size() &&
                             g.visible_proc_cols[i] == g.cfg.proc_sort_col_id);
            RECT tr{ ir.left + 8, ir.top, ir.right - (isSorted ? 20 : 6), ir.bottom };
            SetTextColor(mem, isSorted ? COL_CYAN : COL_BLUE_LT);
            DrawTextW(mem, txt, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            if (isSorted && (ir.right - ir.left) > 26) {
                int cx = ir.right - 12;
                int cy = (ir.top + ir.bottom) / 2;
                POINT tri[3];
                if (g.cfg.proc_sort_mode == 2) {
                    tri[0] = { cx, cy - 3 }; tri[1] = { cx - 4, cy + 3 }; tri[2] = { cx + 4, cy + 3 };
                } else {
                    tri[0] = { cx - 4, cy - 3 }; tri[1] = { cx + 4, cy - 3 }; tri[2] = { cx, cy + 3 };
                }
                HBRUSH hTri = CreateSolidBrush(COL_CYAN);
                HPEN   hTP  = CreatePen(PS_SOLID, 1, COL_CYAN);
                HGDIOBJ ob2 = SelectObject(mem, hTri); HGDIOBJ op2 = SelectObject(mem, hTP);
                Polygon(mem, tri, 3);
                SelectObject(mem, ob2); SelectObject(mem, op2);
                DeleteObject(hTri); DeleteObject(hTP);
            }
            MoveToEx(mem, ir.right - 1, ir.top + 4, nullptr);
            LineTo(mem, ir.right - 1, ir.bottom - 4);
        }
        SelectObject(mem, of); SelectObject(mem, op); DeleteObject(hPen);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, obmp); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return CallWindowProcW(g_origHeaderProc, hwnd, msg, wParam, lParam);
}

void ApplyDarkHeader(HWND lv) {
    HWND hdr = ListView_GetHeader(lv);
    if (hdr) {
        WNDPROC prev = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(hdr, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(DarkHeaderProc)));
        if (!g_origHeaderProc) g_origHeaderProc = prev;
    }
}

TrayPreset ResolveActiveTrayPreset() {
    if (g.cfg.tray_preset == 0) {
        if (g.stats.phys_pct >= static_cast<double>(g.cfg.danger_pct)) return kTrayPresets[4];
        if (g.stats.phys_pct >= static_cast<double>(g.cfg.warn_pct))   return kTrayPresets[3];
        return kTrayPresets[1];
    }
    return kTrayPresets[std::clamp(g.cfg.tray_preset, 0, 5)];
}

int CountCheckedRegions(uint32_t mask) {
    int n = 0;
    for (int i = 0; i < 10; ++i) if (mask & kRegions[i].mask) n++;
    return n;
}

uint32_t& ActiveRegionMask() {
    if (g.active_region_tab == 1) return g.cfg.mask_monitored;
    if (g.active_region_tab == 2) return g.cfg.mask_autoclean;
    return g.cfg.mask;
}

void UpdateCleanButtonLabels() {
    int nAll  = CountCheckedRegions(g.cfg.mask);
    int nMon  = CountCheckedRegions(g.cfg.mask_monitored);
    int nAuto = CountCheckedRegions(g.cfg.mask_autoclean);
    uint32_t curMask = ActiveRegionMask();
    int nCur = CountCheckedRegions(curMask);
    const wchar_t* tabLbl = (g.active_region_tab == 1) ? L"Monitored Process"
                          : ((g.active_region_tab == 2) ? L"Auto-clean" : L"All");
    std::wostringstream q, b;
    q << L"Quick Clean RAM (" << nAll << L"/10 Regions)";
    b << L"Clean Memory [" << tabLbl << L"] - Execute " << nCur << L"/10 Regions (Mask 0x"
      << std::uppercase << std::hex << curMask << std::dec << L")";
    if (g.btnQuickClean) { SetWindowTextW(g.btnQuickClean, q.str().c_str()); InvalidateRect(g.btnQuickClean, nullptr, FALSE); }
    if (g.btnRunClean)   { SetWindowTextW(g.btnRunClean,   b.str().c_str()); InvalidateRect(g.btnRunClean,   nullptr, FALSE); }
    if (g.btnRegTabs[0]) { SetWindowTextW(g.btnRegTabs[0], (L"All (" + std::to_wstring(nAll) + L"/10)").c_str()); InvalidateRect(g.btnRegTabs[0], nullptr, FALSE); }
    if (g.btnRegTabs[1]) { SetWindowTextW(g.btnRegTabs[1], (L"Monitored Process (" + std::to_wstring(nMon) + L"/10)").c_str()); InvalidateRect(g.btnRegTabs[1], nullptr, FALSE); }
    if (g.btnRegTabs[2]) { SetWindowTextW(g.btnRegTabs[2], (L"Auto-clean (" + std::to_wstring(nAuto) + L"/10)").c_str()); InvalidateRect(g.btnRegTabs[2], nullptr, FALSE); }
}

void UpdateTabLabels() {
    std::wstring t1 = L"Process Memory (" + std::to_wstring(g.processes.size()) + L")";
    std::wstring t3 = L"Monitored Auto-Clean (" + std::to_wstring(g.cfg.monitored.size()) + L")";
    std::wstring t4 = L"Process(es) Excluded (" + std::to_wstring(g.cfg.excluded.size()) + L")";
    if (g.btnTabs[1]) { SetWindowTextW(g.btnTabs[1], t1.c_str()); InvalidateRect(g.btnTabs[1], nullptr, FALSE); }
    if (g.btnTabs[3]) { SetWindowTextW(g.btnTabs[3], t3.c_str()); InvalidateRect(g.btnTabs[3], nullptr, FALSE); }
    if (g.btnTabs[4]) { SetWindowTextW(g.btnTabs[4], t4.c_str()); InvalidateRect(g.btnTabs[4], nullptr, FALSE); }
}

HICON CreateDynamicTrayIcon(const std::wstring& text, const TrayPreset& preset) {
    constexpr int sz = 32;
    HDC hdcScreen = GetDC(nullptr);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sz; bmi.bmiHeader.biHeight = -sz;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP hColor = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP hMask  = CreateBitmap(sz, sz, 1, 1, nullptr);
    HGDIOBJ oldBmp = SelectObject(hdcMem, hColor);

    RECT rc{0, 0, sz, sz};
    HBRUSH hBg = CreateSolidBrush(preset.bg);
    HPEN   hPen = CreatePen(PS_SOLID, 2, preset.border);
    HGDIOBJ oldBr = SelectObject(hdcMem, hBg); HGDIOBJ oldPn = SelectObject(hdcMem, hPen);
    RoundRect(hdcMem, 1, 1, sz - 1, sz - 1, 6, 6);
    SelectObject(hdcMem, oldBr); SelectObject(hdcMem, oldPn);
    DeleteObject(hBg); DeleteObject(hPen);

    HFONT hFont = CreateFontW(text.size() <= 2 ? 20 : 15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(hdcMem, hFont);
    SetBkMode(hdcMem, TRANSPARENT); SetTextColor(hdcMem, preset.fg);
    DrawTextW(hdcMem, text.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdcMem, oldFont); DeleteObject(hFont);
    SelectObject(hdcMem, oldBmp); DeleteDC(hdcMem); ReleaseDC(nullptr, hdcScreen);

    ICONINFO ii{ TRUE, 0, 0, hMask, hColor };
    HICON hIcon = CreateIconIndirect(&ii);
    DeleteObject(hColor); DeleteObject(hMask);
    return hIcon;
}

void UpdateTrayIcon(const std::wstring& balloonTitle = L"", const std::wstring& balloonMsg = L"") {
    std::wstring label;
    if (g.cfg.tray_metric == 0) label = std::to_wstring(static_cast<int>(std::round(g.stats.phys_pct)));
    else if (g.cfg.tray_metric == 1) label = std::to_wstring(static_cast<int>(std::round(g.stats.page_pct)));
    else label = std::to_wstring(static_cast<int>(std::round(static_cast<double>(g.stats.phys_avail) / (1024.0 * 1024.0 * 1024.0)))) + L"G";

    HICON newIcon = CreateDynamicTrayIcon(label, ResolveActiveTrayPreset());
    if (g.hTrayIcon) DestroyIcon(g.hTrayIcon);
    g.hTrayIcon = newIcon;

    g.nid.cbSize = sizeof(g.nid); g.nid.hWnd = g.hwnd; g.nid.uID = 1;
    g.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g.nid.uCallbackMessage = WM_TRAYICON; g.nid.hIcon = g.hTrayIcon;

    std::wstring tip = L"System Memory Manager v9.5.0 | RAM: " + FormatPercent(g.stats.phys_pct) +
                       L" (" + FormatBytes(static_cast<int64_t>(g.stats.phys_avail)) + L" Free)";
    wcsncpy(g.nid.szTip, tip.c_str(), 127); g.nid.szTip[127] = L'\0';

    if (!balloonMsg.empty()) {
        g.nid.uFlags |= NIF_INFO; g.nid.dwInfoFlags = NIIF_INFO;
        wcsncpy(g.nid.szInfoTitle, balloonTitle.c_str(), 63); g.nid.szInfoTitle[63] = L'\0';
        wcsncpy(g.nid.szInfo, balloonMsg.c_str(), 255); g.nid.szInfo[255] = L'\0';
    }
    if (!g.tray_added) {
        g.tray_added = (Shell_NotifyIconW(NIM_ADD, &g.nid) != FALSE);
    } else if (!Shell_NotifyIconW(NIM_MODIFY, &g.nid)) {
        // Explorer crashed or restarted and dropped the tray registration — self-heal immediately!
        g.tray_added = (Shell_NotifyIconW(NIM_ADD, &g.nid) != FALSE);
        if (g.tray_added) {
            LogEvent(LogLevel::INFO, L"TRAY", L"System tray icon self-healed via NIM_ADD after Explorer restart.");
        }
    }
}

std::wstring FormatHotkeyLabel(uint32_t mods, uint32_t vk) {
    std::wstring s;
    if (mods & MOD_CONTROL) s += L"Ctrl+";
    if (mods & MOD_ALT)     s += L"Alt+";
    if (mods & MOD_SHIFT)   s += L"Shift+";
    if (mods & MOD_WIN)     s += L"Win+";
    if (vk >= VK_F1 && vk <= VK_F24) {
        s += L"F" + std::to_wstring(vk - VK_F1 + 1);
    } else if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        s += static_cast<wchar_t>(vk);
    } else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        s += L"Num" + std::to_wstring(vk - VK_NUMPAD0);
    } else if (vk == VK_MULTIPLY) s += L"Num*";
    else if (vk == VK_ADD)        s += L"Num+";
    else if (vk == VK_SUBTRACT)   s += L"Num-";
    else if (vk == VK_DECIMAL)    s += L"Num.";
    else if (vk == VK_DIVIDE)     s += L"Num/";
    else if (vk == VK_SPACE)      s += L"Space";
    else if (vk == VK_TAB)        s += L"Tab";
    else if (vk == VK_RETURN)     s += L"Enter";
    else if (vk == VK_BACK)       s += L"Backspace";
    else if (vk == VK_HOME)       s += L"Home";
    else if (vk == VK_END)        s += L"End";
    else if (vk == VK_PRIOR)      s += L"PgUp";
    else if (vk == VK_NEXT)       s += L"PgDn";
    else if (vk == VK_INSERT)     s += L"Insert";
    else if (vk == VK_DELETE)     s += L"Delete";
    else if (vk == VK_UP)         s += L"Up";
    else if (vk == VK_DOWN)       s += L"Down";
    else if (vk == VK_LEFT)       s += L"Left";
    else if (vk == VK_RIGHT)      s += L"Right";
    else if (vk == VK_PAUSE)      s += L"Pause";
    else if (vk == VK_SNAPSHOT)   s += L"PrtSc";
    else {
        UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
        wchar_t kn[64] = {};
        if (sc != 0 && GetKeyNameTextW(static_cast<LONG>(sc << 16), kn, 63) > 0) {
            s += kn;
        } else {
            s += L"VK_" + std::to_wstring(vk);
        }
    }
    return s;
}

static bool IsModifierVk(UINT vk) {
    return vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
           vk == VK_MENU    || vk == VK_LMENU    || vk == VK_RMENU    ||
           vk == VK_SHIFT   || vk == VK_LSHIFT   || vk == VK_RSHIFT   ||
           vk == VK_LWIN    || vk == VK_RWIN;
}

static uint32_t QueryCurrentModifierMask() {
    uint32_t m = 0;
    if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_CONTROL) & 0x8000)) m |= MOD_CONTROL;
    if ((GetAsyncKeyState(VK_MENU)    & 0x8000) || (GetKeyState(VK_MENU)    & 0x8000)) m |= MOD_ALT;
    if ((GetAsyncKeyState(VK_SHIFT)   & 0x8000) || (GetKeyState(VK_SHIFT)   & 0x8000)) m |= MOD_SHIFT;
    if ((GetAsyncKeyState(VK_LWIN)    & 0x8000) || (GetAsyncKeyState(VK_RWIN) & 0x8000) ||
        (GetKeyState(VK_LWIN) & 0x8000)         || (GetKeyState(VK_RWIN) & 0x8000))     m |= MOD_WIN;
    return m;
}

static std::wstring FormatLiveModifierPreview(uint32_t mods) {
    std::wstring s;
    if (mods & MOD_CONTROL) s += L"Ctrl+";
    if (mods & MOD_ALT)     s += L"Alt+";
    if (mods & MOD_SHIFT)   s += L"Shift+";
    if (mods & MOD_WIN)     s += L"Win+";
    return s.empty() ? L"Press any key combo... (Esc cancel)" : (s + L"...");
}

bool SyncGlobalHotkey(HWND hwnd) {
    UnregisterHotKey(hwnd, HOTKEY_QUICK_CLEAN);
    if (!g.cfg.global_hotkey_enabled) return true;
    BOOL ok = RegisterHotKey(hwnd, HOTKEY_QUICK_CLEAN, g.cfg.global_hotkey_mods, g.cfg.global_hotkey_vk);
    LogEvent(ok ? LogLevel::INFO : LogLevel::WARN, L"HOTKEY",
             L"RegisterHotKey(" + FormatHotkeyLabel(g.cfg.global_hotkey_mods, g.cfg.global_hotkey_vk) +
             L") -> " + (ok ? L"OK" : (L"FAILED GLE=" + std::to_wstring(GetLastError()))));
    return ok != FALSE;
}

void UpdateHotkeyRecorderUI() {
    if (!g.btnRecordHotkey) return;
    if (g.hotkey_recording) {
        std::wstring cap = FormatLiveModifierPreview(g.hotkey_live_mods);
        SetWindowTextW(g.btnRecordHotkey, cap.c_str());
    } else {
        std::wstring cap = L"Record: " + FormatHotkeyLabel(g.cfg.global_hotkey_mods, g.cfg.global_hotkey_vk);
        SetWindowTextW(g.btnRecordHotkey, cap.c_str());
    }
    InvalidateRect(g.btnRecordHotkey, nullptr, FALSE);
    if (g.chkGlobalHotkey) InvalidateRect(g.chkGlobalHotkey, nullptr, FALSE);
    if (g.hwnd) {
        RECT rc{}; GetClientRect(g.hwnd, &rc);
        RECT bot{ 0, rc.bottom - 26, rc.right, rc.bottom };
        InvalidateRect(g.hwnd, &bot, FALSE);
    }
}

void CancelHotkeyRecording(HWND hwnd, bool showToast = false) {
    if (!g.hotkey_recording) return;
    g.hotkey_recording = false;
    g.hotkey_live_mods = 0;
    SyncGlobalHotkey(hwnd);
    UpdateHotkeyRecorderUI();
    if (showToast) {
        g.status_toast = L"Hotkey recording cancelled (kept " +
                         FormatHotkeyLabel(g.cfg.global_hotkey_mods, g.cfg.global_hotkey_vk) + L").";
    }
}

void HandleHotkeyRecordKey(HWND hwnd, UINT msg, UINT vk) {
    if (!g.hotkey_recording) return;
    if (msg == WM_KEYUP || msg == WM_SYSKEYUP) {
        g.hotkey_live_mods = QueryCurrentModifierMask();
        UpdateHotkeyRecorderUI();
        return;
    }
    if (vk == VK_ESCAPE) {
        CancelHotkeyRecording(hwnd, true);
        return;
    }
    if (IsModifierVk(vk)) {
        g.hotkey_live_mods = QueryCurrentModifierMask();
        if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) g.hotkey_live_mods |= MOD_CONTROL;
        if (vk == VK_MENU    || vk == VK_LMENU    || vk == VK_RMENU)    g.hotkey_live_mods |= MOD_ALT;
        if (vk == VK_SHIFT   || vk == VK_LSHIFT   || vk == VK_RSHIFT)   g.hotkey_live_mods |= MOD_SHIFT;
        if (vk == VK_LWIN    || vk == VK_RWIN)                          g.hotkey_live_mods |= MOD_WIN;
        UpdateHotkeyRecorderUI();
        return;
    }
    uint32_t mods = QueryCurrentModifierMask() | g.hotkey_live_mods;
    bool allowBare = (vk >= VK_F1 && vk <= VK_F24) || (vk >= VK_NUMPAD0 && vk <= VK_DIVIDE) ||
                     vk == VK_PAUSE || vk == VK_SNAPSHOT || vk == VK_INSERT;
    if (mods == 0 && !allowBare) {
        g.status_toast = L"Hold a modifier (Ctrl/Alt/Shift/Win) or press F1-F24 / Numpad key.";
        UpdateHotkeyRecorderUI();
        return;
    }
    uint32_t prevMod = g.cfg.global_hotkey_mods;
    uint32_t prevVk  = g.cfg.global_hotkey_vk;
    g.hotkey_recording = false;
    g.hotkey_live_mods = 0;
    g.cfg.global_hotkey_mods = mods;
    g.cfg.global_hotkey_vk   = static_cast<uint32_t>(vk);
    if (SyncGlobalHotkey(hwnd)) {
        SaveAppConfig(g.cfg);
        g.status_toast = L"Macro Hotkey recorded: " + FormatHotkeyLabel(mods, vk) + L" (saved & active).";
    } else {
        g.cfg.global_hotkey_mods = prevMod;
        g.cfg.global_hotkey_vk   = prevVk;
        SyncGlobalHotkey(hwnd);
        g.status_toast = L"Hotkey " + FormatHotkeyLabel(mods, vk) + L" is already reserved by Windows/another app!";
    }
    UpdateHotkeyRecorderUI();
}

void RefreshLeakHunterUI() {
    if (!g.listLeakProcs || !g.listLeakPools) return;
    g.leak_snap = QueryKernelLeakSnapshot(120, 60, g.leak_sort_by_phys_ram);
    g.leak_diag = RunKernelLeakChainDiagnostics(g.leak_snap);

    SendMessageW(g.listLeakProcs, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g.listLeakProcs);
    for (size_t i = 0; i < g.leak_snap.top_handle_procs.size(); ++i) {
        const auto& e = g.leak_snap.top_handle_procs[i];
        LVITEMW it{}; it.mask = LVIF_TEXT | LVIF_PARAM;
        it.iItem = static_cast<int>(i);
        it.lParam = static_cast<LPARAM>(e.pid);
        std::wstring nm = e.name;
        if (!e.hosted_services.empty()) {
            nm += L" [";
            for (size_t si = 0; si < e.hosted_services.size() && si < 2; ++si) {
                if (si > 0) nm += L", ";
                nm += e.hosted_services[si];
            }
            if (e.hosted_services.size() > 2) nm += L", +" + std::to_wstring(e.hosted_services.size() - 2);
            nm += L"]";
        }
        it.pszText = nm.data();
        int row = ListView_InsertItem(g.listLeakProcs, &it);
        auto setSub = [&](int col, const std::wstring& val) {
            std::wstring v = val;
            ListView_SetItemText(g.listLeakProcs, row, col, v.data());
        };
        setSub(1, std::to_wstring(e.pid));
        setSub(2, FormatBytes(static_cast<int64_t>(e.working_set)));
        setSub(3, FormatBytes(static_cast<int64_t>(e.private_working_set)));
        setSub(4, FormatPercent(e.phys_ram_pct, 1));
        setSub(5, std::to_wstring(e.handle_count) + (e.handle_delta != 0 ? (L" (" + std::wstring(e.handle_delta > 0 ? L"+" : L"") + std::to_wstring(e.handle_delta) + L")") : L""));
        setSub(6, FormatBytes(static_cast<int64_t>(e.nonpaged_pool)));
        std::wstring risk = e.is_protected ? L"OS Protected"
            : (e.handle_count >= g.cfg.leak_handle_threshold ? L"HIGH LEAK"
               : (e.working_set >= 512ULL * 1024ULL * 1024ULL ? L"High RAM"
                  : (e.handle_count >= 3000 ? L"Elevated" : L"Normal")));
        setSub(7, risk);
    }
    SendMessageW(g.listLeakProcs, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g.listLeakProcs, nullptr, FALSE);

    SendMessageW(g.listLeakPools, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g.listLeakPools);
    for (size_t i = 0; i < g.leak_snap.top_pool_tags.size(); ++i) {
        const auto& pt = g.leak_snap.top_pool_tags[i];
        LVITEMW it{}; it.mask = LVIF_TEXT;
        it.iItem = static_cast<int>(i);
        std::wstring tg = pt.tag;
        it.pszText = tg.data();
        int row = ListView_InsertItem(g.listLeakPools, &it);
        auto setSub = [&](int col, const std::wstring& val) {
            std::wstring v = val;
            ListView_SetItemText(g.listLeakPools, row, col, v.data());
        };
        setSub(1, FormatBytes(static_cast<int64_t>(pt.nonpaged_bytes)));
        setSub(2, FormatBytes(static_cast<int64_t>(pt.paged_bytes)));
        setSub(3, std::to_wstring(pt.nonpaged_allocs + pt.paged_allocs));
        std::wstring drvCol = pt.driver_name.empty() ? L"(Kernel/Unknown)"
            : (pt.driver_version.empty() ? pt.driver_name : (pt.driver_name + L" (" + pt.driver_version + L")"));
        setSub(4, drvCol);
        setSub(5, pt.subsystem_hint);
    }
    SendMessageW(g.listLeakPools, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g.listLeakPools, nullptr, FALSE);
    if (g.hwnd && g.active_tab == 7) {
        RECT rG{ 14, 182, 4000, 362 };
        InvalidateRect(g.hwnd, &rG, FALSE);
    }
}

void ApplyLeakTargetPlan(double targetGb) {
    RefreshLeakHunterUI();
    double totalGb = static_cast<double>(g.leak_snap.phys_total_bytes) / (1024.0 * 1024.0 * 1024.0);
    if (totalGb < 1.0) totalGb = 16.0;
    targetGb = std::clamp(targetGb, 0.5, totalGb);
    uint64_t targetBytes = static_cast<uint64_t>(targetGb * 1024.0 * 1024.0 * 1024.0);
    g.leak_plan = PlanTargetFreeRamReclaim(g.leak_snap, targetBytes, g.cfg.excluded);
    g.leak_plan_active = true;
    std::unordered_set<DWORD> recPids;
    for (const auto& r : g.leak_plan.recommended_targets) recPids.insert(r.pid);
    int firstIdx = -1;
    if (g.listLeakProcs) {
        int cnt = ListView_GetItemCount(g.listLeakProcs);
        for (int i = 0; i < cnt && static_cast<size_t>(i) < g.leak_snap.top_handle_procs.size(); ++i) {
            bool rec = recPids.count(g.leak_snap.top_handle_procs[static_cast<size_t>(i)].pid) > 0;
            ListView_SetCheckState(g.listLeakProcs, i, rec ? TRUE : FALSE);
            if (rec && firstIdx < 0) firstIdx = i;
        }
        if (firstIdx >= 0) ListView_EnsureVisible(g.listLeakProcs, firstIdx, FALSE);
        InvalidateRect(g.listLeakProcs, nullptr, FALSE);
    }
    if (g.hwnd && g.active_tab == 7) {
        RECT rG{ 14, 182, 4000, 362 };
        InvalidateRect(g.hwnd, &rG, FALSE);
    }
}

// ============================================================================
// v9.5.0: Interactive Dark-Themed 'Kernel Leak Attribution & Treatment Center'
// ============================================================================
void DrawRoundBox(HDC hdc, RECT rc, COLORREF fill, COLORREF border, int radius, int borderW);
void SetStatusToast(const std::wstring& msg);
static LRESULT CALLBACK LeakDiagWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, COL_TEXT);
        SetBkColor(hdc, COL_PANEL);
        return reinterpret_cast<LRESULT>(g.hBrushPanel);
    }
    case WM_ERASEBKGND: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        RECT rc{}; GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, g.hBrushRoot);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, g.hBrushRoot);
        RECT hdr{ 12, 10, rc.right - 12, 54 };
        bool hasCrit = (!g.leak_diag.findings.empty() && g.leak_diag.findings[0].severity == L"CRITICAL");
        bool hasWarn = (!g.leak_diag.findings.empty() && g.leak_diag.findings[0].severity == L"WARNING");
        COLORREF accent = hasCrit ? COL_RED : (hasWarn ? COL_AMBER : COL_GREEN_LT);
        DrawRoundBox(hdc, hdr, COL_PANEL, accent, 8, 1);
        SetBkMode(hdc, TRANSPARENT);
        HGDIOBJ of = SelectObject(hdc, g.hFontBold);
        SetTextColor(hdc, accent);
        RECT tR{ 24, 14, rc.right - 24, 34 };
        DrawTextW(hdc, L"Kernel Leak Attribution & Treatment Center (Leaker -> Kernel Locker -> Treatment)", -1, &tR, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, g.hFontSmall);
        SetTextColor(hdc, COL_MUTED);
        RECT sR{ 24, 34, rc.right - 24, 50 };
        std::wstring sub = L"System PID 4: " + std::to_wstring(g.leak_diag.system_pid4_handles) + L" handles (" +
                           std::to_wstring(g.leak_diag.system_pid4_file_handles) + L" File) | Kernel Pool: " +
                           FormatBytes(static_cast<int64_t>(g.leak_diag.kernel_nonpaged_bytes + g.leak_diag.kernel_paged_bytes)) +
                           L" | Active ETW Sessions: " + std::to_wstring(g.leak_diag.etw_active_sessions);
        DrawTextW(hdc, sub.c_str(), -1, &sR, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(hdc, of);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE: {
        int w = LOWORD(lParam), h = HIWORD(lParam);
        HWND hEd = GetDlgItem(hwnd, IDC_DIAG_EDIT);
        if (hEd) MoveWindow(hEd, 12, 62, std::max(200, w - 24), std::max(140, h - 114), TRUE);
        int by = h - 40;
        HWND hCopy = GetDlgItem(hwnd, IDC_DIAG_BTN_COPY);
        HWND hExp  = GetDlgItem(hwnd, IDC_DIAG_BTN_EXPORT);
        HWND hCls  = GetDlgItem(hwnd, IDC_DIAG_BTN_CLOSE);
        if (hCopy) MoveWindow(hCopy, 12, by, 170, 28, TRUE);
        if (hExp)  MoveWindow(hExp, 190, by, 170, 28, TRUE);
        if (hCls)  MoveWindow(hCls, w - 102, by, 90, 28, TRUE);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDC_DIAG_BTN_COPY) {
            std::wstring cmd;
            for (const auto& f : g.leak_diag.findings) {
                if (!f.action_cmd.empty()) { cmd = f.action_cmd; break; }
            }
            if (cmd.empty()) cmd = g.leak_diag.full_plain_report;
            if (OpenClipboard(hwnd)) {
                EmptyClipboard();
                HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, (cmd.size() + 1) * sizeof(wchar_t));
                if (hMem) {
                    void* ptr = GlobalLock(hMem);
                    if (ptr) { memcpy(ptr, cmd.c_str(), (cmd.size() + 1) * sizeof(wchar_t)); GlobalUnlock(hMem); }
                    SetClipboardData(CF_UNICODETEXT, hMem);
                }
                CloseClipboard();
                SetStatusToast(L"Copied recommended treatment command to clipboard.");
            }
            return 0;
        }
        if (id == IDC_DIAG_BTN_EXPORT) {
            std::wstring outPath = GetAppDirectory() + L"SMM_LeakChain_Report.txt";
            HANDLE hF = CreateFileW(outPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hF != INVALID_HANDLE_VALUE) {
                int utf8Len = WideCharToMultiByte(CP_UTF8, 0, g.leak_diag.full_plain_report.c_str(), -1, nullptr, 0, nullptr, nullptr);
                if (utf8Len > 1) {
                    std::string u8(static_cast<size_t>(utf8Len - 1), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, g.leak_diag.full_plain_report.c_str(), -1, u8.data(), utf8Len, nullptr, nullptr);
                    DWORD wr = 0;
                    WriteFile(hF, u8.data(), static_cast<DWORD>(u8.size()), &wr, nullptr);
                }
                CloseHandle(hF);
                SetStatusToast(L"Exported Kernel Leak Attribution Report -> " + outPath);
            }
            return 0;
        }
        if (id == IDC_DIAG_BTN_CLOSE || id == IDCANCEL) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        g.hwndLeakDiag = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void ShowLeakChainDiagDialog(HWND parent) {
    RefreshLeakHunterUI();
    if (g.hwndLeakDiag && IsWindow(g.hwndLeakDiag)) {
        HWND hEd = GetDlgItem(g.hwndLeakDiag, IDC_DIAG_EDIT);
        if (hEd) SetWindowTextW(hEd, g.leak_diag.full_plain_report.c_str());
        ShowWindow(g.hwndLeakDiag, SW_SHOW);
        SetForegroundWindow(g.hwndLeakDiag);
        InvalidateRect(g.hwndLeakDiag, nullptr, TRUE);
        return;
    }
    static bool clsReg = false;
    if (!clsReg) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = LeakDiagWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        wc.lpszClassName = L"SMMLeakDiagClass";
        RegisterClassExW(&wc);
        clsReg = true;
    }
    RECT pr{}; GetWindowRect(parent, &pr);
    int dw = 860, dh = 560;
    int dx = pr.left + std::max(20, static_cast<int>((pr.right - pr.left - dw) / 2));
    int dy = pr.top  + std::max(20, static_cast<int>((pr.bottom - pr.top - dh) / 2));
    HWND dlg = CreateWindowExW(
        0, L"SMMLeakDiagClass", L"Kernel Leak Attribution & Treatment Center",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        dx, dy, dw, dh, parent, nullptr, GetModuleHandleW(nullptr), nullptr
    );
    if (!dlg) return;
    g.hwndLeakDiag = dlg;
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(dlg, 20, &darkMode, sizeof(darkMode));
    HWND hEd = CreateWindowExW(0, L"EDIT", g.leak_diag.full_plain_report.c_str(),
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_BORDER,
        12, 62, dw - 40, dh - 150, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_DIAG_EDIT)), nullptr, nullptr);
    SetWindowTheme(hEd, L"DarkMode_Explorer", nullptr);
    SendMessageW(hEd, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFontMono), TRUE);

    auto mkDlgBtn = [&](const wchar_t* label, int cid) {
        HWND hb = CreateWindowW(L"BUTTON", label, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            0, 0, 140, 28, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(cid)), nullptr, nullptr);
        SetWindowTheme(hb, L"DarkMode_Explorer", nullptr);
        SendMessageW(hb, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFontBold), TRUE);
        return hb;
    };
    mkDlgBtn(L"Copy Treatment Cmd", IDC_DIAG_BTN_COPY);
    mkDlgBtn(L"Export Report (.txt)", IDC_DIAG_BTN_EXPORT);
    mkDlgBtn(L"Close", IDC_DIAG_BTN_CLOSE);

    RECT cr{}; GetClientRect(dlg, &cr);
    SendMessageW(dlg, WM_SIZE, 0, MAKELPARAM(cr.right, cr.bottom));
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
}


// Helper: collect checked items (or selected item if none checked) from Tab 7 listLeakProcs
static std::vector<HandleLeakEntry> GetLeakHunterTargetEntries() {
    std::vector<HandleLeakEntry> targets;
    if (!g.listLeakProcs) return targets;
    int cnt = ListView_GetItemCount(g.listLeakProcs);
    for (int i = 0; i < cnt && static_cast<size_t>(i) < g.leak_snap.top_handle_procs.size(); ++i) {
        if (ListView_GetCheckState(g.listLeakProcs, i)) {
            targets.push_back(g.leak_snap.top_handle_procs[static_cast<size_t>(i)]);
        }
    }
    if (targets.empty()) {
        int sel = ListView_GetNextItem(g.listLeakProcs, -1, LVNI_SELECTED);
        if (sel >= 0 && static_cast<size_t>(sel) < g.leak_snap.top_handle_procs.size()) {
            targets.push_back(g.leak_snap.top_handle_procs[static_cast<size_t>(sel)]);
        }
    }
    return targets;
}

void HideIpPopupIfVisible() {
    if (g.hwnd) KillTimer(g.hwnd, TIMER_IP_HOVER);
    g.ip_hover_tracking = false;
    if (g.ip_popup_visible && g.hwndIpPopup) {
        ShowWindow(g.hwndIpPopup, SW_HIDE);
        g.ip_popup_visible = false;
    }
}

void ToggleWindowShowHide(HWND hwnd) {
    if (IsWindowVisible(hwnd) && !IsIconic(hwnd)) {
        HideIpPopupIfVisible();
        ShowWindow(hwnd, SW_HIDE);
        LogEvent(LogLevel::TRACE, L"GUI", L"Window hidden to System Tray.");
    } else {
        ShowWindow(hwnd, g.cfg.win_maximized ? SW_SHOWMAXIMIZED : SW_RESTORE);
        InvalidateRect(hwnd, nullptr, FALSE);
        SetForegroundWindow(hwnd);
        LogEvent(LogLevel::TRACE, L"GUI", L"Window restored from System Tray.");
    }
}

void SwitchPermissionStage(int stage) {
    stage = std::clamp(stage, 0, 2);
    if (stage >= 1 && !IsProcessElevated()) {
        wchar_t exePath[MAX_PATH] = {}; GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        const wchar_t* arg = (stage == 2) ? L"--absolute-authority" : L"--stage-admin";
        ShellExecuteW(g.hwnd, L"runas", exePath, arg, nullptr, SW_SHOWNORMAL);
        return;
    }
    g.auth = SetPermissionStage(stage);
    g.cfg.permission_stage = g.auth.permission_stage;
    g.cfg.absolute_authority_on = (g.auth.permission_stage == 2);
    SaveAppConfig(g.cfg);
    const wchar_t* stLbl = (g.auth.permission_stage == 2) ? L"TI (TrustedInstaller + SYSTEM)"
                         : ((g.auth.permission_stage == 1) ? L"Administrator (Ring-0)" : L"Standard User");
    g.status_toast = std::wstring(L"Permission Stage -> ") + stLbl;
    RECT rc{}; GetClientRect(g.hwnd, &rc);
    RECT hdr{ 0, 0, rc.right, 52 }; RECT bot{ 0, rc.bottom - 26, rc.right, rc.bottom };
    InvalidateRect(g.hwnd, &hdr, FALSE); InvalidateRect(g.hwnd, &bot, FALSE);
}
void ToggleAbsoluteAuthority() {
    SwitchPermissionStage((g.auth.permission_stage == 2) ? 1 : 2);
}

static std::atomic<bool> g_shutting_down{false};

static LONG WINAPI SmmUnhandledExceptionFilter(EXCEPTION_POINTERS* ep) {
    DWORD code = (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionCode : 0;
    void* addr = (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionAddress : nullptr;
    std::wostringstream oss;
    oss << L"FATAL UNHANDLED EXCEPTION Code=0x" << std::hex << std::uppercase << code
        << L" Addr=0x" << reinterpret_cast<uintptr_t>(addr);
    LogEvent(LogLevel::ERR, L"CRASH_GUARD", oss.str());
    return EXCEPTION_EXECUTE_HANDLER;
}

void StartAsyncClean(uint32_t mask, const std::wstring& source, bool is_manual) {
    if (is_manual && g.cfg.ask_confirm_clean) {
        if (MessageBoxW(g.hwnd, L"Execute RAM cleaning for all checked Parent Memory Regions?",
                        L"Confirm RAM Clean", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    }
    if (g.bg_drain_active) return;
    bool expected = false;
    if (!g.cleaning.compare_exchange_strong(expected, true)) return;
    g.last_clean_was_manual = is_manual;

    bool expectsBgDrain = (g.cfg.fast_1s_mode &&
                           ((mask & REDUCT_MODIFIED_LIST) || (mask & REDUCT_COMBINE_MEMORY_LISTS) ||
                            (mask & REDUCT_REGISTRY_CACHE) || (mask & REDUCT_MODIFIED_FILE_CACHE)));
    g.clean_ui_active   = true;
    g.bg_drain_active   = expectsBgDrain;
    g.bg_drain_start_ms = expectsBgDrain ? GetTickCount64() : 0;
    g.active_clean_mask = mask;
    for (int i = 0; i < 10; ++i) { g.reg_clean_state[i] = 0; g.reg_start_ms[i] = 0; }
    SetTimer(g.hwnd, TIMER_CLEAN_COUNTDOWN, 100, nullptr);

    EnableWindow(g.btnQuickClean, FALSE); EnableWindow(g.btnRunClean, FALSE);
    if (g.btnPurgeP0) EnableWindow(g.btnPurgeP0, FALSE);
    if (g.btnPurgeSbAll) EnableWindow(g.btnPurgeSbAll, FALSE);
    SetWindowTextW(g.btnQuickClean, L"Cleaning RAM...");
    SetWindowTextW(g.btnRunClean,   L"Cleaning Memory Regions...");
    InvalidateRect(g.btnQuickClean, nullptr, FALSE);
    InvalidateRect(g.btnRunClean,   nullptr, FALSE);
    for (int i = 0; i < 10; ++i) if (g.chkRegions[i]) InvalidateRect(g.chkRegions[i], nullptr, FALSE);

    struct CleanJob { uint32_t mask; std::wstring source; std::vector<ExcludedEntry> excluded; bool fast_1s; bool force_r0; bool expectsBg; };
    auto* job = new CleanJob{ mask, source, g.cfg.excluded, g.cfg.fast_1s_mode, g.cfg.force_ring0_ws, expectsBgDrain };
    HANDLE hTh = CreateThread(nullptr, 0, [](LPVOID param) -> DWORD {
        auto* j = static_cast<CleanJob*>(param);
        bool willBg = j->expectsBg;
        try {
            CleanReport rep = CleanMemory(j->mask, j->source, j->excluded, j->fast_1s, j->force_r0, g.hwnd, WM_BG_DRAIN_DONE, WM_REGION_PROGRESS);
            if (!g_shutting_down.load(std::memory_order_relaxed)) {
                AcquireSRWLockExclusive(&g.report_lock);
                g.last_report = std::move(rep); g.has_report = true;
                ReleaseSRWLockExclusive(&g.report_lock);
            }
        } catch (...) {
            LogEvent(LogLevel::ERR, L"CRASH_GUARD", L"Caught exception in StartAsyncClean worker thread.");
        }
        delete j;
        g.cleaning.store(false);
        if (!g_shutting_down.load(std::memory_order_relaxed) && g.hwnd && IsWindow(g.hwnd)) {
            PostMessageW(g.hwnd, WM_CLEAN_COMPLETE, willBg ? 1 : 0, 0);
        }
        return 0;
    }, job, 0, nullptr);
    if (hTh) CloseHandle(hTh); else { delete job; g.cleaning.store(false); g.clean_ui_active = false; g.bg_drain_active = false; KillTimer(g.hwnd, TIMER_CLEAN_COUNTDOWN); }
}

void PopulateMonitoredProcessDropdown() {
    if (!g.comboMonProc) return;
    wchar_t cur[128] = {};
    GetWindowTextW(g.comboMonProc, cur, 127);
    SendMessageW(g.comboMonProc, CB_RESETCONTENT, 0, 0);
    std::vector<std::wstring> names;
    for (const auto& p : g.processes) {
        if (p.pid <= 4 || p.name.empty()) continue;
        bool dup = false;
        for (const auto& n : names) if (_wcsicmp(n.c_str(), p.name.c_str()) == 0) { dup = true; break; }
        if (!dup) names.push_back(p.name);
    }
    std::sort(names.begin(), names.end());
    for (const auto& n : names) SendMessageW(g.comboMonProc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(n.c_str()));
    if (cur[0] != L'\0') SetWindowTextW(g.comboMonProc, cur);
    else if (!names.empty()) SendMessageW(g.comboMonProc, CB_SETCURSEL, 0, 0);
}

// Crisp GDI+ Vector Icons for Excluded (Emerald Shield) & Monitored (Amber/Cyan Radar-Eye)
void DrawExcludedBadgeIcon(HDC hdc, int x, int y, int sz) {
    Gdiplus::Graphics gr(hdc);
    gr.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    float fx = static_cast<float>(x), fy = static_cast<float>(y), fs = static_cast<float>(sz);
    Gdiplus::PointF pts[5] = {
        { fx + fs * 0.50f, fy + fs * 0.06f },
        { fx + fs * 0.90f, fy + fs * 0.24f },
        { fx + fs * 0.84f, fy + fs * 0.66f },
        { fx + fs * 0.50f, fy + fs * 0.94f },
        { fx + fs * 0.16f, fy + fs * 0.66f }
    };
    Gdiplus::PointF shield[6] = {
        { fx + fs * 0.50f, fy + fs * 0.06f },
        { fx + fs * 0.90f, fy + fs * 0.22f },
        { fx + fs * 0.84f, fy + fs * 0.66f },
        { fx + fs * 0.50f, fy + fs * 0.94f },
        { fx + fs * 0.16f, fy + fs * 0.66f },
        { fx + fs * 0.10f, fy + fs * 0.22f }
    };
    (void)pts;
    Gdiplus::SolidBrush fill(Gdiplus::Color(255, 16, 185, 129));
    Gdiplus::Pen border(Gdiplus::Color(255, 110, 231, 183), 1.2f);
    gr.FillPolygon(&fill, shield, 6);
    gr.DrawPolygon(&border, shield, 6);
    // White shield checkmark
    Gdiplus::Pen chk(Gdiplus::Color(255, 255, 255, 255), 1.8f);
    chk.SetStartCap(Gdiplus::LineCapRound); chk.SetEndCap(Gdiplus::LineCapRound);
    gr.DrawLine(&chk, fx + fs * 0.30f, fy + fs * 0.52f, fx + fs * 0.45f, fy + fs * 0.68f);
    gr.DrawLine(&chk, fx + fs * 0.45f, fy + fs * 0.68f, fx + fs * 0.72f, fy + fs * 0.36f);
}

void DrawMonitoredBadgeIcon(HDC hdc, int x, int y, int sz) {
    Gdiplus::Graphics gr(hdc);
    gr.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    float fx = static_cast<float>(x), fy = static_cast<float>(y), fs = static_cast<float>(sz);
    // Outer radar ring (amber-gold)
    Gdiplus::SolidBrush bg(Gdiplus::Color(230, 217, 119, 6));
    Gdiplus::Pen ring(Gdiplus::Color(255, 253, 224, 71), 1.3f);
    gr.FillEllipse(&bg, fx + 1.0f, fy + 1.0f, fs - 2.0f, fs - 2.0f);
    gr.DrawEllipse(&ring, fx + 1.0f, fy + 1.0f, fs - 2.0f, fs - 2.0f);
    // Inner radar cross & eye pupil
    Gdiplus::Pen inner(Gdiplus::Color(255, 255, 255, 255), 1.2f);
    gr.DrawEllipse(&inner, fx + fs * 0.28f, fy + fs * 0.28f, fs * 0.44f, fs * 0.44f);
    Gdiplus::SolidBrush pupil(Gdiplus::Color(255, 255, 255, 255));
    gr.FillEllipse(&pupil, fx + fs * 0.41f, fy + fs * 0.41f, fs * 0.18f, fs * 0.18f);
}

void DrawRestartBadgeIcon(HDC hdc, int x, int y, int sz) {
    Gdiplus::Graphics gfx(hdc);
    gfx.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    float pad = std::max(2.0f, sz * 0.16f);
    float d   = static_cast<float>(sz) - pad * 2.0f;
    Gdiplus::Pen arcPen(Gdiplus::Color(255, 224, 247, 255), std::max(1.8f, sz * 0.14f));
    arcPen.SetStartCap(Gdiplus::LineCapRound);
    arcPen.SetEndCap(Gdiplus::LineCapRound);
    gfx.DrawArc(&arcPen, static_cast<float>(x) + pad, static_cast<float>(y) + pad, d, d, -55.0f, 285.0f);
    float ax = static_cast<float>(x) + pad + d * 0.84f;
    float ay = static_cast<float>(y) + pad + d * 0.18f;
    float s  = std::max(2.8f, sz * 0.24f);
    Gdiplus::PointF tri[3] = {
        { ax + s * 0.45f, ay + s * 0.45f },
        { ax - s * 0.85f, ay + s * 0.30f },
        { ax + s * 0.30f, ay - s * 0.85f }
    };
    Gdiplus::SolidBrush arrBr(Gdiplus::Color(255, 224, 247, 255));
    gfx.FillPolygon(&arrBr, tri, 3);
}

HICON CreateFunctionBadgeIcon(bool isExcluded) {
    constexpr int sz = 16;
    HDC scr = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(scr);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sz; bmi.bmiHeader.biHeight = -sz;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP hCol = CreateDIBSection(scr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP hMsk = CreateBitmap(sz, sz, 1, 1, nullptr);
    HGDIOBJ ob = SelectObject(mem, hCol);
    if (bits) std::memset(bits, 0, sz * sz * 4);
    if (isExcluded) DrawExcludedBadgeIcon(mem, 0, 0, sz);
    else            DrawMonitoredBadgeIcon(mem, 0, 0, sz);
    SelectObject(mem, ob); DeleteDC(mem); ReleaseDC(nullptr, scr);
    ICONINFO ii{ TRUE, 0, 0, hMsk, hCol };
    HICON hi = CreateIconIndirect(&ii);
    DeleteObject(hCol); DeleteObject(hMsk);
    return hi;
}

HBITMAP CreateFunctionMenuBitmap(bool isExcluded) {
    constexpr int sz = 16;
    HDC scr = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(scr);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sz; bmi.bmiHeader.biHeight = -sz;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP hBmp = CreateDIBSection(scr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ ob = SelectObject(mem, hBmp);
    if (bits) std::memset(bits, 0, sz * sz * 4);
    if (isExcluded) DrawExcludedBadgeIcon(mem, 0, 0, sz);
    else            DrawMonitoredBadgeIcon(mem, 0, 0, sz);
    SelectObject(mem, ob); DeleteDC(mem); ReleaseDC(nullptr, scr);
    return hBmp;
}

bool IsProcessInMonitored(const ProcessItem& p) {
    for (const auto& r : g.cfg.monitored)
        if (ProcessMatchesPathRule(p, r.exe_path, r.name)) return true;
    return false;
}

bool IsProcessInExcluded(const ProcessItem& p) {
    for (const auto& e : g.cfg.excluded)
        if (ProcessMatchesPathRule(p, e.exe_path, e.name)) return true;
    return false;
}

HIMAGELIST CreateDarkCheckboxImageList() {
    HIMAGELIST hil = ImageList_Create(16, 16, ILC_COLOR32 | ILC_MASK, 2, 0);
    if (!hil) return nullptr;
    auto makeBoxIcon = [](bool checked) -> HICON {
        constexpr int sz = 16;
        HDC scr = GetDC(nullptr);
        HDC mem = CreateCompatibleDC(scr);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = sz; bmi.bmiHeader.biHeight = -sz;
        bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP hCol = CreateDIBSection(scr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HBITMAP hMsk = CreateBitmap(sz, sz, 1, 1, nullptr);
        HGDIOBJ ob = SelectObject(mem, hCol);
        RECT lr{ 0, 0, sz, sz };
        HBRUSH hBg = CreateSolidBrush(COL_PANEL); FillRect(mem, &lr, hBg); DeleteObject(hBg);
        HBRUSH hFill = CreateSolidBrush(checked ? COL_BLUE : COL_CARD);
        HPEN   hPen  = CreatePen(PS_SOLID, 1, checked ? COL_BLUE_LT : COL_BORDER);
        HGDIOBJ o1 = SelectObject(mem, hFill); HGDIOBJ o2 = SelectObject(mem, hPen);
        RoundRect(mem, 1, 1, 15, 15, 4, 4);
        SelectObject(mem, o1); SelectObject(mem, o2);
        DeleteObject(hFill); DeleteObject(hPen);
        if (checked) {
            HPEN hChk = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
            HGDIOBJ oc = SelectObject(mem, hChk);
            MoveToEx(mem, 4, 8, nullptr);
            LineTo(mem, 7, 11);
            LineTo(mem, 12, 5);
            SelectObject(mem, oc); DeleteObject(hChk);
        }
        SelectObject(mem, ob); DeleteDC(mem); ReleaseDC(nullptr, scr);
        ICONINFO ii{ TRUE, 0, 0, hMsk, hCol };
        HICON hi = CreateIconIndirect(&ii);
        DeleteObject(hCol); DeleteObject(hMsk);
        return hi;
    };
    HICON hUnchk = makeBoxIcon(false);
    HICON hChk   = makeBoxIcon(true);
    if (hUnchk) { ImageList_AddIcon(hil, hUnchk); DestroyIcon(hUnchk); }
    if (hChk)   { ImageList_AddIcon(hil, hChk);   DestroyIcon(hChk); }
    return hil;
}

int GetOrCacheProcessIcon(const std::wstring& exe_path) {
    if (!g.hProcIcons || exe_path.empty()) return g.default_proc_icon;
    auto itIco = g.icon_cache.find(exe_path);
    if (itIco != g.icon_cache.end()) return itIco->second;
    int imgIdx = g.default_proc_icon;
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(exe_path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON) && sfi.hIcon) {
        int idx = ImageList_AddIcon(g.hProcIcons, sfi.hIcon);
        DestroyIcon(sfi.hIcon);
        imgIdx = (idx >= 0) ? idx : g.default_proc_icon;
    }
    g.icon_cache[exe_path] = imgIdx;
    return imgIdx;
}

// Instant (< 0.1 ms) virtual ListView row index rebuild — preserves scroll position & selection!
void RebuildVisibleProcRows() {
    if (!g.listProcs) return;
    wchar_t filterBuf[128] = {};
    if (g.editProcSearch) GetWindowTextW(g.editProcSearch, filterBuf, 127);
    std::wstring filter(filterBuf);
    std::transform(filter.begin(), filter.end(), filter.begin(), ::towlower);

    g.visible_proc_rows.clear();
    g.visible_proc_rows.reserve(g.processes.size());

    int hide_below_depth = 999;
    for (size_t i = 0; i < g.processes.size(); ++i) {
        const auto& p = g.processes[i];
        if (filter.empty()) {
            if (p.depth > hide_below_depth) continue;
            hide_below_depth = 999;
            if (p.child_count > 0 && g.collapsed_pids.count(p.pid)) {
                hide_below_depth = p.depth;
            }
        } else {
            auto hasSub = [&](const std::wstring& s) {
                if (s.empty()) return false;
                std::wstring lw = s;
                std::transform(lw.begin(), lw.end(), lw.begin(), ::towlower);
                return lw.find(filter) != std::wstring::npos;
            };
            if (!hasSub(p.name) && !hasSub(p.exe_path) && !hasSub(p.command_line) &&
                !hasSub(p.user_name) && !hasSub(p.description) && !hasSub(p.company_name) &&
                std::to_wstring(p.pid).find(filter) == std::wstring::npos) continue;
        }
        g.visible_proc_rows.push_back(i);
    }

    ListView_SetItemCountEx(g.listProcs, static_cast<int>(g.visible_proc_rows.size()), LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
    InvalidateRect(g.listProcs, nullptr, FALSE);
}

// Tree-preserving recursive sort across all 19 Process Monitor columns
void SortProcessesByColumn() {
    if (g.processes.size() <= 1) return;
    int colId = g.cfg.proc_sort_col_id;
    bool asc  = (g.cfg.proc_sort_mode == 2);

    std::unordered_map<DWORD, size_t> pid_to_idx;
    pid_to_idx.reserve(g.processes.size());
    for (size_t i = 0; i < g.processes.size(); ++i) pid_to_idx[g.processes[i].pid] = i;

    std::unordered_map<DWORD, std::vector<size_t>> children;
    std::vector<size_t> roots;
    for (size_t i = 0; i < g.processes.size(); ++i) {
        DWORD ppid = g.processes[i].ppid;
        if (ppid != 0 && ppid != g.processes[i].pid && pid_to_idx.count(ppid)) children[ppid].push_back(i);
        else roots.push_back(i);
    }

    auto cmp = [&](size_t ia, size_t ib) -> bool {
        const auto& a = g.processes[ia];
        const auto& b = g.processes[ib];
        auto cmpW = [&](const std::wstring& x, const std::wstring& y) {
            int r = _wcsicmp(x.c_str(), y.c_str());
            return asc ? (r < 0) : (r > 0);
        };
        auto cmpNum = [&](auto x, auto y) {
            if (x == y) return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
            return asc ? (x < y) : (x > y);
        };
        switch (colId) {
        case 0:  return cmpW(a.name, b.name);
        case 1:  return cmpNum(a.pid, b.pid);
        case 2:  return cmpNum(a.cpu_pct, b.cpu_pct);
        case 3:  return cmpNum(a.io_total_rate, b.io_total_rate);
        case 4:  return cmpNum(a.private_bytes, b.private_bytes);
        case 5:  return cmpNum(a.working_set, b.working_set);
        case 6:  return cmpW(a.user_name, b.user_name);
        case 7:  return cmpW(a.description, b.description);
        case 8:  return cmpW(a.company_name, b.company_name);
        case 9:  return cmpW(a.file_version, b.file_version);
        case 10: return cmpW(a.exe_path.empty() ? a.name : a.exe_path, b.exe_path.empty() ? b.name : b.exe_path);
        case 11: return cmpW(a.command_line, b.command_line);
        case 12: return cmpNum(a.peak_working_set, b.peak_working_set);
        case 13: return cmpNum(a.virtual_size, b.virtual_size);
        case 14: return cmpNum(a.page_faults, b.page_faults);
        case 15: return cmpNum(a.session_id, b.session_id);
        case 16: return cmpW(a.priority_str, b.priority_str);
        case 17: return cmpNum(a.base_priority, b.base_priority);
        case 18: return cmpNum(a.threads, b.threads);
        case 19: return cmpNum(a.handles, b.handles);
        case 20: return cmpNum(a.gdi_handles, b.gdi_handles);
        case 21: return cmpNum(a.user_handles, b.user_handles);
        case 22: return cmpNum(a.io_ro_rate, b.io_ro_rate);
        case 23: return cmpNum(a.io_write_rate, b.io_write_rate);
        case 24: return cmpNum(a.io_read_bytes, b.io_read_bytes);
        case 25: return cmpNum(a.io_write_bytes, b.io_write_bytes);
        case 26: return cmpW(a.integrity_str, b.integrity_str);
        case 27: return cmpW(a.elevation_str, b.elevation_str);
        case 28: return cmpW(a.arch_str, b.arch_str);
        case 29: return cmpW(a.start_time_str, b.start_time_str);
        case 30: return cmpNum(a.total_cpu_100ns, b.total_cpu_100ns);
        case 31: return cmpNum(a.paged_pool, b.paged_pool);
        case 32: return cmpNum(a.nonpaged_pool, b.nonpaged_pool);
        case 33: return cmpNum(a.ppid, b.ppid);
        case 34: return cmpNum(a.gpu_pct, b.gpu_pct);
        case 35: return cmpNum(a.gpu_vram_bytes, b.gpu_vram_bytes);
        case 36: return cmpNum(a.ws_trend_mb_min, b.ws_trend_mb_min);
        case 37: return cmpW(IsProcessInExcluded(a) ? L"Excluded" : (IsProcessInMonitored(a) ? L"Monitored" : L"Running"),
                             IsProcessInExcluded(b) ? L"Excluded" : (IsProcessInMonitored(b) ? L"Monitored" : L"Running"));
        case 38: return cmpNum(a.pagefile_owned, b.pagefile_owned);
        default: return cmpNum(a.working_set, b.working_set);
        }
    };

    // System Informer Tri-State Sort:
    // mode == 1 (Desc) or 2 (Asc) -> FLAT global sort across ALL processes (no tree trapping!)
    // mode == 0 (No Sort)         -> Hierarchical Parent-Child Tree View
    if (g.cfg.proc_sort_mode != 0) {
        std::vector<size_t> flat(g.processes.size());
        for (size_t i = 0; i < g.processes.size(); ++i) flat[i] = i;
        std::sort(flat.begin(), flat.end(), cmp);
        std::vector<ProcessItem> ordered;
        ordered.reserve(g.processes.size());
        for (size_t idx : flat) {
            ProcessItem copy = g.processes[idx];
            copy.depth = 0;
            copy.child_count = 0;
            ordered.push_back(std::move(copy));
        }
        g.processes.swap(ordered);
        return;
    }

    // Tree View (mode == 0): sort siblings by PID ascending (exact System Informer tree order)
    auto cmpPid = [&](size_t ia, size_t ib) { return g.processes[ia].pid < g.processes[ib].pid; };
    std::sort(roots.begin(), roots.end(), cmpPid);
    for (auto& kv : children) std::sort(kv.second.begin(), kv.second.end(), cmpPid);

    std::vector<ProcessItem> ordered;
    ordered.reserve(g.processes.size());
    std::unordered_set<DWORD> visited;
    struct Dfs {
        const std::vector<ProcessItem>& src;
        const std::unordered_map<DWORD, std::vector<size_t>>& children;
        std::vector<ProcessItem>& out;
        std::unordered_set<DWORD>& vis;
        uint32_t run(size_t idx, int depth) {
            DWORD pid = src[idx].pid;
            if (!vis.insert(pid).second) return 0;
            size_t pos = out.size();
            ProcessItem copy = src[idx];
            copy.depth = depth;
            out.push_back(std::move(copy));
            uint32_t desc = 0;
            auto it = children.find(pid);
            if (it != children.end()) {
                for (size_t c : it->second) desc += 1 + run(c, depth + 1);
            }
            out[pos].child_count = desc;
            return desc;
        }
    } dfs{ g.processes, children, ordered, visited };

    for (size_t r : roots) dfs.run(r, 0);
    for (size_t i = 0; i < g.processes.size(); ++i) {
        if (!visited.count(g.processes[i].pid)) dfs.run(i, 0);
    }
    g.processes.swap(ordered);
}

static const int kRefreshPresetsMs[5] = { 250, 500, 1000, 2000, 5000 };
int RefreshMsToComboIdx(int ms) {
    int best = 2, bestDiff = 999999;
    for (int i = 0; i < 5; ++i) {
        int d = std::abs(kRefreshPresetsMs[i] - ms);
        if (d < bestDiff) { bestDiff = d; best = i; }
    }
    return best;
}

void ApplyRefreshTimer(HWND hwnd) {
    int ms = std::clamp(g.cfg.refresh_interval_ms, 250, 10000);
    KillTimer(hwnd, TIMER_TELEMETRY);
    SetTimer(hwnd, TIMER_TELEMETRY, static_cast<UINT>(ms), nullptr);
    LogEvent(LogLevel::TRACE, L"TIMER", L"Applied overall telemetry refresh interval: " + std::to_wstring(ms) + L" ms");
}

void PopulateProcessList() {
    if (!g.listProcs) return;
    g.processes = EnumerateProcessesHierarchical();
    g.last_proc_enum_ms = GetTickCount64();
    SortProcessesByColumn();
    UpdateTabLabels();
    RebuildVisibleProcRows();
}

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return "";
    std::string out(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &out[0], n, nullptr, nullptr);
    return out;
}

static std::string CsvEscape(const std::string& s) {
    std::string o(1, '"');
    for (char c : s) { if (c == '"') o += "\"\""; else o += c; }
    o.push_back('"');
    return o;
}

static std::string JsonEscape(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c >= 0x20) o += static_cast<char>(c);
    }
    return o;
}

static std::wstring FileTimestampTag() {
    SYSTEMTIME st{}; GetLocalTime(&st);
    std::wostringstream oss;
    oss << std::setfill(L'0') << std::setw(4) << st.wYear << std::setw(2) << st.wMonth << std::setw(2) << st.wDay
        << L"_" << std::setw(2) << st.wHour << std::setw(2) << st.wMinute << std::setw(2) << st.wSecond;
    return oss.str();
}

void ExportTelemetryCsvJson(HWND hwnd) {
    if (g.processes.empty()) g.processes = EnumerateProcessesHierarchical();
    std::wstring tag = FileTimestampTag();
    std::wstring csvPath  = GetAppDirectory() + L"smm_snapshot_" + tag + L".csv";
    std::wstring jsonPath = GetAppDirectory() + L"smm_snapshot_" + tag + L".json";

    {
        std::ofstream ofs(csvPath.c_str(), std::ios::binary | std::ios::trunc);
        ofs << "PID,PPID,Name,CPU_Pct,GPU_Pct,GPU_VRAM_Bytes,WorkingSet_Bytes,Private_Bytes,PeakWS_Bytes,Threads,Handles,LeakTrend_MB_Min,IsLeaking,Path\r\n";
        for (const auto& pr : g.processes) {
            ofs << pr.pid << "," << pr.ppid << "," << CsvEscape(WideToUtf8(pr.name)) << ","
                << std::fixed << std::setprecision(2) << pr.cpu_pct << "," << pr.gpu_pct << ","
                << pr.gpu_vram_bytes << "," << pr.working_set << "," << pr.private_bytes << ","
                << pr.peak_working_set << "," << pr.threads << "," << pr.handles << ","
                << pr.ws_trend_mb_min << "," << (pr.is_leaking ? "1" : "0") << ","
                << CsvEscape(WideToUtf8(pr.exe_path)) << "\r\n";
        }
    }
    {
        std::ofstream ofs(jsonPath.c_str(), std::ios::binary | std::ios::trunc);
        ofs << "{\n  \"timestamp\": \"" << WideToUtf8(CurrentTimestampStr()) << "\",\n"
            << "  \"system\": { \"phys_used\": " << g.stats.phys_used << ", \"phys_total\": " << g.stats.phys_total
            << ", \"standby\": " << g.stats.standby_bytes << ", \"commit\": " << g.stats.commit_total
            << ", \"kernel_paged\": " << g.stats.kernel_paged << ", \"kernel_nonpaged\": " << g.stats.kernel_nonpaged << " },\n"
            << "  \"processes\": [\n";
        for (size_t i = 0; i < g.processes.size(); ++i) {
            const auto& pr = g.processes[i];
            ofs << "    {\"pid\":" << pr.pid << ",\"ppid\":" << pr.ppid
                << ",\"name\":\"" << JsonEscape(WideToUtf8(pr.name)) << "\""
                << ",\"cpu_pct\":" << std::fixed << std::setprecision(2) << pr.cpu_pct
                << ",\"gpu_pct\":" << pr.gpu_pct
                << ",\"gpu_vram\":" << pr.gpu_vram_bytes
                << ",\"ws\":" << pr.working_set << ",\"private\":" << pr.private_bytes
                << ",\"threads\":" << pr.threads << ",\"handles\":" << pr.handles
                << ",\"leak_mb_min\":" << pr.ws_trend_mb_min << ",\"leaking\":" << (pr.is_leaking ? "true" : "false") << "}"
                << (i + 1 < g.processes.size() ? "," : "") << "\n";
        }
        ofs << "  ]\n}\n";
    }
    LogEvent(LogLevel::INFO, L"EXPORT", L"Exported " + std::to_wstring(g.processes.size()) + L" processes to " + csvPath + L" and " + jsonPath);
    std::wstring msg = L"Exported " + std::to_wstring(g.processes.size()) + L" processes:\r\n\r\nCSV: " + csvPath + L"\r\nJSON: " + jsonPath;
    MessageBoxW(hwnd, msg.c_str(), L"Telemetry Export Complete", MB_OK | MB_ICONINFORMATION);
}

void HandleSnapshotDiff(HWND hwnd) {
    g.stats = QueryMemoryStats();
    g.processes = EnumerateProcessesHierarchical();
    if (!g.has_snap_base) {
        g.has_snap_base   = true;
        g.snap_base_stats = g.stats;
        g.snap_base_procs = g.processes;
        g.snap_base_ts    = CurrentTimestampStr();
        if (g.btnProcSnapDiff) { SetWindowTextW(g.btnProcSnapDiff, L"Diff vs Baseline"); InvalidateRect(g.btnProcSnapDiff, nullptr, FALSE); }
        LogEvent(LogLevel::INFO, L"SNAPDIFF", L"Captured baseline snapshot (" + std::to_wstring(g.processes.size()) + L" procs, PhysUsed=" + FormatBytes(static_cast<int64_t>(g.stats.phys_used)) + L")");
        return;
    }

    std::unordered_map<DWORD, ProcessItem> baseMap;
    for (const auto& b : g.snap_base_procs) baseMap[b.pid] = b;
    struct DiffRow { DWORD pid; std::wstring name; int64_t dWs; int64_t dPriv; int64_t dHnd; bool isNew; };
    std::vector<DiffRow> diffs;
    for (const auto& c : g.processes) {
        auto it = baseMap.find(c.pid);
        if (it == baseMap.end()) {
            diffs.push_back({ c.pid, c.name, static_cast<int64_t>(c.working_set), static_cast<int64_t>(c.private_bytes), static_cast<int64_t>(c.handles), true });
        } else {
            int64_t dw = static_cast<int64_t>(c.working_set) - static_cast<int64_t>(it->second.working_set);
            int64_t dp = static_cast<int64_t>(c.private_bytes) - static_cast<int64_t>(it->second.private_bytes);
            int64_t dh = static_cast<int64_t>(c.handles) - static_cast<int64_t>(it->second.handles);
            if (std::abs(dw) >= 256 * 1024 || std::abs(dp) >= 256 * 1024 || std::abs(dh) >= 20) {
                diffs.push_back({ c.pid, c.name, dw, dp, dh, false });
            }
        }
    }
    std::sort(diffs.begin(), diffs.end(), [](const DiffRow& a, const DiffRow& b) { return a.dWs > b.dWs; });

    std::wostringstream oss;
    oss << L"=== Memory Snapshot Diff ===\r\n"
        << L"Baseline: " << g.snap_base_ts << L"  ->  Now: " << CurrentTimestampStr() << L"\r\n"
        << L"Physical RAM Delta: " << FormatBytes(static_cast<int64_t>(g.stats.phys_used) - static_cast<int64_t>(g.snap_base_stats.phys_used))
        << L"  |  Commit Delta: " << FormatBytes(static_cast<int64_t>(g.stats.commit_total) - static_cast<int64_t>(g.snap_base_stats.commit_total)) << L"\r\n"
        << L"Kernel Paged Delta: " << FormatBytes(static_cast<int64_t>(g.stats.kernel_paged) - static_cast<int64_t>(g.snap_base_stats.kernel_paged))
        << L"  |  Handles Delta: " << (static_cast<int64_t>(g.stats.handle_count) - static_cast<int64_t>(g.snap_base_stats.handle_count)) << L"\r\n\r\n"
        << L"Top Process Working Set / Commit Growth:\r\n";
    for (size_t i = 0; i < std::min<size_t>(15, diffs.size()); ++i) {
        const auto& d = diffs[i];
        oss << L"  " << d.name << L" (PID " << d.pid << (d.isNew ? L", NEW" : L"") << L"): WS "
            << (d.dWs >= 0 ? L"+" : L"") << FormatBytes(d.dWs)
            << L" | Priv " << (d.dPriv >= 0 ? L"+" : L"") << FormatBytes(d.dPriv)
            << L" | Hnd " << (d.dHnd >= 0 ? L"+" : L"") << d.dHnd << L"\r\n";
    }
    std::wstring report = oss.str();
    std::wstring diffPath = GetAppDirectory() + L"smm_diff_" + FileTimestampTag() + L".txt";
    {
        std::ofstream ofs(diffPath.c_str(), std::ios::binary | std::ios::trunc);
        std::string u8 = WideToUtf8(report);
        ofs.write(u8.data(), static_cast<std::streamsize>(u8.size()));
    }
    LogEvent(LogLevel::INFO, L"SNAPDIFF", L"Saved snapshot diff report to " + diffPath);
    g.has_snap_base = false;
    if (g.btnProcSnapDiff) { SetWindowTextW(g.btnProcSnapDiff, L"Snap / Diff"); InvalidateRect(g.btnProcSnapDiff, nullptr, FALSE); }
    MessageBoxW(hwnd, (report + L"\r\nSaved to: " + diffPath).c_str(), L"Memory Snapshot Diff Report", MB_OK | MB_ICONINFORMATION);
}

std::vector<int> GetSelectedMonitoredIndices() {
    std::vector<int> out;
    if (!g.listMonitored) return out;
    int count = ListView_GetItemCount(g.listMonitored);
    for (int i = 0; i < count && static_cast<size_t>(i) < g.cfg.monitored.size(); ++i) {
        bool chk = (ListView_GetCheckState(g.listMonitored, i) != 0);
        bool sel = (ListView_GetItemState(g.listMonitored, i, LVIS_SELECTED) & LVIS_SELECTED) != 0;
        if (chk || sel) out.push_back(i);
    }
    return out;
}

void PopulateMonitoredList() {
    if (!g.listMonitored) return;
    g.populating_monitored = true;
    int topIdx = ListView_GetTopIndex(g.listMonitored);
    int curCount = ListView_GetItemCount(g.listMonitored);
    bool rebuild = (curCount != static_cast<int>(g.cfg.monitored.size()));
    SendMessageW(g.listMonitored, WM_SETREDRAW, FALSE, 0);
    if (rebuild) ListView_DeleteAllItems(g.listMonitored);
    for (size_t i = 0; i < g.cfg.monitored.size(); ++i) {
        auto& r = g.cfg.monitored[i];
        r.enabled = true;
        uint64_t totalWs = 0; int instCount = 0;
        std::wstring pathStr = !r.exe_path.empty() ? r.exe_path : r.name;
        for (const auto& p : g.processes) {
            if (ProcessMatchesPathRule(p, r.exe_path, r.name)) {
                totalWs += p.working_set;
                instCount++;
                if (r.exe_path.empty() && !p.exe_path.empty()) { r.exe_path = p.exe_path; pathStr = p.exe_path; }
            }
        }
        std::wstring key = NormalizeProcessPathKey(r.exe_path, r.name);
        bool isChecked = (g.mon_checked_keys.count(key) > 0);
        std::wstring instStr = std::to_wstring(instCount);
        std::wstring stateStr = (instCount > 0) ? L"Running" : L"Not Running";
        double ramPct = (g.stats.phys_total > 0)
            ? (100.0 * static_cast<double>(totalWs) / static_cast<double>(g.stats.phys_total)) : 0.0;
        std::wstring ramStr = FormatPercent(ramPct, 2) + L" (" + FormatBytes(static_cast<int64_t>(totalWs)) + L")";
        std::wstring threshStr = std::to_wstring(r.threshold_mb) + L" MB";
        std::wstring cdStr = std::to_wstring(r.cooldown_sec) + L" s";
        std::wstring cleanStr = std::to_wstring(r.times_cleaned);

        int icoIdx = !r.exe_path.empty() ? GetOrCacheProcessIcon(r.exe_path) : g.mon_badge_icon;
        if (icoIdx == g.default_proc_icon) icoIdx = g.mon_badge_icon;

        // Pack running flag & over-threshold flag into lParam for fast NM_CUSTOMDRAW coloring
        LPARAM meta = static_cast<LPARAM>(i)
                    | ((instCount > 0) ? (1LL << 20) : 0LL)
                    | ((totalWs >= static_cast<uint64_t>(r.threshold_mb) * 1024ULL * 1024ULL) ? (1LL << 21) : 0LL)
                    | ((r.times_cleaned > 0) ? (1LL << 22) : 0LL);

        if (rebuild) {
            LVITEMW lvi{}; lvi.mask = LVIF_TEXT | LVIF_PARAM | LVIF_IMAGE;
            lvi.iItem = static_cast<int>(i); lvi.lParam = meta; lvi.iImage = icoIdx;
            lvi.pszText = const_cast<LPWSTR>(r.name.c_str());
            ListView_InsertItem(g.listMonitored, &lvi);
        } else {
            LVITEMW lvi{}; lvi.mask = LVIF_TEXT | LVIF_PARAM | LVIF_IMAGE;
            lvi.iItem = static_cast<int>(i); lvi.lParam = meta; lvi.iImage = icoIdx;
            lvi.pszText = const_cast<LPWSTR>(r.name.c_str());
            ListView_SetItem(g.listMonitored, &lvi);
        }
        ListView_SetCheckState(g.listMonitored, static_cast<int>(i), isChecked ? TRUE : FALSE);
        if (rebuild || isChecked) {
            ListView_SetItemState(g.listMonitored, static_cast<int>(i), isChecked ? LVIS_SELECTED : 0, LVIS_SELECTED);
        }

        ListView_SetItemText(g.listMonitored, static_cast<int>(i), 1, const_cast<LPWSTR>(instStr.c_str()));
        ListView_SetItemText(g.listMonitored, static_cast<int>(i), 2, const_cast<LPWSTR>(stateStr.c_str()));
        ListView_SetItemText(g.listMonitored, static_cast<int>(i), 3, const_cast<LPWSTR>(pathStr.c_str()));
        ListView_SetItemText(g.listMonitored, static_cast<int>(i), 4, const_cast<LPWSTR>(ramStr.c_str()));
        ListView_SetItemText(g.listMonitored, static_cast<int>(i), 5, const_cast<LPWSTR>(threshStr.c_str()));
        ListView_SetItemText(g.listMonitored, static_cast<int>(i), 6, const_cast<LPWSTR>(cdStr.c_str()));
        ListView_SetItemText(g.listMonitored, static_cast<int>(i), 7, const_cast<LPWSTR>(cleanStr.c_str()));
    }
    if (rebuild && topIdx > 0 && topIdx < static_cast<int>(g.cfg.monitored.size())) {
        ListView_EnsureVisible(g.listMonitored, static_cast<int>(g.cfg.monitored.size()) - 1, FALSE);
        ListView_EnsureVisible(g.listMonitored, topIdx, FALSE);
    }
    SendMessageW(g.listMonitored, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g.listMonitored, nullptr, FALSE);
    g.populating_monitored = false;
    UpdateTabLabels();
}

void PopulateExcludedList() {
    if (!g.listExcluded) return;
    SendMessageW(g.listExcluded, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g.listExcluded);
    for (size_t i = 0; i < g.cfg.excluded.size(); ++i) {
        auto& e = g.cfg.excluded[i];
        uint64_t totalWs = 0; int instCount = 0;
        std::wstring pathStr = !e.exe_path.empty() ? e.exe_path : e.name;
        for (const auto& p : g.processes) {
            if (ProcessMatchesPathRule(p, e.exe_path, e.name)) {
                totalWs += p.working_set;
                instCount++;
                if (e.exe_path.empty() && !p.exe_path.empty()) { e.exe_path = p.exe_path; pathStr = p.exe_path; }
            }
        }
        std::wstring instStr = (instCount > 0)
            ? (std::to_wstring(instCount) + (instCount == 1 ? L" shielded" : L" instances"))
            : L"Offline";
        int icoIdx = !e.exe_path.empty() ? GetOrCacheProcessIcon(e.exe_path) : g.excl_badge_icon;
        if (icoIdx == g.default_proc_icon) icoIdx = g.excl_badge_icon;

        LVITEMW lvi{}; lvi.mask = LVIF_TEXT | LVIF_PARAM | LVIF_IMAGE;
        lvi.iItem = static_cast<int>(i); lvi.lParam = static_cast<LPARAM>(i); lvi.iImage = icoIdx;
        lvi.pszText = const_cast<LPWSTR>(instStr.c_str());
        ListView_InsertItem(g.listExcluded, &lvi);
        ListView_SetCheckState(g.listExcluded, static_cast<int>(i), FALSE);

        double ramPct = (g.stats.phys_total > 0) ? (100.0 * static_cast<double>(totalWs) / static_cast<double>(g.stats.phys_total)) : 0.0;
        std::wstring wsStr = FormatPercent(ramPct, 2) + L" (" + FormatBytes(static_cast<int64_t>(totalWs)) + L")";
        std::wstring tsStr = e.timestamp.empty() ? L"-" : e.timestamp;
        ListView_SetItemText(g.listExcluded, static_cast<int>(i), 1, const_cast<LPWSTR>(e.name.c_str()));
        ListView_SetItemText(g.listExcluded, static_cast<int>(i), 2, const_cast<LPWSTR>(pathStr.c_str()));
        ListView_SetItemText(g.listExcluded, static_cast<int>(i), 3, const_cast<LPWSTR>(wsStr.c_str()));
        ListView_SetItemText(g.listExcluded, static_cast<int>(i), 4, const_cast<LPWSTR>(tsStr.c_str()));
    }
    SendMessageW(g.listExcluded, WM_SETREDRAW, TRUE, 0);
    UpdateTabLabels();
}

void RefreshFilteredLogs() {
    if (!g.editLogs) return;
    std::wstring raw = ReadLogTail();
    int entIdx = g.comboLogEntity ? static_cast<int>(SendMessageW(g.comboLogEntity, CB_GETCURSEL, 0, 0)) : 0;
    const wchar_t* entFilter = nullptr;
    if (entIdx == 1) entFilter = L"[Authority]";
    else if (entIdx == 2) entFilter = L"CleanMemory";
    else if (entIdx == 3) entFilter = L"[Process]";
    else if (entIdx == 4) entFilter = L"[Monitored";

    std::wstring out;
    if (!entFilter) {
        out = std::move(raw);
    } else {
        std::wstringstream ss(raw);
        std::wstring line;
        while (std::getline(ss, line)) {
            if (line.find(entFilter) != std::wstring::npos) { out += line + L"\n"; }
        }
        if (out.empty()) out = L"No matching log entries for selected filter.";
    }
    SetWindowTextW(g.editLogs, out.c_str());
    if (g.log_auto_scroll) {
        int len = GetWindowTextLengthW(g.editLogs);
        SendMessageW(g.editLogs, EM_SETSEL, len, len);
        SendMessageW(g.editLogs, EM_SCROLLCARET, 0, 0);
    }
}

void SetStatusToast(const std::wstring& msg);

void EvaluateMonitoredProcesses(bool force_now = false) {
    if (g.cfg.monitored.empty()) {
        if (force_now) SetStatusToast(L"No monitored processes configured.");
        return;
    }
    uint64_t now = GetTickCount64();
    // Reuse fresh process snapshot if enumerated within last 2 seconds (prevents UI lag!)
    if (force_now || g.processes.empty() || (now - g.last_proc_enum_ms) >= 2000ULL) {
        g.processes = EnumerateProcessesHierarchical();
        g.last_proc_enum_ms = now;
    }
    uint32_t monMask = g.cfg.mask_monitored;
    if (monMask == 0) {
        if (force_now) SetStatusToast(L"Monitored Process tab has 0/10 regions checked.");
        return;
    }
    bool any_triggered = false;
    int total_procs_cleaned = 0;
    int64_t total_freed = 0;
    std::unordered_set<int> selectedSet;
    if (force_now && g.active_tab == 3) {
        for (int idx : GetSelectedMonitoredIndices()) selectedSet.insert(idx);
    }
    for (size_t ri = 0; ri < g.cfg.monitored.size(); ++ri) {
        auto& r = g.cfg.monitored[ri];
        if (force_now && !selectedSet.empty() && !selectedSet.count(static_cast<int>(ri))) continue;
        if (!force_now && r.last_clean_ms != 0 && (now - r.last_clean_ms) < (static_cast<uint64_t>(r.cooldown_sec) * 1000ULL)) continue;
        uint64_t limit_bytes = static_cast<uint64_t>(r.threshold_mb) * 1024ULL * 1024ULL;
        // Sum Combined Working Set across ALL running instances of this rule (matches UI "Combined RAM" column!)
        std::vector<std::pair<DWORD, std::wstring>> matchedPids;
        uint64_t combinedWs = 0;
        for (const auto& p : g.processes) {
            if (ProcessMatchesPathRule(p, r.exe_path, r.name)) {
                bool isExcl = false;
                for (const auto& ex : g.cfg.excluded) {
                    if (ProcessMatchesPathRule(p, ex.exe_path, ex.name)) { isExcl = true; break; }
                }
                if (isExcl) continue; // Strict Zero-Trim Exclusion always overrides Monitored!
                combinedWs += p.working_set;
                matchedPids.push_back({ p.pid, p.name });
            }
        }
        if (matchedPids.empty()) continue;
        if (!force_now && combinedWs < limit_bytes) continue;
        int64_t ruleFreed = 0;
        int ruleOk = 0;
        if (monMask & REDUCT_WORKING_SET) {
            for (const auto& mp : matchedPids) {
                int64_t f = 0;
                if (CleanSingleProcess(mp.first, &f)) {
                    ruleFreed += f;
                    ruleOk++;
                }
            }
        }
        if (ruleOk > 0 || (monMask & ~REDUCT_WORKING_SET) != 0) {
            r.times_cleaned++;
            r.last_clean_ms = now;
            any_triggered = true;
            total_procs_cleaned += ruleOk;
            total_freed += ruleFreed;
            AppendLog(L"[Monitored Auto-Clean] Cleaned " + r.name + L" (" + std::to_wstring(matchedPids.size()) +
                      L" inst, CombinedWS=" + FormatBytes(static_cast<int64_t>(combinedWs)) +
                      L", Thresh=" + std::to_wstring(r.threshold_mb) + L" MB, Mask=0x" +
                      ([&]{ std::wostringstream s; s << std::hex << std::uppercase << monMask; return s.str(); })() +
                      L") -> trimmed " + std::to_wstring(ruleOk) + L" proc(s), freed " + FormatBytes(ruleFreed));
        }
    }
    // If additional system regions (beyond Working Set) are checked in the "Monitored Process" tab, execute them too!
    uint32_t extraRegions = monMask & ~REDUCT_WORKING_SET;
    if (any_triggered && extraRegions != 0 && !g.cleaning.load()) {
        StartAsyncClean(extraRegions, L"Monitored Process Regions", force_now);
    }
    if (any_triggered) {
        if (total_freed > 0) g.lifetime_freed_bytes += total_freed;
        if (g.active_tab == 3) {
            g.processes = EnumerateProcessesHierarchical();
            g.last_proc_enum_ms = GetTickCount64();
            PopulateMonitoredList();
        }
        if (force_now) {
            SetStatusToast(L"Monitored Clean complete: trimmed " + std::to_wstring(total_procs_cleaned) +
                           L" process(es), freed " + FormatBytes(total_freed) + L".");
        }
    } else if (force_now) {
        SetStatusToast(selectedSet.empty()
            ? L"No running monitored processes found to clean."
            : L"None of the selected monitored processes are currently running.");
    }
}

std::vector<DWORD> GetSelectedPids(HWND lv) {
    std::vector<DWORD> pids;
    int idx = -1;
    if (lv == g.listProcs) {
        if (!g.checked_pids.empty()) {
            for (size_t pi : g.visible_proc_rows) {
                if (pi < g.processes.size() && g.checked_pids.count(g.processes[pi].pid))
                    pids.push_back(g.processes[pi].pid);
            }
            if (!pids.empty()) return pids;
        }
        while ((idx = ListView_GetNextItem(lv, idx, LVNI_SELECTED)) != -1) {
            if (idx >= 0 && static_cast<size_t>(idx) < g.visible_proc_rows.size()) {
                size_t pi = g.visible_proc_rows[idx];
                if (pi < g.processes.size()) pids.push_back(g.processes[pi].pid);
            }
        }
        return pids;
    }
    while ((idx = ListView_GetNextItem(lv, idx, LVNI_SELECTED)) != -1) {
        LVITEMW lvi{}; lvi.mask = LVIF_PARAM; lvi.iItem = idx;
        if (ListView_GetItem(lv, &lvi)) pids.push_back(static_cast<DWORD>(lvi.lParam));
    }
    if (pids.empty()) {
        int cnt = ListView_GetItemCount(lv);
        for (int i = 0; i < cnt; ++i) {
            if (ListView_GetCheckState(lv, i)) {
                LVITEMW lvi{}; lvi.mask = LVIF_PARAM; lvi.iItem = i;
                if (ListView_GetItem(lv, &lvi)) pids.push_back(static_cast<DWORD>(lvi.lParam));
            }
        }
    }
    return pids;
}

void SetStatusToast(const std::wstring& msg) {
    g.status_toast = msg;
    if (g.hwnd) {
        RECT rc{}; GetClientRect(g.hwnd, &rc);
        RECT bot{ 0, rc.bottom - 26, rc.right, rc.bottom };
        InvalidateRect(g.hwnd, &bot, FALSE);
    }
}

void SelectAllListView(HWND lv, bool sel = true) {
    if (!lv) return;
    int count = ListView_GetItemCount(lv);
    if (lv == g.listProcs) {
        if (sel) {
            g.checked_pids.clear();
            for (size_t pi : g.visible_proc_rows) {
                if (pi < g.processes.size()) g.checked_pids.insert(g.processes[pi].pid);
            }
            for (int i = 0; i < count; ++i) ListView_SetItemState(lv, i, LVIS_SELECTED, LVIS_SELECTED);
            LogEvent(LogLevel::TRACE, L"PROCUI", L"Select All -> selected & checked " + std::to_wstring(g.checked_pids.size()) + L" process(es).");
            SetStatusToast(L"Selected all " + std::to_wstring(g.checked_pids.size()) + L" visible processes.");
        } else {
            size_t prevChk = g.checked_pids.size();
            g.checked_pids.clear();
            int idx = -1;
            while ((idx = ListView_GetNextItem(lv, idx, LVNI_SELECTED)) != -1) {
                ListView_SetItemState(lv, idx, 0, LVIS_SELECTED | LVIS_FOCUSED);
            }
            int foc = ListView_GetNextItem(lv, -1, LVNI_FOCUSED);
            if (foc != -1) ListView_SetItemState(lv, foc, 0, LVIS_SELECTED | LVIS_FOCUSED);
            ListView_SetItemState(lv, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
            ListView_SetSelectionMark(lv, -1);
            LogEvent(LogLevel::TRACE, L"PROCUI", L"Clear Sel -> cleared selection and " + std::to_wstring(prevChk) + L" checked PID(s).");
            SetStatusToast(L"Cleared process selection.");
        }
        if (count > 0) ListView_RedrawItems(lv, 0, count - 1);
        InvalidateRect(lv, nullptr, FALSE);
        UpdateWindow(lv);
        return;
    }
    if (lv == g.listMonitored) {
        g.populating_monitored = true;
        g.mon_checked_keys.clear();
        for (int i = 0; i < count && static_cast<size_t>(i) < g.cfg.monitored.size(); ++i) {
            if (sel) g.mon_checked_keys.insert(NormalizeProcessPathKey(g.cfg.monitored[i].exe_path, g.cfg.monitored[i].name));
            ListView_SetCheckState(lv, i, sel ? TRUE : FALSE);
            ListView_SetItemState(lv, i, sel ? LVIS_SELECTED : 0, sel ? LVIS_SELECTED : (LVIS_SELECTED | LVIS_FOCUSED));
        }
        g.mon_all_checked = sel;
        if (!sel) ListView_SetSelectionMark(lv, -1);
        g.populating_monitored = false;
        SetStatusToast(sel
            ? (L"Selected all " + std::to_wstring(count) + L" monitored process(es). Edit Threshold/Cooldown and click '+ Add / Update' to bulk-apply.")
            : L"Cleared monitored process selection.");
        if (count > 0) ListView_RedrawItems(lv, 0, count - 1);
        InvalidateRect(lv, nullptr, FALSE);
        UpdateWindow(lv);
        return;
    }
    UINT val = sel ? LVIS_SELECTED : 0;
    for (int i = 0; i < count; ++i) {
        ListView_SetCheckState(lv, i, sel ? TRUE : FALSE);
        ListView_SetItemState(lv, i, val, sel ? LVIS_SELECTED : (LVIS_SELECTED | LVIS_FOCUSED));
    }
    if (!sel) ListView_SetSelectionMark(lv, -1);
    if (count > 0) ListView_RedrawItems(lv, 0, count - 1);
    InvalidateRect(lv, nullptr, FALSE);
    UpdateWindow(lv);
}

void AddSelectedProcessesToMonitored() {
    auto pids = GetSelectedPids(g.listProcs); int added = 0, dupes = 0;
    std::unordered_set<std::wstring> existingKeys;
    for (const auto& r : g.cfg.monitored) existingKeys.insert(NormalizeProcessPathKey(r.exe_path, r.name));
    for (DWORD pid : pids) {
        for (const auto& p : g.processes) {
            if (p.pid == pid) {
                std::wstring key = NormalizeProcessPathKey(p.exe_path, p.name);
                if (!key.empty() && existingKeys.insert(key).second) {
                    std::wstring dispName = !p.name.empty() ? p.name : ExtractFileNameFromPath(p.exe_path);
                    g.cfg.monitored.push_back(MonitoredRule{ true, dispName, p.exe_path, 0, 250, 30, 0, 0 });
                    added++;
                } else {
                    dupes++;
                }
                break;
            }
        }
    }
    if (added > 0) {
        SaveAppConfig(g.cfg); PopulateMonitoredList();
        InvalidateRect(g.listProcs, nullptr, FALSE);
        std::wstring msg = L"Added " + std::to_wstring(added) + L" unique Path+Filename rule(s) to Monitored Auto-Clean";
        if (dupes > 0) msg += L" (" + std::to_wstring(dupes) + L" duplicate instance(s) skipped)";
        SetStatusToast(msg + L".");
    } else {
        SetStatusToast(pids.empty() ? L"Select or check at least one process first." : L"All selected process path(s) are already in Monitored Auto-Clean.");
    }
    LogEvent(LogLevel::TRACE, L"PROCUI", L"Send to Monitored Clean: selected=" + std::to_wstring(pids.size()) + L" added=" + std::to_wstring(added) + L" dupes=" + std::to_wstring(dupes));
}

void AddSelectedProcessesToExcluded() {
    auto pids = GetSelectedPids(g.listProcs); int added = 0, dupes = 0;
    std::wstring ts = CurrentTimestampStr();
    std::unordered_set<std::wstring> existingKeys;
    for (const auto& e : g.cfg.excluded) existingKeys.insert(NormalizeProcessPathKey(e.exe_path, e.name));
    for (DWORD pid : pids) {
        for (const auto& p : g.processes) {
            if (p.pid == pid) {
                std::wstring key = NormalizeProcessPathKey(p.exe_path, p.name);
                if (!key.empty() && existingKeys.insert(key).second) {
                    std::wstring dispName = !p.name.empty() ? p.name : ExtractFileNameFromPath(p.exe_path);
                    g.cfg.excluded.push_back(ExcludedEntry{ dispName, p.exe_path, 0, ts });
                    added++;
                } else {
                    dupes++;
                }
                break;
            }
        }
    }
    if (added > 0) {
        SaveAppConfig(g.cfg); PopulateExcludedList();
        InvalidateRect(g.listProcs, nullptr, FALSE);
        std::wstring msg = L"Added " + std::to_wstring(added) + L" unique Path+Filename rule(s) to Excluded";
        if (dupes > 0) msg += L" (" + std::to_wstring(dupes) + L" duplicate instance(s) skipped)";
        SetStatusToast(msg + L".");
    } else {
        SetStatusToast(pids.empty() ? L"Select or check at least one process first." : L"All selected process path(s) are already in Excluded.");
    }
    LogEvent(LogLevel::TRACE, L"PROCUI", L"Send to Excluded: selected=" + std::to_wstring(pids.size()) + L" added=" + std::to_wstring(added) + L" dupes=" + std::to_wstring(dupes));
}

void SwitchTab(int tab) {
    g.active_tab = tab;
    if (g.hwnd) {
        if (tab == 2) SetTimer(g.hwnd, TIMER_PERF_60FPS, 16, nullptr);
        else          KillTimer(g.hwnd, TIMER_PERF_60FPS);
        if (tab != 1 && g.hwndIpPopup && g.ip_popup_visible) {
            ShowWindow(g.hwndIpPopup, SW_HIDE);
            g.ip_popup_visible = false;
            g.ip_hover_tracking = false;
            KillTimer(g.hwnd, TIMER_IP_HOVER);
        }
    }
    auto sw = [](HWND h, bool show) { if (h) ShowWindow(h, show ? SW_SHOW : SW_HIDE); };
    for (int i = 0; i < NUM_TABS; ++i) InvalidateRect(g.btnTabs[i], nullptr, FALSE);

    for (int i = 0; i < 3; ++i)  sw(g.btnRegTabs[i], tab == 0);
    for (int i = 0; i < 10; ++i) sw(g.chkRegions[i], tab == 0);
    sw(g.chkEmptyAll, tab == 0); sw(g.btnPresetAll, tab == 0); sw(g.btnPresetBal, tab == 0);
    sw(g.btnPresetGame, tab == 0); sw(g.btnPresetPf, tab == 0); sw(g.btnPresetNone, tab == 0);
    sw(g.btnRunClean, tab == 0); sw(g.editReport, tab == 0); sw(g.btnPurgeP0, tab == 0); sw(g.btnPurgeSbAll, tab == 0);

    sw(g.editProcSearch, tab == 1); sw(g.btnProcExpand, tab == 1); sw(g.btnProcCollapse, tab == 1);
    sw(g.btnProcSelAll, tab == 1); sw(g.btnProcClear, tab == 1); sw(g.btnProcClean, tab == 1);
    sw(g.btnProcMonitor, tab == 1); sw(g.btnProcExclude, tab == 1); sw(g.btnProcRestart, tab == 1); sw(g.btnProcKill, tab == 1);
    sw(g.listProcs, tab == 1); sw(g.btnProcExport, tab == 1); sw(g.btnProcSnapDiff, tab == 1);
    if (tab == 1) PopulateProcessList();

    bool perfCpu = (tab == 2 && g.active_perf == 0);
    sw(g.btnPerfOverall, perfCpu); sw(g.btnPerfLogical, perfCpu); sw(g.chkPerfKernel, perfCpu);

    sw(g.comboMonProc, tab == 3); sw(g.editMonThresh, tab == 3); sw(g.editMonCooldown, tab == 3);
    sw(g.btnMonAdd, tab == 3); sw(g.btnMonSelAll, tab == 3); sw(g.btnMonClear, tab == 3);
    sw(g.btnMonRemove, tab == 3); sw(g.btnMonCleanNow, tab == 3); sw(g.listMonitored, tab == 3);
    if (tab == 3) {
        if (g.processes.empty()) g.processes = EnumerateProcessesHierarchical();
        PopulateMonitoredProcessDropdown();
        PopulateMonitoredList();
    }

    sw(g.btnExSelAll, tab == 4); sw(g.btnExClearSel, tab == 4); sw(g.btnExRemove, tab == 4);
    sw(g.btnExClearAll, tab == 4); sw(g.listExcluded, tab == 4);
    if (tab == 4) { if (g.processes.empty()) g.processes = EnumerateProcessesHierarchical(); PopulateExcludedList(); }

    sw(g.chkCloseTray, tab == 5); sw(g.chkMinTray, tab == 5); sw(g.chkStartMin, tab == 5);
    sw(g.chkAlwaysTop, tab == 5); sw(g.chkCleanStart, tab == 5); sw(g.chkTrayBalloon, tab == 5);
    sw(g.chkManualPopup, tab == 5); sw(g.chkConfirmClean, tab == 5); sw(g.comboTrayMetric, tab == 5);
    sw(g.comboTrayPreset, tab == 5); sw(g.editWarnPct, tab == 5); sw(g.editDangerPct, tab == 5);
    sw(g.chkAutoEnable, tab == 5); sw(g.editInterval, tab == 5); sw(g.comboScope, tab == 5);
    sw(g.chkPhysThresh, tab == 5); sw(g.editThreshold, tab == 5); sw(g.chkVirtThresh, tab == 5);
    sw(g.editVirtThresh, tab == 5); sw(g.comboRefreshRate, tab == 5); sw(g.chkFast1s, tab == 5); sw(g.chkAuthStartup, tab == 5);
    sw(g.chkSkipFullscr, tab == 5); sw(g.chkGlobalHotkey, tab == 5); sw(g.chkForceRing0Ws, tab == 5);
    if (tab != 5 && g.hotkey_recording && g.hwnd) CancelHotkeyRecording(g.hwnd, false);
    sw(g.btnRecordHotkey, tab == 5); sw(g.btnResetHotkey, tab == 5);
    sw(g.chkWorkloadProfiles, tab == 5); sw(g.chkCompGovernor, tab == 5);
    sw(g.btnOpenRoot, tab == 5); sw(g.btnSaveSettings, tab == 5);

    sw(g.comboLogLevel, tab == 6); sw(g.comboLogEntity, tab == 6); sw(g.chkLogAutoScr, tab == 6);
    sw(g.btnLogRefresh, tab == 6); sw(g.btnLogClear, tab == 6); sw(g.btnLogFolder, tab == 6); sw(g.editLogs, tab == 6);
    if (tab == 6) RefreshFilteredLogs();

    sw(g.btnLeakScan, tab == 7); sw(g.btnLeakSort, tab == 7); sw(g.btnLeakReset, tab == 7);
    sw(g.btnLeakBatchRestart, tab == 7); sw(g.btnLeakTerminate, tab == 7);
    sw(g.btnLeakRestartSvc, tab == 7); sw(g.btnLeakHandles, tab == 7); sw(g.btnLeakCloseHnd, tab == 7);
    sw(g.btnLeakTrimCache, tab == 7); sw(g.chkLeakWatchdog, tab == 7);
    sw(g.editLeakTargetGb, tab == 7); sw(g.btnLeakPlan, tab == 7);
    sw(g.btnLeakPreset75, tab == 7); sw(g.btnLeakPreset80, tab == 7); sw(g.btnLeakExecPlan, tab == 7); sw(g.btnLeakDiag, tab == 7);
    sw(g.listLeakProcs, tab == 7); sw(g.listLeakPools, tab == 7);
    if (tab == 7) {
        RefreshLeakHunterUI();
        if (g.editLeakTargetGb && GetWindowTextLengthW(g.editLeakTargetGb) == 0 && g.leak_snap.phys_total_bytes > 0) {
            double defGb = (static_cast<double>(g.leak_snap.phys_total_bytes) * 0.75) / (1024.0 * 1024.0 * 1024.0);
            wchar_t b[32] = {}; swprintf(b, 31, L"%.1f", defGb);
            SetWindowTextW(g.editLeakTargetGb, b);
        }
    }

    RedrawWindow(g.hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

inline Gdiplus::Color ToGpColor(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

void DrawRoundBox(HDC hdc, RECT rc, COLORREF fill, COLORREF border, int radius = 6, int borderW = 1) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 1 || h <= 1) return;
    Gdiplus::Graphics gfx(hdc);
    gfx.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    float r = static_cast<float>(std::min({ radius, w / 2, h / 2 }));
    float d = r * 2.0f;
    float x = static_cast<float>(rc.left), y = static_cast<float>(rc.top);
    float fw = static_cast<float>(w - 1), fh = static_cast<float>(h - 1);
    Gdiplus::GraphicsPath path;
    if (r >= 1.0f) {
        path.AddArc(x, y, d, d, 180.0f, 90.0f);
        path.AddArc(x + fw - d, y, d, d, 270.0f, 90.0f);
        path.AddArc(x + fw - d, y + fh - d, d, d, 0.0f, 90.0f);
        path.AddArc(x, y + fh - d, d, d, 90.0f, 90.0f);
        path.CloseFigure();
    } else {
        path.AddRectangle(Gdiplus::RectF(x, y, fw, fh));
    }
    Gdiplus::SolidBrush br(ToGpColor(fill));
    gfx.FillPath(&br, &path);
    if (borderW > 0) {
        Gdiplus::Pen pen(ToGpColor(border), static_cast<float>(borderW));
        gfx.DrawPath(&pen, &path);
    }
}

void DrawCheckmark(HDC hdc, int bx, int by, int sz, bool checked) {
    DrawRoundBox(hdc, RECT{ bx, by, bx + sz, by + sz }, checked ? COL_BLUE : COL_CARD, checked ? COL_BLUE_LT : COL_BORDER, 4, 1);
    if (checked) {
        HPEN hChk = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
        HGDIOBJ op = SelectObject(hdc, hChk);
        MoveToEx(hdc, bx + 3, by + sz / 2, nullptr);
        LineTo(hdc, bx + sz / 2 - 1, by + sz - 4);
        LineTo(hdc, bx + sz - 3, by + 4);
        SelectObject(hdc, op); DeleteObject(hChk);
    }
}

void HandleDrawItem(const DRAWITEMSTRUCT* dis) {
    if (!dis || dis->CtlType != ODT_BUTTON) return;
    HDC hdc = dis->hDC; RECT rc = dis->rcItem;
    int id = static_cast<int>(dis->CtlID);
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ obmp = SelectObject(mem, bmp);
    RECT lr{ 0, 0, w, h };

    bool isSettingsChk = (id >= IDC_CHK_CLOSE_TRAY && id <= IDC_CHK_CONFIRM_CLEAN) ||
                         id == IDC_CHK_AUTO_ENABLE || id == IDC_CHK_PHYS_THRESH || id == IDC_CHK_VIRT_THRESH ||
                         (id >= IDC_CHK_FAST_1S && id <= IDC_CHK_FORCE_RING0_WS) ||
                         id == IDC_CHK_WORKLOAD_PROFILES || id == IDC_CHK_COMP_GOVERNOR ||
                         id == IDC_CHK_LEAK_WATCHDOG;

    if ((id >= IDC_CHK_REG_BASE && id <= IDC_CHK_EMPTY_ALL) || id == IDC_CHK_AUTOCLEAN ||
        id == IDC_CHK_PERF_KERNEL || id == IDC_CHK_LOG_AUTOSCR || isSettingsChk) {
        COLORREF bg = (id == IDC_CHK_AUTOCLEAN || id == IDC_CHK_LOG_AUTOSCR) ? COL_ROOT : COL_PANEL;
        HBRUSH hBg = CreateSolidBrush(bg); FillRect(mem, &lr, hBg); DeleteObject(hBg);

        bool checked = false;
        std::wstring leftText, tagText, apiText; COLORREF tagCol = COL_GREEN_LT;
        if (id >= IDC_CHK_REG_BASE && id < IDC_CHK_REG_BASE + 10) {
            int idx = id - IDC_CHK_REG_BASE;
            checked = (ActiveRegionMask() & kRegions[idx].mask) != 0;
            leftText = kRegions[idx].label; tagText = kRegions[idx].tag;
            apiText  = kRegions[idx].api;   tagCol  = kRegions[idx].tag_col;
        } else if (id == IDC_CHK_EMPTY_ALL)     { checked = (ActiveRegionMask() == REDUCT_MASK_ALL); leftText = L"Empty all (Select / Execute All 10 Regions)"; tagText = L"[Master Toggle]"; apiText = L"0x3FF | Full 10-Stage Pipeline"; }
        else if (id == IDC_CHK_AUTOCLEAN)       { checked = g.cfg.auto_clean_enabled;    leftText = L"Auto-Clean"; }
        else if (id == IDC_CHK_PERF_KERNEL)     { checked = g.perf_show_kernel;          leftText = L"Show Kernel Times"; }
        else if (id == IDC_CHK_LOG_AUTOSCR)     { checked = g.log_auto_scroll;           leftText = L"Auto-Scroll"; }
        else if (id == IDC_CHK_CLOSE_TRAY)      { checked = g.cfg.close_to_tray;         leftText = L"Close to System Tray when clicking Window Close (X)"; }
        else if (id == IDC_CHK_MIN_TRAY)        { checked = g.cfg.minimize_to_tray;      leftText = L"Minimize to System Tray when minimizing window"; }
        else if (id == IDC_CHK_START_MIN)       { checked = g.cfg.start_minimized;       leftText = L"Start application minimized in System Tray"; }
        else if (id == IDC_CHK_ALWAYS_TOP)      { checked = g.cfg.always_on_top;         leftText = L"Keep window Always on Top"; }
        else if (id == IDC_CHK_CLEAN_START)     { checked = g.cfg.clean_on_startup;      leftText = L"Clean memory automatically on application startup"; }
        else if (id == IDC_CHK_TRAY_BALLOON)    { checked = g.cfg.show_tray_balloon;     leftText = L"Show desktop notification after auto / tray / hotkey clean"; }
        else if (id == IDC_CHK_MANUAL_POPUP)    { checked = g.cfg.show_manual_popup;     leftText = L"Show detailed execution popup after manual 'Clean Memory'"; }
        else if (id == IDC_CHK_CONFIRM_CLEAN)   { checked = g.cfg.ask_confirm_clean;     leftText = L"Ask for confirmation before manual memory clean"; }
        else if (id == IDC_CHK_AUTO_ENABLE)     { checked = g.cfg.auto_clean_enabled;    leftText = L"Enable Periodic Interval Auto-Clean Timer"; }
        else if (id == IDC_CHK_PHYS_THRESH)     { checked = g.cfg.phys_threshold_enabled;leftText = L"Enable Physical RAM Threshold Auto-Clean (When RAM > X%)"; }
        else if (id == IDC_CHK_VIRT_THRESH)     { checked = g.cfg.virt_threshold_enabled;leftText = L"Enable Virtual RAM (Pagefile) Threshold Auto-Clean (> X%)"; }
        else if (id == IDC_CHK_FAST_1S)         { checked = g.cfg.fast_1s_mode;          leftText = L"Fast Sub-Second Mode (Run Registry/VolFlush/Modified/Combine in background; uncheck for Deep Parallel)"; }
        else if (id == IDC_CHK_AUTH_STARTUP)    { checked = g.cfg.absolute_authority_on; leftText = L"Auto-activate Absolute Authority (SYSTEM + TrustedInstaller)"; }
        else if (id == IDC_CHK_SKIP_FULLSCR)    { checked = g.cfg.skip_fullscreen_game;  leftText = L"Skip Auto-Clean when a fullscreen game or D3D app is active"; }
        else if (id == IDC_CHK_GLOBAL_HOTKEY)   { checked = g.cfg.global_hotkey_enabled; leftText = L"Global Hotkey (" + FormatHotkeyLabel(g.cfg.global_hotkey_mods, g.cfg.global_hotkey_vk) + L"):"; }
        else if (id == IDC_CHK_FORCE_RING0_WS)  { checked = g.cfg.force_ring0_ws;        leftText = L"Deep Ring-0 EmptyWorkingSets + Re-Warm Shield (Protects Excluded Apps)"; }
        else if (id == IDC_CHK_WORKLOAD_PROFILES){ checked = g.cfg.workload_profiles_enabled; leftText = L"Intelligent Game/Workload Profiles (Auto-pause periodic clean mid-game)"; }
        else if (id == IDC_CHK_COMP_GOVERNOR)   { checked = g.cfg.comp_governor_enabled; leftText = L"MemCompression Auto-Governor (Trim only if WS > " + std::to_wstring(g.cfg.comp_governor_ws_mb) + L" MB or ratio >= " + std::to_wstring(g.cfg.comp_governor_ratio_pct) + L"%)"; }
        else if (id == IDC_CHK_LEAK_WATCHDOG)   { checked = g.cfg.leak_watchdog_enabled; leftText = L"Watchdog (>" + std::to_wstring(g.cfg.leak_handle_threshold) + L" Hnd)"; }

        DrawCheckmark(mem, 2, (h - 15) / 2, 15, checked);
        SetBkMode(mem, TRANSPARENT);
        HGDIOBJ of = SelectObject(mem, isSettingsChk ? g.hFontSmall : g.hFontNorm);
        SetTextColor(mem, COL_TEXT);
        bool isRegionRow = (id >= IDC_CHK_REG_BASE && id < IDC_CHK_REG_BASE + 10);
        if (isRegionRow) {
            int ridx = id - IDC_CHK_REG_BASE;
            int barW = 166;
            int apiW = 196;
            int barR = w - apiW - 8;
            int barL = barR - barW;
            RECT rLeft{ 23, 0, std::max(140, barL - 6), h };
            DrawTextW(mem, leftText.c_str(), -1, &rLeft, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

            RECT rBar{ barL, 3, barR, h - 3 };
            DrawRoundBox(mem, rBar, RGB(18, 24, 36), COL_BORDER, 4, 1);

            double fillRatio = 0.0;
            COLORREF fillCol = tagCol;
            std::wstring barTxt;
            bool inActiveClean = g.clean_ui_active && ((g.active_clean_mask & kRegions[ridx].mask) != 0);

            if (inActiveClean) {
                int rstate = g.reg_clean_state[ridx];
                double estSec = std::max(0.1, g.reg_ema_ms[ridx] / 1000.0);
                if (rstate == 2) {
                    fillRatio = 1.0;
                    fillCol = COL_GREEN;
                    barTxt = L"0.0s  Cleaned";
                } else if (rstate == 1) {
                    ULONGLONG now = GetTickCount64();
                    double elSec = (g.reg_start_ms[ridx] > 0 && now >= g.reg_start_ms[ridx])
                                   ? (static_cast<double>(now - g.reg_start_ms[ridx]) / 1000.0) : 0.0;
                    wchar_t cbuf[32] = {};
                    if (elSec < estSec) {
                        double remSec = std::max(0.1, estSec - elSec);
                        fillRatio = std::clamp(remSec / estSec, 0.08, 1.0);
                        swprintf(cbuf, 31, L"%.1fs left", remSec);
                    } else {
                        fillRatio = 0.25 + 0.55 * (0.5 + 0.5 * std::sin(elSec * 4.0));
                        swprintf(cbuf, 31, L"%.1fs...", elSec);
                    }
                    fillCol = COL_AMBER;
                    barTxt = cbuf;
                } else {
                    fillRatio = 0.15;
                    fillCol = RGB(45, 78, 128);
                    wchar_t cbuf[32] = {};
                    swprintf(cbuf, 31, L"~%.1fs queued", estSec);
                    barTxt = cbuf;
                }
            } else {
                double denom = (g.stats.phys_total > 0) ? static_cast<double>(g.stats.phys_total) : 1.0;
                uint64_t valBytes = 0;
                switch (ridx) {
                case 0: valBytes = g.stats.comp_compressed > 0 ? g.stats.comp_compressed : g.stats.comp_ws_bytes; break;
                case 1: valBytes = g.stats.cache_bytes; break;
                case 2: valBytes = g.stats.kernel_paged; break;
                case 3: {
                    uint64_t sub = g.stats.modified_bytes + g.stats.cache_bytes + g.stats.comp_compressed;
                    valBytes = (g.stats.phys_used > sub) ? (g.stats.phys_used - sub) : 0;
                    break;
                }
                case 4: valBytes = g.stats.modified_bytes; break;
                case 5: valBytes = g.stats.standby_bytes; break;
                case 6: valBytes = g.stats.standby_prio[0]; break;
                case 7:
                    valBytes = g.stats.page_used;
                    denom = (g.stats.page_total > 0) ? static_cast<double>(g.stats.page_total) : denom;
                    break;
                case 8: valBytes = g.stats.modified_bytes; break;
                case 9: valBytes = g.stats.phys_used; break;
                }
                fillRatio = std::clamp(static_cast<double>(valBytes) / denom, 0.0, 1.0);
                barTxt = FormatBytes(static_cast<int64_t>(valBytes)) + L" (" + FormatPercent(fillRatio * 100.0, 0) + L")";
            }

            int fw = static_cast<int>(std::round(static_cast<double>(barW - 2) * fillRatio));
            if (fw >= 3) {
                RECT rFill{ rBar.left + 1, rBar.top + 1, rBar.left + 1 + fw, rBar.bottom - 1 };
                DrawRoundBox(mem, rFill, fillCol, fillCol, 3, 0);
            }
            SelectObject(mem, g.hFontSmall);
            SetTextColor(mem, RGB(248, 250, 252));
            DrawTextW(mem, barTxt.c_str(), -1, &rBar, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            SelectObject(mem, g.hFontMono); SetTextColor(mem, COL_MUTED);
            RECT rApi{ barR + 6, 0, w - 4, h };
            DrawTextW(mem, apiText.c_str(), -1, &rApi, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        } else {
            RECT rLeft{ 23, 0, tagText.empty() ? (w - 4) : (w - 315), h };
            DrawTextW(mem, leftText.c_str(), -1, &rLeft, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            if (!tagText.empty()) {
                SelectObject(mem, g.hFontSmall); SetTextColor(mem, tagCol);
                RECT rTag{ w - 312, 0, w - 210, h };
                DrawTextW(mem, tagText.c_str(), -1, &rTag, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(mem, g.hFontMono); SetTextColor(mem, COL_MUTED);
                RECT rApi{ w - 206, 0, w - 4, h };
                DrawTextW(mem, apiText.c_str(), -1, &rApi, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            }
        }
        SelectObject(mem, of);
    } else {
        bool inPanel = (id == IDC_BTN_MON_ADD || id == IDC_BTN_OPEN_ROOT || id == IDC_BTN_SAVE_SETTINGS ||
                        id == IDC_BTN_PERF_OVERALL || id == IDC_BTN_PERF_LOGICAL ||
                        id == IDC_BTN_PRESET_ALL || id == IDC_BTN_PRESET_BAL || id == IDC_BTN_PRESET_GAME ||
                        id == IDC_BTN_PRESET_PF || id == IDC_BTN_PRESET_NONE || id == IDC_BTN_RUN_CLEAN ||
                        id == IDC_BTN_MON_SELALL || id == IDC_BTN_MON_CLEAR || id == IDC_BTN_MON_REMOVE || id == IDC_BTN_MON_CLEAN_NOW ||
                        id == IDC_BTN_PURGE_P0 || id == IDC_BTN_PURGE_SBALL ||
                        id == IDC_BTN_REGTAB_ALL || id == IDC_BTN_REGTAB_MON || id == IDC_BTN_REGTAB_AUTO ||
                        id == IDC_BTN_RECORD_HOTKEY || id == IDC_BTN_RESET_HOTKEY ||
                        id == IDC_BTN_LEAK_PLAN || id == IDC_BTN_LEAK_PRESET_75 || id == IDC_BTN_LEAK_PRESET_80 || id == IDC_BTN_LEAK_EXEC_PLAN);
        HBRUSH hBg = CreateSolidBrush(inPanel ? COL_PANEL : COL_ROOT);
        FillRect(mem, &lr, hBg); DeleteObject(hBg);

        COLORREF fill = COL_BTN, border = COL_BORDER, fg = COL_TEXT;
        if (id >= IDC_TAB_BASE && id < IDC_TAB_BASE + NUM_TABS) {
            bool active = (id - IDC_TAB_BASE) == g.active_tab;
            fill = active ? COL_BLUE : COL_CARD; border = active ? COL_BLUE_LT : COL_BORDER; fg = active ? RGB(255,255,255) : COL_MUTED;
        } else if (id >= IDC_BTN_REGTAB_ALL && id <= IDC_BTN_REGTAB_AUTO) {
            int rtab = id - IDC_BTN_REGTAB_ALL;
            bool active = (rtab == g.active_region_tab);
            if (rtab == 0)      { fill = active ? COL_BLUE  : COL_CARD; border = active ? COL_BLUE_LT  : COL_BORDER; }
            else if (rtab == 1) { fill = active ? RGB(150, 96, 16) : COL_CARD; border = active ? COL_AMBER : COL_BORDER; }
            else                { fill = active ? RGB(20, 110, 62) : COL_CARD; border = active ? COL_GREEN_LT : COL_BORDER; }
            fg = active ? RGB(255,255,255) : COL_MUTED;
        } else if (id == IDC_BTN_PERF_OVERALL) {
            bool active = !g.perf_logical_grid;
            fill = active ? COL_BLUE : COL_BTN; border = active ? COL_BLUE_LT : COL_BORDER; fg = RGB(255,255,255);
        } else if (id == IDC_BTN_PERF_LOGICAL) {
            bool active = g.perf_logical_grid;
            fill = active ? COL_BLUE : COL_BTN; border = active ? COL_BLUE_LT : COL_BORDER; fg = RGB(255,255,255);
        } else if (id == IDC_BTN_RECORD_HOTKEY) {
            if (g.hotkey_recording) { fill = RGB(180, 68, 16); border = RGB(251, 191, 36); fg = RGB(255,255,255); }
            else { fill = pressed ? RGB(24, 86, 185) : RGB(30, 58, 110); border = COL_BLUE_LT; fg = RGB(255,255,255); }
        } else if (id == IDC_BTN_QUICK_CLEAN || id == IDC_BTN_RUN_CLEAN || id == IDC_BTN_SAVE_SETTINGS || id == IDC_BTN_LEAK_EXEC_PLAN) {
            fill = disabled ? COL_BTN : (pressed ? RGB(26, 107, 42) : COL_GREEN); border = disabled ? COL_BORDER : COL_GREEN_LT; fg = RGB(255,255,255);
        } else if (id == IDC_BTN_PROC_KILL || id == IDC_BTN_EX_CLEARALL || id == IDC_BTN_LEAK_TERMINATE) {
            fill = pressed ? RGB(165, 34, 34) : COL_RED; border = COL_RED_LT; fg = RGB(255,255,255);
        } else if (id == IDC_BTN_PROC_RESTART || id == IDC_BTN_LEAK_BATCH_RESTART) {
            fill = pressed ? RGB(12, 74, 96) : RGB(18, 102, 130); border = COL_CYAN; fg = RGB(255,255,255);
        } else if (id == IDC_BTN_PROC_CLEAN || id == IDC_BTN_MON_ADD || id == IDC_BTN_EX_REMOVE || id == IDC_BTN_LEAK_PLAN) {
            fill = pressed ? RGB(24, 86, 185) : COL_BLUE; border = COL_BLUE_LT; fg = RGB(255,255,255);
        } else if (id == IDC_BTN_MON_REMOVE) {
            fill = pressed ? RGB(150, 105, 20) : COL_AMBER; border = RGB(245, 185, 66); fg = RGB(255,255,255);
        } else if (pressed) fill = COL_BTN_HOV;

        DrawRoundBox(mem, lr, fill, border, 6, 1);
        wchar_t caption[160] = {}; GetWindowTextW(dis->hwndItem, caption, 159);
        SetBkMode(mem, TRANSPARENT);
        HGDIOBJ of = SelectObject(mem, (id == IDC_BTN_QUICK_CLEAN || id == IDC_BTN_RUN_CLEAN || (id >= IDC_TAB_BASE && id < IDC_TAB_BASE + NUM_TABS) || (id >= IDC_BTN_REGTAB_ALL && id <= IDC_BTN_REGTAB_AUTO)) ? g.hFontBold : g.hFontNorm);
        SetTextColor(mem, fg);
        bool isMonBtn     = (id == IDC_TAB_BASE + 3 || id == IDC_BTN_PROC_MONITOR || id == IDC_BTN_MON_CLEAN_NOW);
        bool isExclBtn    = (id == IDC_TAB_BASE + 4 || id == IDC_BTN_PROC_EXCLUDE);
        bool isRestartBtn = (id == IDC_BTN_PROC_RESTART);
        if (isMonBtn || isExclBtn || isRestartBtn) {
            constexpr int icoSz = 14;
            constexpr int gap = 5;
            SIZE tsz{};
            GetTextExtentPoint32W(mem, caption, static_cast<int>(wcslen(caption)), &tsz);
            int totalW = icoSz + gap + tsz.cx;
            int startX = std::max(6, (w - totalW) / 2);
            int icoY   = (h - icoSz) / 2;
            if (isExclBtn)         DrawExcludedBadgeIcon(mem, startX, icoY, icoSz);
            else if (isRestartBtn) DrawRestartBadgeIcon(mem, startX, icoY, icoSz);
            else                   DrawMonitoredBadgeIcon(mem, startX, icoY, icoSz);
            RECT tr{ startX + icoSz + gap, 0, w - 4, h };
            DrawTextW(mem, caption, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        } else {
            DrawTextW(mem, caption, -1, &lr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        SelectObject(mem, of);
    }

    BitBlt(hdc, rc.left, rc.top, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, obmp); DeleteObject(bmp); DeleteDC(mem);
}

void DrawAuthoritySliderCard(HDC hdc, RECT client) {
    int panelH = 42;
    int rightEdge = client.right - 344;
    int minLeft   = (client.right < 1180) ? 392 : 454;
    int panelW    = std::min(364, std::max(220, rightEdge - minLeft));
    int leftEdge  = std::max(minLeft, rightEdge - panelW);
    g.rcAuthCard = RECT{ leftEdge, 6, leftEdge + panelW, 6 + panelH };

    int stage = g.auth.permission_stage; // 0=Standard User, 1=Administrator, 2=TI
    COLORREF cardBg = (stage == 2) ? RGB(44, 15, 22) : ((stage == 1) ? RGB(12, 38, 24) : COL_CARD);
    COLORREF cardBr = (stage == 2) ? COL_RED         : ((stage == 1) ? COL_GREEN       : COL_BLUE);
    COLORREF accent = (stage == 2) ? COL_RED_LT      : ((stage == 1) ? COL_GREEN_LT    : COL_BLUE_LT);
    DrawRoundBox(hdc, g.rcAuthCard, cardBg, cardBr, 8, (stage >= 1) ? 2 : 1);

    Gdiplus::Graphics gfx(hdc);
    gfx.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);

    float ix = static_cast<float>(g.rcAuthCard.left + 10);
    float iy = static_cast<float>(g.rcAuthCard.top + 11);
    float isz = 20.0f;
    if (stage == 0) {
        Gdiplus::SolidBrush ub(Gdiplus::Color(255, 147, 197, 253));
        gfx.FillEllipse(&ub, ix + 5.5f, iy + 1.5f, 9.0f, 9.0f);
        gfx.FillPie(&ub, ix + 2.0f, iy + 11.0f, 16.0f, 12.0f, 180.0f, 180.0f);
    } else if (stage == 1) {
        Gdiplus::PointF shFull[6] = {
            { ix + isz * 0.5f, iy + 1.0f }, { ix + isz - 2.0f, iy + 4.5f },
            { ix + isz - 3.0f, iy + isz * 0.62f }, { ix + isz * 0.5f, iy + isz - 1.0f },
            { ix + 3.0f, iy + isz * 0.62f }, { ix + 2.0f, iy + 4.5f }
        };
        Gdiplus::SolidBrush sb(Gdiplus::Color(235, 34, 197, 94));
        Gdiplus::Pen sp(Gdiplus::Color(255, 134, 239, 172), 1.3f);
        gfx.FillPolygon(&sb, shFull, 6);
        gfx.DrawPolygon(&sp, shFull, 6);
    } else {
        Gdiplus::PointF shFull[6] = {
            { ix + isz * 0.5f, iy + 1.0f }, { ix + isz - 2.0f, iy + 4.5f },
            { ix + isz - 3.0f, iy + isz * 0.62f }, { ix + isz * 0.5f, iy + isz - 1.0f },
            { ix + 3.0f, iy + isz * 0.62f }, { ix + 2.0f, iy + 4.5f }
        };
        Gdiplus::SolidBrush sb(Gdiplus::Color(240, 220, 38, 38));
        Gdiplus::Pen sp(Gdiplus::Color(255, 252, 165, 165), 1.4f);
        gfx.FillPolygon(&sb, shFull, 6);
        gfx.DrawPolygon(&sp, shFull, 6);
        Gdiplus::SolidBrush star(Gdiplus::Color(255, 254, 240, 138));
        gfx.FillEllipse(&star, ix + 7.2f, iy + 7.2f, 5.6f, 5.6f);
    }

    float tx0 = static_cast<float>(g.rcAuthCard.left + 46);
    float tx1 = static_cast<float>(g.rcAuthCard.right - 24);
    float ty  = static_cast<float>(g.rcAuthCard.top + 14);
    float tw  = std::max(120.0f, tx1 - tx0);
    float midX = tx0 + tw * 0.5f;

    Gdiplus::Pen baseTrack(Gdiplus::Color(255, 55, 65, 81), 4.0f);
    baseTrack.SetStartCap(Gdiplus::LineCapRound); baseTrack.SetEndCap(Gdiplus::LineCapRound);
    gfx.DrawLine(&baseTrack, tx0, ty, tx1, ty);

    float thumbX = tx0 + tw * std::clamp(g.auth_anim_pos, 0.0f, 1.0f);
    Gdiplus::Color actCol = (stage == 2) ? Gdiplus::Color(255, 239, 68, 68)
                          : ((stage == 1) ? Gdiplus::Color(255, 34, 197, 94) : Gdiplus::Color(255, 96, 165, 250));
    if (thumbX > tx0 + 1.0f) {
        Gdiplus::Pen actTrack(actCol, 4.0f);
        actTrack.SetStartCap(Gdiplus::LineCapRound); actTrack.SetEndCap(Gdiplus::LineCapRound);
        gfx.DrawLine(&actTrack, tx0, ty, thumbX, ty);
    }

    float nodesX[3] = { tx0, midX, tx1 };
    for (int i = 0; i < 3; ++i) {
        bool passed = (i <= stage);
        Gdiplus::SolidBrush nb(passed ? actCol : Gdiplus::Color(255, 75, 85, 99));
        gfx.FillEllipse(&nb, nodesX[i] - 4.0f, ty - 4.0f, 8.0f, 8.0f);
    }

    Gdiplus::SolidBrush glowBr(Gdiplus::Color(70, actCol.GetR(), actCol.GetG(), actCol.GetB()));
    gfx.FillEllipse(&glowBr, thumbX - 10.0f, ty - 10.0f, 20.0f, 20.0f);
    Gdiplus::SolidBrush knobBr(Gdiplus::Color(255, 255, 255, 255));
    Gdiplus::Pen knobPen(actCol, 2.0f);
    gfx.FillEllipse(&knobBr, thumbX - 6.5f, ty - 6.5f, 13.0f, 13.0f);
    gfx.DrawEllipse(&knobPen, thumbX - 6.5f, ty - 6.5f, 13.0f, 13.0f);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ of = SelectObject(hdc, g.hFontSmall);
    RECT rL0{ g.rcAuthCard.left + 32, g.rcAuthCard.top + 25, static_cast<int>(tx0 + tw * 0.30f), g.rcAuthCard.bottom - 2 };
    RECT rL1{ static_cast<int>(midX - 54), g.rcAuthCard.top + 25, static_cast<int>(midX + 54), g.rcAuthCard.bottom - 2 };
    RECT rL2{ static_cast<int>(tx1 - 24), g.rcAuthCard.top + 25, g.rcAuthCard.right - 4, g.rcAuthCard.bottom - 2 };
    SetTextColor(hdc, (stage == 0) ? accent : COL_MUTED);
    DrawTextW(hdc, L"Standard User", -1, &rL0, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(hdc, (stage == 1) ? accent : COL_MUTED);
    DrawTextW(hdc, L"Administrator", -1, &rL1, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(hdc, (stage == 2) ? accent : COL_MUTED);
    DrawTextW(hdc, L"TI", -1, &rL2, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, of);
}

void DrawIpGlowBox(HDC hdc) {
    if (g.rcIpBox.right <= g.rcIpBox.left) return;
    bool on = g.cfg.restart_inherit_privs;
    Gdiplus::Graphics gfx(hdc);
    gfx.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);

    if (on) {
        for (int pad = 5; pad >= 1; --pad) {
            BYTE a = static_cast<BYTE>(22 + (5 - pad) * 18);
            Gdiplus::Pen gp(Gdiplus::Color(a, 251, 191, 36), 2.0f);
            Gdiplus::RectF gr(
                static_cast<float>(g.rcIpBox.left - pad),
                static_cast<float>(g.rcIpBox.top - pad),
                static_cast<float>((g.rcIpBox.right - g.rcIpBox.left) + pad * 2),
                static_cast<float>((g.rcIpBox.bottom - g.rcIpBox.top) + pad * 2)
            );
            gfx.DrawRectangle(&gp, gr);
        }
        DrawRoundBox(hdc, g.rcIpBox, RGB(78, 48, 8), RGB(251, 191, 36), 6, 2);
    } else {
        DrawRoundBox(hdc, g.rcIpBox, COL_CARD, COL_BORDER, 6, 1);
    }

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ of = SelectObject(hdc, g.hFontBold);
    SetTextColor(hdc, on ? RGB(254, 240, 138) : COL_MUTED);
    DrawTextW(hdc, L"IP", -1, &g.rcIpBox, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, of);
}

LRESULT CALLBACK IpPopupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ ob = SelectObject(mem, bmp);

        bool on = g.cfg.restart_inherit_privs;
        DrawRoundBox(mem, rc, RGB(18, 24, 34), on ? RGB(251, 191, 36) : COL_BLUE_LT, 8, 2);
        SetBkMode(mem, TRANSPARENT);

        HGDIOBJ of = SelectObject(mem, g.hFontBold);
        SetTextColor(mem, on ? RGB(254, 240, 138) : COL_BLUE_LT);
        RECT rTitle{ 12, 8, rc.right - 92, 26 };
        DrawTextW(mem, L"IP - Inherit Privileges", -1, &rTitle, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        RECT rBadge{ rc.right - 84, 8, rc.right - 10, 26 };
        DrawRoundBox(mem, rBadge, on ? RGB(78, 48, 8) : COL_CARD, on ? RGB(251, 191, 36) : COL_BORDER, 5, 1);
        SelectObject(mem, g.hFontSmall);
        SetTextColor(mem, on ? RGB(254, 240, 138) : COL_MUTED);
        DrawTextW(mem, on ? L"ENABLED" : L"DISABLED", -1, &rBadge, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SetTextColor(mem, COL_TEXT);
        RECT rBody{ 12, 32, rc.right - 12, rc.bottom - 10 };
        const wchar_t* desc =
            L"Controls whether 'Restart Process' inherits System Memory Manager's active permission stage (Standard User / Administrator / TI).\n"
            L"• OFF (Default): Safely relaunches apps as Standard User.\n"
            L"• ON (Glowing): Relaunched apps inherit current privileges.";
        DrawTextW(mem, desc, -1, &rBody, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(mem, of);

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void DrawMonitoredSliderCard(HDC hdc, RECT rCard) {
    int cardW = rCard.right - rCard.left;
    int minLeft = (cardW < 1192) ? (rCard.left + 686) : (rCard.left + 856);
    int panelW = std::min(342, std::max(240, static_cast<int>(rCard.right - 10 - minLeft)));
    int panelH = 52;
    int leftEdge = std::max(minLeft, static_cast<int>(rCard.right - panelW - 10));
    int topEdge = rCard.top + 30;
    g.rcMonSliderCard = RECT{ leftEdge, topEdge, leftEdge + panelW, topEdge + panelH };

    bool on = g.cfg.monitored_clean_enabled;
    DrawRoundBox(hdc, g.rcMonSliderCard, on ? RGB(12, 42, 30) : COL_CARD, on ? COL_GREEN : COL_BORDER, 8, on ? 2 : 1);

    // Custom vector icon badge on the left
    int icoSz = 22;
    int icoX  = g.rcMonSliderCard.left + 10;
    int icoY  = g.rcMonSliderCard.top + (panelH - icoSz) / 2;
    DrawMonitoredBadgeIcon(hdc, icoX, icoY, icoSz);

    // Animated toggle switch track + knob on the right
    int sw = 50, sh = 24;
    int sx = g.rcMonSliderCard.right - sw - 12;
    int sy = g.rcMonSliderCard.top + (panelH - sh) / 2;
    DrawRoundBox(hdc, RECT{ sx, sy, sx + sw, sy + sh }, on ? COL_GREEN : COL_BTN_HOV, on ? COL_GREEN_LT : COL_MUTED, sh, 1);

    int knobD = sh - 6;
    int kx = sx + 3 + static_cast<int>(std::round((sw - knobD - 6) * g.mon_anim_pos));
    int ky = sy + 3;
    HBRUSH hKnob = CreateSolidBrush(on ? RGB(255, 255, 255) : RGB(205, 214, 226));
    HPEN   hKnPn = CreatePen(PS_SOLID, 1, on ? RGB(255, 255, 255) : RGB(205, 214, 226));
    HGDIOBJ ob = SelectObject(hdc, hKnob); HGDIOBJ op = SelectObject(hdc, hKnPn);
    Ellipse(hdc, kx, ky, kx + knobD, ky + knobD);
    SelectObject(hdc, ob); SelectObject(hdc, op);
    DeleteObject(hKnob); DeleteObject(hKnPn);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ of = SelectObject(hdc, g.hFontBold);
    SetTextColor(hdc, on ? COL_GREEN_LT : COL_TEXT);
    RECT rTop{ icoX + icoSz + 10, g.rcMonSliderCard.top + 8, sx - 8, g.rcMonSliderCard.top + 26 };
    DrawTextW(hdc, on ? L"MONITORED RAM CLEAN: ON" : L"MONITORED RAM CLEAN: OFF", -1, &rTop, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(hdc, g.hFontSmall);
    SetTextColor(hdc, on ? COL_TEAL : COL_MUTED);
    RECT rSub{ icoX + icoSz + 10, g.rcMonSliderCard.top + 26, sx - 8, g.rcMonSliderCard.bottom - 6 };
    DrawTextW(hdc, on ? L"Auto-cleaning active for all listed rules" : L"Slide to enable automatic RAM cleaning", -1, &rSub, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(hdc, of);
}

void DrawTopMetricCard(HDC hdc, RECT rc, const std::wstring& leftTitle, COLORREF leftCol,
                       const std::wstring& rightTitle, COLORREF rightCol, double pct, COLORREF barCol) {
    DrawRoundBox(hdc, rc, COL_PANEL, COL_BORDER, 8, 1);
    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ of = SelectObject(hdc, g.hFontBold); SetTextColor(hdc, leftCol);
    RECT rL{ rc.left + 10, rc.top + 5, rc.right - 14, rc.top + 23 };
    DrawTextW(hdc, leftTitle.c_str(), -1, &rL, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, rightCol);
    RECT rR{ rc.left + 10, rc.top + 5, rc.right - 14, rc.top + 23 };
    DrawTextW(hdc, rightTitle.c_str(), -1, &rR, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP);

    RECT barBg{ rc.left + 10, rc.top + 26, rc.right - 10, rc.bottom - 8 };
    DrawRoundBox(hdc, barBg, COL_CARD, COL_BORDER, 6, 1);
    double clamped = std::clamp(pct, 0.0, 100.0);
    int w = static_cast<int>((barBg.right - barBg.left - 2) * (clamped / 100.0));
    if (w > 4) DrawRoundBox(hdc, RECT{ barBg.left + 1, barBg.top + 1, barBg.left + 1 + w, barBg.bottom - 1 }, barCol, barCol, 5, 1);

    SelectObject(hdc, g.hFontBold); SetTextColor(hdc, COL_TEXT);
    std::wstring pctStr = FormatPercent(clamped, 0);
    DrawTextW(hdc, pctStr.c_str(), -1, &barBg, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, of);
}

double GetPerfFlowPhase() {
    if (g.perf_last_sample_ms == 0) return 0.0;
    ULONGLONG now = GetTickCount64();
    double dt = (now >= g.perf_last_sample_ms) ? static_cast<double>(now - g.perf_last_sample_ms) : 0.0;
    double interval = static_cast<double>(std::clamp(g.cfg.refresh_interval_ms, 100, 10000));
    return std::clamp(dt / interval, 0.0, 1.0);
}

void DrawFilledSeries(HDC hdc, RECT plot, const std::deque<double>& ser, COLORREF col, BYTE fillAlpha = 68, double maxVal = 100.0, bool dashed = false) {
    if (ser.size() < 2) return;
    float pw = static_cast<float>(plot.right - plot.left - 4);
    float ph = static_cast<float>(plot.bottom - plot.top - 4);
    if (pw <= 4.0f || ph <= 4.0f) return;
    if (maxVal <= 0.0) maxVal = 100.0;

    Gdiplus::Graphics gfx(hdc);
    gfx.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    float x0 = static_cast<float>(plot.left + 2);
    float y0 = static_cast<float>(plot.top + 2);
    gfx.SetClip(Gdiplus::RectF(x0, y0, pw, ph));

    // C0-continuous 60 FPS sub-tick scroll (GlassWire flowing-wave technique):
    double phase = GetPerfFlowPhase();
    constexpr float kVisibleIntervals = 58.0f;
    float stepX = pw / kVisibleIntervals;
    size_t n = ser.size();

    auto valToY = [&](double v) -> float {
        float ratio = static_cast<float>(std::clamp(v / maxVal, 0.0, 1.0));
        return y0 + ph - ph * ratio;
    };

    std::vector<Gdiplus::PointF> pts;
    pts.reserve(n + 2);
    for (size_t i = 0; i + 1 < n; ++i) {
        float distFromRight = static_cast<float>((n - 2) - i) + static_cast<float>(phase);
        float x = x0 + pw - distFromRight * stepX;
        pts.push_back(Gdiplus::PointF(x, valToY(ser[i])));
    }
    double tipVal = ser[n - 2] + (ser[n - 1] - ser[n - 2]) * phase;
    pts.push_back(Gdiplus::PointF(x0 + pw, valToY(tipVal)));
    if (pts.size() < 2) return;

    constexpr float kTension = 0.30f;
    if (fillAlpha > 0) {
        Gdiplus::GraphicsPath fillPath;
        fillPath.AddCurve(pts.data(), static_cast<INT>(pts.size()), kTension);
        fillPath.AddLine(pts.back().X, pts.back().Y, pts.back().X, y0 + ph);
        fillPath.AddLine(pts.back().X, y0 + ph, pts.front().X, y0 + ph);
        fillPath.CloseFigure();
        Gdiplus::LinearGradientBrush grad(
            Gdiplus::PointF(x0, y0), Gdiplus::PointF(x0, y0 + ph),
            ToGpColor(col, static_cast<BYTE>(std::min<int>(255, fillAlpha + 22))), ToGpColor(col, 6));
        gfx.FillPath(&grad, &fillPath);
    }

    if (!dashed && pw > 90.0f) {
        Gdiplus::Pen glowPen(ToGpColor(col, 48), 5.0f);
        glowPen.SetLineJoin(Gdiplus::LineJoinRound);
        gfx.DrawCurve(&glowPen, pts.data(), static_cast<INT>(pts.size()), kTension);
    }
    Gdiplus::Pen corePen(ToGpColor(col, 248), pw > 90.0f ? 2.0f : 1.4f);
    corePen.SetLineJoin(Gdiplus::LineJoinRound);
    if (dashed) corePen.SetDashStyle(Gdiplus::DashStyleDash);
    gfx.DrawCurve(&corePen, pts.data(), static_cast<INT>(pts.size()), kTension);

    if (!dashed && pw > 140.0f) {
        const auto& tip = pts.back();
        Gdiplus::SolidBrush halo(ToGpColor(col, 72));
        Gdiplus::SolidBrush dot(ToGpColor(col, 255));
        gfx.FillEllipse(&halo, tip.X - 5.0f, tip.Y - 5.0f, 10.0f, 10.0f);
        gfx.FillEllipse(&dot,  tip.X - 2.5f, tip.Y - 2.5f, 5.0f,  5.0f);
    }
}

double ComputeNiceRateScale(const std::deque<double>& s1, const std::deque<double>& s2) {
    double peak = 0.0;
    for (double v : s1) if (v > peak) peak = v;
    for (double v : s2) if (v > peak) peak = v;
    static const double kSteps[] = {
        10.0 * 1024.0, 50.0 * 1024.0, 100.0 * 1024.0, 500.0 * 1024.0,
        1.0 * 1024.0 * 1024.0, 5.0 * 1024.0 * 1024.0, 10.0 * 1024.0 * 1024.0,
        50.0 * 1024.0 * 1024.0, 100.0 * 1024.0 * 1024.0, 500.0 * 1024.0 * 1024.0,
        1024.0 * 1024.0 * 1024.0
    };
    double target = peak * 1.25;
    for (double st : kSteps) if (target <= st) return st;
    return target;
}

void DrawTab0LiveMemoryLists(HDC hdc, RECT box) {
    DrawRoundBox(hdc, box, COL_PANEL, COL_BORDER, 8, 1);
    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ of = SelectObject(hdc, g.hFontBold); SetTextColor(hdc, COL_BLUE_LT);
    RECT rHdr{ box.left + 12, box.top + 8, box.right - 12, box.top + 28 };
    DrawTextW(hdc, L"Live Memory Lists, System Cache + Virtual RAM (pagefile.sys)", -1, &rHdr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_MUTED);
    int y = box.top + 32;
    RECT rCol1{ box.left + 12, y, box.left + 244, y + 18 };
    RECT rCol2{ box.left + 244, y, box.left + 334, y + 18 };
    RECT rCol3{ box.left + 338, y, box.right - 12, y + 18 };
    DrawTextW(hdc, L"Memory List / Virtual RAM Region", -1, &rCol1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Current Size", -1, &rCol2, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Repurposed / Peak", -1, &rCol3, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);

    struct MemRow { std::wstring name; COLORREF col; std::wstring cur; std::wstring extra; };
    std::vector<MemRow> rows = {
        { L"Zeroed Page List",                 COL_TEXT,    FormatBytes(static_cast<int64_t>(g.stats.zero_bytes)),         L"" },
        { L"Free Page List",                   COL_BLUE_LT, FormatBytes(static_cast<int64_t>(g.stats.free_bytes)),         L"" },
        { L"Modified Page List",               COL_TEXT,    FormatBytes(static_cast<int64_t>(g.stats.modified_bytes)),     L"" },
        { L"Modified No-Write",                COL_TEXT,    FormatBytes(static_cast<int64_t>(g.stats.mod_nowrite_bytes)),  L"" },
        { L"Modified Pagefile Queue",          COL_PURPLE,  FormatBytes(static_cast<int64_t>(g.stats.mod_pagefile_bytes)), L"" },
        { L"Bad Page List",                    COL_TEXT,    FormatBytes(static_cast<int64_t>(g.stats.bad_bytes)),          L"" },
        { L"System File Cache (Working Set)",  COL_BLUE_LT, FormatBytes(static_cast<int64_t>(g.stats.cache_bytes)),        L"" },
        { L"Virtual RAM (pagefile.sys In-Use)",COL_PURPLE,  FormatBytes(static_cast<int64_t>(g.stats.page_used)),          L"" },
        { L"Virtual RAM (pagefile Allocated)", COL_PURPLE,  FormatBytes(static_cast<int64_t>(g.stats.page_total)),         L"" },
        { L"System Commit Charge (Used/Lim)",  COL_PURPLE,  FormatBytes(static_cast<int64_t>(g.stats.commit_total)),       L"Limit: " + FormatBytes(static_cast<int64_t>(g.stats.commit_limit)) },
        { L"Standby List (All Priorities 0-7)",COL_BLUE_LT, FormatBytes(static_cast<int64_t>(g.stats.standby_bytes)),      L"" }
    };
    for (int p = 0; p < 8; ++p) {
        std::wstring lbl = L"   Priority " + std::to_wstring(p) + (p == 0 ? L" (Lowest)" : (p == 7 ? L" (Highest)" : L""));
        rows.push_back({ lbl, COL_MUTED, FormatBytes(static_cast<int64_t>(g.stats.standby_prio[p])), FormatBytes(static_cast<int64_t>(g.stats.repurp_prio[p])) });
    }

    y += 22; int rowH = 22;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (y + rowH > box.bottom - 8) break;
        if (i % 2 == 0) {
            RECT rStrip{ box.left + 8, y, box.right - 8, y + rowH };
            HBRUSH hSt = CreateSolidBrush(COL_CARD); FillRect(hdc, &rStrip, hSt); DeleteObject(hSt);
        }
        SelectObject(hdc, (rows[i].col == COL_BLUE_LT || rows[i].col == COL_PURPLE) ? g.hFontBold : g.hFontSmall);
        SetTextColor(hdc, rows[i].col);
        RECT c1{ box.left + 12, y, box.left + 244, y + rowH };
        DrawTextW(hdc, rows[i].name.c_str(), -1, &c1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, g.hFontMonoB); SetTextColor(hdc, COL_TEXT);
        RECT c2{ box.left + 244, y, box.left + 334, y + rowH };
        DrawTextW(hdc, rows[i].cur.c_str(), -1, &c2, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, g.hFontMono); SetTextColor(hdc, COL_MUTED);
        RECT c3{ box.left + 338, y, box.right - 12, y + rowH };
        DrawTextW(hdc, rows[i].extra.c_str(), -1, &c3, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        y += rowH;
    }

    // Standby Priority Distribution (P0-P7) Stacked Bar Chart
    if (y + 52 < box.bottom - 38) {
        y += 8;
        SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_BLUE_LT);
        RECT rLbl{ box.left + 12, y, box.right - 12, y + 16 };
        DrawTextW(hdc, L"Standby Priority Distribution (P0 Lowest -> P7 Highest)", -1, &rLbl, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        y += 18;
        RECT bar{ box.left + 12, y, box.right - 12, y + 16 };
        DrawRoundBox(hdc, bar, COL_CARD, COL_BORDER, 4, 1);
        static const COLORREF kPrioCols[8] = {
            RGB(100,116,139), RGB(59,130,246), RGB(14,165,233), RGB(20,184,166),
            RGB(34,197,94),   RGB(234,179,8),  RGB(249,115,22), RGB(239,68,68)
        };
        uint64_t totSb = 0;
        for (int p = 0; p < 8; ++p) totSb += g.stats.standby_prio[p];
        if (totSb > 0) {
            int bw = bar.right - bar.left - 2;
            int bx = bar.left + 1;
            for (int p = 0; p < 8; ++p) {
                if (g.stats.standby_prio[p] == 0) continue;
                int segW = std::max(2, static_cast<int>(bw * static_cast<double>(g.stats.standby_prio[p]) / static_cast<double>(totSb)));
                if (bx + segW > bar.right - 1) segW = bar.right - 1 - bx;
                if (segW > 0) {
                    RECT sr{ bx, bar.top + 1, bx + segW, bar.bottom - 1 };
                    HBRUSH hb = CreateSolidBrush(kPrioCols[p]); FillRect(hdc, &sr, hb); DeleteObject(hb);
                    bx += segW;
                }
            }
        }
        y += 20;
        int lx = box.left + 12;
        for (int p = 0; p < 8; ++p) {
            RECT swR{ lx, y + 3, lx + 8, y + 11 };
            HBRUSH hb = CreateSolidBrush(kPrioCols[p]); FillRect(hdc, &swR, hb); DeleteObject(hb);
            SetTextColor(hdc, COL_MUTED);
            std::wstring pt = L"P" + std::to_wstring(p);
            RECT tr{ lx + 11, y, lx + 48, y + 14 };
            DrawTextW(hdc, pt.c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
            lx += 54;
        }
    }
    SelectObject(hdc, of);
}

void DrawPerfSparkline(HDC hdc, RECT r, const std::deque<double>& data, COLORREF col) {
    DrawRoundBox(hdc, r, COL_ROOT, COL_BORDER, 4, 1);
    if (data.size() < 2) return;
    DrawFilledSeries(hdc, r, data, col, 48, 100.0, false);
}

void DrawPerformanceTab(HDC hdc, RECT client) {
    int top = 156, margin = 14, sideW = 264;
    RECT sideBox{ margin, top, margin + sideW, client.bottom - 28 };
    DrawRoundBox(hdc, sideBox, COL_PANEL, COL_BORDER, 8, 1);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ of = SelectObject(hdc, g.hFontBold); SetTextColor(hdc, COL_BLUE_LT);
    RECT rSideHdr{ sideBox.left + 12, sideBox.top + 8, sideBox.right - 12, sideBox.top + 26 };
    DrawTextW(hdc, L"Resource Telemetry Views", -1, &rSideHdr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    struct SideItem { std::wstring title, sub1, sub2; COLORREF col; const std::deque<double>* series; };
    SideItem items[6] = {
        { L"CPU", FormatPercent(g.stats.cpu_pct) + L" (" + std::to_wstring(g.stats.logical_cpus) + L" LP)",
          L"Kern: " + FormatPercent(g.stats.cpu_kernel_pct) + L" | Procs: " + std::to_wstring(g.stats.process_count), COL_BLUE_LT, &g.hist_cpu },
        { L"Memory", FormatBytes(static_cast<int64_t>(g.stats.phys_used)) + L" / " + FormatBytes(static_cast<int64_t>(g.stats.phys_total)),
          L"Standby: " + FormatBytes(static_cast<int64_t>(g.stats.standby_bytes)), COL_PURPLE, &g.hist_phys },
        { L"Disk (I/O + Volumes)", FormatPercent(g.hw.disk_active_pct) + L" Active",
          L"R: " + FormatRate(g.hw.disk_read_bps) + L" | W: " + FormatRate(g.hw.disk_write_bps), COL_GREEN_LT, &g.hist_disk },
        { L"Network (Internet)", FormatRate(g.hw.net_recv_bps + g.hw.net_send_bps) + L" (" + std::to_wstring(g.hw.adapters.size()) + L" NICs)",
          L"S: " + FormatRate(g.hw.net_send_bps) + L" | R: " + FormatRate(g.hw.net_recv_bps), COL_ORANGE, &g.hist_net },
        { L"GPU (Engines + VRAM)", FormatPercent(g.hw.gpu_overall_pct) + L" 3D/Eng | " + FormatPercent(g.hw.gpu_vram_pct) + L" VRAM",
          L"VRAM: " + FormatBytes(static_cast<int64_t>(g.hw.gpu_vram_used)) + L" / " + FormatBytes(static_cast<int64_t>(g.hw.gpu_vram_total)), COL_TEAL, &g.hist_gpu },
        { L"Kernel, Pools + Pagefile", L"Pagefile: " + FormatBytes(static_cast<int64_t>(g.stats.page_used)),
          L"Pools: " + FormatBytes(static_cast<int64_t>(g.stats.kernel_paged + g.stats.kernel_nonpaged)), COL_RED_LT, &g.hist_page }
    };

    int cy = sideBox.top + 32, ch = 72;
    for (int i = 0; i < 6; ++i) {
        RECT card{ sideBox.left + 8, cy, sideBox.right - 8, cy + ch };
        g.rcPerfSidebar[i] = card;
        bool sel = (g.active_perf == i);
        DrawRoundBox(hdc, card, sel ? RGB(24, 38, 56) : COL_CARD, sel ? COL_BLUE_LT : COL_BORDER, 6, sel ? 2 : 1);
        DrawPerfSparkline(hdc, RECT{ card.left + 8, card.top + 10, card.left + 58, card.bottom - 10 }, *items[i].series, items[i].col);

        SelectObject(hdc, g.hFontBold); SetTextColor(hdc, COL_TEXT);
        RECT rt{ card.left + 66, card.top + 8, card.right - 6, card.top + 24 };
        DrawTextW(hdc, items[i].title.c_str(), -1, &rt, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, items[i].col);
        RECT rs1{ card.left + 66, card.top + 26, card.right - 6, card.top + 44 };
        DrawTextW(hdc, items[i].sub1.c_str(), -1, &rs1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SetTextColor(hdc, COL_MUTED);
        RECT rs2{ card.left + 66, card.top + 45, card.right - 6, card.bottom - 4 };
        DrawTextW(hdc, items[i].sub2.c_str(), -1, &rs2, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        cy += ch + 8;
    }

    RECT mainBox{ sideBox.right + 12, top, client.right - margin, client.bottom - 28 };
    DrawRoundBox(hdc, mainBox, COL_PANEL, COL_BORDER, 8, 1);

    const auto& activeItem = items[g.active_perf];
    SelectObject(hdc, g.hFontTitle); SetTextColor(hdc, COL_BLUE_LT);
    RECT rMainHdr{ mainBox.left + 16, mainBox.top + 10, (g.active_perf == 0) ? (mainBox.left + 320) : (mainBox.right - 16), mainBox.top + 36 };
    std::wstring hwBadge = (g.active_perf == 0) ? L"Processor Telemetry"
                         : (g.active_perf == 3) ? ((g.active_net_adapter >= 0 && static_cast<size_t>(g.active_net_adapter) < g.hw.adapters.size())
                                                   ? g.hw.adapters[g.active_net_adapter].name : (L"All Network Adapters (" + std::to_wstring(g.hw.adapters.size()) + L")"))
                         : (g.active_perf == 4) ? g.hw.gpu_name
                         : activeItem.sub1;
    DrawTextW(hdc, (activeItem.title + L" - " + hwBadge).c_str(), -1, &rMainHdr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    if (g.active_perf == 0) {
        SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_TEXT);
        RECT rBrand{ mainBox.right - 220, mainBox.top + 14, mainBox.right - 14, mainBox.top + 34 };
        DrawTextW(hdc, g.hw.cpu_brand.c_str(), -1, &rBrand, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }

    g.rcAdapterPills.clear();
    int plotTop = mainBox.top + 44;
    if (g.active_perf == 3) {
        int px = mainBox.left + 16, py = mainBox.top + 40, pillH = 23, rowCount = 1;
        auto drawPill = [&](const std::wstring& txt, bool sel, int maxW) {
            if (px + maxW > mainBox.right - 16 && px > mainBox.left + 16) {
                if (rowCount >= 2) return;
                px = mainBox.left + 16; py += pillH + 5; rowCount++;
            }
            RECT pr{ px, py, std::min<LONG>(px + maxW, mainBox.right - 16), py + pillH };
            if (pr.right - pr.left < 50) return;
            DrawRoundBox(hdc, pr, sel ? COL_BLUE : COL_CARD, sel ? COL_BLUE_LT : COL_BORDER, 5, 1);
            SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, sel ? RGB(255,255,255) : COL_TEXT);
            RECT tr{ pr.left + 6, pr.top, pr.right - 6, pr.bottom };
            DrawTextW(hdc, txt.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            g.rcAdapterPills.push_back(pr); px = pr.right + 6;
        };
        drawPill(L"All Adapters (" + std::to_wstring(g.hw.adapters.size()) + L")", g.active_net_adapter == -1, 118);
        for (size_t i = 0; i < g.hw.adapters.size() && i < 12; ++i) {
            const auto& ad = g.hw.adapters[i];
            std::wstring label = !ad.alias.empty() ? ad.alias : (ad.type_str + L": " + ad.name);
            drawPill(label, g.active_net_adapter == static_cast<int>(i), 148);
        }
        plotTop = py + pillH + 8;
    }

    int plotBot = (g.active_perf == 3) ? (mainBox.bottom - 245) : (mainBox.bottom - 168);
    RECT plot{ mainBox.left + 16, plotTop, mainBox.right - 16, std::max(plotTop + 90, plotBot) };
    DrawRoundBox(hdc, plot, COL_ROOT, COL_BORDER, 6, 1);

    if (g.active_perf == 3) {
        if (g.active_net_ifindex == 0) g.active_net_adapter = -1;
        else {
            g.active_net_adapter = -1;
            for (size_t i = 0; i < g.hw.adapters.size(); ++i) {
                if (g.hw.adapters[i].if_index == g.active_net_ifindex) { g.active_net_adapter = static_cast<int>(i); break; }
            }
        }
    }
    g.rcGpuPills.clear();
    if (g.active_perf == 4 && g.hw.gpus.size() > 1) {
        if (g.active_gpu_idx >= static_cast<int>(g.hw.gpus.size())) g.active_gpu_idx = 0;
        int px = mainBox.left + 16, py = mainBox.top + 40;
        for (size_t i = 0; i < g.hw.gpus.size() && i < 4; ++i) {
            RECT pr{ px, py, std::min<LONG>(px + 220, mainBox.right - 16), py + 23 };
            bool sel = (static_cast<int>(i) == g.active_gpu_idx);
            DrawRoundBox(hdc, pr, sel ? COL_BLUE : COL_CARD, sel ? COL_BLUE_LT : COL_BORDER, 5, 1);
            SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, sel ? RGB(255,255,255) : COL_TEXT);
            RECT tr{ pr.left + 6, pr.top, pr.right - 6, pr.bottom };
            DrawTextW(hdc, (L"GPU " + std::to_wstring(i) + L": " + g.hw.gpus[i].name).c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            g.rcGpuPills.push_back(pr); px = pr.right + 6;
        }
        plot.top = py + 31;
    }

    if (g.active_perf == 0 && g.perf_logical_grid) {
        int nLP = std::clamp(static_cast<int>(g.stats.logical_cpus), 2, 16);
        int cols = (nLP <= 4) ? 2 : 4;
        int rows = (nLP + cols - 1) / cols;
        int cw = (plot.right - plot.left - 12 - (cols - 1) * 6) / cols;
        int chG = (plot.bottom - plot.top - 12 - (rows - 1) * 6) / rows;
        for (int i = 0; i < nLP; ++i) {
            int r = i / cols, c = i % cols;
            RECT cell{ plot.left + 6 + c * (cw + 6), plot.top + 6 + r * (chG + 6),
                       plot.left + 6 + c * (cw + 6) + cw, plot.top + 6 + r * (chG + 6) + chG };
            DrawRoundBox(hdc, cell, COL_PANEL, COL_BORDER, 5, 1);
            DrawFilledSeries(hdc, cell, g.hist_cpu, COL_BLUE_LT, 50);
            SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_MUTED);
            RECT rL{ cell.left + 6, cell.top + 3, cell.right - 6, cell.top + 18 };
            DrawTextW(hdc, (L"CPU " + std::to_wstring(i)).c_str(), -1, &rL, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        }
    } else if (g.active_perf == 4) {
        const GpuAdapterInfo* pg = (!g.hw.gpus.empty() && g.active_gpu_idx < static_cast<int>(g.hw.gpus.size())) ? &g.hw.gpus[g.active_gpu_idx] : nullptr;
        int cw = (plot.right - plot.left - 18) / 2;
        int chG = (plot.bottom - plot.top - 18) / 2;
        struct GpuCell { const wchar_t* title; double val; const std::deque<double>* ser; COLORREF col; };
        static const std::deque<double> kEmpty;
        GpuCell cells[4] = {
            { L"3D",           pg ? pg->util_3d      : 0.0, pg ? &pg->hist_3d      : &kEmpty, COL_TEAL },
            { L"Copy",         pg ? pg->util_copy    : 0.0, pg ? &pg->hist_copy    : &kEmpty, COL_BLUE_LT },
            { L"Video Decode", pg ? pg->util_vid_dec : 0.0, pg ? &pg->hist_vid_dec : &kEmpty, COL_PURPLE },
            { L"Video Encode", pg ? pg->util_vid_enc : 0.0, pg ? &pg->hist_vid_enc : &kEmpty, COL_ORANGE }
        };
        for (int i = 0; i < 4; ++i) {
            int r = i / 2, c = i % 2;
            RECT cell{ plot.left + 6 + c * (cw + 6), plot.top + 6 + r * (chG + 6),
                       plot.left + 6 + c * (cw + 6) + cw, plot.top + 6 + r * (chG + 6) + chG };
            DrawRoundBox(hdc, cell, COL_PANEL, COL_BORDER, 6, 1);
            HPEN hG = CreatePen(PS_SOLID, 1, RGB(26, 33, 44));
            HGDIOBJ op = SelectObject(hdc, hG);
            for (int k = 1; k < 4; ++k) { int gy = cell.top + (cell.bottom - cell.top) * k / 4; MoveToEx(hdc, cell.left + 1, gy, nullptr); LineTo(hdc, cell.right - 1, gy); }
            for (int k = 1; k < 5; ++k) { int gx = cell.left + (cell.right - cell.left) * k / 5; MoveToEx(hdc, gx, cell.top + 1, nullptr); LineTo(hdc, gx, cell.bottom - 1); }
            SelectObject(hdc, op); DeleteObject(hG);
            DrawFilledSeries(hdc, cell, *cells[i].ser, cells[i].col, 65, 100.0);
            SelectObject(hdc, g.hFontBold); SetTextColor(hdc, cells[i].col);
            RECT rL{ cell.left + 8, cell.top + 5, cell.right - 80, cell.top + 22 };
            DrawTextW(hdc, cells[i].title, -1, &rL, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, g.hFontMonoB); SetTextColor(hdc, COL_TEXT);
            RECT rV{ cell.right - 78, cell.top + 5, cell.right - 8, cell.top + 22 };
            DrawTextW(hdc, FormatPercent(cells[i].val).c_str(), -1, &rV, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
        }
    } else if (g.active_perf == 3) {
        HPEN hGrid = CreatePen(PS_SOLID, 1, RGB(28, 35, 46));
        HGDIOBJ op = SelectObject(hdc, hGrid);
        for (int i = 1; i < 5; ++i) { int gy = plot.top + (plot.bottom - plot.top) * i / 5; MoveToEx(hdc, plot.left + 1, gy, nullptr); LineTo(hdc, plot.right - 1, gy); }
        for (int i = 1; i < 6; ++i) {
            int gx = plot.left + (plot.right - plot.left) * i / 6;
            MoveToEx(hdc, gx, plot.top + 1, nullptr);
            LineTo(hdc, gx, plot.bottom - 1);
        }
        SelectObject(hdc, op); DeleteObject(hGrid);

        const std::deque<double>* pRecv = &g.hw.net_hist_recv_bps;
        const std::deque<double>* pSend = &g.hw.net_hist_send_bps;
        if (g.active_net_adapter >= 0 && static_cast<size_t>(g.active_net_adapter) < g.hw.adapters.size()) {
            pRecv = &g.hw.adapters[g.active_net_adapter].hist_recv_bps;
            pSend = &g.hw.adapters[g.active_net_adapter].hist_send_bps;
        }
        double scaleBps = ComputeNiceRateScale(*pRecv, *pSend);
        DrawFilledSeries(hdc, plot, *pRecv, COL_TEAL, 65, scaleBps, false);
        DrawFilledSeries(hdc, plot, *pSend, COL_ORANGE, 40, scaleBps, true);

        SelectObject(hdc, g.hFontMono); SetTextColor(hdc, COL_MUTED);
        RECT rSc{ plot.left + 8, plot.top + 4, plot.right - 8, plot.top + 20 };
        std::wstring scLbl = L"Scale: " + FormatRate(scaleBps) + L"  |  Recv (Cyan)  /  Send (Orange Dashed)";
        DrawTextW(hdc, scLbl.c_str(), -1, &rSc, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
    } else {
        HPEN hGrid = CreatePen(PS_SOLID, 1, RGB(28, 35, 46));
        HGDIOBJ op = SelectObject(hdc, hGrid);
        for (int i = 1; i < 5; ++i) { int gy = plot.top + (plot.bottom - plot.top) * i / 5; MoveToEx(hdc, plot.left + 1, gy, nullptr); LineTo(hdc, plot.right - 1, gy); }
        for (int i = 1; i < 6; ++i) {
            int gx = plot.left + (plot.right - plot.left) * i / 6;
            MoveToEx(hdc, gx, plot.top + 1, nullptr);
            LineTo(hdc, gx, plot.bottom - 1);
        }
        SelectObject(hdc, op); DeleteObject(hGrid);

        const std::deque<double>* pSer = activeItem.series;
        if (pSer) DrawFilledSeries(hdc, plot, *pSer, activeItem.col, 68, 100.0);
        if (g.active_perf == 0 && g.perf_show_kernel) DrawFilledSeries(hdc, plot, g.hist_kern, COL_GREEN_LT, 50, 100.0);
    }

    if (g.active_perf == 3) {
        int ty = plot.bottom + 10;
        if (g.active_net_adapter >= 0 && static_cast<size_t>(g.active_net_adapter) < g.hw.adapters.size()) {
            const auto& ad = g.hw.adapters[g.active_net_adapter];
            int colW = (mainBox.right - mainBox.left - 40) / 3;
            struct KV { std::wstring k, v; };
            KV cols[3][3] = {
                { {L"Adapter Name:", ad.name}, {L"Type / Status:", ad.type_str + L" (" + ad.status_str + L")"}, {L"Link Speed:", std::to_wstring(ad.link_mbps) + L" Mbps"} },
                { {L"IPv4 Address:", ad.ipv4}, {L"MAC Address:", ad.mac}, {L"Utilization:", FormatPercent(ad.util_pct)} },
                { {L"Receive Rate:", FormatRate(ad.recv_bps)}, {L"Send Rate:", FormatRate(ad.send_bps)}, {L"Total R / S:", FormatBytes(static_cast<int64_t>(ad.total_recv)) + L" / " + FormatBytes(static_cast<int64_t>(ad.total_send))} }
            };
            for (int ci = 0; ci < 3; ++ci) {
                int x0 = mainBox.left + 16 + ci * (colW + 8);
                for (int ri = 0; ri < 3; ++ri) {
                    int ry = ty + ri * 21;
                    SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_MUTED);
                    RECT rk{ x0, ry, x0 + 96, ry + 18 }; DrawTextW(hdc, cols[ci][ri].k.c_str(), -1, &rk, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(hdc, g.hFontMonoB); SetTextColor(hdc, COL_TEXT);
                    RECT rv{ x0 + 96, ry, x0 + colW - 6, ry + 18 }; DrawTextW(hdc, cols[ci][ri].v.c_str(), -1, &rv, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                }
            }
            ty += 70;
        }
        RECT tbl{ mainBox.left + 16, ty, mainBox.right - 16, mainBox.bottom - 10 };
        DrawRoundBox(hdc, tbl, COL_ROOT, COL_BORDER, 6, 1);
        int hy = tbl.top + 6;
        SelectObject(hdc, g.hFontBold); SetTextColor(hdc, COL_BLUE_LT);
        int tw = tbl.right - tbl.left - 16;
        int xName = tbl.left + 8, xType = xName + tw * 32 / 100, xIp = xName + tw * 46 / 100,
            xSpd = xName + tw * 62 / 100, xRecv = xName + tw * 74 / 100, xSend = xName + tw * 87 / 100;
        auto dt = [&](int x, int r, const std::wstring& s, UINT fl = DT_LEFT) {
            RECT rr{ x, hy, r, hy + 18 }; DrawTextW(hdc, s.c_str(), -1, &rr, fl | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        };
        dt(xName, xType - 4, L"Per-Adapter Breakdown (Click Pill Above)");
        dt(xType, xIp - 4, L"Type / State"); dt(xIp, xSpd - 4, L"IPv4 Address");
        dt(xSpd, xRecv - 4, L"Link", DT_RIGHT); dt(xRecv, xSend - 4, L"Recv/s", DT_RIGHT); dt(xSend, tbl.right - 8, L"Send/s", DT_RIGHT);
        hy += 22;
        if (g.hw.adapters.empty()) {
            SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_MUTED);
            dt(xName, tbl.right - 8, L"No active non-loopback network adapters detected.");
        } else {
            for (size_t i = 0; i < g.hw.adapters.size(); ++i) {
                if (hy + 20 > tbl.bottom - 4) break;
                const auto& a = g.hw.adapters[i];
                if (static_cast<int>(i) == g.active_net_adapter) {
                    RECT hl{ tbl.left + 4, hy, tbl.right - 4, hy + 19 };
                    HBRUSH hb = CreateSolidBrush(RGB(24, 38, 56)); FillRect(hdc, &hl, hb); DeleteObject(hb);
                }
                std::wstring dispName = (!a.alias.empty() && a.alias != a.name) ? (a.alias + L" - " + a.name) : a.name;
                SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_TEXT); dt(xName, xType - 4, dispName);
                SetTextColor(hdc, a.status_str == L"Connected" ? COL_GREEN_LT : (a.status_str == L"Standby" ? COL_AMBER : COL_MUTED)); dt(xType, xIp - 4, a.type_str + L" (" + a.status_str + L")");
                SelectObject(hdc, g.hFontMono); SetTextColor(hdc, COL_TEXT); dt(xIp, xSpd - 4, a.ipv4);
                dt(xSpd, xRecv - 4, std::to_wstring(a.link_mbps) + L"M", DT_RIGHT);
                SetTextColor(hdc, COL_TEAL); dt(xRecv, xSend - 4, FormatRate(a.recv_bps), DT_RIGHT);
                SetTextColor(hdc, COL_ORANGE); dt(xSend, tbl.right - 8, FormatRate(a.send_bps), DT_RIGHT);
                hy += 20;
            }
        }
        SelectObject(hdc, of); return;
    }

    int ty = plot.bottom + 14;
    int colW = (mainBox.right - mainBox.left - 40) / 3;
    uint64_t up = g.stats.uptime_sec;
    std::wostringstream upOss;
    upOss << (up / 86400ULL) << L"d " << std::setw(2) << std::setfill(L'0') << ((up % 86400ULL) / 3600ULL) << L":"
          << std::setw(2) << ((up % 3600ULL) / 60ULL) << L":" << std::setw(2) << (up % 60ULL);

    struct KV { std::wstring k, v; };
    KV c1[6], c2[6], c3[6];
    if (g.active_perf == 2) {
        c1[0]={L"Read Throughput:",FormatRate(g.hw.disk_read_bps)}; c1[1]={L"Write Throughput:",FormatRate(g.hw.disk_write_bps)};
        c1[2]={L"Read IOPS:",std::to_wstring(g.hw.disk_read_iops)+L" /s"}; c1[3]={L"Write IOPS:",std::to_wstring(g.hw.disk_write_iops)+L" /s"};
        c1[4]={L"Disk Active Est:",FormatPercent(g.hw.disk_active_pct)}; c1[5]={L"System Up Time:",upOss.str()};
        c2[0]={L"System File Cache:",FormatBytes(static_cast<int64_t>(g.stats.cache_bytes))}; c2[1]={L"Modified Page List:",FormatBytes(static_cast<int64_t>(g.stats.modified_bytes))};
        c2[2]={L"Modified Pagefile:",FormatBytes(static_cast<int64_t>(g.stats.mod_pagefile_bytes))}; c2[3]={L"Pagefile In-Use:",FormatBytes(static_cast<int64_t>(g.stats.page_used))};
        c2[4]={L"Pagefile Allocated:",FormatBytes(static_cast<int64_t>(g.stats.page_total))}; c2[5]={L"Volumes:",g.hw.disk_volumes_summary};
        c3[0]={L"Context Switches/s:",std::to_wstring(g.hw.context_switches_per_sec)}; c3[1]={L"System Calls/s:",std::to_wstring(g.hw.system_calls_per_sec)};
        c3[2]={L"Processes:",std::to_wstring(g.stats.process_count)}; c3[3]={L"Threads:",std::to_wstring(g.stats.thread_count)};
        c3[4]={L"Handles:",std::to_wstring(g.stats.handle_count)}; c3[5]={L"Standby Cache:",FormatBytes(static_cast<int64_t>(g.stats.standby_bytes))};
    } else if (g.active_perf == 4) {
        const GpuAdapterInfo* pg = (!g.hw.gpus.empty() && g.active_gpu_idx < static_cast<int>(g.hw.gpus.size())) ? &g.hw.gpus[g.active_gpu_idx] : nullptr;
        c1[0]={L"GPU Adapter:", pg ? pg->name : g.hw.gpu_name};
        c1[1]={L"Dedicated VRAM:", FormatBytes(static_cast<int64_t>(pg ? pg->vram_used : g.hw.gpu_vram_used)) + L" / " + FormatBytes(static_cast<int64_t>(pg ? pg->vram_total : g.hw.gpu_vram_total))};
        c1[2]={L"Shared GPU Mem:", FormatBytes(static_cast<int64_t>(pg ? pg->shared_used : g.hw.gpu_shared_used)) + L" / " + FormatBytes(static_cast<int64_t>(pg ? pg->shared_total : g.hw.gpu_shared_total))};
        c1[3]={L"3D / Copy Engine:", FormatPercent(pg ? pg->util_3d : 0.0) + L" / " + FormatPercent(pg ? pg->util_copy : 0.0)};
        c1[4]={L"Video Dec / Enc:", FormatPercent(pg ? pg->util_vid_dec : 0.0) + L" / " + FormatPercent(pg ? pg->util_vid_enc : 0.0)};
        c1[5]={L"Overall / VRAM %:", FormatPercent(pg ? pg->util_overall : 0.0) + L" / " + FormatPercent(pg ? pg->vram_pct : g.hw.gpu_vram_pct)};
        c2[0]={L"Physical RAM Used:",FormatBytes(static_cast<int64_t>(g.stats.phys_used))}; c2[1]={L"Physical Available:",FormatBytes(static_cast<int64_t>(g.stats.phys_avail))};
        c2[2]={L"Standby Cache:",FormatBytes(static_cast<int64_t>(g.stats.standby_bytes))}; c2[3]={L"Commit Charge:",FormatBytes(static_cast<int64_t>(g.stats.commit_total))};
        c2[4]={L"Commit Limit:",FormatBytes(static_cast<int64_t>(g.stats.commit_limit))}; c2[5]={L"System Up Time:",upOss.str()};
        c3[0]={L"CPU Utilization:",FormatPercent(g.stats.cpu_pct)}; c3[1]={L"Kernel Time:",FormatPercent(g.stats.cpu_kernel_pct)};
        c3[2]={L"Paged Pool:",FormatBytes(static_cast<int64_t>(g.stats.kernel_paged))}; c3[3]={L"Non-Paged Pool:",FormatBytes(static_cast<int64_t>(g.stats.kernel_nonpaged))};
        c3[4]={L"Processes:",std::to_wstring(g.stats.process_count)}; c3[5]={L"Threads / Handles:",std::to_wstring(g.stats.thread_count)+L" / "+std::to_wstring(g.stats.handle_count)};
    } else {
        c1[0]={L"CPU Utilization:",FormatPercent(g.stats.cpu_pct)}; c1[1]={L"Kernel Time (Ring-0):",FormatPercent(g.stats.cpu_kernel_pct)};
        c1[2]={L"Logical Processors:",std::to_wstring(g.stats.logical_cpus)}; c1[3]={L"Context Switches/s:",std::to_wstring(g.hw.context_switches_per_sec)};
        c1[4]={L"System Calls/s:",std::to_wstring(g.hw.system_calls_per_sec)}; c1[5]={L"System Up Time:",upOss.str()};
        c2[0]={L"Physical Used:",FormatBytes(static_cast<int64_t>(g.stats.phys_used))}; c2[1]={L"Physical Available:",FormatBytes(static_cast<int64_t>(g.stats.phys_avail))};
        c2[2]={L"Standby Cache (0-7):",FormatBytes(static_cast<int64_t>(g.stats.standby_bytes))}; c2[3]={L"Modified Page List:",FormatBytes(static_cast<int64_t>(g.stats.modified_bytes))};
        c2[4]={L"Free + Zero Pages:",FormatBytes(static_cast<int64_t>(g.stats.free_bytes+g.stats.zero_bytes))}; c2[5]={L"System File Cache:",FormatBytes(static_cast<int64_t>(g.stats.cache_bytes))};
        c3[0]={L"Commit Charge:",FormatBytes(static_cast<int64_t>(g.stats.commit_total))}; c3[1]={L"Commit Limit:",FormatBytes(static_cast<int64_t>(g.stats.commit_limit))};
        c3[2]={L"Commit Peak:",FormatBytes(static_cast<int64_t>(g.stats.commit_peak))}; c3[3]={L"Pagefile In-Use:",FormatBytes(static_cast<int64_t>(g.stats.page_used))};
        c3[4]={L"Paged / Non-Paged:",FormatBytes(static_cast<int64_t>(g.stats.kernel_paged))+L" / "+FormatBytes(static_cast<int64_t>(g.stats.kernel_nonpaged))};
        c3[5]={L"Processes / Handles:",std::to_wstring(g.stats.process_count)+L" / "+std::to_wstring(g.stats.handle_count)};
    }
    KV* cols[3] = { c1, c2, c3 };
    for (int ci = 0; ci < 3; ++ci) {
        int x0 = mainBox.left + 16 + ci * (colW + 8);
        for (int ri = 0; ri < 6; ++ri) {
            int ry = ty + ri * 23;
            SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_MUTED);
            RECT rk{ x0, ry, x0 + colW - 115, ry + 20 }; DrawTextW(hdc, cols[ci][ri].k.c_str(), -1, &rk, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, g.hFontMonoB); SetTextColor(hdc, COL_TEXT);
            RECT rv{ x0 + colW - 145, ry, x0 + colW - 6, ry + 20 }; DrawTextW(hdc, cols[ci][ri].v.c_str(), -1, &rv, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
    }
    SelectObject(hdc, of);
}

void DrawSettingsCards(HDC hdc, RECT rc) {
    int margin = 14, top = 154, bot = rc.bottom - 28, midX = rc.right / 2;
    int midY = top + (bot - top) * 63 / 100;

    RECT c1{ margin, top, midX - 6, midY - 6 };
    RECT c2{ midX + 6, top, rc.right - margin, midY - 6 };
    RECT c3{ margin, midY + 6, midX - 6, bot };
    RECT c4{ midX + 6, midY + 6, rc.right - margin, bot };
    DrawRoundBox(hdc, c1, COL_PANEL, COL_BORDER, 8, 1);
    DrawRoundBox(hdc, c2, COL_PANEL, COL_BORDER, 8, 1);
    DrawRoundBox(hdc, c3, COL_PANEL, COL_BORDER, 8, 1);
    DrawRoundBox(hdc, c4, COL_PANEL, COL_BORDER, 8, 1);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ of = SelectObject(hdc, g.hFontBold); SetTextColor(hdc, COL_BLUE_LT);
    RECT h1{ c1.left + 14, c1.top + 8, c1.right - 14, c1.top + 26 };
    RECT h2{ c2.left + 14, c2.top + 8, c2.right - 14, c2.top + 26 };
    RECT h3{ c3.left + 14, c3.top + 8, c3.right - 14, c3.top + 26 };
    RECT h4{ c4.left + 14, c4.top + 8, c4.right - 14, c4.top + 26 };
    DrawTextW(hdc, L"1. Window + System Tray Behavior (Single-Click Tray = Toggle Window)", -1, &h1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"2. Auto RAM Cleaning (Interval + Physical & Virtual Thresholds)", -1, &h2, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"3. NTAPI Memory Engine, Game Guard & Global Hotkey", -1, &h3, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"4. Root Folder TRACE Logging + Config Persistence", -1, &h4, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_MUTED);
    RECT ltm{ c1.left + 14, c1.top + 218, c1.left + 165, c1.top + 240 };
    RECT ltp{ c1.left + 14, c1.top + 250, c1.left + 165, c1.top + 272 };
    RECT lth{ c1.left + 14, c1.top + 284, c1.left + 215, c1.top + 306 };
    RECT ldg{ c1.left + 285, c1.top + 284, c1.left + 355, c1.top + 306 };
    DrawTextW(hdc, L"Tray Displayed Metric:", -1, &ltm, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Tray Color Preset:",     -1, &ltp, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Warning Threshold (%):", -1, &lth, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Danger (%):",            -1, &ldg, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    auto pr = ResolveActiveTrayPreset();
    RECT rPrev{ c1.right - 56, c1.top + 248, c1.right - 18, c1.top + 274 };
    DrawRoundBox(hdc, rPrev, pr.bg, pr.border, 5, 2);
    SelectObject(hdc, g.hFontBold); SetTextColor(hdc, pr.fg);
    std::wstring pTxt = std::to_wstring(static_cast<int>(std::round(g.stats.phys_pct)));
    DrawTextW(hdc, pTxt.c_str(), -1, &rPrev, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, g.hFontSmall); SetTextColor(hdc, COL_MUTED);
    RECT l2a{ c2.left + 14, c2.top + 64,  c2.left + 205, c2.top + 86 };
    RECT l2b{ c2.left + 14, c2.top + 98,  c2.left + 205, c2.top + 120 };
    RECT l2c{ c2.left + 14, c2.top + 162, c2.left + 205, c2.top + 184 };
    RECT l2d{ c2.left + 14, c2.top + 226, c2.left + 205, c2.top + 248 };
    RECT l2e{ c2.left + 14, c2.top + 266, c2.left + 205, c2.top + 288 };
    DrawTextW(hdc, L"Periodic Interval (sec):",   -1, &l2a, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Auto-Clean Target Scope:",   -1, &l2b, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Physical RAM Trigger (%):",  -1, &l2c, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Virtual/Pagefile Trigger %:",-1, &l2d, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Overall Data Refresh Rate:", -1, &l2e, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, g.hFontMono);
    RECT l4a{ c4.left + 14, c4.top + 34, c4.left + 78,  c4.top + 52 };
    RECT l4b{ c4.left + 78, c4.top + 34, c4.right - 14, c4.top + 52 };
    RECT l4c{ c4.left + 14, c4.top + 56, c4.left + 78,  c4.top + 74 };
    RECT l4d{ c4.left + 78, c4.top + 56, c4.right - 14, c4.top + 74 };
    RECT l4e{ c4.left + 14, c4.top + 80, c4.right - 14, c4.top + 98 };
    SetTextColor(hdc, COL_MUTED);
    DrawTextW(hdc, L"Config:", -1, &l4a, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(hdc, L"Log:",    -1, &l4c, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(hdc, COL_BLUE_LT);
    std::wstring cfgP = GetAppDirectory() + L"config.ini";
    std::wstring logP = GetLogFilePath();
    DrawTextW(hdc, cfgP.c_str(), -1, &l4b, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_PATH_ELLIPSIS);
    DrawTextW(hdc, logP.c_str(), -1, &l4d, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_PATH_ELLIPSIS);
    SetTextColor(hdc, COL_GREEN_LT);
    std::wstring ltf = L"Lifetime RAM Freed: " + FormatBytes(g.lifetime_freed_bytes);
    DrawTextW(hdc, ltf.c_str(), -1, &l4e, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, of);
}


void DrawLeakHunterGraphs(HDC hdc, RECT rc) {
    int margin = 14;
    int totalW = std::max(600, static_cast<int>(rc.right - 2 * margin));

    // ---- Target Free Physical RAM Reclaim Planner Strip (y = 184..218) ----
    RECT pBar{ margin, 184, margin + totalW, 218 };
    DrawRoundBox(hdc, pBar, COL_PANEL, g.leak_plan_active ? COL_GREEN_LT : COL_BORDER, 6, 1);
    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ of0 = SelectObject(hdc, g.hFontBold);
    SetTextColor(hdc, COL_GREEN_LT);
    RECT lblR{ margin + 10, 184, margin + 152, 218 };
    DrawTextW(hdc, L"Target Free RAM (GB):", -1, &lblR, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, g.hFontSmall);
    RECT sumR{ margin + 576, 184, margin + totalW - 10, 218 };
    if (g.leak_plan_active && !g.leak_plan.summary.empty()) {
        SetTextColor(hdc, g.leak_plan.target_achievable_safely ? COL_GREEN_LT : COL_AMBER);
        DrawTextW(hdc, g.leak_plan.summary.c_str(), -1, &sumR, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    } else {
        if (!g.leak_diag.headline_summary.empty()) {
            bool isCrit = (!g.leak_diag.findings.empty() && g.leak_diag.findings[0].severity == L"CRITICAL");
            bool isWarn = (!g.leak_diag.findings.empty() && g.leak_diag.findings[0].severity == L"WARNING");
            SetTextColor(hdc, isCrit ? COL_RED : (isWarn ? COL_AMBER : COL_GREEN_LT));
            DrawTextW(hdc, g.leak_diag.headline_summary.c_str(), -1, &sumR, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        } else {
            SetTextColor(hdc, COL_MUTED);
            std::wstring hint = L"Out of " + FormatBytes(static_cast<int64_t>(g.leak_snap.phys_total_bytes)) +
                                L" total -> Enter desired free GB (or click 75%/80% Free) to auto-select top aggressors.";
            DrawTextW(hdc, hint.c_str(), -1, &sumR, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
    }
    SelectObject(hdc, of0);

    int gTop = 224, gH = 134;
    int gap = 8;
    int w1 = (totalW - 2 * gap) * 34 / 100;
    int w2 = (totalW - 2 * gap) * 33 / 100;
    int w3 = totalW - 2 * gap - w1 - w2;

    RECT c1{ margin, gTop, margin + w1, gTop + gH };
    RECT c2{ c1.right + gap, gTop, c1.right + gap + w2, gTop + gH };
    RECT c3{ c2.right + gap, gTop, c2.right + gap + w3, gTop + gH };
    DrawRoundBox(hdc, c1, COL_PANEL, COL_BORDER, 8, 1);
    DrawRoundBox(hdc, c2, COL_PANEL, COL_BORDER, 8, 1);
    DrawRoundBox(hdc, c3, COL_PANEL, COL_BORDER, 8, 1);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ of = SelectObject(hdc, g.hFontBold);

    // ---- Card 1: Physical RAM Composition Stacked Bar ----
    SetTextColor(hdc, COL_BLUE_LT);
    RECT h1{ c1.left + 10, c1.top + 6, c1.right - 10, c1.top + 22 };
    std::wstring t1 = L"Physical RAM Breakdown (" + FormatBytes(static_cast<int64_t>(g.leak_snap.phys_used_bytes)) +
                      L" / " + FormatBytes(static_cast<int64_t>(g.leak_snap.phys_total_bytes)) + L")";
    DrawTextW(hdc, t1.c_str(), -1, &h1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    uint64_t tot = std::max<uint64_t>(1ULL, g.leak_snap.phys_total_bytes);
    uint64_t kNP = g.leak_snap.kernel_nonpaged_bytes;
    uint64_t kPG = g.leak_snap.kernel_paged_bytes;
    uint64_t cmp = g.leak_snap.comp_ws_bytes;
    uint64_t mod = g.leak_snap.modified_bytes;
    uint64_t stb = g.leak_snap.standby_bytes;
    uint64_t fre = g.leak_snap.free_bytes;
    uint64_t known = kNP + kPG + cmp + mod;
    uint64_t act = (g.leak_snap.phys_used_bytes > known) ? (g.leak_snap.phys_used_bytes - known) : g.leak_snap.sum_proc_private_ws;
    uint64_t segVals[7] = { act, kNP, kPG, cmp, mod, stb, fre };
    COLORREF segCols[7] = { COL_BLUE, RGB(239, 68, 68), COL_ORANGE, RGB(168, 85, 247), RGB(234, 179, 8), RGB(6, 182, 212), COL_GREEN };
    const wchar_t* segLbls[7] = { L"Apps", L"NonPaged", L"Paged", L"Comp", L"Mod", L"Standby", L"Free" };

    RECT barBg{ c1.left + 10, c1.top + 28, c1.right - 10, c1.top + 48 };
    DrawRoundBox(hdc, barBg, COL_ROOT, COL_BORDER, 4, 1);
    int barW = std::max(1, static_cast<int>(barBg.right - barBg.left - 2));
    uint64_t segSum = 0; for (int i = 0; i < 7; ++i) segSum += segVals[i];
    if (segSum == 0) segSum = tot;
    int curX = barBg.left + 1;
    for (int i = 0; i < 7; ++i) {
        int sw = (i == 6) ? std::max(0, static_cast<int>(barBg.right - 1) - curX)
                          : static_cast<int>((static_cast<double>(segVals[i]) / static_cast<double>(segSum)) * barW);
        if (segVals[i] > 0 && sw < 2 && curX + 2 < barBg.right) sw = 2;
        if (sw > 0 && curX < barBg.right - 1) {
            RECT sr{ curX, barBg.top + 1, std::min<LONG>(barBg.right - 1, curX + sw), barBg.bottom - 1 };
            HBRUSH br = CreateSolidBrush(segCols[i]); FillRect(hdc, &sr, br); DeleteObject(br);
            curX += sw;
        }
    }
    if (g.leak_plan_active && g.leak_plan.phys_total_bytes > 0 && g.leak_plan.target_free_bytes > 0) {
        double usedTargetRatio = 1.0 - std::clamp(static_cast<double>(g.leak_plan.target_free_bytes) / static_cast<double>(g.leak_plan.phys_total_bytes), 0.0, 1.0);
        int markX = barBg.left + 1 + static_cast<int>(usedTargetRatio * barW);
        markX = std::clamp(markX, static_cast<int>(barBg.left) + 2, static_cast<int>(barBg.right) - 3);
        RECT mk{ markX - 1, barBg.top - 2, markX + 2, barBg.bottom + 2 };
        HBRUSH hMk = CreateSolidBrush(RGB(16, 235, 130)); FillRect(hdc, &mk, hMk); DeleteObject(hMk);
    }
    SelectObject(hdc, g.hFontSmall);
    for (int i = 0; i < 7; ++i) {
        int col = i % 2;
        int row = i / 2;
        int lx = c1.left + 10 + col * ((w1 - 20) / 2);
        int ly = c1.top + 56 + row * 19;
        RECT swR{ lx, ly + 3, lx + 9, ly + 12 };
        HBRUSH br = CreateSolidBrush(segCols[i]); FillRect(hdc, &swR, br); DeleteObject(br);
        SetTextColor(hdc, COL_TEXT);
        RECT txR{ lx + 13, ly, lx + (w1 - 20) / 2 - 4, ly + 16 };
        std::wstring s = std::wstring(segLbls[i]) + L": " + FormatBytes(static_cast<int64_t>(segVals[i]));
        DrawTextW(hdc, s.c_str(), -1, &txR, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }

    // ---- Card 2: Top 6 Physical RAM Consumers (Clickable Interactive Bar Chart) ----
    SelectObject(hdc, g.hFontBold); SetTextColor(hdc, COL_GREEN_LT);
    RECT h2{ c2.left + 10, c2.top + 6, c2.right - 10, c2.top + 22 };
    DrawTextW(hdc, L"Top 6 Physical RAM Consumers (Click Bar to Select)", -1, &h2, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    for (int i = 0; i < 6; ++i) { g.leak_bar_rects[i] = RECT{0,0,0,0}; g.leak_bar_pids[i] = 0; }
    std::vector<const HandleLeakEntry*> byRam;
    byRam.reserve(g.leak_snap.top_handle_procs.size());
    for (const auto& e : g.leak_snap.top_handle_procs) byRam.push_back(&e);
    std::sort(byRam.begin(), byRam.end(), [](const HandleLeakEntry* a, const HandleLeakEntry* b) { return a->working_set > b->working_set; });
    uint64_t maxWs = (!byRam.empty() && byRam[0]->working_set > 0) ? byRam[0]->working_set : 1ULL;
    SelectObject(hdc, g.hFontSmall);
    for (size_t i = 0; i < byRam.size() && i < 6; ++i) {
        const auto* e = byRam[i];
        int ry = c2.top + 26 + static_cast<int>(i) * 18;
        RECT rowR{ c2.left + 8, ry, c2.right - 8, ry + 16 };
        g.leak_bar_rects[i] = rowR;
        g.leak_bar_pids[i]  = e->pid;
        int nameW = std::min(120, (w2 - 20) * 38 / 100);
        int valW  = 86;
        int bLeft = c2.left + 10 + nameW + 4;
        int bRight = std::max<int>(bLeft + 20, static_cast<int>(c2.right) - 10 - valW);
        RECT tr{ c2.left + 10, ry, c2.left + 10 + nameW, ry + 16 };
        SetTextColor(hdc, e->is_protected ? COL_MUTED : COL_TEXT);
        DrawTextW(hdc, e->name.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        RECT bg{ bLeft, ry + 3, bRight, ry + 13 };
        HBRUSH hBg = CreateSolidBrush(COL_ROOT); FillRect(hdc, &bg, hBg); DeleteObject(hBg);
        int fw = std::max(2, static_cast<int>((static_cast<double>(e->working_set) / static_cast<double>(maxWs)) * (bRight - bLeft)));
        RECT fg{ bLeft, ry + 3, std::min<LONG>(bRight, bLeft + fw), ry + 13 };
        COLORREF bc = e->is_protected ? RGB(100, 116, 139) : (e->working_set >= 512ULL * 1024ULL * 1024ULL ? RGB(239, 68, 68) : COL_BLUE);
        HBRUSH hFg = CreateSolidBrush(bc); FillRect(hdc, &fg, hFg); DeleteObject(hFg);
        RECT vr{ bRight + 4, ry, c2.right - 8, ry + 16 };
        SetTextColor(hdc, COL_BLUE_LT);
        std::wstring vs = FormatBytes(static_cast<int64_t>(e->working_set)) + L" (" + FormatPercent(e->phys_ram_pct, 1) + L")";
        DrawTextW(hdc, vs.c_str(), -1, &vr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }

    // ---- Card 3: Top 6 Kernel Pool Tags & .sys Drivers ----
    SelectObject(hdc, g.hFontBold); SetTextColor(hdc, COL_ORANGE);
    RECT h3{ c3.left + 10, c3.top + 6, c3.right - 10, c3.top + 22 };
    DrawTextW(hdc, L"Top 6 Kernel Pool Tags & .sys Drivers (NonPaged + Paged)", -1, &h3, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    uint64_t maxPool = 1ULL;
    if (!g.leak_snap.top_pool_tags.empty()) {
        maxPool = std::max<uint64_t>(1ULL, g.leak_snap.top_pool_tags[0].nonpaged_bytes + g.leak_snap.top_pool_tags[0].paged_bytes);
    }
    SelectObject(hdc, g.hFontSmall);
    for (size_t i = 0; i < g.leak_snap.top_pool_tags.size() && i < 6; ++i) {
        const auto& pt = g.leak_snap.top_pool_tags[i];
        uint64_t pb = pt.nonpaged_bytes + pt.paged_bytes;
        int ry = c3.top + 26 + static_cast<int>(i) * 18;
        int lblW = std::min(132, (w3 - 20) * 42 / 100);
        int valW = 68;
        int bLeft = c3.left + 10 + lblW + 4;
        int bRight = std::max<int>(bLeft + 20, static_cast<int>(c3.right) - 10 - valW);
        RECT tr{ c3.left + 10, ry, c3.left + 10 + lblW, ry + 16 };
        SetTextColor(hdc, COL_TEXT);
        std::wstring plbl = pt.tag + (pt.driver_name.empty() ? L"" : (L" " + pt.driver_name));
        DrawTextW(hdc, plbl.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        RECT bg{ bLeft, ry + 3, bRight, ry + 13 };
        HBRUSH hBg = CreateSolidBrush(COL_ROOT); FillRect(hdc, &bg, hBg); DeleteObject(hBg);
        int fw = std::max(2, static_cast<int>((static_cast<double>(pb) / static_cast<double>(maxPool)) * (bRight - bLeft)));
        RECT fg{ bLeft, ry + 3, std::min<LONG>(bRight, bLeft + fw), ry + 13 };
        COLORREF bc = (pt.nonpaged_bytes >= pt.paged_bytes) ? RGB(239, 68, 68) : COL_ORANGE;
        HBRUSH hFg = CreateSolidBrush(bc); FillRect(hdc, &fg, hFg); DeleteObject(hFg);
        RECT vr{ bRight + 4, ry, c3.right - 8, ry + 16 };
        SetTextColor(hdc, COL_ORANGE);
        std::wstring vs = FormatBytes(static_cast<int64_t>(pb));
        DrawTextW(hdc, vs.c_str(), -1, &vr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    SelectObject(hdc, of);
}

void PaintWindow(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc{}; GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) { EndPaint(hwnd, &ps); return; }

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);
    FillRect(mem, &rc, g.hBrushRoot);

    SetBkMode(mem, TRANSPARENT);
    HGDIOBJ of = SelectObject(mem, g.hFontTitle); SetTextColor(mem, COL_BLUE_LT);
    RECT rTitle{ 14, 12, 282, 40 };
    DrawTextW(mem, L"System Memory Manager v9.5.0", -1, &rTitle, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    g.rcAuthPill = (rc.right < 1180) ? RECT{ 232, 13, 386, 39 } : RECT{ 286, 13, 448, 39 };
    COLORREF pillBg, pillBr, pillFg; std::wstring pillTxt;
    if (g.auth.permission_stage == 2 && g.auth.has_trusted_installer) {
        pillBg = RGB(56, 16, 24); pillBr = COL_RED; pillFg = COL_RED_LT; pillTxt = L"TrustedInstaller + SYSTEM";
    } else if (g.auth.permission_stage == 2 && g.auth.has_system_token) {
        pillBg = RGB(54, 34, 8); pillBr = COL_AMBER; pillFg = COL_ORANGE; pillTxt = L"NT AUTHORITY\\SYSTEM";
    } else if (g.auth.permission_stage == 1 && g.auth.is_admin) {
        pillBg = RGB(12, 42, 24); pillBr = COL_GREEN; pillFg = COL_GREEN_LT; pillTxt = L"Administrator (Ring-0)";
    } else {
        pillBg = COL_CARD; pillBr = COL_BLUE; pillFg = COL_BLUE_LT; pillTxt = L"Standard User";
    }
    DrawRoundBox(mem, g.rcAuthPill, pillBg, pillBr, 6, 1);
    SelectObject(mem, g.hFontSmall); SetTextColor(mem, pillFg);
    DrawTextW(mem, pillTxt.c_str(), -1, &g.rcAuthPill, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(mem, of);

    DrawAuthoritySliderCard(mem, rc);

    int cardW = (rc.right - 44) / 3;
    std::wstring pLeft  = L"Physical RAM: " + FormatBytes(static_cast<int64_t>(g.stats.phys_used)) + L" / " + FormatBytes(static_cast<int64_t>(g.stats.phys_total));
    std::wstring pRight = L"Avail: " + FormatBytes(static_cast<int64_t>(g.stats.phys_avail)) + L" (" + FormatPercent(g.stats.phys_pct, 0) + L")";
    std::wstring vLeft  = L"Pagefile: " + FormatBytes(static_cast<int64_t>(g.stats.page_used)) + L" / " + FormatBytes(static_cast<int64_t>(g.stats.page_total));
    std::wstring vRight = L"Commit: " + FormatBytes(static_cast<int64_t>(g.stats.commit_total)) + L" / " + FormatBytes(static_cast<int64_t>(g.stats.commit_limit));
    double standby_pct  = (g.stats.phys_total > 0) ? (100.0 * static_cast<double>(g.stats.standby_bytes) / static_cast<double>(g.stats.phys_total)) : 0.0;
    std::wstring sLeft  = L"Standby: " + FormatBytes(static_cast<int64_t>(g.stats.standby_bytes)) + L" | Cache: " + FormatBytes(static_cast<int64_t>(g.stats.cache_bytes));
    std::wstring sRight = L"Free: " + FormatBytes(static_cast<int64_t>(g.stats.free_bytes));

    COLORREF pBarCol = (g.stats.phys_pct >= g.cfg.danger_pct) ? COL_RED : ((g.stats.phys_pct >= g.cfg.warn_pct) ? COL_AMBER : COL_BLUE_LT);
    DrawTopMetricCard(mem, RECT{14, 54, 14 + cardW, 104}, pLeft, COL_TEXT, pRight, COL_GREEN_LT, g.stats.phys_pct, pBarCol);
    DrawTopMetricCard(mem, RECT{22 + cardW, 54, 22 + 2 * cardW, 104}, vLeft, COL_PURPLE, vRight, COL_MUTED, g.stats.page_pct, COL_BLUE_LT);
    DrawTopMetricCard(mem, RECT{30 + 2 * cardW, 54, rc.right - 14, 104}, sLeft, COL_BLUE_LT, sRight, COL_BLUE_LT, standby_pct, COL_BLUE_LT);

    if (g.active_tab == 0) {
        int leftW = 468;
        DrawTab0LiveMemoryLists(mem, RECT{ 14, 154, 14 + leftW, rc.bottom - 28 });
        RECT rSel{ 14 + leftW + 12, 154, rc.right - 14, 540 };
        DrawRoundBox(mem, rSel, COL_PANEL, COL_BORDER, 8, 1);
        of = SelectObject(mem, g.hFontBold); SetTextColor(mem, COL_BLUE_LT);
        RECT rSelT{ rSel.left + 12, rSel.top + 8, rSel.right - 12, rSel.top + 26 };
        const wchar_t* regHdr = (g.active_region_tab == 1)
            ? L"Memory Region Selector — Monitored Process Cleaning Areas"
            : ((g.active_region_tab == 2)
               ? L"Memory Region Selector — Auto-clean (Periodic & Threshold) Areas"
               : L"Memory Region Selector — All (Manual, Quick Clean, Hotkey & Tray) Areas");
        DrawTextW(mem, regHdr, -1, &rSelT, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        RECT rRep{ 14 + leftW + 12, 548, rc.right - 14, rc.bottom - 28 };
        DrawRoundBox(mem, rRep, COL_PANEL, COL_BORDER, 8, 1);
        RECT rRepT{ rRep.left + 12, rRep.top + 6, rRep.right - 12, rRep.top + 24 };
        DrawTextW(mem, L"Last Memory Cleaning Execution Report", -1, &rRepT, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, of);
    } else if (g.active_tab == 1) {
        of = SelectObject(mem, g.hFontBold); SetTextColor(mem, COL_BLUE_LT);
        RECT rH{ 16, 158, rc.right - 310, 180 };
        DrawTextW(mem, L"Inherited Process Tree + Multi-Select (Right-Click: Suspend, Resume, Priority, Terminate Tree, Open Location)", -1, &rH, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, of);
        DrawIpGlowBox(mem);
    } else if (g.active_tab == 2) {
        DrawPerformanceTab(mem, rc);
    } else if (g.active_tab == 3) {
        RECT rCard{ 14, 154, rc.right - 14, 246 };
        DrawRoundBox(mem, rCard, COL_PANEL, COL_BORDER, 8, 1);
        of = SelectObject(mem, g.hFontBold); SetTextColor(mem, COL_BLUE_LT);
        RECT rH{ rCard.left + 12, rCard.top + 6, rCard.right - 12, rCard.top + 24 };
        DrawTextW(mem, L"Add / Configure Monitored Processes (Check/Select 1+ rows -> set Threshold/Cooldown -> click '+ Add / Update')", -1, &rH, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, g.hFontSmall); SetTextColor(mem, COL_MUTED);
        bool monCompact = (rc.right < 1220);
        RECT l1{ rCard.left + 12,  rCard.top + 32, rCard.left + (monCompact ? 66 : 74),  rCard.top + 56 };
        RECT l2{ rCard.left + (monCompact ? 248 : 306), rCard.top + 32, rCard.left + (monCompact ? 346 : 448), rCard.top + 56 };
        RECT l3{ rCard.left + (monCompact ? 412 : 536), rCard.top + 32, rCard.left + (monCompact ? 496 : 624), rCard.top + 56 };
        DrawTextW(mem, L"Process:", -1, &l1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        DrawTextW(mem, L"Threshold (MB):", -1, &l2, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        DrawTextW(mem, L"Cooldown (s):", -1, &l3, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, of);
        DrawMonitoredSliderCard(mem, rCard);
    } else if (g.active_tab == 4) {
        of = SelectObject(mem, g.hFontBold); SetTextColor(mem, COL_ORANGE);
        RECT rH{ 16, 156, rc.right - 16, 178 };
        DrawTextW(mem, L"Excluded processes and their verified child processes are protected from RAM/Pagefile trimming. (Ctrl+A, Shift+Click, Del)", -1, &rH, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, of);
    } else if (g.active_tab == 5) {
        DrawSettingsCards(mem, rc);
    } else if (g.active_tab == 6) {
        of = SelectObject(mem, g.hFontSmall); SetTextColor(mem, COL_MUTED);
        RECT l1{ 16,  160, 125, 182 };
        RECT l2{ 230, 160, 315, 182 };
        DrawTextW(mem, L"Log Level:", -1, &l1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        DrawTextW(mem, L"Entity Filter:", -1, &l2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, of);
    } else if (g.active_tab == 7) {
        DrawLeakHunterGraphs(mem, rc);
    }

    of = SelectObject(mem, g.hFontSmall); SetTextColor(mem, COL_MUTED);
    RECT rStat{ 14, rc.bottom - 22, rc.right - 14, rc.bottom - 4 };
    std::wstring stLine = (g.status_toast.empty() ? L"Ready. " : (g.status_toast + L"  |  ")) +
                          std::wstring(L"Pure C++23 x64 | Authority: ") + g.auth.summary +
                          L" | Profile: " + (g.active_profile.profile_label.empty() ? L"Standard" : g.active_profile.profile_label) +
                          (g.active_profile.matched_trigger.empty() ? L"" : (L" (" + g.active_profile.matched_trigger + L")")) +
                          L" | Hotkey: " + FormatHotkeyLabel(g.cfg.global_hotkey_mods, g.cfg.global_hotkey_vk) +
                          L" | Lifetime Freed: " + FormatBytes(g.lifetime_freed_bytes);
    DrawTextW(mem, stLine.c_str(), -1, &rStat, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(mem, of);

    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp); DeleteObject(bmp); DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

struct ProcColDef { const wchar_t* title; int weight; bool rightAlign; };
constexpr int NUM_PROC_COLS = 39;
static const ProcColDef kProcCols[NUM_PROC_COLS] = {
    // System Informer Default Visible Columns (0..7)
    { L"Name",                22, false }, // 0 (always ON)
    { L"PID",                  6, true  }, // 1
    { L"CPU",                  6, true  }, // 2
    { L"I/O total rate",      10, true  }, // 3
    { L"Private bytes",       10, true  }, // 4
    { L"Working set",         14, true  }, // 5
    { L"User name",           14, false }, // 6
    { L"Description",         20, false }, // 7
    // System Informer Customizable Columns (8..37)
    { L"Company name",        16, false }, // 8
    { L"Version",             10, false }, // 9
    { L"File name",           24, false }, // 10
    { L"Command line",        24, false }, // 11
    { L"Peak working set",    10, true  }, // 12
    { L"Virtual size",        10, true  }, // 13
    { L"Page faults",          9, true  }, // 14
    { L"Session ID",           7, true  }, // 15
    { L"Priority class",      10, false }, // 16
    { L"Base priority",        7, true  }, // 17
    { L"Threads",              6, true  }, // 18
    { L"Handles",              7, true  }, // 19
    { L"GDI handles",          7, true  }, // 20
    { L"USER handles",         7, true  }, // 21
    { L"I/O read+other rate", 11, true  }, // 22
    { L"I/O write rate",      10, true  }, // 23
    { L"I/O read bytes",      10, true  }, // 24
    { L"I/O write bytes",     10, true  }, // 25
    { L"Integrity",           10, false }, // 26
    { L"Elevation",            8, false }, // 27
    { L"Architecture",         8, false }, // 28
    { L"Start time",          14, false }, // 29
    { L"Total CPU time",      10, true  }, // 30
    { L"Paged pool",           9, true  }, // 31
    { L"Non-paged pool",       9, true  }, // 32
    { L"Parent PID",           7, true  }, // 33
    { L"GPU %",                7, true  }, // 34
    { L"GPU VRAM",             9, true  }, // 35
    { L"Leak Trend (MB/m)",   11, true  }, // 36
    { L"Status",               9, false }, // 37
    { L"Pagefile Owned",      14, true  }  // 38
};

void AutoSizeListViewColumns(HWND lv, const int* weights, int count, int totalW);

void CaptureProcColumnLayout() {
    if (!g.listProcs || g.visible_proc_cols.empty()) return;
    int n = static_cast<int>(g.visible_proc_cols.size());
    for (int i = 0; i < n; ++i) {
        int colId = g.visible_proc_cols[i];
        int cw = ListView_GetColumnWidth(g.listProcs, i);
        if (colId >= 0 && colId < NUM_PROC_COLS && cw >= 30) g.cfg.proc_col_widths[colId] = cw;
    }
    std::vector<int> order(n, 0);
    if (ListView_GetColumnOrderArray(g.listProcs, n, order.data())) {
        std::wostringstream oss;
        for (int i = 0; i < n; ++i) {
            int subIdx = order[i];
            if (subIdx >= 0 && subIdx < n) {
                if (i > 0) oss << L",";
                oss << g.visible_proc_cols[subIdx];
            }
        }
        g.cfg.proc_col_order = oss.str();
    }
}

bool HasSavedProcColWidths() {
    for (int i = 0; i < NUM_PROC_COLS; ++i) if (g.cfg.proc_col_widths[i] > 0) return true;
    return false;
}

void RebuildProcColumns(int totalW, bool forceAutoSize = false) {
    if (!g.listProcs) return;
    HWND hdr = ListView_GetHeader(g.listProcs);
    int existing = hdr ? Header_GetItemCount(hdr) : 0;
    for (int i = existing - 1; i >= 0; --i) ListView_DeleteColumn(g.listProcs, i);
    g.visible_proc_cols.clear();

    uint64_t mask = g.cfg.proc_col_mask | 1ULL;
    std::vector<int> orderedIds;
    std::unordered_set<int> seen;
    // First honor saved display order from config.ini
    if (!g.cfg.proc_col_order.empty()) {
        std::wstringstream ss(g.cfg.proc_col_order);
        std::wstring tok;
        while (std::getline(ss, tok, L',')) {
            int cid = _wtoi(tok.c_str());
            if (cid >= 0 && cid < NUM_PROC_COLS && (mask & (1ULL << cid)) && seen.insert(cid).second) {
                orderedIds.push_back(cid);
            }
        }
    }
    // Append any newly-enabled columns not yet in saved order
    for (int i = 0; i < NUM_PROC_COLS; ++i) {
        if ((mask & (1ULL << i)) && seen.insert(i).second) orderedIds.push_back(i);
    }

    // Always keep column 0 (Process Name) as subitem 0 for ListView icon + checkbox support, then apply display order via SetColumnOrderArray
    std::vector<int> subItemIds;
    subItemIds.push_back(0);
    for (int cid : orderedIds) if (cid != 0) subItemIds.push_back(cid);

    bool useSavedWidths = !forceAutoSize && HasSavedProcColWidths();
    std::vector<int> weights;
    for (size_t i = 0; i < subItemIds.size(); ++i) {
        int cid = subItemIds[i];
        int cw = (useSavedWidths && g.cfg.proc_col_widths[cid] >= 30) ? g.cfg.proc_col_widths[cid] : std::max(72, kProcCols[cid].weight * 10);
        LVCOLUMNW lvc{};
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        lvc.fmt  = (i > 0 && kProcCols[cid].rightAlign) ? LVCFMT_RIGHT : LVCFMT_LEFT;
        lvc.cx   = cw;
        lvc.pszText = const_cast<LPWSTR>(kProcCols[cid].title);
        ListView_InsertColumn(g.listProcs, static_cast<int>(i), &lvc);
        g.visible_proc_cols.push_back(cid);
        weights.push_back(kProcCols[cid].weight);
    }

    // Apply saved visual column order if column 0 was dragged elsewhere
    if (orderedIds.size() == subItemIds.size()) {
        std::vector<int> orderArr;
        orderArr.reserve(orderedIds.size());
        for (int cid : orderedIds) {
            auto it = std::find(subItemIds.begin(), subItemIds.end(), cid);
            orderArr.push_back(it != subItemIds.end() ? static_cast<int>(it - subItemIds.begin()) : 0);
        }
        ListView_SetColumnOrderArray(g.listProcs, static_cast<int>(orderArr.size()), orderArr.data());
    }

    if (!useSavedWidths && totalW > 120 && !weights.empty()) {
        AutoSizeListViewColumns(g.listProcs, weights.data(), static_cast<int>(weights.size()), totalW);
    }
}


// ============================================================================
// System Informer Dual-Box "Choose Columns" Modal Dialog (IDD_CHOOSECOLUMNS)
// ============================================================================
struct ChooseColsState {
    std::vector<int> inactive;
    std::vector<int> active;
    HWND hwnd = nullptr;
    HWND editSearchIn = nullptr;
    HWND editSearchAc = nullptr;
    HWND listInactive = nullptr;
    HWND listActive   = nullptr;
    HWND btnShow      = nullptr;
    HWND btnHide      = nullptr;
    HWND btnUp        = nullptr;
    HWND btnDown      = nullptr;
    HWND btnReset     = nullptr;
    HWND btnOk        = nullptr;
    HWND btnCancel    = nullptr;
    bool accepted     = false;
    bool done         = false;
};

constexpr int IDC_CC_SEARCH_IN = 7101;
constexpr int IDC_CC_SEARCH_AC = 7102;
constexpr int IDC_CC_INACTIVE  = 7103;
constexpr int IDC_CC_ACTIVE    = 7104;
constexpr int IDC_CC_SHOW      = 7105;
constexpr int IDC_CC_HIDE      = 7106;
constexpr int IDC_CC_UP        = 7107;
constexpr int IDC_CC_DOWN      = 7108;
constexpr int IDC_CC_RESET     = 7109;
constexpr int IDC_CC_OK        = 7110;
constexpr int IDC_CC_CANCEL    = 7111;

static void PopulateChooseColsLists(ChooseColsState* st, int selectActiveColId = -1) {
    wchar_t fIn[128] = {}, fAc[128] = {};
    if (st->editSearchIn) GetWindowTextW(st->editSearchIn, fIn, 127);
    if (st->editSearchAc) GetWindowTextW(st->editSearchAc, fAc, 127);
    std::wstring sIn(fIn), sAc(fAc);
    std::transform(sIn.begin(), sIn.end(), sIn.begin(), ::towlower);
    std::transform(sAc.begin(), sAc.end(), sAc.begin(), ::towlower);

    std::sort(st->inactive.begin(), st->inactive.end(), [](int a, int b) {
        return _wcsicmp(kProcCols[a].title, kProcCols[b].title) < 0;
    });

    SendMessageW(st->listInactive, WM_SETREDRAW, FALSE, 0);
    SendMessageW(st->listInactive, LB_RESETCONTENT, 0, 0);
    for (int cid : st->inactive) {
        std::wstring low(kProcCols[cid].title);
        std::transform(low.begin(), low.end(), low.begin(), ::towlower);
        if (!sIn.empty() && low.find(sIn) == std::wstring::npos) continue;
        int idx = static_cast<int>(SendMessageW(st->listInactive, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kProcCols[cid].title)));
        if (idx >= 0) SendMessageW(st->listInactive, LB_SETITEMDATA, idx, cid);
    }
    SendMessageW(st->listInactive, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(st->listInactive, nullptr, TRUE);

    SendMessageW(st->listActive, WM_SETREDRAW, FALSE, 0);
    SendMessageW(st->listActive, LB_RESETCONTENT, 0, 0);
    int newSel = -1;
    for (int cid : st->active) {
        std::wstring low(kProcCols[cid].title);
        std::transform(low.begin(), low.end(), low.begin(), ::towlower);
        if (!sAc.empty() && low.find(sAc) == std::wstring::npos) continue;
        std::wstring lbl = (cid == 0) ? (std::wstring(kProcCols[cid].title) + L" (Fixed)") : std::wstring(kProcCols[cid].title);
        int idx = static_cast<int>(SendMessageW(st->listActive, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str())));
        if (idx >= 0) {
            SendMessageW(st->listActive, LB_SETITEMDATA, idx, cid);
            if (cid == selectActiveColId) newSel = idx;
        }
    }
    if (newSel >= 0) SendMessageW(st->listActive, LB_SETCURSEL, newSel, 0);
    SendMessageW(st->listActive, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(st->listActive, nullptr, TRUE);
}

static LRESULT CALLBACK ChooseColsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<ChooseColsState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = reinterpret_cast<ChooseColsState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        st->hwnd = hwnd;
        BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));

        auto mkLbl = [&](const wchar_t* txt, int x, int y, int w, int h) {
            HWND l = CreateWindowW(L"STATIC", txt, WS_CHILD | WS_VISIBLE, x, y, w, h, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(l, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFontNorm), TRUE);
            return l;
        };
        auto mkEdit = [&](int id, int x, int y, int w, int h) {
            HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP,
                                     x, y, w, h, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
            SendMessageW(e, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFontNorm), TRUE);
            SetWindowTheme(e, L"DarkMode_Explorer", nullptr);
            return e;
        };
        auto mkBtn = [&](const wchar_t* txt, int id, int x, int y, int w, int h) {
            HWND b = CreateWindowW(L"BUTTON", txt, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                   x, y, w, h, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
            SendMessageW(b, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFontNorm), TRUE);
            SetWindowTheme(b, L"DarkMode_Explorer", nullptr);
            return b;
        };

        mkLbl(L"Select the columns that will appear in the Process Memory list:", 14, 12, 620, 20);
        mkLbl(L"Inactive columns:", 14, 38, 220, 18);
        mkLbl(L"Active columns:",   324, 38, 220, 18);

        st->editSearchIn = mkEdit(IDC_CC_SEARCH_IN, 14, 58, 214, 24);
        SendMessageW(st->editSearchIn, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Search inactive..."));
        st->editSearchAc = mkEdit(IDC_CC_SEARCH_AC, 324, 58, 214, 24);
        SendMessageW(st->editSearchAc, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Search active..."));

        st->listInactive = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
            14, 88, 214, 266, hwnd, reinterpret_cast<HMENU>(IDC_CC_INACTIVE), nullptr, nullptr);
        st->listActive = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
            324, 88, 214, 266, hwnd, reinterpret_cast<HMENU>(IDC_CC_ACTIVE), nullptr, nullptr);
        for (HWND lb : { st->listInactive, st->listActive }) {
            SendMessageW(lb, WM_SETFONT, reinterpret_cast<WPARAM>(g.hFontNorm), TRUE);
            SetWindowTheme(lb, L"DarkMode_Explorer", nullptr);
        }

        st->btnShow   = mkBtn(L"Show >",    IDC_CC_SHOW,   236, 178, 80, 28);
        st->btnHide   = mkBtn(L"< Hide",    IDC_CC_HIDE,   236, 214, 80, 28);
        st->btnUp     = mkBtn(L"Move up",   IDC_CC_UP,     548,  88, 88, 28);
        st->btnDown   = mkBtn(L"Move down", IDC_CC_DOWN,   548, 124, 88, 28);

        st->btnReset  = mkBtn(L"Reset",     IDC_CC_RESET,   14, 366, 86, 28);
        st->btnOk     = mkBtn(L"OK",        IDC_CC_OK,     460, 366, 84, 28);
        st->btnCancel = mkBtn(L"Cancel",    IDC_CC_CANCEL, 552, 366, 84, 28);

        PopulateChooseColsLists(st);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, COL_TEXT); SetBkColor(hdc, COL_ROOT);
        return reinterpret_cast<LRESULT>(g.hBrushRoot);
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, COL_TEXT); SetBkColor(hdc, COL_PANEL);
        return reinterpret_cast<LRESULT>(g.hBrushPanel);
    }
    case WM_ERASEBKGND: {
        RECT rc{}; GetClientRect(hwnd, &rc);
        FillRect(reinterpret_cast<HDC>(wParam), &rc, g.hBrushRoot);
        return 1;
    }
    case WM_COMMAND: {
        if (!st) break;
        int id = LOWORD(wParam), code = HIWORD(wParam);
        if ((id == IDC_CC_SEARCH_IN || id == IDC_CC_SEARCH_AC) && code == EN_CHANGE) {
            PopulateChooseColsLists(st);
        } else if (id == IDC_CC_SHOW || (id == IDC_CC_INACTIVE && code == LBN_DBLCLK)) {
            int sel = static_cast<int>(SendMessageW(st->listInactive, LB_GETCURSEL, 0, 0));
            if (sel != LB_ERR) {
                int cid = static_cast<int>(SendMessageW(st->listInactive, LB_GETITEMDATA, sel, 0));
                st->inactive.erase(std::remove(st->inactive.begin(), st->inactive.end(), cid), st->inactive.end());
                if (std::find(st->active.begin(), st->active.end(), cid) == st->active.end()) st->active.push_back(cid);
                PopulateChooseColsLists(st, cid);
            }
        } else if (id == IDC_CC_HIDE || (id == IDC_CC_ACTIVE && code == LBN_DBLCLK)) {
            int sel = static_cast<int>(SendMessageW(st->listActive, LB_GETCURSEL, 0, 0));
            if (sel != LB_ERR) {
                int cid = static_cast<int>(SendMessageW(st->listActive, LB_GETITEMDATA, sel, 0));
                if (cid != 0) { // Name column is always active
                    st->active.erase(std::remove(st->active.begin(), st->active.end(), cid), st->active.end());
                    if (std::find(st->inactive.begin(), st->inactive.end(), cid) == st->inactive.end()) st->inactive.push_back(cid);
                    PopulateChooseColsLists(st);
                }
            }
        } else if (id == IDC_CC_UP) {
            int sel = static_cast<int>(SendMessageW(st->listActive, LB_GETCURSEL, 0, 0));
            if (sel != LB_ERR) {
                int cid = static_cast<int>(SendMessageW(st->listActive, LB_GETITEMDATA, sel, 0));
                auto it = std::find(st->active.begin(), st->active.end(), cid);
                if (it != st->active.end() && it != st->active.begin()) {
                    std::iter_swap(it, it - 1);
                    PopulateChooseColsLists(st, cid);
                }
            }
        } else if (id == IDC_CC_DOWN) {
            int sel = static_cast<int>(SendMessageW(st->listActive, LB_GETCURSEL, 0, 0));
            if (sel != LB_ERR) {
                int cid = static_cast<int>(SendMessageW(st->listActive, LB_GETITEMDATA, sel, 0));
                auto it = std::find(st->active.begin(), st->active.end(), cid);
                if (it != st->active.end() && (it + 1) != st->active.end()) {
                    std::iter_swap(it, it + 1);
                    PopulateChooseColsLists(st, cid);
                }
            }
        } else if (id == IDC_CC_RESET) {
            st->active.clear(); st->inactive.clear();
            for (int i = 0; i < NUM_PROC_COLS; ++i) {
                if (DEFAULT_SI_PROC_COL_MASK & (1ULL << i)) st->active.push_back(i);
                else st->inactive.push_back(i);
            }
            PopulateChooseColsLists(st);
        } else if (id == IDC_CC_OK) {
            st->accepted = true; st->done = true; DestroyWindow(hwnd);
        } else if (id == IDC_CC_CANCEL) {
            st->accepted = false; st->done = true; DestroyWindow(hwnd);
        }
        return 0;
    }
    case WM_CLOSE:
        if (st) { st->accepted = false; st->done = true; }
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool ShowChooseColumnsDialog(HWND parent) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ChooseColsWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g.hBrushRoot;
        wc.lpszClassName = L"SMM_ChooseColumnsDlg";
        RegisterClassExW(&wc);
        reg = true;
    }

    CaptureProcColumnLayout();
    ChooseColsState st{};
    std::unordered_set<int> actSet;
    // Populate Active in current display order
    if (!g.cfg.proc_col_order.empty()) {
        std::wstringstream ss(g.cfg.proc_col_order); std::wstring tok;
        while (std::getline(ss, tok, L',')) {
            int cid = _wtoi(tok.c_str());
            if (cid >= 0 && cid < NUM_PROC_COLS && (g.cfg.proc_col_mask & (1ULL << cid)) && actSet.insert(cid).second) {
                st.active.push_back(cid);
            }
        }
    }
    for (int i = 0; i < NUM_PROC_COLS; ++i) {
        if ((g.cfg.proc_col_mask & (1ULL << i)) && actSet.insert(i).second) st.active.push_back(i);
    }
    if (actSet.insert(0).second) st.active.insert(st.active.begin(), 0);
    for (int i = 0; i < NUM_PROC_COLS; ++i) {
        if (!actSet.count(i)) st.inactive.push_back(i);
    }

    RECT pr{}; GetWindowRect(parent, &pr);
    int dw = 656, dh = 442;
    int dx = pr.left + std::max(20, static_cast<int>((pr.right - pr.left) - dw) / 2);
    int dy = pr.top  + std::max(20, static_cast<int>((pr.bottom - pr.top) - dh) / 2);

    EnableWindow(parent, FALSE);
    HWND hDlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"SMM_ChooseColumnsDlg", L"Choose Columns",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        dx, dy, dw, dh, parent, nullptr, GetModuleHandleW(nullptr), &st);

    MSG m{};
    while (!st.done && IsWindow(hDlg) && GetMessageW(&m, nullptr, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) {
            st.accepted = false; st.done = true; DestroyWindow(hDlg); break;
        }
        if (!IsDialogMessageW(hDlg, &m)) {
            TranslateMessage(&m); DispatchMessageW(&m);
        }
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);

    if (st.accepted && !st.active.empty()) {
        uint64_t newMask = 1ULL;
        std::wostringstream ord;
        for (size_t i = 0; i < st.active.size(); ++i) {
            newMask |= (1ULL << st.active[i]);
            if (i > 0) ord << L",";
            ord << st.active[i];
        }
        g.cfg.proc_col_mask  = newMask;
        g.cfg.proc_col_order = ord.str();
        return true;
    }
    return false;
}

void AutoSizeListViewColumns(HWND lv, const int* weights, int count, int totalW) {
    if (!lv || totalW <= 120) return;
    int avail = totalW - 24;
    int sumW = 0;
    for (int i = 0; i < count; ++i) sumW += weights[i];
    if (sumW <= 0) return;
    SendMessageW(lv, WM_SETREDRAW, FALSE, 0);
    int used = 0;
    for (int i = 0; i < count; ++i) {
        int cw = (i == count - 1) ? std::max(60, avail - used) : std::max(54, avail * weights[i] / sumW);
        ListView_SetColumnWidth(lv, i, cw);
        used += cw;
    }
    SendMessageW(lv, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lv, nullptr, FALSE);
}

void LayoutControls(HWND hwnd) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    HDWP hdwp = BeginDeferWindowPos(80);
    auto place = [&](HWND ctrl, int x, int y, int cw, int ch) {
        if (!ctrl) return;
        if (hdwp) hdwp = DeferWindowPos(hdwp, ctrl, nullptr, x, y, cw, ch, SWP_NOZORDER | SWP_NOACTIVATE);
        else MoveWindow(ctrl, x, y, cw, ch, TRUE);
    };

    place(g.chkAutoClean,  w - 336, 15, 102, 24);
    place(g.btnQuickClean, w - 228, 10, 214, 34);

    int tabX = 14;
    int tabWidths[NUM_TABS] = { 174, 148, 102, 190, 186, 80, 134, 136 };
    int totalTabW = 0;
    for (int i = 0; i < NUM_TABS; ++i) totalTabW += tabWidths[i];
    int availTabW = std::max(400, w - 28 - (NUM_TABS - 1) * 6);
    if (totalTabW > availTabW) {
        double scale = static_cast<double>(availTabW) / static_cast<double>(totalTabW);
        int usedT = 0;
        for (int i = 0; i < NUM_TABS; ++i) {
            tabWidths[i] = (i == NUM_TABS - 1) ? std::max(60, availTabW - usedT) : std::max(58, static_cast<int>(tabWidths[i] * scale));
            usedT += tabWidths[i];
        }
    }
    for (int i = 0; i < NUM_TABS; ++i) { place(g.btnTabs[i], tabX, 112, tabWidths[i], 32); tabX += tabWidths[i] + 6; }

    // Tab 0 (Memory Region Sub-Tabs: All | Monitored Process | Auto-clean)
    int rx = 506, rw = std::max(420, w - rx - 24), pw = (rw - 24) / 5;
    int rtw = (rw - 12) / 3;
    place(g.btnRegTabs[0], rx,               184, rtw, 25);
    place(g.btnRegTabs[1], rx + (rtw + 6),   184, rtw, 25);
    place(g.btnRegTabs[2], rx + 2*(rtw + 6), 184, rw - 2*(rtw + 6), 25);
    place(g.btnPresetAll,  rx,               214, pw, 23);
    place(g.btnPresetBal,  rx + (pw + 6),    214, pw, 23);
    place(g.btnPresetGame, rx + 2*(pw + 6),  214, pw, 23);
    place(g.btnPresetPf,   rx + 3*(pw + 6),  214, pw, 23);
    place(g.btnPresetNone, rx + 4*(pw + 6),  214, pw, 23);
    int cy = 243;
    for (int i = 0; i < 10; ++i) place(g.chkRegions[i], rx, cy + i * 22, rw, 21);
    place(g.chkEmptyAll, rx, cy + 10 * 22, rw, 21);
    place(g.btnRunClean, rx, cy + 11 * 22 + 7, rw, 34);
    place(g.editReport,    rx,  572, rw, std::max(16, h - 606));
    place(g.btnPurgeP0,    26,  h - 66, 214, 28);
    place(g.btnPurgeSbAll, 248, h - 66, 222, 28);

    // Tab 1: Auto-wrap right action toolbar to Row 2 when width < 1395px (zero button collision!)
    place(g.editProcSearch,  w - 294, 154, 280, 26);
    place(g.btnProcExpand,   14,      188, 84,  28);
    place(g.btnProcCollapse, 104,     188, 90,  28);
    place(g.btnProcSelAll,   200,     188, 114, 28);
    place(g.btnProcClear,    320,     188, 78,  28);
    place(g.btnProcExport,   404,     188, 114, 28);
    place(g.btnProcSnapDiff, 524,     188, 96,  28);
    if (w >= 1395) {
        place(g.btnProcClean,    w - 760, 188, 110, 28);
        place(g.btnProcMonitor,  w - 644, 188, 172, 28);
        place(g.btnProcExclude,  w - 466, 188, 144, 28);
        place(g.btnProcRestart,  w - 316, 188, 126, 28);
        g.rcIpBox = RECT{ w - 184, 188, w - 140, 216 };
        place(g.btnProcKill,     w - 130, 188, 116, 28);
        place(g.listProcs,       14,      224, w - 28, h - 254);
    } else {
        int ry2 = 222;
        place(g.btnProcClean,    14,      ry2, 110, 28);
        place(g.btnProcMonitor,  130,     ry2, 172, 28);
        place(g.btnProcExclude,  308,     ry2, 144, 28);
        place(g.btnProcRestart,  458,     ry2, 126, 28);
        g.rcIpBox = RECT{ 590, ry2, 634, ry2 + 28 };
        place(g.btnProcKill,     642,     ry2, 116, 28);
        place(g.listProcs,       14,      258, w - 28, h - 288);
    }

    // Tab 2 CPU toggles (cleanly anchored so Show Kernel Times never clips at 1024px)
    int cpuRight = std::max(760, w - 14);
    place(g.btnPerfOverall, cpuRight - 458, 166, 128, 26);
    place(g.btnPerfLogical, cpuRight - 324, 166, 148, 26);
    place(g.chkPerfKernel,  cpuRight - 170, 168, 166, 22);

    // Tab 3 (Compact when w < 1220 so MONITORED RAM CLEAN toggle card fits cleanly inside card!)
    bool monCompact = (w < 1220);
    if (!monCompact) {
        place(g.comboMonProc,    94,  186, 214, 220);
        place(g.editMonThresh,   468, 186, 72,  26);
        place(g.editMonCooldown, 646, 186, 68,  26);
        place(g.btnMonAdd,       726, 186, 130, 26);
        place(g.btnMonSelAll,    26,  218, 132, 24);
        place(g.btnMonClear,     166, 218, 116, 24);
        place(g.btnMonRemove,    290, 218, 156, 24);
        place(g.btnMonCleanNow,  454, 218, 160, 24);
    } else {
        place(g.comboMonProc,    82,  186, 176, 220);
        place(g.editMonThresh,   364, 186, 56,  26);
        place(g.editMonCooldown, 514, 186, 54,  26);
        place(g.btnMonAdd,       576, 186, 116, 26);
        place(g.btnMonSelAll,    26,  218, 126, 24);
        place(g.btnMonClear,     158, 218, 112, 24);
        place(g.btnMonRemove,    276, 218, 148, 24);
        place(g.btnMonCleanNow,  430, 218, 152, 24);
    }
    place(g.listMonitored,   14,  254, w - 28, h - 284);

    // Tab 4
    place(g.btnExSelAll,   14,  184, 132, 28);
    place(g.btnExClearSel, 154, 184, 118, 28);
    place(g.btnExRemove,   280, 184, 168, 28);
    place(g.btnExClearAll, 456, 184, 152, 28);
    place(g.listExcluded,  14,  220, w - 28, h - 250);

    // Tab 5
    int margin = 14, top = 154, bot = h - 28, midX = w / 2, midY = top + (bot - top) * 63 / 100;
    int c1x = margin + 14, c1w = midX - margin - 34;
    place(g.chkCloseTray,    c1x, top + 30,  c1w, 22);
    place(g.chkMinTray,      c1x, top + 53,  c1w, 22);
    place(g.chkStartMin,     c1x, top + 76,  c1w, 22);
    place(g.chkAlwaysTop,    c1x, top + 99,  c1w, 22);
    place(g.chkCleanStart,   c1x, top + 122, c1w, 22);
    place(g.chkTrayBalloon,  c1x, top + 145, c1w, 22);
    place(g.chkManualPopup,  c1x, top + 168, c1w, 22);
    place(g.chkConfirmClean, c1x, top + 191, c1w, 22);
    place(g.comboTrayMetric, c1x + 158, top + 218, c1w - 166, 120);
    place(g.comboTrayPreset, c1x + 158, top + 250, c1w - 220, 150);
    place(g.editWarnPct,     c1x + 206, top + 284, 58, 22);
    place(g.editDangerPct,   c1x + 346, top + 284, 58, 22);

    int c2x = midX + 20, c2w = w - margin - c2x - 14;
    place(g.chkAutoEnable,  c2x, top + 32,  c2w, 22);
    place(g.editInterval,   c2x + 196, top + 64,  100, 22);
    place(g.comboScope,     c2x + 196, top + 98,  c2w - 204, 120);
    place(g.chkPhysThresh,  c2x, top + 132, c2w, 22);
    place(g.editThreshold,  c2x + 196, top + 162, 100, 22);
    place(g.chkVirtThresh,  c2x, top + 196, c2w, 22);
    place(g.editVirtThresh,   c2x + 196, top + 226, 100, 22);
    place(g.comboRefreshRate, c2x + 196, top + 266, c2w - 204, 150);

    place(g.chkFast1s,       c1x, midY + 34, c1w, 22);
    place(g.chkAuthStartup,  c1x, midY + 58, c1w, 22);
    place(g.chkSkipFullscr,  c1x, midY + 82, c1w, 22);
    int hkChkW = std::max(130, std::min(196, c1w - 278));
    int hkRecW = std::max(160, c1w - hkChkW - 72);
    place(g.chkGlobalHotkey, c1x,                     midY + 106, hkChkW, 22);
    place(g.btnRecordHotkey, c1x + hkChkW + 6,        midY + 104, hkRecW, 24);
    place(g.btnResetHotkey,  c1x + hkChkW + hkRecW + 12, midY + 104, 56, 24);
    place(g.chkForceRing0Ws, c1x, midY + 132, c1w, 22);

    place(g.chkWorkloadProfiles, c2x, midY + 112, c2w, 22);
    place(g.chkCompGovernor,     c2x, midY + 138, c2w, 22);
    int btnY4 = std::max(midY + 166, bot - 44);
    place(g.btnOpenRoot,     c2x,       btnY4, 155, 32);
    place(g.btnSaveSettings, c2x + 168, btnY4, 195, 32);

    // Tab 6
    place(g.comboLogLevel,  95,      158, 120, 120);
    place(g.comboLogEntity, 315,     158, 140, 140);
    place(g.chkLogAutoScr,  468,     160, 108, 22);
    place(g.btnLogRefresh,  w - 418, 156, 114, 28);
    place(g.btnLogFolder,   w - 296, 156, 134, 28);
    place(g.btnLogClear,    w - 154, 156, 140, 28);
    place(g.editLogs,       14,      194, w - 28, h - 224);

    // Tab 7: RAM Analyzer & Leak Hunter + Live Graphs + Apex Toolkit (v9.5.0)
    int lx = 14;
    auto putT7 = [&](HWND hw, int bw) { place(hw, lx, 156, bw, 28); lx += bw + 4; };
    putT7(g.btnLeakScan,         68);
    putT7(g.btnLeakSort,         110);
    putT7(g.btnLeakHandles,      94);
    putT7(g.btnLeakCloseHnd,     84);
    putT7(g.btnLeakBatchRestart, 106);
    putT7(g.btnLeakRestartSvc,   92);
    putT7(g.btnLeakTerminate,    86);
    putT7(g.btnLeakTrimCache,    86);
    putT7(g.btnLeakReset,        82);
    putT7(g.btnLeakDiag,        124);
    place(g.chkLeakWatchdog, lx + 4, 159, std::max(130, w - lx - 18), 22);
    place(g.editLeakTargetGb, 170, 190, 56, 22);
    place(g.btnLeakPreset75,  232, 189, 68, 24);
    place(g.btnLeakPreset80,  304, 189, 68, 24);
    place(g.btnLeakPlan,      378, 189, 98, 24);
    place(g.btnLeakExecPlan,  480, 189, 98, 24);
    int leakSplit = (w - 36) * 54 / 100;
    int leakTblY  = 364;
    int leakTblH  = std::max(150, h - leakTblY - 28);
    place(g.listLeakProcs, 14,                 leakTblY, leakSplit,              leakTblH);
    place(g.listLeakPools, 14 + leakSplit + 8, leakTblY, w - 28 - leakSplit - 8, leakTblH);

    if (hdwp) EndDeferWindowPos(hdwp);
    if (std::abs(w - g.last_layout_w) >= 2) {
        g.last_layout_w = w;
        std::vector<int> procW;
        for (int cid : g.visible_proc_cols) procW.push_back(kProcCols[cid].weight);
        static const int kMonW[8]  = { 17, 7, 9, 27, 14, 9, 8, 9 };
        static const int kExclW[5] = { 13, 18, 37, 17, 15 };
        if (!procW.empty() && !HasSavedProcColWidths()) AutoSizeListViewColumns(g.listProcs, procW.data(), static_cast<int>(procW.size()), w - 28);
        AutoSizeListViewColumns(g.listMonitored, kMonW,  8, w - 28);
        AutoSizeListViewColumns(g.listExcluded,  kExclW, 5, w - 28);
        static const int kLeakPW[8] = { 25, 8, 12, 12, 9, 11, 11, 12 };
        static const int kLeakKW[6] = { 11, 14, 14, 11, 24, 26 };
        int lkHalf = (w - 36) * 54 / 100;
        if (g.listLeakProcs) AutoSizeListViewColumns(g.listLeakProcs, kLeakPW, 8, lkHalf);
        if (g.listLeakPools) AutoSizeListViewColumns(g.listLeakPools, kLeakKW, 6, w - 28 - lkHalf - 8);
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void CreateUI(HWND hwnd) {
    g.hFontTitle  = CreateFontW(20, 0, 0, 0, FW_BOLD,     FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g.hFontBold   = CreateFontW(15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g.hFontNorm   = CreateFontW(15, 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g.hFontSmall  = CreateFontW(13, 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g.hFontMono   = CreateFontW(13, 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
    g.hFontMonoB  = CreateFontW(13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
    g.hBrushRoot  = CreateSolidBrush(COL_ROOT);
    g.hBrushPanel = CreateSolidBrush(COL_PANEL);
    g.hBrushCard  = CreateSolidBrush(COL_CARD);

    auto mkBtn = [&](const wchar_t* txt, int id, bool vis = true) {
        HWND h = CreateWindowW(L"BUTTON", txt, WS_CHILD | (vis ? WS_VISIBLE : 0) | BS_OWNERDRAW,
                               0, 0, 100, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        WNDPROC prev = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(h, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(DarkBtnSubclassProc)));
        if (!g_origBtnProc) g_origBtnProc = prev;
        return h;
    };
    auto mkEdit = [&](const wchar_t* txt, int id, DWORD extra = 0) {
        HWND h = CreateWindowExW(0, L"EDIT", txt, WS_CHILD | WS_BORDER | extra,
                                 0, 0, 100, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        SetWindowTheme(h, L"DarkMode_Explorer", nullptr);
        return h;
    };
    auto setFont = [](HWND h, HFONT f) { SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE); };
    auto styleLV = [&](HWND lv, DWORD exStyle) {
        SetWindowTheme(lv, L"DarkMode_Explorer", nullptr);
        ListView_SetExtendedListViewStyle(lv, exStyle);
        ListView_SetBkColor(lv, COL_PANEL);
        ListView_SetTextBkColor(lv, COL_PANEL);
        ListView_SetTextColor(lv, COL_TEXT);
        setFont(lv, g.hFontNorm);
        ApplyDarkHeader(lv);
    };

    g.btnQuickClean = mkBtn(L"Quick Clean RAM (10/10 Regions)", IDC_BTN_QUICK_CLEAN);
    g.chkAutoClean  = mkBtn(L"Auto-Clean", IDC_CHK_AUTOCLEAN);

    const wchar_t* tabNames[NUM_TABS] = {
        L"Memory Regions + Cleaner", L"Process Memory (0)", L"Performance",
        L"Monitored Auto-Clean (0)", L"Process(es) Excluded (0)", L"Settings", L"TRACE Log Console", L"Leak Hunter"
    };
    for (int i = 0; i < NUM_TABS; ++i) g.btnTabs[i] = mkBtn(tabNames[i], IDC_TAB_BASE + i);

    // Tab 0
    g.btnRegTabs[0] = mkBtn(L"All (10/10)",              IDC_BTN_REGTAB_ALL);
    g.btnRegTabs[1] = mkBtn(L"Monitored Process (1/10)", IDC_BTN_REGTAB_MON);
    g.btnRegTabs[2] = mkBtn(L"Auto-clean (10/10)",       IDC_BTN_REGTAB_AUTO);
    g.btnPresetAll  = mkBtn(L"Check All (0x3FF)", IDC_BTN_PRESET_ALL);
    g.btnPresetBal  = mkBtn(L"Balanced (0x2E7)",  IDC_BTN_PRESET_BAL);
    g.btnPresetGame = mkBtn(L"Fast Gaming",       IDC_BTN_PRESET_GAME);
    g.btnPresetPf   = mkBtn(L"Pagefile Focus",    IDC_BTN_PRESET_PF);
    g.btnPresetNone = mkBtn(L"Uncheck All",       IDC_BTN_PRESET_NONE);
    for (int i = 0; i < 10; ++i) g.chkRegions[i] = mkBtn(kRegions[i].label, IDC_CHK_REG_BASE + i);
    g.chkEmptyAll   = mkBtn(L"Empty all", IDC_CHK_EMPTY_ALL);
    g.btnRunClean   = mkBtn(L"Clean Memory", IDC_BTN_RUN_CLEAN);
    g.btnPurgeP0    = mkBtn(L"Purge Standby P0 Only", IDC_BTN_PURGE_P0);
    g.btnPurgeSbAll = mkBtn(L"Purge All Standby (P0-P7)", IDC_BTN_PURGE_SBALL);
    g.editReport    = CreateWindowExW(0, L"EDIT",
        L"Click 'Clean Memory', 'Quick Clean RAM', or press Ctrl+F1 to execute all checked Parent Memory Regions...",
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
        0, 0, 300, 120, hwnd, reinterpret_cast<HMENU>(IDC_EDIT_REPORT), nullptr, nullptr);
    SetWindowTheme(g.editReport, L"DarkMode_Explorer", nullptr);
    setFont(g.editReport, g.hFontMono);

    // Tab 1
    g.editProcSearch  = mkEdit(L"", IDC_EDIT_PROC_SEARCH, ES_AUTOHSCROLL);
    setFont(g.editProcSearch, g.hFontNorm);
    g.btnProcExpand   = mkBtn(L"Expand All",              IDC_BTN_PROC_EXPAND,   false);
    g.btnProcCollapse = mkBtn(L"Collapse All",            IDC_BTN_PROC_COLLAPSE, false);
    g.btnProcSelAll   = mkBtn(L"Select All (Ctrl+A)",     IDC_BTN_PROC_SELALL,   false);
    g.btnProcClear    = mkBtn(L"Clear Sel",               IDC_BTN_PROC_CLEAR,    false);
    g.btnProcClean    = mkBtn(L"Clean Selected",          IDC_BTN_PROC_CLEAN,    false);
    g.btnProcMonitor  = mkBtn(L"Send to Monitored Clean", IDC_BTN_PROC_MONITOR,  false);
    g.btnProcExclude  = mkBtn(L"Send to Excluded",        IDC_BTN_PROC_EXCLUDE,  false);
    g.btnProcRestart  = mkBtn(L"Restart Process",         IDC_BTN_PROC_RESTART,  false);
    g.btnProcKill     = mkBtn(L"End Task (Del)",          IDC_BTN_PROC_KILL,     false);
    g.btnProcExport   = mkBtn(L"Export CSV/JSON",         IDC_BTN_PROC_EXPORT,   false);
    g.btnProcSnapDiff = mkBtn(L"Snap / Diff",             IDC_BTN_PROC_SNAPDIFF, false);

    g.listProcs = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_OWNERDATA,
                                  0, 0, 500, 300, hwnd, reinterpret_cast<HMENU>(IDC_LIST_PROCESSES), nullptr, nullptr);
    styleLV(g.listProcs, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_HEADERDRAGDROP);
    g.hProcIcons = ImageList_Create(16, 16, ILC_COLOR32 | ILC_MASK, 64, 64);
    if (g.hProcIcons) {
        HICON hDef = LoadIconW(nullptr, IDI_APPLICATION);
        g.default_proc_icon = ImageList_AddIcon(g.hProcIcons, hDef);
        HICON hMon = CreateFunctionBadgeIcon(false);
        HICON hExc = CreateFunctionBadgeIcon(true);
        g.mon_badge_icon  = hMon ? ImageList_AddIcon(g.hProcIcons, hMon) : g.default_proc_icon;
        g.excl_badge_icon = hExc ? ImageList_AddIcon(g.hProcIcons, hExc) : g.default_proc_icon;
        if (hMon) DestroyIcon(hMon);
        if (hExc) DestroyIcon(hExc);
        g.hBmpMonMenu  = CreateFunctionMenuBitmap(false);
        g.hBmpExclMenu = CreateFunctionMenuBitmap(true);
        ListView_SetImageList(g.listProcs, g.hProcIcons, LVSIL_SMALL);
    }
    g.hProcChkIcons = CreateDarkCheckboxImageList();
    if (g.hProcChkIcons) {
        ListView_SetImageList(g.listProcs, g.hProcChkIcons, LVSIL_STATE);
        ListView_SetCallbackMask(g.listProcs, LVIS_STATEIMAGEMASK);
    }
    RebuildProcColumns(1200);

    // Tab 2 CPU view toggles
    g.btnPerfOverall = mkBtn(L"Overall Utilization",     IDC_BTN_PERF_OVERALL, false);
    g.btnPerfLogical = mkBtn(L"Logical Processors Grid", IDC_BTN_PERF_LOGICAL, false);
    g.chkPerfKernel  = mkBtn(L"Show Kernel Times",       IDC_CHK_PERF_KERNEL,  false);

    // Tab 3
    g.comboMonProc    = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWN | WS_VSCROLL, 0, 0, 214, 220, hwnd, reinterpret_cast<HMENU>(IDC_COMBO_MON_PROC), nullptr, nullptr);
    g.editMonThresh   = mkEdit(L"250", IDC_EDIT_MON_THRESH, ES_NUMBER);
    g.editMonCooldown = mkEdit(L"30",  IDC_EDIT_MON_COOLDOWN, ES_NUMBER);
    for (HWND h : { g.comboMonProc, g.editMonThresh, g.editMonCooldown }) setFont(h, g.hFontNorm);
    g.btnMonAdd      = mkBtn(L"+ Add / Update",       IDC_BTN_MON_ADD,       false);
    g.btnMonSelAll   = mkBtn(L"Select All (Ctrl+A)",  IDC_BTN_MON_SELALL,    false);
    g.btnMonClear    = mkBtn(L"Clear Selection",      IDC_BTN_MON_CLEAR,     false);
    g.btnMonRemove   = mkBtn(L"Remove Selected (Del)",IDC_BTN_MON_REMOVE,    false);
    g.btnMonCleanNow = mkBtn(L"Clean Monitored Now",  IDC_BTN_MON_CLEAN_NOW, false);

    g.listMonitored = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | LVS_REPORT | LVS_SHOWSELALWAYS,
                                      0, 0, 500, 300, hwnd, reinterpret_cast<HMENU>(IDC_LIST_MONITORED), nullptr, nullptr);
    styleLV(g.listMonitored, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES | LVS_EX_HEADERDRAGDROP);
    if (g.hProcIcons) ListView_SetImageList(g.listMonitored, g.hProcIcons, LVSIL_SMALL);
    const wchar_t* mCols[8] = { L"[x] Process Name", L"Instances", L"State", L"Full Path (Path+Filename)", L"Total RAM Used", L"Threshold (MB)", L"Cooldown (s)", L"Times Cleaned" };
    const int mWidths[8]    = { 210, 80, 105, 340, 165, 110, 95, 105 };
    for (int i = 0; i < 8; ++i) {
        LVCOLUMNW lvc{ LVCF_TEXT | LVCF_WIDTH, 0, mWidths[i], const_cast<LPWSTR>(mCols[i]), 0, 0, 0, 0, 0, 0, 0 };
        ListView_InsertColumn(g.listMonitored, i, &lvc);
    }

    // Tab 4
    g.btnExSelAll   = mkBtn(L"Select All (Ctrl+A)",  IDC_BTN_EX_SELALL,   false);
    g.btnExClearSel = mkBtn(L"Clear Selection",      IDC_BTN_EX_CLEARSEL, false);
    g.btnExRemove   = mkBtn(L"Remove Selected (Del)",IDC_BTN_EX_REMOVE,   false);
    g.btnExClearAll = mkBtn(L"Clear All Exclusions", IDC_BTN_EX_CLEARALL, false);

    g.listExcluded = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | LVS_REPORT | LVS_SHOWSELALWAYS,
                                     0, 0, 500, 300, hwnd, reinterpret_cast<HMENU>(IDC_LIST_EXCLUDED), nullptr, nullptr);
    styleLV(g.listExcluded, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES | LVS_EX_HEADERDRAGDROP);
    if (g.hProcIcons) ListView_SetImageList(g.listExcluded, g.hProcIcons, LVSIL_SMALL);
    const wchar_t* eCols[5] = { L"[x] Instances", L"Process Name", L"Full Path (Path+Filename)", L"Combined Working Set", L"Excluded Timestamp" };
    const int eWidths[5]    = { 135, 190, 360, 210, 180 };
    for (int i = 0; i < 5; ++i) {
        LVCOLUMNW lvc{ LVCF_TEXT | LVCF_WIDTH, 0, eWidths[i], const_cast<LPWSTR>(eCols[i]), 0, 0, 0, 0, 0, 0, 0 };
        ListView_InsertColumn(g.listExcluded, i, &lvc);
    }

    // Tab 5
    g.chkCloseTray    = mkBtn(L"", IDC_CHK_CLOSE_TRAY,   false);
    g.chkMinTray      = mkBtn(L"", IDC_CHK_MIN_TRAY,     false);
    g.chkStartMin     = mkBtn(L"", IDC_CHK_START_MIN,    false);
    g.chkAlwaysTop    = mkBtn(L"", IDC_CHK_ALWAYS_TOP,   false);
    g.chkCleanStart   = mkBtn(L"", IDC_CHK_CLEAN_START,  false);
    g.chkTrayBalloon  = mkBtn(L"", IDC_CHK_TRAY_BALLOON, false);
    g.chkManualPopup  = mkBtn(L"", IDC_CHK_MANUAL_POPUP, false);
    g.chkConfirmClean = mkBtn(L"", IDC_CHK_CONFIRM_CLEAN,false);

    g.comboTrayMetric = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 240, 120, hwnd, reinterpret_cast<HMENU>(IDC_COMBO_TRAY_METRIC), nullptr, nullptr);
    SendMessageW(g.comboTrayMetric, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Physical RAM Usage % (Digit - Default)"));
    SendMessageW(g.comboTrayMetric, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Virtual / Pagefile Usage %"));
    SendMessageW(g.comboTrayMetric, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Free Physical RAM (GB)"));
    SendMessageW(g.comboTrayMetric, CB_SETCURSEL, g.cfg.tray_metric, 0);

    g.comboTrayPreset = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 240, 160, hwnd, reinterpret_cast<HMENU>(IDC_COMBO_TRAY_PRESET), nullptr, nullptr);
    for (int i = 0; i < 6; ++i) SendMessageW(g.comboTrayPreset, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kTrayPresets[i].name));
    SendMessageW(g.comboTrayPreset, CB_SETCURSEL, g.cfg.tray_preset, 0);

    g.editWarnPct   = mkEdit(std::to_wstring(g.cfg.warn_pct).c_str(),   IDC_EDIT_WARN_PCT,   ES_NUMBER);
    g.editDangerPct = mkEdit(std::to_wstring(g.cfg.danger_pct).c_str(), IDC_EDIT_DANGER_PCT, ES_NUMBER);

    g.chkAutoEnable  = mkBtn(L"", IDC_CHK_AUTO_ENABLE, false);
    g.editInterval   = mkEdit(std::to_wstring(g.cfg.auto_clean_interval_sec).c_str(), IDC_EDIT_INTERVAL, ES_NUMBER);
    g.comboScope     = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 240, 120, hwnd, reinterpret_cast<HMENU>(IDC_COMBO_SCOPE), nullptr, nullptr);
    SendMessageW(g.comboScope, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Both System-Wide and Monitored Processes"));
    SendMessageW(g.comboScope, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"System-Wide Memory Regions Only"));
    SendMessageW(g.comboScope, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Monitored Processes Only"));
    SendMessageW(g.comboScope, CB_SETCURSEL, g.cfg.auto_clean_scope, 0);
    g.chkPhysThresh  = mkBtn(L"", IDC_CHK_PHYS_THRESH, false);
    g.editThreshold  = mkEdit(std::to_wstring(g.cfg.auto_clean_threshold_pct).c_str(), IDC_EDIT_THRESHOLD, ES_NUMBER);
    g.chkVirtThresh  = mkBtn(L"", IDC_CHK_VIRT_THRESH, false);
    g.editVirtThresh = mkEdit(std::to_wstring(g.cfg.virt_threshold_pct).c_str(), IDC_EDIT_VIRT_THRESH, ES_NUMBER);
    g.comboRefreshRate = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 240, 150, hwnd, reinterpret_cast<HMENU>(IDC_COMBO_REFRESH_RATE), nullptr, nullptr);
    SendMessageW(g.comboRefreshRate, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"250 ms (Ultra Fast)"));
    SendMessageW(g.comboRefreshRate, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"500 ms (Fast)"));
    SendMessageW(g.comboRefreshRate, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"1000 ms (1s - Normal)"));
    SendMessageW(g.comboRefreshRate, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"2000 ms (2s - Balanced)"));
    SendMessageW(g.comboRefreshRate, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"5000 ms (5s - Low CPU)"));
    SendMessageW(g.comboRefreshRate, CB_SETCURSEL, RefreshMsToComboIdx(g.cfg.refresh_interval_ms), 0);

    for (HWND h : { g.comboTrayMetric, g.comboTrayPreset, g.editWarnPct, g.editDangerPct,
                    g.editInterval, g.comboScope, g.editThreshold, g.editVirtThresh, g.comboRefreshRate }) setFont(h, g.hFontSmall);

    g.chkFast1s       = mkBtn(L"", IDC_CHK_FAST_1S,       false);
    g.chkAuthStartup  = mkBtn(L"", IDC_CHK_AUTH_STARTUP,  false);
    g.chkSkipFullscr  = mkBtn(L"", IDC_CHK_SKIP_FULLSCR,  false);
    g.chkGlobalHotkey = mkBtn(L"", IDC_CHK_GLOBAL_HOTKEY, false);
    std::wstring initHkCap = L"Record: " + FormatHotkeyLabel(g.cfg.global_hotkey_mods, g.cfg.global_hotkey_vk);
    g.btnRecordHotkey = mkBtn(initHkCap.c_str(), IDC_BTN_RECORD_HOTKEY, false);
    g.btnResetHotkey  = mkBtn(L"Reset", IDC_BTN_RESET_HOTKEY, false);
    g.chkForceRing0Ws = mkBtn(L"", IDC_CHK_FORCE_RING0_WS, false);
    g.chkWorkloadProfiles = mkBtn(L"", IDC_CHK_WORKLOAD_PROFILES, false);
    g.chkCompGovernor     = mkBtn(L"", IDC_CHK_COMP_GOVERNOR,     false);
    g.btnOpenRoot         = mkBtn(L"Open Root Folder",  IDC_BTN_OPEN_ROOT,     false);
    g.btnSaveSettings     = mkBtn(L"Save All Settings", IDC_BTN_SAVE_SETTINGS, false);

    // Tab 6
    g.comboLogLevel  = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 120, 120, hwnd, reinterpret_cast<HMENU>(IDC_COMBO_LOG_LEVEL), nullptr, nullptr);
    SendMessageW(g.comboLogLevel, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"TRACE"));
    SendMessageW(g.comboLogLevel, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"INFO"));
    SendMessageW(g.comboLogLevel, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"WARN"));
    SendMessageW(g.comboLogLevel, CB_SETCURSEL, 0, 0);

    g.comboLogEntity = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 140, 140, hwnd, reinterpret_cast<HMENU>(IDC_COMBO_LOG_ENTITY), nullptr, nullptr);
    SendMessageW(g.comboLogEntity, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"ALL"));
    SendMessageW(g.comboLogEntity, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Authority"));
    SendMessageW(g.comboLogEntity, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"CleanMemory"));
    SendMessageW(g.comboLogEntity, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Process"));
    SendMessageW(g.comboLogEntity, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Monitored"));
    SendMessageW(g.comboLogEntity, CB_SETCURSEL, 0, 0);
    setFont(g.comboLogLevel, g.hFontSmall); setFont(g.comboLogEntity, g.hFontSmall);

    g.chkLogAutoScr = mkBtn(L"Auto-Scroll",      IDC_CHK_LOG_AUTOSCR, false);
    g.btnLogRefresh = mkBtn(L"Refresh Logs",     IDC_BTN_LOG_REFRESH, false);
    g.btnLogFolder  = mkBtn(L"Open Log Folder",  IDC_BTN_LOG_FOLDER,  false);
    g.btnLogClear   = mkBtn(L"Clear Console",    IDC_BTN_LOG_CLEAR,   false);
    g.editLogs      = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
                                      0, 0, 400, 300, hwnd, reinterpret_cast<HMENU>(IDC_EDIT_LOGS), nullptr, nullptr);
    SetWindowTheme(g.editLogs, L"DarkMode_Explorer", nullptr);
    setFont(g.editLogs, g.hFontMono);

    // Tab 7: RAM Analyzer & Leak Hunter + Live Graphs + Apex Toolkit (v9.5.0)
    g.btnLeakScan         = mkBtn(L"Scan",           IDC_BTN_LEAK_SCAN,          false);
    g.btnLeakSort         = mkBtn(L"Sort: Phys RAM", IDC_BTN_LEAK_SORT,          false);
    g.btnLeakHandles      = mkBtn(L"Inspect Hnd",    IDC_BTN_LEAK_HANDLES,       false);
    g.btnLeakCloseHnd     = mkBtn(L"Close Hnd",      IDC_BTN_LEAK_CLOSE_HND,     false);
    g.btnLeakBatchRestart = mkBtn(L"Batch Restart",  IDC_BTN_LEAK_BATCH_RESTART, false);
    g.btnLeakRestartSvc   = mkBtn(L"Restart Svc",    IDC_BTN_LEAK_RESTART_SVC,   false);
    g.btnLeakTerminate    = mkBtn(L"Terminate",      IDC_BTN_LEAK_TERMINATE,     false);
    g.btnLeakTrimCache    = mkBtn(L"Trim Cache",     IDC_BTN_LEAK_TRIMCACHE,     false);
    g.btnLeakReset        = mkBtn(L"Reset Base",     IDC_BTN_LEAK_RESET,         false);
    g.chkLeakWatchdog     = mkBtn(L"",               IDC_CHK_LEAK_WATCHDOG,      false);
    g.editLeakTargetGb    = mkEdit(L"", IDC_EDIT_LEAK_TARGET_GB, ES_AUTOHSCROLL);
    setFont(g.editLeakTargetGb, g.hFontSmall);
    g.btnLeakPreset75     = mkBtn(L"75% Free",       IDC_BTN_LEAK_PRESET_75,     false);
    g.btnLeakPreset80     = mkBtn(L"80% Free",       IDC_BTN_LEAK_PRESET_80,     false);
    g.btnLeakPlan         = mkBtn(L"Plan Reclaim",   IDC_BTN_LEAK_PLAN,          false);
    g.btnLeakExecPlan     = mkBtn(L"Execute Plan",   IDC_BTN_LEAK_EXEC_PLAN,     false);
    g.btnLeakDiag         = mkBtn(L"Leak Chain Diag", IDC_BTN_LEAK_DIAG,         false);

    g.listLeakProcs = CreateWindowExW(0, WC_LISTVIEWW, L"",
        WS_CHILD | LVS_REPORT | LVS_SHOWSELALWAYS,
        0, 0, 400, 300, hwnd, reinterpret_cast<HMENU>(IDC_LIST_LEAK_PROCS), nullptr, nullptr);
    styleLV(g.listLeakProcs, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    const wchar_t* leakPCols[] = { L"Process (Check for Batch)", L"PID", L"Phys RAM", L"Priv WS", L"% RAM", L"Handles", L"NonPaged", L"Risk" };
    for (int i = 0; i < 8; ++i) {
        LVCOLUMNW c{}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.cx = (i == 0 ? 150 : 75);
        c.pszText = const_cast<LPWSTR>(leakPCols[i]);
        ListView_InsertColumn(g.listLeakProcs, i, &c);
    }

    g.listLeakPools = CreateWindowExW(0, WC_LISTVIEWW, L"",
        WS_CHILD | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        0, 0, 400, 300, hwnd, reinterpret_cast<HMENU>(IDC_LIST_LEAK_POOLS), nullptr, nullptr);
    styleLV(g.listLeakPools, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    const wchar_t* leakKCols[] = { L"Pool Tag", L"NonPaged", L"Paged", L"Allocs", L"Driver (.sys & Version)", L"Subsystem Hint" };
    for (int i = 0; i < 6; ++i) {
        LVCOLUMNW c{}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.cx = (i >= 4 ? 175 : 75);
        c.pszText = const_cast<LPWSTR>(leakKCols[i]);
        ListView_InsertColumn(g.listLeakPools, i, &c);
    }

    UpdateCleanButtonLabels();
    SwitchTab(0);
}

struct StartupWarmupPayload { HardwareTelemetry hw; std::vector<ProcessItem> procs; };
static UINT g_wmTaskbarCreated = 0;

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (g_wmTaskbarCreated != 0 && msg == g_wmTaskbarCreated) {
        g.tray_added = false;
        UpdateTrayIcon();
        LogEvent(LogLevel::INFO, L"TRAY", L"Explorer restarted (TaskbarCreated) -> restored system tray icon automatically.");
        return 0;
    }
    switch (msg) {
    case WM_CREATE: {
        g.hwnd = hwnd;
        g.auth_anim_pos = static_cast<float>(g.auth.permission_stage) * 0.5f;
        g.hwndIpPopup = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            L"SMMIpPopupClass", L"", WS_POPUP,
            0, 0, 380, 114, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr
        );
        g.mon_anim_pos  = g.cfg.monitored_clean_enabled ? 1.0f : 0.0f;
        CreateUI(hwnd);
        LayoutControls(hwnd);
        uint64_t tCreate0 = GetTickCount64();
        g.stats = QueryMemoryStats();
        UpdateTabLabels();
        g.perf_last_sample_ms = GetTickCount64(); g.hist_cpu.push_back(g.stats.cpu_pct);
        g.hist_kern.push_back(g.stats.cpu_kernel_pct);
        g.hist_phys.push_back(g.stats.phys_pct);
        g.hist_disk.push_back(0.0);
        g.hist_net.push_back(0.0);
        g.hist_gpu.push_back(0.0);
        g.hist_page.push_back(g.stats.page_pct);

        // v9.5.0 FIX (#20): Offload slow GPU_PDH init (1.3-3.4s) & initial 400-process scan (0.7-3.5s)
        // to an async background thread so the GUI window appears in < 250 ms!
        HANDLE hWarm = CreateThread(nullptr, 0, [](LPVOID pHwnd) -> DWORD {
            HWND target = static_cast<HWND>(pHwnd);
            try {
                uint64_t tW0 = GetTickCount64();
                ScopedThreadAuthority auth;
                auto* payload = new StartupWarmupPayload{};
                payload->hw    = QueryHardwareTelemetry();
                payload->procs = EnumerateProcessesHierarchical();
                uint64_t msW = GetTickCount64() - tW0;
                LogEvent(LogLevel::INFO, L"STARTUP", L"Async telemetry warmup completed in " + std::to_wstring(msW) +
                         L" ms (" + std::to_wstring(payload->procs.size()) + L" procs).");
                if (!g_shutting_down.load(std::memory_order_relaxed) && target && IsWindow(target)) {
                    if (!PostMessageW(target, WM_STARTUP_DATA_READY, 0, reinterpret_cast<LPARAM>(payload))) {
                        delete payload;
                    }
                } else {
                    delete payload;
                }
            } catch (...) {}
            return 0;
        }, hwnd, 0, nullptr);
        if (hWarm) CloseHandle(hWarm);
        uint64_t initMs = GetTickCount64() - tCreate0;
        LogEvent(LogLevel::INFO, L"STARTUP", L"Cold GUI WM_CREATE ready in " + std::to_wstring(initMs) + L" ms (async warmup dispatched).");
        g_wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        if (g_wmTaskbarCreated) {
            ChangeWindowMessageFilterEx(hwnd, g_wmTaskbarCreated, MSGFLT_ALLOW, nullptr);
        }
        UpdateTrayIcon();
        SyncGlobalHotkey(hwnd);
        if (g.cfg.always_on_top) SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        if (g.cfg.clean_on_startup) StartAsyncClean(g.cfg.mask, L"Startup Clean", false);
        g.last_autoclean_ms = GetTickCount64();
        ApplyRefreshTimer(hwnd);
        SetTimer(hwnd, TIMER_ANIM, 16, nullptr);
        return 0;
    }

    case WM_STARTUP_DATA_READY: {
        auto* payload = reinterpret_cast<StartupWarmupPayload*>(lParam);
        if (payload) {
            g.hw = std::move(payload->hw);
            g.processes = std::move(payload->procs);
            delete payload;
            SortProcessesByColumn();
            UpdateTabLabels();
            RebuildVisibleProcRows();
            if (g.active_tab == 1) PopulateProcessList();
            else if (g.active_tab == 3) { PopulateMonitoredProcessDropdown(); PopulateMonitoredList(); }
            else if (g.active_tab == 4) PopulateExcludedList();
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_HOTKEY:
        if (wParam == HOTKEY_QUICK_CLEAN)
            StartAsyncClean(g.cfg.mask, L"Global Hotkey (" + FormatHotkeyLabel(g.cfg.global_hotkey_mods, g.cfg.global_hotkey_vk) + L")", false);
        return 0;

    case WM_DRAWITEM:
        HandleDrawItem(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
        return TRUE;

    case WM_LBUTTONDOWN: {
        POINT pt{ static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
        if (PtInRect(&g.rcAuthCard, pt)) {
            int cw = std::max(1, static_cast<int>(g.rcAuthCard.right - g.rcAuthCard.left));
            int relX = pt.x - g.rcAuthCard.left;
            int targetStage = (relX < cw / 3) ? 0 : ((relX < (2 * cw) / 3) ? 1 : 2);
            SwitchPermissionStage(targetStage);
            return 0;
        }
        if (g.active_tab == 7 && g.listLeakProcs) {
            for (int i = 0; i < 6; ++i) {
                if (g.leak_bar_pids[i] != 0 && PtInRect(&g.leak_bar_rects[i], pt)) {
                    DWORD targetPid = g.leak_bar_pids[i];
                    int cnt = ListView_GetItemCount(g.listLeakProcs);
                    for (int r = 0; r < cnt; ++r) {
                        LVITEMW li{}; li.mask = LVIF_PARAM; li.iItem = r;
                        if (ListView_GetItem(g.listLeakProcs, &li) && static_cast<DWORD>(li.lParam) == targetPid) {
                            ListView_SetItemState(g.listLeakProcs, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
                            ListView_SetItemState(g.listLeakProcs, r, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                            ListView_EnsureVisible(g.listLeakProcs, r, FALSE);
                            SetFocus(g.listLeakProcs);
                            SetStatusToast(L"Selected PID " + std::to_wstring(targetPid) + L" from Physical RAM chart.");
                            return 0;
                        }
                    }
                }
            }
        }
        if (g.active_tab == 1 && PtInRect(&g.rcIpBox, pt)) {
            g.cfg.restart_inherit_privs = !g.cfg.restart_inherit_privs;
            SaveAppConfig(g.cfg);
            SetStatusToast(g.cfg.restart_inherit_privs
                ? L"IP (Inherit Privileges) ENABLED - Restart Process will inherit active permissions."
                : L"IP (Inherit Privileges) DISABLED - Restart Process will safely launch as Standard User.");
            RECT inv{ g.rcIpBox.left - 8, g.rcIpBox.top - 8, g.rcIpBox.right + 8, g.rcIpBox.bottom + 8 };
            InvalidateRect(hwnd, &inv, FALSE);
            if (g.hwndIpPopup && g.ip_popup_visible) InvalidateRect(g.hwndIpPopup, nullptr, FALSE);
            return 0;
        }
        if (g.active_tab == 3 && PtInRect(&g.rcMonSliderCard, pt)) {
            g.cfg.monitored_clean_enabled = !g.cfg.monitored_clean_enabled;
            SaveAppConfig(g.cfg);
            LogEvent(LogLevel::INFO, L"MON_CLEAN",
                     std::wstring(L"Monitored Process RAM Cleaning -> ") + (g.cfg.monitored_clean_enabled ? L"ENABLED" : L"DISABLED"));
            SetStatusToast(g.cfg.monitored_clean_enabled
                ? L"Monitored Process RAM Cleaning ENABLED."
                : L"Monitored Process RAM Cleaning DISABLED.");
            InvalidateRect(hwnd, &g.rcMonSliderCard, FALSE);
            return 0;
        }
        if (g.active_tab == 2) {
            for (int i = 0; i < 6; ++i) {
                if (PtInRect(&g.rcPerfSidebar[i], pt)) {
                    g.active_perf = i;
                    bool perfCpu = (g.active_perf == 0);
                    ShowWindow(g.btnPerfOverall, perfCpu ? SW_SHOW : SW_HIDE);
                    ShowWindow(g.btnPerfLogical, perfCpu ? SW_SHOW : SW_HIDE);
                    ShowWindow(g.chkPerfKernel,  perfCpu ? SW_SHOW : SW_HIDE);
                    RECT rc{}; GetClientRect(hwnd, &rc);
                    RECT perfRc{ 0, 150, rc.right, rc.bottom };
                    InvalidateRect(hwnd, &perfRc, FALSE);
                    return 0;
                }
            }
            if (g.active_perf == 3) {
                for (size_t i = 0; i < g.rcAdapterPills.size(); ++i) {
                    if (PtInRect(&g.rcAdapterPills[i], pt)) {
                        g.active_net_adapter = static_cast<int>(i) - 1;
                        g.active_net_ifindex = (g.active_net_adapter >= 0 && static_cast<size_t>(g.active_net_adapter) < g.hw.adapters.size())
                            ? g.hw.adapters[g.active_net_adapter].if_index : 0;
                        RECT rc{}; GetClientRect(hwnd, &rc);
                        RECT perfRc{ 280, 150, rc.right, rc.bottom };
                        InvalidateRect(hwnd, &perfRc, FALSE);
                        return 0;
                    }
                }
            } else if (g.active_perf == 4) {
                for (size_t i = 0; i < g.rcGpuPills.size(); ++i) {
                    if (PtInRect(&g.rcGpuPills[i], pt)) {
                        g.active_gpu_idx = static_cast<int>(i);
                        RECT rc{}; GetClientRect(hwnd, &rc);
                        RECT perfRc{ 280, 150, rc.right, rc.bottom };
                        InvalidateRect(hwnd, &perfRc, FALSE);
                        return 0;
                    }
                }
            }
        }
        break;
    }

    case WM_MOUSEMOVE: {
        POINT pt{ static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
        if (g.active_tab == 1 && PtInRect(&g.rcIpBox, pt)) {
            if (g.ip_popup_visible && (pt.x != g.ip_hover_pt.x || pt.y != g.ip_hover_pt.y)) {
                if (g.hwndIpPopup) ShowWindow(g.hwndIpPopup, SW_HIDE);
                g.ip_popup_visible = false;
                g.ip_hover_pt = pt;
                SetTimer(hwnd, TIMER_IP_HOVER, 1000, nullptr);
            } else if (!g.ip_hover_tracking) {
                g.ip_hover_tracking = true;
                g.ip_hover_pt = pt;
                SetTimer(hwnd, TIMER_IP_HOVER, 1000, nullptr);
                TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
            }
        } else if (g.ip_hover_tracking || g.ip_popup_visible) {
            KillTimer(hwnd, TIMER_IP_HOVER);
            g.ip_hover_tracking = false;
            if (g.ip_popup_visible && g.hwndIpPopup) {
                ShowWindow(g.hwndIpPopup, SW_HIDE);
                g.ip_popup_visible = false;
            }
        }
        break;
    }

    case WM_MOUSELEAVE: {
        KillTimer(hwnd, TIMER_IP_HOVER);
        g.ip_hover_tracking = false;
        if (g.ip_popup_visible && g.hwndIpPopup) {
            ShowWindow(g.hwndIpPopup, SW_HIDE);
            g.ip_popup_visible = false;
        }
        break;
    }

    case WM_SETCURSOR: {
        POINT pt{}; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
        if (PtInRect(&g.rcAuthCard, pt)) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
        if (g.active_tab == 1 && PtInRect(&g.rcIpBox, pt)) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
        if (g.active_tab == 3 && PtInRect(&g.rcMonSliderCard, pt)) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
        if (g.active_tab == 2) {
            for (int i = 0; i < 6; ++i) if (PtInRect(&g.rcPerfSidebar[i], pt)) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
            for (const auto& r : g.rcAdapterPills) if (PtInRect(&r, pt)) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
        }
        break;
    }

    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) HideIpPopupIfVisible();
        break;
    case WM_ACTIVATEAPP:
        if (!wParam) HideIpPopupIfVisible();
        break;
    case WM_KILLFOCUS:
        HideIpPopupIfVisible();
        break;

    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) {
            HideIpPopupIfVisible();
            if (g.cfg.minimize_to_tray) { ShowWindow(hwnd, SW_HIDE); return 0; }
        }
        LayoutControls(hwnd);
        return 0;

    case WM_ERASEBKGND: return 1;
    case WM_PAINT:      PaintWindow(hwnd); return 0;

    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, COL_TEXT);
        SetBkColor(hdc, COL_CARD);
        return reinterpret_cast<LRESULT>(g.hBrushCard);
    }

    case WM_TIMER:
        if (wParam == TIMER_ANIM) {
            float target = static_cast<float>(g.auth.permission_stage) * 0.5f;
            if (std::fabs(g.auth_anim_pos - target) > 0.01f) {
                g.auth_anim_pos += (target - g.auth_anim_pos) * 0.25f;
                if (std::fabs(g.auth_anim_pos - target) <= 0.02f) g.auth_anim_pos = target;
                InvalidateRect(hwnd, &g.rcAuthCard, FALSE);
            }
            float monTarget = g.cfg.monitored_clean_enabled ? 1.0f : 0.0f;
            if (std::fabs(g.mon_anim_pos - monTarget) > 0.01f) {
                g.mon_anim_pos += (monTarget - g.mon_anim_pos) * 0.25f;
                if (std::fabs(g.mon_anim_pos - monTarget) <= 0.02f) g.mon_anim_pos = monTarget;
                if (g.active_tab == 3) InvalidateRect(hwnd, &g.rcMonSliderCard, FALSE);
            }
            // Watchdog: if IP popup is visible, verify mouse is still inside rcIpBox & window is visible
            if (g.ip_popup_visible) {
                POINT cur{}; GetCursorPos(&cur);
                POINT cli = cur; ScreenToClient(hwnd, &cli);
                if (!IsWindowVisible(hwnd) || IsIconic(hwnd) || g.active_tab != 1 || !PtInRect(&g.rcIpBox, cli)) {
                    HideIpPopupIfVisible();
                }
            }
        } else if (wParam == TIMER_TELEMETRY) {
            g.stats = QueryMemoryStats();
            g.hw    = QueryHardwareTelemetry();
            g.perf_last_sample_ms = GetTickCount64(); g.hist_cpu.push_back(g.stats.cpu_pct);
            g.hist_kern.push_back(g.stats.cpu_kernel_pct);
            g.hist_phys.push_back(g.stats.phys_pct);
            g.hist_disk.push_back(g.hw.disk_active_pct);
            g.hist_net.push_back(g.hw.net_util_pct);
            g.hist_gpu.push_back(g.hw.gpu_vram_pct);
            g.hist_page.push_back(g.stats.page_pct);
            for (auto* dq : { &g.hist_cpu, &g.hist_kern, &g.hist_phys, &g.hist_disk, &g.hist_net, &g.hist_gpu, &g.hist_page })
                if (dq->size() > 60) dq->pop_front();
            UpdateTrayIcon();

            uint64_t nowMs = GetTickCount64();
            // Apex #3: Evaluate Intelligent Game / Workload Profile every 5 seconds
            if (g.cfg.workload_profiles_enabled) {
                if (g.last_profile_eval_ms == 0 || (nowMs - g.last_profile_eval_ms) >= 5000ULL) {
                    g.last_profile_eval_ms = nowMs;
                    auto prevProf = g.active_profile.active_profile;
                    g.active_profile = EvaluateWorkloadProfile(
                        g.processes, g.cfg.mask_autoclean, g.cfg.force_ring0_ws,
                        g.cfg.auto_clean_interval_sec, g.cfg.game_profile_procs, g.cfg.recorder_profile_procs);
                    if (g.active_profile.active_profile != prevProf) {
                        LogEvent(LogLevel::INFO, L"PROFILE",
                                 L"Switched Workload Profile -> " + g.active_profile.profile_label +
                                 (g.active_profile.matched_trigger.empty() ? L"" : (L" (Trigger=" + g.active_profile.matched_trigger + L")")) +
                                 L" PausePeriodic=" + (g.active_profile.pause_periodic_clean ? L"ON" : L"OFF"));
                    }
                }
            } else {
                g.active_profile = WorkloadProfileState{};
                g.active_profile.profile_label          = L"Standard";
                g.active_profile.effective_mask         = g.cfg.mask_autoclean;
                g.active_profile.effective_force_ring0  = g.cfg.force_ring0_ws;
                g.active_profile.effective_interval_sec = g.cfg.auto_clean_interval_sec;
            }

            // v9.5.0 FIX (#34): BG_DRAIN UI Watchdog — guarantees buttons never stay permanently stuck
            if (g.bg_drain_active && !g.cleaning.load() && g.bg_drain_start_ms > 0) {
                uint64_t bgAge = nowMs - g.bg_drain_start_ms;
                if ((bgAge >= 12000ULL && !IsBgDrainActive()) || bgAge >= 25000ULL) {
                    LogEvent(LogLevel::WARN, L"WATCHDOG", L"BG_DRAIN UI watchdog triggered after " + std::to_wstring(bgAge) + L" ms — restoring interactive Clean controls.");
                    PostMessageW(hwnd, WM_BG_DRAIN_DONE, 0, 0);
                }
            }

            // Apex #5 + v9.5.0 FIX (#35): Non-blocking background Memory Compression Store Auto-Governor
            // Never blocks the Win32 GUI main thread and never collides with active CleanMemory or BG_DRAIN.
            if (g.cfg.comp_governor_enabled && !g.cleaning.load() && !g.bg_drain_active && !IsBgDrainActive() &&
                !g.comp_gov_busy.load(std::memory_order_acquire) && !g.active_profile.pause_periodic_clean &&
                (g.last_comp_gov_ms == 0 || (nowMs - g.last_comp_gov_ms) >= 15000ULL)) {
                g.last_comp_gov_ms = nowMs;
                bool expGovUi = false;
                if (g.comp_gov_busy.compare_exchange_strong(expGovUi, true, std::memory_order_acq_rel)) {
                    struct GovUiJob { uint32_t ws_mb; double ratio_pct; };
                    auto* gj = new GovUiJob{ g.cfg.comp_governor_ws_mb, static_cast<double>(g.cfg.comp_governor_ratio_pct) };
                    HANDLE hGov = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD {
                        auto* j = static_cast<GovUiJob*>(p);
                        uint32_t wsMb = j->ws_mb; double rPct = j->ratio_pct; delete j;
                        try {
                            if (!g_shutting_down.load(std::memory_order_relaxed)) {
                                int64_t govFreed = 0;
                                RunCompressionGovernorTick(wsMb, rPct, &govFreed, nullptr);
                            }
                        } catch (...) {}
                        g.comp_gov_busy.store(false, std::memory_order_release);
                        return 0;
                    }, gj, 0, nullptr);
                    if (hGov) CloseHandle(hGov); else { delete gj; g.comp_gov_busy.store(false, std::memory_order_release); }
                }
            }

            bool skipFs = g.cfg.skip_fullscreen_game && IsFullscreenAppActive();
            if (!skipFs && !g.cleaning.load()) {
                uint32_t effMask = g.cfg.workload_profiles_enabled ? g.active_profile.effective_mask : g.cfg.mask_autoclean;
                int effInterval  = g.cfg.workload_profiles_enabled ? g.active_profile.effective_interval_sec : g.cfg.auto_clean_interval_sec;
                if (g.cfg.monitored_clean_enabled && (g.cfg.auto_clean_scope == 0 || g.cfg.auto_clean_scope == 2)) {
                    EvaluateMonitoredProcesses(false);
                }
                if ((g.cfg.auto_clean_scope == 0 || g.cfg.auto_clean_scope == 1) && effMask != 0) {
                    bool threshCooldownOk = (g.last_threshold_clean_ms == 0 || (nowMs - g.last_threshold_clean_ms) >= 30000ULL);
                    if (threshCooldownOk && g.cfg.phys_threshold_enabled && g.stats.phys_pct >= static_cast<double>(g.cfg.auto_clean_threshold_pct)) {
                        g.last_threshold_clean_ms = nowMs;
                        g.auto_clean_countdown = effInterval;
                        StartAsyncClean(effMask, L"Auto-Clean (Physical RAM Threshold)", false);
                    } else if (threshCooldownOk && g.cfg.virt_threshold_enabled && g.stats.page_pct >= static_cast<double>(g.cfg.virt_threshold_pct)) {
                        g.last_threshold_clean_ms = nowMs;
                        g.auto_clean_countdown = effInterval;
                        StartAsyncClean(effMask, L"Auto-Clean (Virtual RAM Threshold)", false);
                    } else if (g.cfg.auto_clean_enabled && !g.active_profile.pause_periodic_clean) {
                        if (nowMs - g.last_autoclean_ms >= static_cast<uint64_t>(effInterval) * 1000ULL) {
                            g.last_autoclean_ms = nowMs;
                            g.auto_clean_countdown = effInterval;
                            StartAsyncClean(effMask, L"Auto-Clean (Periodic Timer)", false);
                        }
                    }
                }
            }

            RECT rc{}; GetClientRect(hwnd, &rc);
            RECT topCards{ 0, 50, rc.right, 108 };
            InvalidateRect(hwnd, &topCards, FALSE);
            if (g.active_tab == 0) {
                RECT lt{ 14, 154, 484, rc.bottom - 28 }; InvalidateRect(hwnd, &lt, FALSE);
                for (int i = 0; i < 10; ++i) if (g.chkRegions[i]) InvalidateRect(g.chkRegions[i], nullptr, FALSE);
            }
            else if (g.active_tab == 1) {
                int ticksNeeded = (g.cfg.refresh_interval_ms < 500) ? 2 : 1;
                if (++g.proc_refresh_tick >= ticksNeeded) {
                    g.proc_refresh_tick = 0;
                    PopulateProcessList();
                }
            }
            else if (g.active_tab == 2) { RECT pa{ 14, 154, rc.right - 14, rc.bottom - 28 }; InvalidateRect(hwnd, &pa, FALSE); }
            else if (g.active_tab == 3) {
                uint64_t nowMon = GetTickCount64();
                if (g.processes.empty() || (nowMon - g.last_proc_enum_ms) >= 2000ULL) {
                    g.processes = EnumerateProcessesHierarchical();
                    g.last_proc_enum_ms = nowMon;
                }
                PopulateMonitoredList();
            }
        } else if (wParam == TIMER_CLEAN_COUNTDOWN) {
            if (g.clean_ui_active && g.active_tab == 0) {
                for (int i = 0; i < 10; ++i) if (g.chkRegions[i]) InvalidateRect(g.chkRegions[i], nullptr, FALSE);
            } else if (!g.clean_ui_active) {
                KillTimer(hwnd, TIMER_CLEAN_COUNTDOWN);
            }
        } else if (wParam == TIMER_IP_HOVER) {
            KillTimer(hwnd, TIMER_IP_HOVER);
            POINT cur{}; GetCursorPos(&cur);
            POINT cli = cur; ScreenToClient(hwnd, &cli);
            if (g.active_tab == 1 && PtInRect(&g.rcIpBox, cli) && g.hwndIpPopup) {
                g.ip_hover_pt = cli;
                int px = cur.x - 160;
                int py = cur.y + 18;
                MONITORINFO mi{}; mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(MonitorFromPoint(cur, MONITOR_DEFAULTTONEAREST), &mi)) {
                    if (px + 380 > mi.rcWork.right - 8) px = mi.rcWork.right - 388;
                    if (px < mi.rcWork.left + 8) px = mi.rcWork.left + 8;
                    if (py + 114 > mi.rcWork.bottom - 8) py = cur.y - 124;
                }
                SetWindowPos(g.hwndIpPopup, HWND_TOPMOST, px, py, 380, 114, SWP_NOACTIVATE | SWP_SHOWWINDOW);
                InvalidateRect(g.hwndIpPopup, nullptr, FALSE);
                g.ip_popup_visible = true;
            }
        } else if (wParam == TIMER_PERF_60FPS) {
            if (g.active_tab == 2 && IsWindowVisible(hwnd) && !IsIconic(hwnd)) {
                RECT rc{}; GetClientRect(hwnd, &rc);
                RECT pa{ 14, 154, rc.right - 14, rc.bottom - 28 };
                InvalidateRect(hwnd, &pa, FALSE);
            }
        }
        return 0;

    case WM_REGION_PROGRESS: {
        int ridx  = static_cast<int>(LOWORD(wParam));
        int state = static_cast<int>(HIWORD(wParam));
        double elMs = static_cast<double>(lParam);
        if (ridx >= 0 && ridx < 10) {
            g.reg_clean_state[ridx] = state;
            if (state == 1) g.reg_start_ms[ridx] = GetTickCount64();
            else if (state == 2 && elMs > 10.0) g.reg_ema_ms[ridx] = g.reg_ema_ms[ridx] * 0.5 + elMs * 0.5;
            if (g.active_tab == 0 && g.chkRegions[ridx]) InvalidateRect(g.chkRegions[ridx], nullptr, FALSE);
        }
        return 0;
    }

    case WM_CLEAN_COMPLETE: {
        bool waitingBg = (wParam != 0) && g.bg_drain_active;
        // v9.5.0 Sub-1-Second Non-Blocking UX (#38): Re-enable Clean controls immediately once the <1s foreground
        // sweep finishes (BG_DRAIN runs in parallel in background and safely coalesces if triggered again — zero 25s lockout!).
        EnableWindow(g.btnQuickClean, TRUE); EnableWindow(g.btnRunClean, TRUE);
        if (g.btnPurgeP0) EnableWindow(g.btnPurgeP0, TRUE);
        if (g.btnPurgeSbAll) EnableWindow(g.btnPurgeSbAll, TRUE);
        UpdateCleanButtonLabels();
        g.clean_ui_active = false;
        if (!waitingBg) {
            g.bg_drain_active = false;
            g.bg_drain_start_ms = 0;
        }
        KillTimer(hwnd, TIMER_CLEAN_COUNTDOWN);
        std::wstring text; CleanReport repCopy{}; bool hasRep = false;
        AcquireSRWLockShared(&g.report_lock);
        if (g.has_report) { repCopy = g.last_report; text = FormatReportText(repCopy); hasRep = true; }
        ReleaseSRWLockShared(&g.report_lock);
        if (hasRep) {
            if (repCopy.phys_freed > 0) g.lifetime_freed_bytes += repCopy.phys_freed;
            SetWindowTextW(g.editReport, text.c_str());
            if (!g.last_clean_was_manual && g.cfg.show_tray_balloon) {
                std::wstring msgB = L"Freed " + FormatBytes(repCopy.phys_freed) + L" Physical RAM | Standby Purged: " +
                                    FormatBytes(repCopy.standby_freed) + L" (" + std::to_wstring(static_cast<int>(repCopy.total_ms)) + L" ms)";
                UpdateTrayIcon(L"System Memory Manager v9.5.0", msgB);
            }
            if (g.last_clean_was_manual && g.cfg.show_manual_popup)
                MessageBoxW(hwnd, text.c_str(), L"Clean Memory - Execution Report", MB_OK | MB_ICONINFORMATION);
        }
        g.stats = QueryMemoryStats(); UpdateTrayIcon();
        if (g.cfg.fast_1s_mode && g.stats.modified_bytes > 256ULL * 1024ULL * 1024ULL) {
            SetStatusToast(L"Foreground clean done; draining " + FormatBytes(static_cast<int64_t>(g.stats.modified_bytes)) + L" Modified Pages in background...");
        } else {
            SetStatusToast(L"Clean complete: RAM " + FormatPercent(g.stats.phys_pct, 0) + L" (" + FormatBytes(static_cast<int64_t>(g.stats.phys_used)) + L" used).");
        }
        RECT rc{}; GetClientRect(hwnd, &rc);
        RECT topCards{ 0, 50, rc.right, 108 }; RECT bot{ 0, rc.bottom - 26, rc.right, rc.bottom };
        InvalidateRect(hwnd, &topCards, FALSE); InvalidateRect(hwnd, &bot, FALSE);
        if (g.active_tab == 0) { RECT lt{ 14, 154, 484, rc.bottom - 28 }; InvalidateRect(hwnd, &lt, FALSE); }
        return 0;
    }

    case WM_BG_DRAIN_DONE: {
        g.bg_drain_active = false;
        g.bg_drain_start_ms = 0;
        if (!g.cleaning.load()) {
            g.clean_ui_active = false;
            KillTimer(hwnd, TIMER_CLEAN_COUNTDOWN);
            for (int i = 0; i < 10; ++i) g.reg_clean_state[i] = 0;
        }

        EnableWindow(g.btnQuickClean, TRUE); EnableWindow(g.btnRunClean, TRUE);
        if (g.btnPurgeP0) EnableWindow(g.btnPurgeP0, TRUE);
        if (g.btnPurgeSbAll) EnableWindow(g.btnPurgeSbAll, TRUE);
        UpdateCleanButtonLabels();

        g.stats = QueryMemoryStats();
        UpdateTrayIcon();
        SetStatusToast(L"RAM clean fully complete -> RAM: " + FormatBytes(static_cast<int64_t>(g.stats.phys_used)) +
                       L" (" + FormatPercent(g.stats.phys_pct, 0) + L") | Mod: " + FormatBytes(static_cast<int64_t>(g.stats.modified_bytes)));
        RECT rc{}; GetClientRect(hwnd, &rc);
        RECT topCards{ 0, 50, rc.right, 108 };
        InvalidateRect(hwnd, &topCards, FALSE);
        if (g.active_tab == 0) {
            RECT lt{ 14, 154, 484, rc.bottom - 28 }; InvalidateRect(hwnd, &lt, FALSE);
            for (int i = 0; i < 10; ++i) if (g.chkRegions[i]) InvalidateRect(g.chkRegions[i], nullptr, FALSE);
        }
        return 0;
    }

    case WM_NOTIFY: {
        auto* nm = reinterpret_cast<NMHDR*>(lParam);
        if (!nm) return 0;

        // Colorful alternating dark rows & semantic column colors for all 3 ListViews!
        if (nm->code == NM_CUSTOMDRAW &&
            (nm->idFrom == IDC_LIST_PROCESSES || nm->idFrom == IDC_LIST_MONITORED || nm->idFrom == IDC_LIST_EXCLUDED)) {
            auto* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                cd->nmcd.uItemState &= ~(CDIS_SELECTED | CDIS_FOCUS);
                return CDRF_NOTIFYSUBITEMDRAW;
            }
            if (cd->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
                int row = static_cast<int>(cd->nmcd.dwItemSpec);
                int col = cd->iSubItem;
                bool isSel = (ListView_GetItemState(nm->hwndFrom, row, LVIS_SELECTED) & LVIS_SELECTED) != 0;
                if (!isSel && nm->idFrom == IDC_LIST_PROCESSES && row >= 0 && static_cast<size_t>(row) < g.visible_proc_rows.size()) {
                    size_t pi = g.visible_proc_rows[row];
                    if (pi < g.processes.size() && g.checked_pids.count(g.processes[pi].pid)) isSel = true;
                } else if (!isSel && (nm->idFrom == IDC_LIST_MONITORED || nm->idFrom == IDC_LIST_EXCLUDED)) {
                    if (ListView_GetCheckState(nm->hwndFrom, row) != 0) isSel = true;
                }
                COLORREF rowBg = (row % 2 == 0) ? COL_PANEL : COL_ROW_ALT;
                cd->clrText = COL_TEXT;
                if (nm->idFrom == IDC_LIST_PROCESSES && row >= 0 && static_cast<size_t>(row) < g.visible_proc_rows.size()) {
                    size_t pi = g.visible_proc_rows[row];
                    if (pi < g.processes.size()) {
                        const auto& p = g.processes[pi];
                        // System Informer-inspired semantic row tints (adapted for dark theme)
                        if (p.is_newly_created)           rowBg = RGB(16, 46, 36);   // Green new-process flash
                        else if (IsProcessInExcluded(p))  rowBg = RGB(14, 44, 42);   // Emerald/teal Excluded shield tint
                        else if (IsProcessInMonitored(p)) rowBg = RGB(48, 36, 14);   // Amber/gold Monitored tint
                        else if (p.is_system)             rowBg = RGB(24, 28, 46);   // System/Service indigo tint
                        else if (p.is_elevated)           rowBg = RGB(34, 24, 48);   // Elevated violet tint
                    }
                }
                cd->clrTextBk = isSel ? RGB(24, 52, 92) : rowBg;
                if (nm->idFrom == IDC_LIST_PROCESSES && col >= 0 && static_cast<size_t>(col) < g.visible_proc_cols.size()) {
                    int cid = g.visible_proc_cols[col];
                    if (cid == 2) cd->clrText = COL_AMBER;                                  // CPU
                    else if (cid == 3 || cid == 22 || cid == 23 || cid == 24 || cid == 25) cd->clrText = COL_TEAL; // I/O
                    else if (cid == 4 || cid == 12 || cid == 13) cd->clrText = COL_PURPLE;  // Private / Peak / Virtual
                    else if (cid == 5) cd->clrText = COL_BLUE_LT;                           // Working set
                    else if (cid == 10 || cid == 11) cd->clrText = COL_CYAN;                // File name / Command line
                    else if (cid == 26 || cid == 27 || cid == 28) cd->clrText = COL_GREEN_LT; // Integrity / Elev / Arch
                    else if (cid == 34) cd->clrText = COL_TEAL;                             // GPU %
                    else if (cid == 35) cd->clrText = COL_PURPLE;                           // GPU VRAM
                    else if (cid == 36) cd->clrText = COL_GREEN_LT;                         // Leak Trend
                    else if (cid == 38) cd->clrText = COL_PURPLE;                           // Pagefile Owned
                    if (row >= 0 && static_cast<size_t>(row) < g.visible_proc_rows.size()) {
                        size_t pi = g.visible_proc_rows[row];
                        if (pi < g.processes.size()) {
                            const auto& p = g.processes[pi];
                            if (cid == 37) {
                                if (IsProcessInExcluded(p)) cd->clrText = COL_GREEN_LT;
                                else if (IsProcessInMonitored(p)) cd->clrText = COL_AMBER;
                                else cd->clrText = COL_MUTED;
                            } else if (cid == 38) {
                                uint64_t pfDen = (g.stats.pagefile_disk_total > 0) ? g.stats.pagefile_disk_total
                                               : ((g.stats.page_total > g.stats.phys_total) ? (g.stats.page_total - g.stats.phys_total) : g.stats.page_total);
                                double pfPct = (pfDen > 0) ? (100.0 * static_cast<double>(p.pagefile_owned) / static_cast<double>(pfDen)) : 0.0;
                                if (pfPct >= 25.0) cd->clrText = COL_RED_LT;
                                else if (pfPct >= 10.0) cd->clrText = COL_AMBER;
                                else cd->clrText = COL_PURPLE;
                            }
                            if (p.is_leaking) {
                                cd->clrText = (cid == 36 || cid == 0) ? COL_RED_LT : COL_AMBER;
                            }
                        }
                    }
                } else if (nm->idFrom == IDC_LIST_MONITORED) {
                    LPARAM meta = cd->nmcd.lItemlParam;
                    bool isRunning   = (meta & (1LL << 20)) != 0;
                    bool overThresh  = (meta & (1LL << 21)) != 0;
                    bool hasCleaned  = (meta & (1LL << 22)) != 0;
                    if (col == 1)      cd->clrText = isRunning ? COL_TEXT : COL_MUTED;
                    else if (col == 2) cd->clrText = isRunning ? COL_GREEN_LT : COL_MUTED;
                    else if (col == 3) cd->clrText = COL_CYAN;
                    else if (col == 4) cd->clrText = overThresh ? COL_AMBER : COL_BLUE_LT;
                    else if (col == 5) cd->clrText = COL_ORANGE;
                    else if (col == 7) cd->clrText = hasCleaned ? COL_GREEN_LT : COL_MUTED;
                } else if (nm->idFrom == IDC_LIST_EXCLUDED) {
                    if (col == 2) cd->clrText = COL_CYAN;
                    else if (col == 3) cd->clrText = COL_PURPLE;
                }
                return CDRF_NEWFONT;
            }
        }

        // Persist Process Monitor column width & drag-reordered sequence in config.ini!
        if (g.listProcs && nm->hwndFrom == ListView_GetHeader(g.listProcs) &&
            (nm->code == HDN_ENDDRAG || nm->code == HDN_ENDTRACKW || nm->code == HDN_ENDTRACKA)) {
            PostMessageW(hwnd, WM_PROC_COL_CHANGED, 0, 0);
            return 0;
        }

        // Right-click on Process Memory column header -> forward to System Informer Header Menu
        if (g.listProcs && nm->hwndFrom == ListView_GetHeader(g.listProcs) && nm->code == NM_RCLICK) {
            PostMessageW(hwnd, WM_PROC_HEADER_MENU, 0, 0);
            return 0;
        }

        if (nm->idFrom == IDC_LIST_PROCESSES) {
            if (nm->code == LVN_GETDISPINFOW) {
                auto* di = reinterpret_cast<NMLVDISPINFOW*>(lParam);
                int row = di->item.iItem;
                int col = di->item.iSubItem;
                if (row >= 0 && static_cast<size_t>(row) < g.visible_proc_rows.size()) {
                    size_t pi = g.visible_proc_rows[row];
                    if (pi < g.processes.size()) {
                        const auto& p = g.processes[pi];
                        if (col == 0) {
                            if (di->item.mask & LVIF_IMAGE) {
                                di->item.iImage = GetOrCacheProcessIcon(p.exe_path);
                            }
                            if (di->item.mask & LVIF_STATE) {
                                di->item.stateMask |= LVIS_STATEIMAGEMASK;
                                di->item.state = (di->item.state & ~LVIS_STATEIMAGEMASK) |
                                                 INDEXTOSTATEIMAGEMASK(g.checked_pids.count(p.pid) ? 2 : 1);
                            }
                        }
                        if ((di->item.mask & LVIF_TEXT) && col >= 0 && static_cast<size_t>(col) < g.visible_proc_cols.size()) {
                            static wchar_t cellBuf[512];
                            int colId = g.visible_proc_cols[col];
                            std::wstring val;
                            if (colId == 0) {
                                int d = std::min(p.depth, 6);
                                for (int k = 0; k < d; ++k) val += L"   ";
                                if (p.child_count > 0) {
                                    val += g.collapsed_pids.count(p.pid) ? L"[+] " : L"[-] ";
                                } else if (p.depth > 0) {
                                    val += L"|-- ";
                                }
                                val += p.name;
                                if (p.child_count > 0) val += L" (" + std::to_wstring(p.child_count + 1) + L")";
                            } else {
                                double ramPct = (g.stats.phys_total > 0) ? (100.0 * static_cast<double>(p.working_set) / static_cast<double>(g.stats.phys_total)) : 0.0;
                                switch (colId) {
                                case 1:  val = std::to_wstring(p.pid); break;
                                case 2:  val = (p.cpu_pct >= 0.005) ? FormatPercent(p.cpu_pct, 2) : L""; break;
                                case 3:  val = FormatRate(p.io_total_rate); break;
                                case 4:  val = FormatBytes(static_cast<int64_t>(p.private_bytes)); break;
                                case 5:  val = FormatBytes(static_cast<int64_t>(p.working_set)) + L" (" + FormatPercent(ramPct, 1) + L")"; break;
                                case 6:  val = p.user_name; break;
                                case 7:  val = p.description; break;
                                case 8:  val = p.company_name; break;
                                case 9:  val = p.file_version; break;
                                case 10: val = p.exe_path.empty() ? p.name : p.exe_path; break;
                                case 11: val = p.command_line; break;
                                case 12: val = FormatBytes(static_cast<int64_t>(p.peak_working_set)); break;
                                case 13: val = FormatBytes(static_cast<int64_t>(p.virtual_size)); break;
                                case 14: val = std::to_wstring(p.page_faults); break;
                                case 15: val = std::to_wstring(p.session_id); break;
                                case 16: val = p.priority_str; break;
                                case 17: val = std::to_wstring(p.base_priority); break;
                                case 18: val = std::to_wstring(p.threads); break;
                                case 19: val = std::to_wstring(p.handles); break;
                                case 20: val = std::to_wstring(p.gdi_handles); break;
                                case 21: val = std::to_wstring(p.user_handles); break;
                                case 22: val = FormatRate(p.io_ro_rate); break;
                                case 23: val = FormatRate(p.io_write_rate); break;
                                case 24: val = FormatBytes(static_cast<int64_t>(p.io_read_bytes)); break;
                                case 25: val = FormatBytes(static_cast<int64_t>(p.io_write_bytes)); break;
                                case 26: val = p.integrity_str; break;
                                case 27: val = p.elevation_str; break;
                                case 28: val = p.arch_str; break;
                                case 29: val = p.start_time_str; break;
                                case 30: val = FormatCpuDuration(p.total_cpu_100ns); break;
                                case 31: val = FormatBytes(static_cast<int64_t>(p.paged_pool)); break;
                                case 32: val = FormatBytes(static_cast<int64_t>(p.nonpaged_pool)); break;
                                case 33: val = std::to_wstring(p.ppid); break;
                                case 34: val = (p.gpu_pct >= 0.05) ? FormatPercent(p.gpu_pct, 1) : L""; break;
                                case 35: val = p.gpu_vram_bytes ? FormatBytes(static_cast<int64_t>(p.gpu_vram_bytes)) : L""; break;
                                case 36: {
                                    std::wostringstream ts;
                                    ts << (p.ws_trend_mb_min >= 0.05 ? L"+" : L"") << std::fixed << std::setprecision(1) << p.ws_trend_mb_min << L" MB/m";
                                    if (p.is_leaking) ts << L" [LEAK]";
                                    val = ts.str();
                                    break;
                                }
                                case 37: {
                                    bool ex = IsProcessInExcluded(p), mn = IsProcessInMonitored(p);
                                    if (ex && mn) val = L"Excluded + Monitored";
                                    else if (ex)  val = L"Excluded (Shielded)";
                                    else if (mn)  val = L"Monitored";
                                    else if (p.is_elevated) val = L"Elevated";
                                    else val = L"Running";
                                    break;
                                }
                                case 38: {
                                    uint64_t pfDen = (g.stats.pagefile_disk_total > 0) ? g.stats.pagefile_disk_total
                                                   : ((g.stats.page_total > g.stats.phys_total) ? (g.stats.page_total - g.stats.phys_total) : g.stats.page_total);
                                    double pfPct = (pfDen > 0) ? (100.0 * static_cast<double>(p.pagefile_owned) / static_cast<double>(pfDen)) : 0.0;
                                    val = FormatBytes(static_cast<int64_t>(p.pagefile_owned)) + L" (" + FormatPercent(pfPct, 1) + L")";
                                    break;
                                }
                                default: break;
                                }
                            }
                            wcsncpy(cellBuf, val.c_str(), 511);
                            cellBuf[511] = L'\0';
                            di->item.pszText = cellBuf;
                        }
                    }
                }
                return 0;
            } else if (nm->code == NM_CLICK) {
                auto* ia = reinterpret_cast<NMITEMACTIVATE*>(lParam);
                if (ia && ia->iItem >= 0 && static_cast<size_t>(ia->iItem) < g.visible_proc_rows.size()) {
                    LVHITTESTINFO hti{}; hti.pt = ia->ptAction;
                    ListView_SubItemHitTest(g.listProcs, &hti);
                    size_t pi = g.visible_proc_rows[ia->iItem];
                    if (pi < g.processes.size()) {
                        DWORD pid = g.processes[pi].pid;
                        RECT rcIcon{}; ListView_GetItemRect(g.listProcs, ia->iItem, &rcIcon, LVIR_ICON);
                        bool hitCheckbox = ((hti.flags & LVHT_ONITEMSTATEICON) != 0) ||
                                           (ia->iSubItem == 0 && ia->ptAction.x >= (rcIcon.left - 22) && ia->ptAction.x < rcIcon.left);
                        if (hitCheckbox) {
                            if (g.checked_pids.count(pid)) g.checked_pids.erase(pid);
                            else g.checked_pids.insert(pid);
                            ListView_RedrawItems(g.listProcs, ia->iItem, ia->iItem);
                            SetStatusToast(std::to_wstring(g.checked_pids.size()) + L" process(es) checked.");
                        } else if (ia->iSubItem == 0 && g.processes[pi].child_count > 0) {
                            RECT rcLbl{}; ListView_GetItemRect(g.listProcs, ia->iItem, &rcLbl, LVIR_LABEL);
                            if (ia->ptAction.x >= rcLbl.left && ia->ptAction.x <= rcLbl.left + 85) {
                                if (g.collapsed_pids.count(pid)) g.collapsed_pids.erase(pid);
                                else g.collapsed_pids.insert(pid);
                                RebuildVisibleProcRows();
                            }
                        }
                    }
                }
            } else if (nm->code == NM_DBLCLK) {
                auto* ia = reinterpret_cast<NMITEMACTIVATE*>(lParam);
                if (ia && ia->iItem >= 0 && static_cast<size_t>(ia->iItem) < g.visible_proc_rows.size()) {
                    size_t pi = g.visible_proc_rows[ia->iItem];
                    if (pi < g.processes.size() && g.processes[pi].child_count > 0) {
                        DWORD pid = g.processes[pi].pid;
                        if (g.collapsed_pids.count(pid)) g.collapsed_pids.erase(pid);
                        else g.collapsed_pids.insert(pid);
                        RebuildVisibleProcRows();
                    }
                }
            } else if (nm->code == LVN_KEYDOWN) {
                auto* kd = reinterpret_cast<NMLVKEYDOWN*>(lParam);
                if (kd->wVKey == VK_DELETE) { for (DWORD pid : GetSelectedPids(g.listProcs)) { TerminateProcessForce(pid); }
            PopulateProcessList(); }
                else if (kd->wVKey == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) SelectAllListView(g.listProcs, true);
                else if (kd->wVKey == VK_SPACE) {
                    int idx = -1; bool any = false;
                    while ((idx = ListView_GetNextItem(g.listProcs, idx, LVNI_SELECTED)) != -1) {
                        if (idx >= 0 && static_cast<size_t>(idx) < g.visible_proc_rows.size()) {
                            DWORD pid = g.processes[g.visible_proc_rows[idx]].pid;
                            if (g.checked_pids.count(pid)) g.checked_pids.erase(pid); else g.checked_pids.insert(pid);
                            ListView_RedrawItems(g.listProcs, idx, idx); any = true;
                        }
                    }
                    if (any) SetStatusToast(std::to_wstring(g.checked_pids.size()) + L" process(es) checked.");
                }
            } else if (nm->code == NM_RCLICK) {
                POINT pt{}; GetCursorPos(&pt);
                HMENU hMenu = CreatePopupMenu();
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_CLEAN,      L"Clean Selected Process RAM");
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_MONITOR,    L"Add to Monitored Auto-Clean (Path+Filename)");
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_EXCLUDE,    L"Add to Process(es) Excluded (Path+Filename)");
                if (g.hBmpMonMenu)  SetMenuItemBitmaps(hMenu, IDM_PROC_MONITOR, MF_BYCOMMAND, g.hBmpMonMenu, g.hBmpMonMenu);
                if (g.hBmpExclMenu) SetMenuItemBitmaps(hMenu, IDM_PROC_EXCLUDE, MF_BYCOMMAND, g.hBmpExclMenu, g.hBmpExclMenu);
                AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_SUSPEND,    L"Suspend (NtSuspendProcess)");
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_RESUME,     L"Resume (NtResumeProcess)");
                HMENU hPrio = CreatePopupMenu();
                AppendMenuW(hPrio, MF_STRING, IDM_PROC_PRIO_RT,    L"Realtime");
                AppendMenuW(hPrio, MF_STRING, IDM_PROC_PRIO_HIGH,  L"High");
                AppendMenuW(hPrio, MF_STRING, IDM_PROC_PRIO_ABOVE, L"Above Normal");
                AppendMenuW(hPrio, MF_STRING, IDM_PROC_PRIO_NORM,  L"Normal");
                AppendMenuW(hPrio, MF_STRING, IDM_PROC_PRIO_BELOW, L"Below Normal");
                AppendMenuW(hPrio, MF_STRING, IDM_PROC_PRIO_IDLE,  L"Idle");
                AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hPrio), L"Priority");
                AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_OPEN_LOC,   L"Open File Location");
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_COPY_PATH,  L"Copy File Path");
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_COPY_CMD,   L"Copy Command Line");
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_PROPERTIES, L"Properties...");
                AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_RESTART,    L"Restart Process");
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_KILL,       L"Terminate (Del)");
                AppendMenuW(hMenu, MF_STRING, IDM_PROC_KILL_TREE,  L"Terminate Tree");
                TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
                DestroyMenu(hMenu);
            }
        } else if (nm->idFrom == IDC_LIST_MONITORED) {
            if (nm->code == NM_CLICK) {
                auto* ia = reinterpret_cast<NMITEMACTIVATE*>(lParam);
                if (ia && ia->iItem >= 0 && static_cast<size_t>(ia->iItem) < g.cfg.monitored.size()) {
                    const auto& r = g.cfg.monitored[ia->iItem];
                    SetWindowTextW(g.comboMonProc, (!r.exe_path.empty() ? r.exe_path : r.name).c_str());
                    SetWindowTextW(g.editMonThresh, std::to_wstring(r.threshold_mb).c_str());
                    SetWindowTextW(g.editMonCooldown, std::to_wstring(r.cooldown_sec).c_str());
                }
            } else if (nm->code == LVN_COLUMNCLICK) {
                auto* lv = reinterpret_cast<NMLISTVIEW*>(lParam);
                if (lv->iSubItem == 0) {
                    bool nextSel = !g.mon_all_checked;
                    SelectAllListView(g.listMonitored, nextSel);
                }
            } else if (nm->code == LVN_ITEMCHANGED && !g.populating_monitored) {
                auto* lv = reinterpret_cast<NMLISTVIEW*>(lParam);
                if ((lv->uChanged & LVIF_STATE) && lv->iItem >= 0 && static_cast<size_t>(lv->iItem) < g.cfg.monitored.size()) {
                    UINT oldChk = (lv->uOldState & LVIS_STATEIMAGEMASK);
                    UINT newChk = (lv->uNewState & LVIS_STATEIMAGEMASK);
                    if (oldChk != newChk && newChk != 0) {
                        bool isChecked = (newChk == INDEXTOSTATEIMAGEMASK(2));
                        const auto& r = g.cfg.monitored[lv->iItem];
                        std::wstring key = NormalizeProcessPathKey(r.exe_path, r.name);
                        g.populating_monitored = true;
                        if (isChecked) g.mon_checked_keys.insert(key);
                        else           g.mon_checked_keys.erase(key);
                        ListView_SetItemState(g.listMonitored, lv->iItem, isChecked ? LVIS_SELECTED : 0, LVIS_SELECTED);
                        g.populating_monitored = false;
                        InvalidateRect(g.listMonitored, nullptr, FALSE);
                        SetStatusToast(L"Selected " + std::to_wstring(g.mon_checked_keys.size()) + L" monitored process(es).");
                    }
                }
            } else if (nm->code == LVN_KEYDOWN) {
                auto* kd = reinterpret_cast<NMLVKEYDOWN*>(lParam);
                if (kd->wVKey == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) SelectAllListView(g.listMonitored, true);
                else if (kd->wVKey == VK_DELETE) SendMessageW(hwnd, WM_COMMAND, IDC_BTN_MON_REMOVE, 0);
            }
        } else if (nm->idFrom == IDC_LIST_EXCLUDED) {
            if (nm->code == LVN_KEYDOWN) {
                auto* kd = reinterpret_cast<NMLVKEYDOWN*>(lParam);
                if (kd->wVKey == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) SelectAllListView(g.listExcluded, true);
                else if (kd->wVKey == VK_DELETE) SendMessageW(hwnd, WM_COMMAND, IDC_BTN_EX_REMOVE, 0);
            }
        }
        return 0;
    }

    case WM_PROC_HEADER_MENU: {
        POINT pt{}; GetCursorPos(&pt);
        HMENU hCols = CreatePopupMenu();
        AppendMenuW(hCols, MF_STRING, 6090, L"Choose columns...");
        AppendMenuW(hCols, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hCols, MF_STRING, 6097, L"Auto-size columns");
        AppendMenuW(hCols, MF_STRING, 6098, L"Reset Default Columns");
        int cmd = TrackPopupMenu(hCols, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
        DestroyMenu(hCols);
        bool changed = false, forceAuto = false;
        if (cmd == 6090) {
            if (ShowChooseColumnsDialog(hwnd)) changed = true;
        } else if (cmd == 6097) {
            for (int i = 0; i < NUM_PROC_COLS; ++i) g.cfg.proc_col_widths[i] = 0;
            changed = true; forceAuto = true;
        } else if (cmd == 6098) {
            g.cfg.proc_col_mask = DEFAULT_SI_PROC_COL_MASK;
            g.cfg.proc_col_order.clear();
            for (int i = 0; i < NUM_PROC_COLS; ++i) g.cfg.proc_col_widths[i] = 0;
            changed = true; forceAuto = true;
        }
        if (changed) {
            RECT rc{}; GetClientRect(hwnd, &rc);
            RebuildProcColumns(rc.right - 28, forceAuto);
            CaptureProcColumnLayout();
            RebuildVisibleProcRows();
            SaveAppConfig(g.cfg);
        }
        return 0;
    }

    case WM_PROC_HEADER_SORT: {
        int colIdx = static_cast<int>(wParam);
        if (colIdx >= 0 && static_cast<size_t>(colIdx) < g.visible_proc_cols.size()) {
            int colId = g.visible_proc_cols[colIdx];
            bool isText = !kProcCols[colId].rightAlign;
            if (g.cfg.proc_sort_mode != 0 && g.cfg.proc_sort_col_id == colId) {
                // Tri-State cycle:
                // Numeric: Desc (1) -> Asc (2) -> Tree View (0)
                // Text:    Asc  (2) -> Desc (1) -> Tree View (0)
                if (!isText) {
                    if (g.cfg.proc_sort_mode == 1) g.cfg.proc_sort_mode = 2;
                    else g.cfg.proc_sort_mode = 0;
                } else {
                    if (g.cfg.proc_sort_mode == 2) g.cfg.proc_sort_mode = 1;
                    else g.cfg.proc_sort_mode = 0;
                }
            } else {
                g.cfg.proc_sort_col_id = colId;
                g.cfg.proc_sort_mode = isText ? 2 : 1;
            }
            g.cfg.proc_sort_asc = (g.cfg.proc_sort_mode == 2);
            const wchar_t* modeStr = (g.cfg.proc_sort_mode == 0) ? L"TREE VIEW" : ((g.cfg.proc_sort_mode == 1) ? L"FLAT DESC" : L"FLAT ASC");
            LogEvent(LogLevel::TRACE, L"PROCSORT", L"Process Memory sort: '" + std::wstring(kProcCols[colId].title) + L"' -> " + modeStr);
            SetStatusToast(g.cfg.proc_sort_mode == 0
                ? L"Process Memory: Inherited Tree View (click any column header to sort flat)."
                : (L"Process Memory: Sorted by " + std::wstring(kProcCols[colId].title) + L" (" + modeStr + L") - click again to cycle."));
            SortProcessesByColumn();
            RebuildVisibleProcRows();
            HWND hdr = ListView_GetHeader(g.listProcs);
            if (hdr) InvalidateRect(hdr, nullptr, FALSE);
            SaveAppConfig(g.cfg);
        }
        return 0;
    }

    case WM_PROC_COL_CHANGED:
        CaptureProcColumnLayout();
        SaveAppConfig(g.cfg);
        LogEvent(LogLevel::TRACE, L"PROCCOLS", L"Saved Process Monitor column order=[" + g.cfg.proc_col_order + L"] and custom widths.");
        return 0;

    case WM_TRAYICON:
        if (lParam == WM_LBUTTONUP) ToggleWindowShowHide(hwnd);
        else if (lParam == WM_MBUTTONUP) StartAsyncClean(g.cfg.mask, L"Tray Middle-Click Clean", false);
        else if (lParam == WM_RBUTTONUP) {
            POINT pt{}; GetCursorPos(&pt);
            HMENU hMenu = CreatePopupMenu();
            AppendMenuW(hMenu, MF_STRING, IDM_TRAY_SHOW,  IsWindowVisible(hwnd) ? L"Hide to System Tray" : L"Show System Memory Manager");
            std::wstring hkMenu = L"Quick Clean RAM (" + FormatHotkeyLabel(g.cfg.global_hotkey_mods, g.cfg.global_hotkey_vk) + L")"; AppendMenuW(hMenu, MF_STRING, IDM_TRAY_CLEAN, hkMenu.c_str());
            AppendMenuW(hMenu, MF_STRING, IDM_TRAY_AUTH,  g.auth.absolute_mode_active ? L"Deactivate Absolute Authority" : L"Activate Absolute Authority (TrustedInstaller)");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(hMenu, MF_STRING, IDM_TRAY_EXIT,  L"Exit Completely");
            SetForegroundWindow(hwnd);
            TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
            DestroyMenu(hMenu);
        }
        return 0;

    case WM_COMMAND: {
        int id = LOWORD(wParam), code = HIWORD(wParam);
        auto repaintRegions = []() {
            for (int i = 0; i < 10; ++i) InvalidateRect(g.chkRegions[i], nullptr, FALSE);
            InvalidateRect(g.chkEmptyAll, nullptr, FALSE); UpdateCleanButtonLabels(); SaveAppConfig(g.cfg);
        };
        auto toggleCfg = [&](bool& field, HWND h) { field = !field; InvalidateRect(h, nullptr, FALSE); SaveAppConfig(g.cfg); };

        if (id >= IDC_TAB_BASE && id < IDC_TAB_BASE + NUM_TABS) SwitchTab(id - IDC_TAB_BASE);
        else if (id >= IDC_BTN_REGTAB_ALL && id <= IDC_BTN_REGTAB_AUTO) {
            g.active_region_tab = id - IDC_BTN_REGTAB_ALL;
            for (int i = 0; i < 3; ++i)  if (g.btnRegTabs[i]) InvalidateRect(g.btnRegTabs[i], nullptr, FALSE);
            for (int i = 0; i < 10; ++i) if (g.chkRegions[i]) InvalidateRect(g.chkRegions[i], nullptr, FALSE);
            if (g.chkEmptyAll) InvalidateRect(g.chkEmptyAll, nullptr, FALSE);
            UpdateCleanButtonLabels();
            RECT rc{}; GetClientRect(hwnd, &rc);
            RECT rHdr{ 480, 154, rc.right, 186 };
            InvalidateRect(hwnd, &rHdr, FALSE);
        }
        else if (id == IDC_BTN_QUICK_CLEAN) StartAsyncClean(g.cfg.mask, L"Quick Clean (All)", true);
        else if (id == IDC_BTN_RUN_CLEAN) {
            if (g.active_region_tab == 1) EvaluateMonitoredProcesses(true);
            else if (g.active_region_tab == 2) StartAsyncClean(g.cfg.mask_autoclean, L"Manual Clean (Auto-clean Areas)", true);
            else StartAsyncClean(g.cfg.mask, L"Manual Clean (All)", true);
        }
        else if (id == IDC_BTN_PURGE_P0)    StartAsyncClean(REDUCT_STANDBY_PRIORITY0_LIST, L"Standby P0 Purge", false);
        else if (id == IDC_BTN_PURGE_SBALL) StartAsyncClean(REDUCT_STANDBY_LIST, L"Standby P0-P7 Purge", false);
        else if (id == IDC_BTN_PROC_EXPORT)   ExportTelemetryCsvJson(hwnd);
        else if (id == IDC_BTN_PROC_SNAPDIFF) HandleSnapshotDiff(hwnd);
        else if (id == IDM_TRAY_CLEAN) StartAsyncClean(g.cfg.mask, L"Tray Menu Clean", false);
        else if (id == IDM_TRAY_AUTH)  ToggleAbsoluteAuthority();
        else if (id == IDC_CHK_AUTOCLEAN || id == IDC_CHK_AUTO_ENABLE) {
            g.cfg.auto_clean_enabled = !g.cfg.auto_clean_enabled; g.auto_clean_countdown = g.cfg.auto_clean_interval_sec;
            InvalidateRect(g.chkAutoClean, nullptr, FALSE); InvalidateRect(g.chkAutoEnable, nullptr, FALSE); SaveAppConfig(g.cfg);
        }
        else if (id == IDC_BTN_PERF_OVERALL) { g.perf_logical_grid = false; InvalidateRect(g.btnPerfOverall, nullptr, FALSE); InvalidateRect(g.btnPerfLogical, nullptr, FALSE); InvalidateRect(hwnd, nullptr, FALSE); }
        else if (id == IDC_BTN_PERF_LOGICAL) { g.perf_logical_grid = true;  InvalidateRect(g.btnPerfOverall, nullptr, FALSE); InvalidateRect(g.btnPerfLogical, nullptr, FALSE); InvalidateRect(hwnd, nullptr, FALSE); }
        else if (id == IDC_CHK_PERF_KERNEL)  { g.perf_show_kernel = !g.perf_show_kernel; InvalidateRect(g.chkPerfKernel, nullptr, FALSE); InvalidateRect(hwnd, nullptr, FALSE); }
        else if (id == IDC_CHK_LOG_AUTOSCR)  { g.log_auto_scroll = !g.log_auto_scroll; InvalidateRect(g.chkLogAutoScr, nullptr, FALSE); }
        else if (id == IDC_CHK_CLOSE_TRAY)    toggleCfg(g.cfg.close_to_tray, g.chkCloseTray);
        else if (id == IDC_CHK_MIN_TRAY)      toggleCfg(g.cfg.minimize_to_tray, g.chkMinTray);
        else if (id == IDC_CHK_START_MIN)     toggleCfg(g.cfg.start_minimized, g.chkStartMin);
        else if (id == IDC_CHK_ALWAYS_TOP)    { toggleCfg(g.cfg.always_on_top, g.chkAlwaysTop); SetWindowPos(hwnd, g.cfg.always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); }
        else if (id == IDC_CHK_CLEAN_START)   toggleCfg(g.cfg.clean_on_startup, g.chkCleanStart);
        else if (id == IDC_CHK_TRAY_BALLOON)  toggleCfg(g.cfg.show_tray_balloon, g.chkTrayBalloon);
        else if (id == IDC_CHK_MANUAL_POPUP)  toggleCfg(g.cfg.show_manual_popup, g.chkManualPopup);
        else if (id == IDC_CHK_CONFIRM_CLEAN) toggleCfg(g.cfg.ask_confirm_clean, g.chkConfirmClean);
        else if (id == IDC_CHK_PHYS_THRESH)   toggleCfg(g.cfg.phys_threshold_enabled, g.chkPhysThresh);
        else if (id == IDC_CHK_VIRT_THRESH)   toggleCfg(g.cfg.virt_threshold_enabled, g.chkVirtThresh);
        else if (id == IDC_CHK_FAST_1S)       toggleCfg(g.cfg.fast_1s_mode, g.chkFast1s);
        else if (id == IDC_CHK_AUTH_STARTUP)  toggleCfg(g.cfg.absolute_authority_on, g.chkAuthStartup);
        else if (id == IDC_CHK_SKIP_FULLSCR)  toggleCfg(g.cfg.skip_fullscreen_game, g.chkSkipFullscr);
        else if (id == IDC_CHK_GLOBAL_HOTKEY) { toggleCfg(g.cfg.global_hotkey_enabled, g.chkGlobalHotkey); SyncGlobalHotkey(hwnd); }
        else if (id == IDC_BTN_RECORD_HOTKEY) {
            if (g.hotkey_recording) {
                CancelHotkeyRecording(hwnd, true);
            } else {
                UnregisterHotKey(hwnd, HOTKEY_QUICK_CLEAN);
                g.hotkey_recording = true;
                g.hotkey_live_mods = 0;
                SetFocus(hwnd);
                UpdateHotkeyRecorderUI();
                SetStatusToast(L"Recording macro hotkey... Press any key combination (Esc to cancel).");
            }
        }
        else if (id == IDC_BTN_RESET_HOTKEY) {
            g.hotkey_recording = false;
            g.hotkey_live_mods = 0;
            g.cfg.global_hotkey_mods = MOD_CONTROL;
            g.cfg.global_hotkey_vk   = VK_F1;
            SyncGlobalHotkey(hwnd);
            SaveAppConfig(g.cfg);
            UpdateHotkeyRecorderUI();
            SetStatusToast(L"Global Hotkey reset to default Ctrl+F1.");
        }
        else if (id == IDC_CHK_FORCE_RING0_WS)      toggleCfg(g.cfg.force_ring0_ws, g.chkForceRing0Ws);
        else if (id == IDC_CHK_WORKLOAD_PROFILES)   toggleCfg(g.cfg.workload_profiles_enabled, g.chkWorkloadProfiles);
        else if (id == IDC_CHK_COMP_GOVERNOR)       toggleCfg(g.cfg.comp_governor_enabled, g.chkCompGovernor);
        else if (id == IDC_BTN_LEAK_SCAN) { RefreshLeakHunterUI(); SetStatusToast(L"Analyzed " + std::to_wstring(g.leak_snap.top_handle_procs.size()) + L" procs & " + std::to_wstring(g.leak_snap.top_pool_tags.size()) + L" Ring-0 pool tags."); }
        else if (id == IDC_BTN_LEAK_PRESET_75 || id == IDC_BTN_LEAK_PRESET_80) {
            double frac = (id == IDC_BTN_LEAK_PRESET_80) ? 0.80 : 0.75;
            uint64_t tot = g.leak_snap.phys_total_bytes > 0 ? g.leak_snap.phys_total_bytes : g.stats.phys_total;
            double tgtGb = (static_cast<double>(tot) * frac) / (1024.0 * 1024.0 * 1024.0);
            wchar_t gbBuf[32] = {}; swprintf(gbBuf, 31, L"%.1f", tgtGb);
            SetWindowTextW(g.editLeakTargetGb, gbBuf);
            ApplyLeakTargetPlan(tgtGb);
            SetStatusToast(g.leak_plan.summary);
        }
        else if (id == IDC_BTN_LEAK_PLAN) {
            wchar_t gbBuf[64] = {};
            GetWindowTextW(g.editLeakTargetGb, gbBuf, 63);
            double tgtGb = wcstod(gbBuf, nullptr);
            if (tgtGb <= 0.1) {
                uint64_t tot = g.leak_snap.phys_total_bytes > 0 ? g.leak_snap.phys_total_bytes : g.stats.phys_total;
                tgtGb = (static_cast<double>(tot) * 0.75) / (1024.0 * 1024.0 * 1024.0);
                swprintf(gbBuf, 63, L"%.1f", tgtGb);
                SetWindowTextW(g.editLeakTargetGb, gbBuf);
            }
            ApplyLeakTargetPlan(tgtGb);
            SetStatusToast(g.leak_plan.summary);
        }
        else if (id == IDC_BTN_LEAK_EXEC_PLAN) {
            auto targets = GetLeakHunterTargetEntries();
            if (targets.empty()) {
                SetStatusToast(L"Click 'Plan Reclaim' (or check processes) first to select aggressors.");
            } else {
                uint64_t estWs = 0;
                for (const auto& t : targets) if (!t.is_protected) estWs += (t.private_working_set > 0 ? t.private_working_set : t.working_set);
                std::wstring msgP = L"Execute Target Free RAM Plan: Restart " + std::to_wstring(targets.size()) +
                                    L" narrowed aggressor(s) to reclaim ~" + FormatBytes(static_cast<int64_t>(estWs)) +
                                    L" Physical RAM?\n\nProtected OS processes are strictly excluded.";
                if (MessageBoxW(hwnd, msgP.c_str(), L"Confirm Target Free RAM Reclaim Plan", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    auto br = BatchRestartTargets(targets, g.cfg.restart_inherit_privs);
                    g.leak_plan_active = false;
                    RefreshLeakHunterUI();
                    SetStatusToast(br.summary);
                }
            }
        }
        else if (id == IDC_BTN_LEAK_SORT) {
            g.leak_sort_by_phys_ram = !g.leak_sort_by_phys_ram;
            SetWindowTextW(g.btnLeakSort, g.leak_sort_by_phys_ram ? L"Sort: Phys RAM" : L"Sort: Handles");
            RefreshLeakHunterUI();
            SetStatusToast(g.leak_sort_by_phys_ram ? L"Sorted Leak & RAM Analyzer by Physical RAM (Working Set)." : L"Sorted Leak & RAM Analyzer by Handle Count.");
        }
        else if (id == IDC_BTN_LEAK_BATCH_RESTART) {
            auto targets = GetLeakHunterTargetEntries();
            if (targets.empty()) {
                SetStatusToast(L"Check or select one or more processes in the left table first.");
            } else {
                uint64_t estWs = 0;
                for (const auto& t : targets) if (!t.is_protected) estWs += t.working_set;
                std::wstring promptMsg = L"Batch Restart " + std::to_wstring(targets.size()) + L" selected/checked target(s) (~" +
                                   FormatBytes(static_cast<int64_t>(estWs)) + L" Physical RAM)?\n\n"
                                   L"svchost.exe hosts will restart their specific Windows service safely; protected OS processes are skipped.";
                if (MessageBoxW(hwnd, promptMsg.c_str(), L"Confirm Batch Restart", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    auto br = BatchRestartTargets(targets, g.cfg.restart_inherit_privs);
                    RefreshLeakHunterUI();
                    SetStatusToast(br.summary);
                }
            }
        }
        else if (id == IDC_BTN_LEAK_TERMINATE) {
            auto targets = GetLeakHunterTargetEntries();
            if (targets.empty()) {
                SetStatusToast(L"Check or select one or more processes in the left table first.");
            } else {
                uint64_t estWs = 0;
                for (const auto& t : targets) if (!t.is_protected) estWs += t.working_set;
                std::wstring termMsg = L"Permanently TERMINATE (single-way, no restart) " + std::to_wstring(targets.size()) +
                                   L" target(s) to immediately reclaim ~" + FormatBytes(static_cast<int64_t>(estWs)) +
                                   L" Physical RAM?\n\nProtected OS processes are strictly skipped.";
                if (MessageBoxW(hwnd, termMsg.c_str(), L"Confirm Single-Way Terminate", MB_YESNO | MB_ICONWARNING) == IDYES) {
                    auto tr = BatchTerminateTargets(targets);
                    RefreshLeakHunterUI();
                    SetStatusToast(tr.summary);
                }
            }
        }
        else if (id == IDC_BTN_LEAK_HANDLES) {
            int sel = ListView_GetNextItem(g.listLeakProcs, -1, LVNI_SELECTED);
            if (sel >= 0 && static_cast<size_t>(sel) < g.leak_snap.top_handle_procs.size()) {
                const auto& le = g.leak_snap.top_handle_procs[static_cast<size_t>(sel)];
                auto bd = QueryProcessHandleBreakdown(le.pid, 64);
                std::wostringstream oss;
                oss << L"Process: " << le.name << L" (PID " << le.pid << L")\r\n"
                    << L"Total Handles (0x40): " << bd.total_handles
                    << L" | Safe Non-Critical Closable: " << bd.closable_count << L"\r\n\r\n"
                    << L"Handle-Type Breakdown:\r\n";
                for (size_t i = 0; i < bd.by_type.size() && i < 16; ++i) {
                    oss << L"  - " << bd.by_type[i].type_name << L": " << bd.by_type[i].count << L"\r\n";
                }
                if (!le.hosted_services.empty()) {
                    oss << L"\r\nHosted Windows Services:\r\n";
                    for (const auto& s : le.hosted_services) oss << L"  - " << s << L"\r\n";
                }
                SetStatusToast(L"Handle breakdown for " + le.name + L": " + std::to_wstring(bd.total_handles) + L" total across " + std::to_wstring(bd.by_type.size()) + L" types.");
                MessageBoxW(hwnd, oss.str().c_str(), L"Leak Hunter — Per-Process Handle-Type Breakdown", MB_OK | MB_ICONINFORMATION);
            } else {
                SetStatusToast(L"Select a process in the left Leak Hunter table first.");
            }
        }
        else if (id == IDC_BTN_LEAK_CLOSE_HND) {
            int sel = ListView_GetNextItem(g.listLeakProcs, -1, LVNI_SELECTED);
            if (sel >= 0 && static_cast<size_t>(sel) < g.leak_snap.top_handle_procs.size()) {
                const auto& le = g.leak_snap.top_handle_procs[static_cast<size_t>(sel)];
                if (le.is_protected) {
                    SetStatusToast(L"Blocked: Cannot close handles on protected OS process " + le.name);
                } else {
                    auto bd = QueryProcessHandleBreakdown(le.pid, 32);
                    if (bd.closable_samples.empty()) {
                        SetStatusToast(L"No safe non-critical stale handles eligible to close for " + le.name + L".");
                    } else {
                        std::wstring prompt = L"Surgically close up to " + std::to_wstring(bd.closable_samples.size()) +
                                              L" non-critical handles (Event/File/Key/Section/ALPC) in " + le.name +
                                              L" (PID " + std::to_wstring(le.pid) + L")?\n\nProtected/inherited/thread/process handles are strictly excluded.";
                        if (MessageBoxW(hwnd, prompt.c_str(), L"Confirm Surgical Orphan-Handle Close", MB_YESNO | MB_ICONWARNING) == IDYES) {
                            std::vector<HANDLE> hv;
                            hv.reserve(bd.closable_samples.size());
                            for (const auto& item : bd.closable_samples) hv.push_back(item.handle_value);
                            uint32_t closed = CloseProcessOrphanHandles(le.pid, hv);
                            RefreshLeakHunterUI();
                            SetStatusToast(L"Closed " + std::to_wstring(closed) + L" stale non-critical handle(s) in " + le.name + L".");
                        }
                    }
                }
            } else {
                SetStatusToast(L"Select a non-protected process in the left Leak Hunter table first.");
            }
        }
        else if (id == IDC_BTN_LEAK_RESTART_SVC) {
            int sel = ListView_GetNextItem(g.listLeakProcs, -1, LVNI_SELECTED);
            if (sel >= 0 && static_cast<size_t>(sel) < g.leak_snap.top_handle_procs.size()) {
                const auto& le = g.leak_snap.top_handle_procs[static_cast<size_t>(sel)];
                if (le.hosted_services.empty()) {
                    SetStatusToast(le.name + L" (PID " + std::to_wstring(le.pid) + L") does not host any active Windows services.");
                } else {
                    std::wstring svcName = le.hosted_services[0];
                    std::wstring detail;
                    bool okS = RestartWindowsServiceByName(svcName, &detail);
                    RefreshLeakHunterUI();
                    SetStatusToast(detail.empty() ? (okS ? L"Service restarted." : L"Service restart failed.") : detail);
                }
            } else {
                SetStatusToast(L"Select a svchost.exe service host in the left Leak Hunter table first.");
            }
        }
        else if (id == IDC_BTN_LEAK_RESET) { ResetLeakHunterBaseline(); RefreshLeakHunterUI(); SetStatusToast(L"Leak Hunter handle baseline reset."); }
        else if (id == IDC_BTN_LEAK_DIAG) { ShowLeakChainDiagDialog(hwnd); }
        else if (id == IDC_BTN_LEAK_TRIMCACHE) {
            bool okT = TrimSystemFileCacheOnly();
            RefreshLeakHunterUI();
            SetStatusToast(okT ? L"System File Cache trimmed cleanly." : L"System File Cache trim requires Administrator/TI privileges.");
        }
        else if (id == IDC_CHK_LEAK_WATCHDOG) { toggleCfg(g.cfg.leak_watchdog_enabled, g.chkLeakWatchdog); }
        else if (id == IDC_BTN_LEAK_RESTART) {
            int sel = ListView_GetNextItem(g.listLeakProcs, -1, LVNI_SELECTED);
            if (sel >= 0 && static_cast<size_t>(sel) < g.leak_snap.top_handle_procs.size()) {
                const auto& le = g.leak_snap.top_handle_procs[static_cast<size_t>(sel)];
                if (le.is_protected) {
                    SetStatusToast(L"Blocked: " + le.name + L" is a critical protected OS process.");
                } else if (le.exe_path.empty()) {
                    SetStatusToast(L"Cannot restart " + le.name + L": executable path unavailable.");
                } else {
                    DWORD newPid = 0;
                    bool okR = RestartProcessByPid(le.pid, le.exe_path, L"", g.cfg.restart_inherit_privs, &newPid);
                    SetStatusToast(okR ? (L"Restarted leaking process " + le.name + L" (New PID " + std::to_wstring(newPid) + L").")
                                       : (L"Failed to restart " + le.name + L"."));
                    RefreshLeakHunterUI();
                }
            } else {
                SetStatusToast(L"Select a leaking process in the left table first.");
            }
        }
        else if (id >= IDC_CHK_REG_BASE && id < IDC_CHK_REG_BASE + 10) { ActiveRegionMask() ^= kRegions[id - IDC_CHK_REG_BASE].mask; repaintRegions(); }
        else if (id == IDC_CHK_EMPTY_ALL)     { uint32_t& m = ActiveRegionMask(); m = (m == REDUCT_MASK_ALL) ? 0 : REDUCT_MASK_ALL; repaintRegions(); }
        else if (id == IDC_BTN_PRESET_ALL)    { ActiveRegionMask() = REDUCT_MASK_ALL;      repaintRegions(); }
        else if (id == IDC_BTN_PRESET_BAL)    { ActiveRegionMask() = REDUCT_MASK_BALANCED; repaintRegions(); }
        else if (id == IDC_BTN_PRESET_GAME)   { ActiveRegionMask() = REDUCT_MASK_GAMING;   repaintRegions(); }
        else if (id == IDC_BTN_PRESET_PF)     { ActiveRegionMask() = REDUCT_MASK_PAGEFILE; repaintRegions(); }
        else if (id == IDC_BTN_PRESET_NONE)   { ActiveRegionMask() = 0;                    repaintRegions(); }
        else if (id == IDC_EDIT_PROC_SEARCH && code == EN_CHANGE) RebuildVisibleProcRows();
        else if (id == IDC_BTN_PROC_EXPAND)   { g.proc_tree_expanded = true;  g.collapsed_pids.clear(); RebuildVisibleProcRows(); }
        else if (id == IDC_BTN_PROC_COLLAPSE) { g.proc_tree_expanded = false; g.collapsed_pids.clear(); for (const auto& p : g.processes) if (p.child_count > 0) g.collapsed_pids.insert(p.pid); RebuildVisibleProcRows(); }
        else if (id == IDC_BTN_PROC_SELALL)   SelectAllListView(g.listProcs, true);
        else if (id == IDC_BTN_PROC_CLEAR)    SelectAllListView(g.listProcs, false);
        else if (id == IDC_BTN_PROC_CLEAN || id == IDM_PROC_CLEAN) {
            auto pids = GetSelectedPids(g.listProcs); int64_t tf = 0; int cnt = 0;
            for (DWORD pid : pids) { int64_t f = 0; if (CleanSingleProcess(pid, &f)) { tf += f; cnt++; } }
            PopulateProcessList();
            std::wstring cm = L"Cleaned " + std::to_wstring(cnt) + L" process(es), freed " + FormatBytes(tf);
            SetWindowTextW(g.editReport, cm.c_str());
            SetStatusToast(pids.empty() ? L"Select or check at least one process first." : cm);
            LogEvent(LogLevel::TRACE, L"PROCUI", L"Clean Selected: " + cm);
        } else if (id == IDC_BTN_PROC_MONITOR || id == IDM_PROC_MONITOR) AddSelectedProcessesToMonitored();
        else if (id == IDC_BTN_PROC_EXCLUDE || id == IDM_PROC_EXCLUDE)   AddSelectedProcessesToExcluded();
        else if (id == IDM_PROC_SUSPEND)      { for (DWORD pid : GetSelectedPids(g.listProcs)) SuspendProcess(pid); }
        else if (id == IDM_PROC_RESUME)       { for (DWORD pid : GetSelectedPids(g.listProcs)) ResumeProcess(pid); }
        else if (id == IDM_PROC_PRIO_RT)      { for (DWORD pid : GetSelectedPids(g.listProcs)) SetProcessPriority(pid, REALTIME_PRIORITY_CLASS); }
        else if (id == IDM_PROC_PRIO_HIGH)    { for (DWORD pid : GetSelectedPids(g.listProcs)) SetProcessPriority(pid, HIGH_PRIORITY_CLASS); }
        else if (id == IDM_PROC_PRIO_ABOVE)   { for (DWORD pid : GetSelectedPids(g.listProcs)) SetProcessPriority(pid, ABOVE_NORMAL_PRIORITY_CLASS); }
        else if (id == IDM_PROC_PRIO_NORM)    { for (DWORD pid : GetSelectedPids(g.listProcs)) SetProcessPriority(pid, NORMAL_PRIORITY_CLASS); }
        else if (id == IDM_PROC_PRIO_BELOW)   { for (DWORD pid : GetSelectedPids(g.listProcs)) SetProcessPriority(pid, BELOW_NORMAL_PRIORITY_CLASS); }
        else if (id == IDM_PROC_PRIO_IDLE)    { for (DWORD pid : GetSelectedPids(g.listProcs)) SetProcessPriority(pid, IDLE_PRIORITY_CLASS); }
        else if (id == IDM_PROC_COPY_PATH || id == IDM_PROC_COPY_CMD) {
            auto pids = GetSelectedPids(g.listProcs);
            if (!pids.empty()) {
                for (const auto& p : g.processes) {
                    if (p.pid == pids[0]) {
                        std::wstring txt = (id == IDM_PROC_COPY_PATH) ? (p.exe_path.empty() ? p.name : p.exe_path) : p.command_line;
                        if (!txt.empty() && OpenClipboard(hwnd)) {
                            EmptyClipboard();
                            size_t bytes = (txt.size() + 1) * sizeof(wchar_t);
                            HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
                            if (hg) { std::memcpy(GlobalLock(hg), txt.c_str(), bytes); GlobalUnlock(hg); SetClipboardData(CF_UNICODETEXT, hg); }
                            CloseClipboard();
                            SetStatusToast(id == IDM_PROC_COPY_PATH ? L"Copied file path to clipboard." : L"Copied command line to clipboard.");
                        }
                        break;
                    }
                }
            }
        } else if (id == IDM_PROC_PROPERTIES) {
            auto pids = GetSelectedPids(g.listProcs);
            if (!pids.empty()) {
                for (const auto& p : g.processes) {
                    if (p.pid == pids[0] && !p.exe_path.empty()) {
                        SHELLEXECUTEINFOW sei{}; sei.cbSize = sizeof(sei); sei.hwnd = hwnd;
                        sei.lpVerb = L"properties"; sei.lpFile = p.exe_path.c_str();
                        sei.nShow = SW_SHOW; sei.fMask = SEE_MASK_INVOKEIDLIST;
                        ShellExecuteExW(&sei); break;
                    }
                }
            }
        }
        else if (id == IDM_PROC_OPEN_LOC) {
            auto pids = GetSelectedPids(g.listProcs);
            if (!pids.empty()) {
                for (const auto& p : g.processes) {
                    if (p.pid == pids[0] && !p.exe_path.empty()) {
                        std::wstring arg = L"/select,\"" + p.exe_path + L"\"";
                        ShellExecuteW(hwnd, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL); break;
                    }
                }
            }
        } else if (id == IDC_BTN_PROC_RESTART || id == IDM_PROC_RESTART) {
            auto pids = GetSelectedPids(g.listProcs);
            int restarted = 0, failed = 0;
            DWORD lastNewPid = 0;
            std::wstring lastName;
            for (DWORD pid : pids) {
                std::wstring exePath, cmdLine, pName;
                for (const auto& p : g.processes) {
                    if (p.pid == pid) { exePath = p.exe_path; cmdLine = p.command_line; pName = p.name; break; }
                }
                DWORD newPid = 0;
                if (RestartProcessByPid(pid, exePath, cmdLine, g.cfg.restart_inherit_privs, &newPid)) {
                    restarted++; lastNewPid = newPid; lastName = pName;
                } else {
                    failed++;
                }
            }
            PopulateProcessList();
            if (restarted == 1 && failed == 0) {
                SetStatusToast(L"Restarted " + lastName + L" -> new PID " + std::to_wstring(lastNewPid) + L".");
            } else if (restarted > 0) {
                SetStatusToast(L"Restarted " + std::to_wstring(restarted) + L" process(es)" +
                               (failed ? (L" (" + std::to_wstring(failed) + L" skipped/protected).") : L"."));
            } else if (!pids.empty()) {
                SetStatusToast(L"Could not restart selected process (protected system process or missing executable path).");
            }
        } else if (id == IDC_BTN_PROC_KILL || id == IDM_PROC_KILL) {
            for (DWORD pid : GetSelectedPids(g.listProcs)) { TerminateProcessForce(pid); }
            PopulateProcessList();
        } else if (id == IDM_PROC_KILL_TREE) {
            for (DWORD pid : GetSelectedPids(g.listProcs)) { TerminateProcessTree(pid); }
            PopulateProcessList();
        } else if (id == IDC_BTN_MON_ADD) {
            wchar_t nBuf[512] = {}, tBuf[32] = {}, cBuf[32] = {};
            GetWindowTextW(g.comboMonProc, nBuf, 511); GetWindowTextW(g.editMonThresh, tBuf, 31); GetWindowTextW(g.editMonCooldown, cBuf, 31);
            std::wstring input(nBuf);
            uint32_t mb = static_cast<uint32_t>(std::max(1, _wtoi(tBuf)));
            uint32_t cd = static_cast<uint32_t>(std::max(5, _wtoi(cBuf)));
            auto selIdx = GetSelectedMonitoredIndices();
            if (selIdx.size() > 1) {
                // v9.5.0 FIX: Bulk update Threshold & Cooldown for ALL checked/selected monitored processes!
                for (int idx : selIdx) {
                    if (idx >= 0 && static_cast<size_t>(idx) < g.cfg.monitored.size()) {
                        g.cfg.monitored[idx].threshold_mb = mb;
                        g.cfg.monitored[idx].cooldown_sec = cd;
                        g.cfg.monitored[idx].enabled = true;
                    }
                }
                SaveAppConfig(g.cfg); PopulateMonitoredList();
                SetStatusToast(L"Bulk-updated " + std::to_wstring(selIdx.size()) + L" selected monitored process(es): Threshold=" +
                               std::to_wstring(mb) + L" MB, Cooldown=" + std::to_wstring(cd) + L" s.");
            } else if (!input.empty()) {
                std::wstring resolvedPath, resolvedName = ExtractFileNameFromPath(input);
                if (input.find(L'\\') != std::wstring::npos || input.find(L'/') != std::wstring::npos) {
                    resolvedPath = input;
                } else {
                    for (const auto& p : g.processes) {
                        if (_wcsicmp(p.name.c_str(), input.c_str()) == 0 && !p.exe_path.empty()) { resolvedPath = p.exe_path; break; }
                    }
                }
                std::wstring key = NormalizeProcessPathKey(resolvedPath, resolvedName);
                bool updated = false;
                for (auto& r : g.cfg.monitored) {
                    if (NormalizeProcessPathKey(r.exe_path, r.name) == key) {
                        r.threshold_mb = mb; r.cooldown_sec = cd; r.enabled = true;
                        if (r.exe_path.empty() && !resolvedPath.empty()) r.exe_path = resolvedPath;
                        updated = true; break;
                    }
                }
                if (!updated) g.cfg.monitored.push_back(MonitoredRule{ true, resolvedName, resolvedPath, 0, mb, cd, 0, 0 });
                SaveAppConfig(g.cfg); PopulateMonitoredList();
                SetStatusToast(updated ? L"Updated existing Path+Filename Monitored rule (no duplicate created)." : L"Added unique Path+Filename rule to Monitored Auto-Clean.");
            } else if (selIdx.size() == 1) {
                int idx = selIdx[0];
                g.cfg.monitored[idx].threshold_mb = mb;
                g.cfg.monitored[idx].cooldown_sec = cd;
                g.cfg.monitored[idx].enabled = true;
                SaveAppConfig(g.cfg); PopulateMonitoredList();
                SetStatusToast(L"Updated selected monitored rule: Threshold=" + std::to_wstring(mb) + L" MB, Cooldown=" + std::to_wstring(cd) + L" s.");
            }
        } else if (id == IDC_BTN_MON_SELALL)   SelectAllListView(g.listMonitored, true);
        else if (id == IDC_BTN_MON_CLEAR)      SelectAllListView(g.listMonitored, false);
        else if (id == IDC_BTN_MON_CLEAN_NOW)  { EvaluateMonitoredProcesses(true); PopulateMonitoredList(); }
        else if (id == IDC_BTN_MON_REMOVE) {
            auto sel = GetSelectedMonitoredIndices();
            std::sort(sel.rbegin(), sel.rend());
            for (int r : sel) {
                if (r >= 0 && static_cast<size_t>(r) < g.cfg.monitored.size()) {
                    g.mon_checked_keys.erase(NormalizeProcessPathKey(g.cfg.monitored[r].exe_path, g.cfg.monitored[r].name));
                    g.cfg.monitored.erase(g.cfg.monitored.begin() + r);
                }
            }
            SaveAppConfig(g.cfg); PopulateMonitoredList();
        } else if (id == IDC_BTN_EX_SELALL)    SelectAllListView(g.listExcluded, true);
        else if (id == IDC_BTN_EX_CLEARSEL)    SelectAllListView(g.listExcluded, false);
        else if (id == IDC_BTN_EX_REMOVE) {
            std::vector<int> sel;
            int cnt = ListView_GetItemCount(g.listExcluded);
            for (int i = 0; i < cnt && static_cast<size_t>(i) < g.cfg.excluded.size(); ++i) {
                bool chk = (ListView_GetCheckState(g.listExcluded, i) != 0);
                bool hlt = (ListView_GetItemState(g.listExcluded, i, LVIS_SELECTED) & LVIS_SELECTED) != 0;
                if (chk || hlt) sel.push_back(i);
            }
            std::sort(sel.rbegin(), sel.rend());
            for (int r : sel) if (r >= 0 && static_cast<size_t>(r) < g.cfg.excluded.size()) g.cfg.excluded.erase(g.cfg.excluded.begin() + r);
            SaveAppConfig(g.cfg); PopulateExcludedList();
        } else if (id == IDC_BTN_EX_CLEARALL)  { g.cfg.excluded.clear(); SaveAppConfig(g.cfg); PopulateExcludedList(); }
        else if (id == IDC_BTN_OPEN_ROOT || id == IDC_BTN_LOG_FOLDER) ShellExecuteW(hwnd, L"open", GetAppDirectory().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if ((id == IDC_COMBO_TRAY_PRESET || id == IDC_COMBO_TRAY_METRIC) && code == CBN_SELCHANGE) {
            g.cfg.tray_metric = std::max(0, static_cast<int>(SendMessageW(g.comboTrayMetric, CB_GETCURSEL, 0, 0)));
            g.cfg.tray_preset = std::max(0, static_cast<int>(SendMessageW(g.comboTrayPreset, CB_GETCURSEL, 0, 0)));
            SaveAppConfig(g.cfg); UpdateTrayIcon(); InvalidateRect(hwnd, nullptr, FALSE);
        } else if (id == IDC_COMBO_REFRESH_RATE && code == CBN_SELCHANGE) {
            int sel = std::clamp(static_cast<int>(SendMessageW(g.comboRefreshRate, CB_GETCURSEL, 0, 0)), 0, 4);
            g.cfg.refresh_interval_ms = kRefreshPresetsMs[sel];
            ApplyRefreshTimer(hwnd);
            SaveAppConfig(g.cfg);
        } else if ((id == IDC_COMBO_LOG_ENTITY || id == IDC_COMBO_LOG_LEVEL) && code == CBN_SELCHANGE) {
            RefreshFilteredLogs();
        } else if (id == IDC_BTN_SAVE_SETTINGS) {
            wchar_t b1[32]={}, b2[32]={}, b3[32]={}, b4[32]={}, b5[32]={};
            GetWindowTextW(g.editInterval, b1, 31); GetWindowTextW(g.editThreshold, b2, 31);
            GetWindowTextW(g.editVirtThresh, b3, 31); GetWindowTextW(g.editWarnPct, b4, 31); GetWindowTextW(g.editDangerPct, b5, 31);
            g.cfg.auto_clean_interval_sec  = std::max(10, _wtoi(b1));
            g.cfg.auto_clean_threshold_pct = std::clamp(_wtoi(b2), 30, 99);
            g.cfg.virt_threshold_pct       = std::clamp(_wtoi(b3), 30, 99);
            g.cfg.warn_pct                 = std::clamp(_wtoi(b4), 30, 95);
            g.cfg.danger_pct               = std::clamp(_wtoi(b5), 50, 99);
            g.cfg.auto_clean_scope  = std::max(0, static_cast<int>(SendMessageW(g.comboScope, CB_GETCURSEL, 0, 0)));
            g.cfg.tray_metric       = std::max(0, static_cast<int>(SendMessageW(g.comboTrayMetric, CB_GETCURSEL, 0, 0)));
            g.cfg.tray_preset       = std::max(0, static_cast<int>(SendMessageW(g.comboTrayPreset, CB_GETCURSEL, 0, 0)));
            int rSel = std::clamp(static_cast<int>(SendMessageW(g.comboRefreshRate, CB_GETCURSEL, 0, 0)), 0, 4);
            g.cfg.refresh_interval_ms = kRefreshPresetsMs[rSel];
            g.auto_clean_countdown  = g.cfg.auto_clean_interval_sec;
            g.last_autoclean_ms     = GetTickCount64();
            ApplyRefreshTimer(hwnd);
            SaveAppConfig(g.cfg); UpdateTrayIcon(); SyncGlobalHotkey(hwnd);
            MessageBoxW(hwnd, L"All settings saved to config.ini.", L"System Memory Manager v9.5.0", MB_OK | MB_ICONINFORMATION);
        } else if (id == IDC_BTN_LOG_REFRESH) RefreshFilteredLogs();
        else if (id == IDC_BTN_LOG_CLEAR)     { ClearLogFile(); SetWindowTextW(g.editLogs, L"Log cleared."); }
        else if (id == IDM_TRAY_SHOW)         ToggleWindowShowHide(hwnd);
        else if (id == IDM_TRAY_EXIT)         DestroyWindow(hwnd);
        return 0;
    }

    case WM_CLOSE:
        if (g.cfg.close_to_tray) { ShowWindow(hwnd, SW_HIDE); return 0; }
        DestroyWindow(hwnd); return 0;

    case WM_EXITSIZEMOVE: {
        WINDOWPLACEMENT wp{}; wp.length = sizeof(wp);
        if (GetWindowPlacement(hwnd, &wp)) {
            g.cfg.win_maximized = (wp.showCmd == SW_SHOWMAXIMIZED);
            g.cfg.win_x = wp.rcNormalPosition.left;
            g.cfg.win_y = wp.rcNormalPosition.top;
            g.cfg.win_w = wp.rcNormalPosition.right - wp.rcNormalPosition.left;
            g.cfg.win_h = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
            SaveAppConfig(g.cfg);
        }
        return 0;
    }

    case WM_DESTROY: {
        CaptureProcColumnLayout();
        WINDOWPLACEMENT wp{}; wp.length = sizeof(wp);
        if (GetWindowPlacement(hwnd, &wp)) {
            g.cfg.win_maximized = (wp.showCmd == SW_SHOWMAXIMIZED);
            g.cfg.win_x = wp.rcNormalPosition.left;
            g.cfg.win_y = wp.rcNormalPosition.top;
            g.cfg.win_w = wp.rcNormalPosition.right - wp.rcNormalPosition.left;
            g.cfg.win_h = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
            SaveAppConfig(g.cfg);
        }
    }
        g_shutting_down.store(true, std::memory_order_release);
        RequestCleanerShutdown();
        UnregisterHotKey(hwnd, HOTKEY_QUICK_CLEAN);
        KillTimer(hwnd, TIMER_TELEMETRY); KillTimer(hwnd, TIMER_ANIM);
        KillTimer(hwnd, TIMER_CLEAN_COUNTDOWN); KillTimer(hwnd, TIMER_PERF_60FPS); KillTimer(hwnd, TIMER_IP_HOVER);
        if (g.hwndIpPopup) { DestroyWindow(g.hwndIpPopup); g.hwndIpPopup = nullptr; }
        DeactivateAbsoluteAuthority();
        if (g.tray_added) { Shell_NotifyIconW(NIM_DELETE, &g.nid); g.tray_added = false; }
        if (g.hTrayIcon)   DestroyIcon(g.hTrayIcon);
        if (g.hProcIcons)    { ImageList_Destroy(g.hProcIcons);    g.hProcIcons = nullptr; }
        if (g.hProcChkIcons) { ImageList_Destroy(g.hProcChkIcons); g.hProcChkIcons = nullptr; }
        if (g.hBmpMonMenu)   { DeleteObject(g.hBmpMonMenu);        g.hBmpMonMenu = nullptr; }
        if (g.hBmpExclMenu)  { DeleteObject(g.hBmpExclMenu);       g.hBmpExclMenu = nullptr; }
        if (g.hFontTitle)  DeleteObject(g.hFontTitle);
        if (g.hFontBold)   DeleteObject(g.hFontBold);
        if (g.hFontNorm)   DeleteObject(g.hFontNorm);
        if (g.hFontSmall)  DeleteObject(g.hFontSmall);
        if (g.hFontMono)   DeleteObject(g.hFontMono);
        if (g.hFontMonoB)  DeleteObject(g.hFontMonoB);
        if (g.hBrushRoot)  DeleteObject(g.hBrushRoot);
        if (g.hBrushPanel) DeleteObject(g.hBrushPanel);
        if (g.hBrushCard)  DeleteObject(g.hBrushCard);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR lpCmdLine, int nCmdShow) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    SetUnhandledExceptionFilter(SmmUnhandledExceptionFilter);
    std::set_terminate([]() {
        LogEvent(LogLevel::ERR, L"CRASH_GUARD", L"std::terminate invoked — aborting cleanly.");
        ExitProcess(1);
    });
    EnableAllPrivileges(false);
    g.cfg = LoadAppConfig();
    g.auto_clean_countdown = g.cfg.auto_clean_interval_sec;

    std::wstring cmd(lpCmdLine ? lpCmdLine : L"");
    if (cmd.find(L"--absolute-authority") != std::wstring::npos || g.cfg.permission_stage == 2 || g.cfg.absolute_authority_on)
        g.auth = SetPermissionStage(2);
    else if (cmd.find(L"--stage-admin") != std::wstring::npos || g.cfg.permission_stage == 1)
        g.auth = SetPermissionStage(1);
    else
        g.auth = SetPermissionStage(0);

    if (cmd.find(L"--clean") != std::wstring::npos) {
        CleanReport rep = CleanMemory(g.cfg.mask, L"CLI Headless Clean", g.cfg.excluded, g.cfg.fast_1s_mode, g.cfg.force_ring0_ws);
        return rep.regions.empty() ? 1 : 0;
    }
    if (cmd.find(L"--self-test") != std::wstring::npos) {
        MemoryStats ms = QueryMemoryStats();
        return (ms.phys_total > 0) ? 0 : 1;
    }

    if (HMODULE u32 = GetModuleHandleW(L"user32.dll")) {
        using PFN_SetDpi = BOOL(WINAPI*)(HANDLE);
        auto fn = reinterpret_cast<PFN_SetDpi>(GetProcAddress(u32, "SetProcessDpiAwarenessContext"));
        if (fn) fn(reinterpret_cast<HANDLE>(-4));
    }

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon         = LoadIconW(hInstance, MAKEINTRESOURCEW(1));
    wc.hbrBackground = CreateSolidBrush(COL_ROOT);
    wc.lpszClassName = L"SMMNativeV66Class";
    RegisterClassExW(&wc);
    WNDCLASSEXW wcp{};
    wcp.cbSize        = sizeof(wcp);
    wcp.lpfnWndProc   = IpPopupWndProc;
    wcp.hInstance     = hInstance;
    wcp.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wcp.lpszClassName = L"SMMIpPopupClass";
    RegisterClassExW(&wcp);

    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartupInput gdipIn;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdipIn, nullptr);

    int wx = (g.cfg.win_x >= 0) ? g.cfg.win_x : CW_USEDEFAULT;
    int wy = (g.cfg.win_y >= 0) ? g.cfg.win_y : CW_USEDEFAULT;
    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"System Memory Manager v9.5.0 - Pure C++23 Native Ring-0 Engine",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        wx, wy, g.cfg.win_w, g.cfg.win_h,
        nullptr, nullptr, hInstance, nullptr
    );
    if (!hwnd) { Gdiplus::GdiplusShutdown(gdiplusToken); return 1; }

    if (HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        using PFN_DwmSet = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
        auto fn = reinterpret_cast<PFN_DwmSet>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
        if (fn) { BOOL dark = TRUE; fn(hwnd, 20, &dark, sizeof(dark)); }
        FreeLibrary(dwm);
    }

    if (!g.cfg.start_minimized) {
        ShowWindow(hwnd, g.cfg.win_maximized ? SW_SHOWMAXIMIZED : nCmdShow);
        UpdateWindow(hwnd);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (g.hotkey_recording &&
            (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN ||
             msg.message == WM_KEYUP   || msg.message == WM_SYSKEYUP)) {
            HandleHotkeyRecordKey(hwnd, msg.message, static_cast<UINT>(msg.wParam));
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    Gdiplus::GdiplusShutdown(gdiplusToken);
    return static_cast<int>(msg.wParam);
}
