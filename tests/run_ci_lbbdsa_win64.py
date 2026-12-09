import ctypes
import ctypes.wintypes as wt
import pathlib
import subprocess
import time
from PIL import Image, ImageGrab

user32 = ctypes.windll.user32
gdi32  = ctypes.windll.gdi32
user32.SetProcessDPIAware()

ROOT = pathlib.Path.cwd()
EVID = ROOT / "lbbdsa_evidence"
EVID.mkdir(parents=True, exist_ok=True)
LOG  = ROOT / "lbbdsa_verification.log"

def log(msg: str):
    print(msg, flush=True)
    with LOG.open("a", encoding="utf-8") as f:
        f.write(msg + "\n")

class RECT(ctypes.Structure):
    _fields_ = [("left", ctypes.c_long), ("top", ctypes.c_long),
                ("right", ctypes.c_long), ("bottom", ctypes.c_long)]

class POINT(ctypes.Structure):
    _fields_ = [("x", ctypes.c_long), ("y", ctypes.c_long)]

def find_smm_hwnd():
    found = []
    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def enum_cb(hwnd, _lp):
        if user32.IsWindowVisible(hwnd):
            buf = ctypes.create_unicode_buffer(256)
            user32.GetWindowTextW(hwnd, buf, 256)
            if "System Memory Manager" in buf.value:
                found.append(hwnd)
        return True
    user32.EnumWindows(enum_cb, 0)
    return found[0] if found else None

def capture_hwnd(hwnd, out_png: pathlib.Path, include_popups=False):
    user32.SetForegroundWindow(hwnd)
    time.sleep(0.25)
    rc = RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(rc))
    w, h = rc.right - rc.left, rc.bottom - rc.top
    if include_popups:
        img = ImageGrab.grab(bbox=(rc.left, rc.top, rc.right, rc.bottom), all_screens=True)
        img.save(out_png)
        return w, h
    hwndDC = user32.GetWindowDC(hwnd)
    mfcDC  = gdi32.CreateCompatibleDC(hwndDC)
    bmp    = gdi32.CreateCompatibleBitmap(hwndDC, w, h)
    old    = gdi32.SelectObject(mfcDC, bmp)
    ok = user32.PrintWindow(hwnd, mfcDC, 2)
    if not ok:
        ok = user32.PrintWindow(hwnd, mfcDC, 0)
    class BITMAPINFOHEADER(ctypes.Structure):
        _fields_ = [("biSize", wt.DWORD), ("biWidth", wt.LONG), ("biHeight", wt.LONG),
                    ("biPlanes", wt.WORD), ("biBitCount", wt.WORD), ("biCompression", wt.DWORD),
                    ("biSizeImage", wt.DWORD), ("biXPelsPerMeter", wt.LONG), ("biYPelsPerMeter", wt.LONG),
                    ("biClrUsed", wt.DWORD), ("biClrImportant", wt.DWORD)]
    bmi = BITMAPINFOHEADER()
    bmi.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    bmi.biWidth = w
    bmi.biHeight = -h
    bmi.biPlanes = 1
    bmi.biBitCount = 32
    bmi.biCompression = 0
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(mfcDC, bmp, 0, h, buf, ctypes.byref(bmi), 0)
    gdi32.SelectObject(mfcDC, old)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(mfcDC)
    user32.ReleaseDC(hwnd, hwndDC)
    img = Image.frombuffer("RGBA", (w, h), buf, "raw", "BGRA", 0, 1).convert("RGB")
    img.save(out_png)
    return w, h

def tab_center_x(cw: int, idx: int) -> int:
    tw = [174, 148, 102, 190, 186, 80, 134, 136]
    tot = sum(tw)
    avail = max(400, cw - 28 - 7 * 6)
    if tot > avail:
        scale = avail / tot
        used = 0
        for i in range(8):
            tw[i] = max(60, avail - used) if i == 7 else max(58, int(tw[i] * scale))
            used += tw[i]
    x = 14
    for i in range(idx):
        x += tw[i] + 6
    return x + tw[idx] // 2

def click_client(hwnd, cx, cy):
    pt = POINT(cx, cy)
    user32.ClientToScreen(hwnd, ctypes.byref(pt))
    user32.SetCursorPos(pt.x, pt.y)
    time.sleep(0.08)
    user32.mouse_event(0x0002, 0, 0, 0, 0)
    time.sleep(0.05)
    user32.mouse_event(0x0004, 0, 0, 0, 0)

def hover_client(hwnd, cx, cy, sec=1.4):
    pt = POINT(cx, cy)
    user32.ClientToScreen(hwnd, ctypes.byref(pt))
    user32.SetCursorPos(pt.x, pt.y)
    time.sleep(sec)

def send_ctrl_a_and_type(text: str):
    user32.keybd_event(0x11, 0, 0, 0)
    user32.keybd_event(0x41, 0, 0, 0)
    user32.keybd_event(0x41, 0, 2, 0)
    user32.keybd_event(0x11, 0, 2, 0)
    time.sleep(0.05)
    user32.keybd_event(0x08, 0, 0, 0)
    user32.keybd_event(0x08, 0, 2, 0)
    time.sleep(0.05)
    for ch in text:
        vk = ord(ch.upper())
        user32.keybd_event(vk, 0, 0, 0)
        user32.keybd_event(vk, 0, 2, 0)
        time.sleep(0.03)

def main():
    (ROOT / "config.ini").write_text(
        "[General]\nMask=1023\nMaskMonitored=283\nMaskAutoClean=1023\nFast1sMode=1\nPermissionStage=2\n"
        "[Window]\nX=10\nY=10\nW=1440\nH=860\nMaximized=0\n"
        "[Monitored]\nEnabled=1\nCount=3\n"
        "Item0=0|svchost.exe|C:\\Windows\\System32\\svchost.exe|250|30\n"
        "Item1=0|explorer.exe|C:\\Windows\\explorer.exe|250|30\n"
        "Item2=0|brave.exe|C:\\Program Files\\BraveSoftware\\Brave-Browser\\Application\\brave.exe|250|30\n"
        "[Excluded]\nCount=2\n"
        "Item0=explorer.exe|C:\\Windows\\explorer.exe|2026-12-06 12:00:00\n"
        "Item1=ffmpeg.exe|C:\\tools\\ffmpeg.exe|2026-12-06 12:01:00\n",
        encoding="utf-8",
    )

    t_launch0 = time.perf_counter()
    proc = subprocess.Popen([str(ROOT / "SystemMemoryManager.exe")], cwd=str(ROOT))
    try:
        hwnd = None
        for _ in range(200):
            hwnd = find_smm_hwnd()
            if hwnd:
                break
            time.sleep(0.05)
        startup_ms = (time.perf_counter() - t_launch0) * 1000.0
        if not hwnd:
            raise RuntimeError("SystemMemoryManager.exe window did not appear within 10s")
        log(f"[GUI-STARTUP] Cold window visible in {startup_ms:.1f} ms (Target < 2000 ms)")
        time.sleep(1.5)

        rcC = RECT()
        user32.GetClientRect(hwnd, ctypes.byref(rcC))
        cw, ch = rcC.right, rcC.bottom
        log(f"[GUI] Launched SystemMemoryManager.exe HWND=0x{hwnd:X} client={cw}x{ch}")

        # 1. Tab 0: All, Monitored Process, Auto-clean sub-tabs
        capture_hwnd(hwnd, EVID / "01_tab0_all.png")
        rw = max(420, cw - 506 - 24)
        rtw = (rw - 12) // 3
        click_client(hwnd, 506 + rtw + 6 + rtw // 2, 196)
        time.sleep(0.6)
        capture_hwnd(hwnd, EVID / "02_tab0_mon_subtab.png")
        click_client(hwnd, 506 + 2 * (rtw + 6) + rtw // 2, 196)
        time.sleep(0.6)
        capture_hwnd(hwnd, EVID / "03_tab0_auto_subtab.png")

        # 2. Tab 1: Process Memory + 1.4s IP hover popup + IP glow toggle
        click_client(hwnd, tab_center_x(cw, 1), 128)
        time.sleep(1.5)
        capture_hwnd(hwnd, EVID / "04_tab1_processes.png")
        ip_x = (cw - 162) if cw >= 1395 else 612
        ip_y = 202 if cw >= 1395 else 236
        hover_client(hwnd, ip_x, ip_y, 1.4)
        capture_hwnd(hwnd, EVID / "05_tab1_ip_hover_popup.png", include_popups=True)
        click_client(hwnd, ip_x, ip_y)  # Toggle IP glow ON
        time.sleep(0.4)

        # 3. Tab 2: Performance (CPU + Memory sidebar click)
        click_client(hwnd, tab_center_x(cw, 2), 128)
        time.sleep(1.2)
        capture_hwnd(hwnd, EVID / "06_tab2_perf_cpu.png")
        click_client(hwnd, 120, 290)  # Memory sidebar card
        time.sleep(0.8)
        capture_hwnd(hwnd, EVID / "07_tab2_perf_memory.png")

        # 4. Tab 3: Monitored Auto-Clean + Select All + Bulk Cooldown 75s
        click_client(hwnd, tab_center_x(cw, 3), 128)
        time.sleep(1.2)
        monCompact = (cw < 1220)
        click_client(hwnd, 88, 230)  # Select All (Ctrl+A)
        time.sleep(0.7)
        click_client(hwnd, 540 if monCompact else 680, 199)  # Cooldown edit box
        time.sleep(0.2)
        send_ctrl_a_and_type("75")
        time.sleep(0.2)
        click_client(hwnd, 634 if monCompact else 790, 199)  # + Add / Update
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "08_tab3_monitored_selall_bulk.png")

        cfg_txt = (ROOT / "config.ini").read_text(encoding="utf-8", errors="replace")
        ok_bulk = ("|250|75" in cfg_txt and "Item0=1|" in cfg_txt and "Item1=1|" in cfg_txt and "Item2=1|" in cfg_txt)
        log(f"[GUI] Tab 3 Select All + Bulk Cooldown 75s persistence: {'PASS' if ok_bulk else 'FAIL'}")
        if not ok_bulk:
            raise RuntimeError("Bulk cooldown 75s or auto-enabled recovery did not persist to config.ini!")

        # 5. Tab 4: Excluded
        click_client(hwnd, tab_center_x(cw, 4), 128)
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "09_tab4_excluded.png")

        # 6. Tab 5: Settings + Live Keypress/Macro Hotkey Recording (Issue #32: Ctrl+Alt+Shift+F9)
        click_client(hwnd, tab_center_x(cw, 5), 128)
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "10_tab5_settings.png")
        v94_frames = EVID / "_v94_frames"
        v94_frames.mkdir(parents=True, exist_ok=True)
        v94_idx = 0
        def snap_v94():
            nonlocal v94_idx
            capture_hwnd(hwnd, v94_frames / f"v_{v94_idx:03d}.png")
            v94_idx += 1

        snap_v94()
        # Compute exact position of btnRecordHotkey in Tab 5 (matching LayoutControls)
        t5_margin = 14
        t5_top = 154
        t5_bot = ch - 28
        t5_midX = cw // 2
        t5_midY = t5_top + (t5_bot - t5_top) * 63 // 100
        t5_c1x = t5_margin + 14
        t5_c1w = t5_midX - t5_margin - 34
        hkChkW = max(130, min(196, t5_c1w - 278))
        hkRecW = max(160, t5_c1w - hkChkW - 72)
        rec_cx = t5_c1x + hkChkW + 6 + hkRecW // 2
        rec_cy = t5_midY + 104 + 12

        click_client(hwnd, rec_cx, rec_cy)
        time.sleep(0.5)
        capture_hwnd(hwnd, EVID / "10b_tab5_hotkey_recording.png")
        snap_v94()

        # Send real hardware 3-modifier macro keypress: Ctrl + Alt + Shift + F9
        user32.keybd_event(0x11, 0, 0, 0)  # VK_CONTROL down
        time.sleep(0.05)
        user32.keybd_event(0x12, 0, 0, 0)  # VK_MENU (Alt) down
        time.sleep(0.05)
        user32.keybd_event(0x10, 0, 0, 0)  # VK_SHIFT down
        time.sleep(0.15)
        snap_v94()
        user32.keybd_event(0x78, 0, 0, 0)  # VK_F9 down
        time.sleep(0.08)
        user32.keybd_event(0x78, 0, 2, 0)  # VK_F9 up
        user32.keybd_event(0x10, 0, 2, 0)  # VK_SHIFT up
        user32.keybd_event(0x12, 0, 2, 0)  # VK_MENU up
        user32.keybd_event(0x11, 0, 2, 0)  # VK_CONTROL up
        time.sleep(0.6)
        capture_hwnd(hwnd, EVID / "10c_tab5_hotkey_recorded.png")
        snap_v94()

        cfg_hk = (ROOT / "config.ini").read_text(encoding="utf-8", errors="replace")
        hk_ok = ("GlobalHotkeyMods=7" in cfg_hk and "GlobalHotkeyVK=120" in cfg_hk)
        log(f"[GUI-HOTKEY] Macro Recording Ctrl+Alt+Shift+F9 persistence: {'PASS' if hk_ok else 'FAIL'}")
        if not hk_ok:
            raise RuntimeError("Macro Hotkey Ctrl+Alt+Shift+F9 did not persist to config.ini!")

        # 7. Tab 6: TRACE Log Console
        click_client(hwnd, tab_center_x(cw, 6), 128)
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "11_tab6_trace_logs.png")

        # 7b. Tab 7: System-Mimicking Aggressor Swarm + Target Free Physical RAM Reclaim Planner (Issues #31 & #33)
        swarm_procs = []
        for mb_sz, hnd_cnt in [(700, 3000), (500, 2000), (350, 1000)]:
            swarm_procs.append(subprocess.Popen(
                [str(ROOT / "smm_memhog.exe"), str(mb_sz), "-", str(hnd_cnt)],
                cwd=str(ROOT), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
            ))
        time.sleep(2.2)  # Allow swarm to commit 1.55 GB real RAM + 6,000 kernel handles

        click_client(hwnd, tab_center_x(cw, 7), 128)
        time.sleep(1.4)
        capture_hwnd(hwnd, EVID / "12_tab7_leak_hunter.png")
        # v9.5.0 Issue #40: Open Kernel Leak Attribution & Treatment Center dialog and capture live screenshot
        user32.PostMessageW(hwnd, 0x0111, 1819, 0) # WM_COMMAND IDC_BTN_LEAK_DIAG
        time.sleep(1.0)
        dlg_hwnd = user32.FindWindowW("SMMLeakDiagClass", None)
        if dlg_hwnd:
            capture_hwnd(dlg_hwnd, EVID / "13_tab7_leak_chain_diag.png")
            snap_v94()
            log("[GUI-DIAG] Captured 13_tab7_leak_chain_diag.png (Kernel Leak Attribution & Treatment Center): PASS")
            user32.PostMessageW(dlg_hwnd, 0x0010, 0, 0) # WM_CLOSE
            time.sleep(0.3)
        else:
            raise RuntimeError("Leak Chain Diag dialog (SMMLeakDiagClass) did not open!")
        snap_v94()

        # Click "80% Free" preset button (x=304+34=338, y=189+12=201) to trigger Target Free RAM Planner & auto-check aggressors
        click_client(hwnd, 338, 201)
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "12b_tab7_leak_plan_selected.png")
        for _ in range(3):
            snap_v94()
            time.sleep(0.25)

        log_t7 = (ROOT / "system_memory_manager.log").read_text(encoding="utf-8", errors="replace") if (ROOT / "system_memory_manager.log").exists() else ""
        plan_ok = ("[TargetPlan]" in log_t7)
        log(f"[GUI-PLANNER] Tab 7 Target Free RAM Planner (80% Free on mimicked swarm): {'PASS' if plan_ok else 'FAIL'}")
        if not plan_ok:
            raise RuntimeError("Tab 7 Target Free RAM Planner did not log [TargetPlan] execution!")

        # Teardown GUI swarm cleanly
        for sp in swarm_procs:
            subprocess.run(["taskkill", "/F", "/T", "/PID", str(sp.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.4)
        log("[GUI] All 15 native Windows GUI screenshots (including Macro Hotkey Recording & Tab 7 Target Planner) captured cleanly.")

        # 8. Live Heavy-Use GUI Stress Storm + Anti-Stutter UI Ping + GDI/USER/Handle Leak Check + MP4 Video
        kernel32 = ctypes.windll.kernel32
        hProc = kernel32.OpenProcess(0x0400, False, proc.pid)
        def get_proc_res():
            hc = wt.DWORD(0)
            if hProc:
                kernel32.GetProcessHandleCount(hProc, ctypes.byref(hc))
            gdi  = user32.GetGuiResources(hProc, 0) if hProc else 0
            usr  = user32.GetGuiResources(hProc, 1) if hProc else 0
            return hc.value, gdi, usr

        hc0, gdi0, usr0 = get_proc_res()
        frames_dir = EVID / "_stress_frames"
        frames_dir.mkdir(parents=True, exist_ok=True)
        max_ping_ms = 0.0
        pings_ok = 0
        pings_tot = 0
        frame_idx = 0
        click_client(hwnd, tab_center_x(cw, 0), 128)
        time.sleep(0.3)

        for burst in range(6):
            # Rapidly trigger Quick Clean RAM + cycle tabs under heavy load
            click_client(hwnd, cw - 78, 26)
            for t_i in [0, 1, 2, 3, 4, 5, 6, 0]:
                t_p0 = time.perf_counter()
                res_dw = wt.DWORD(0)
                ok_ping = user32.SendMessageTimeoutW(hwnd, 0x0000, 0, 0, 0x0002, 200, ctypes.byref(res_dw))
                dt_ms = (time.perf_counter() - t_p0) * 1000.0
                pings_tot += 1
                if ok_ping:
                    pings_ok += 1
                if dt_ms > max_ping_ms:
                    max_ping_ms = dt_ms
                if t_i in (0, 1, 3, 4):
                    click_client(hwnd, tab_center_x(cw, t_i), 128)
                    time.sleep(0.08)
                    if frame_idx < 30:
                        capture_hwnd(hwnd, frames_dir / f"f_{frame_idx:03d}.png")
                        frame_idx += 1
        time.sleep(1.5)
        hc1, gdi1, usr1 = get_proc_res()
        if hProc:
            kernel32.CloseHandle(hProc)

        # Encode After-Fix MP4 video via imageio-ffmpeg
        import sys
        try:
            import imageio_ffmpeg
        except ImportError:
            subprocess.run([sys.executable, '-m', 'pip', 'install', '--quiet', 'imageio-ffmpeg'], check=True)
            import imageio_ffmpeg
        ff = imageio_ffmpeg.get_ffmpeg_exe()
        subprocess.run([
            ff, "-y", "-framerate", "5", "-i", str(frames_dir / "f_%03d.png"),
            "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2",
            "-c:v", "libx264", "-pix_fmt", "yuv420p", str(EVID / "after_fix_v9_1_0_stress.mp4")
        ], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

        # 8b. Issue #19 Live Dual-Mode ffmpeg gdigrab Stress Test (Excluded vs Non-Excluded under Deepest Ring-0 Clean)
        psapi = ctypes.windll.psapi
        class PMC(ctypes.Structure):
            _fields_ = [("cb", wt.DWORD), ("PageFaultCount", wt.DWORD), ("PeakWorkingSetSize", ctypes.c_size_t),
                        ("WorkingSetSize", ctypes.c_size_t), ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaPagedPoolUsage", ctypes.c_size_t), ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaNonPagedPoolUsage", ctypes.c_size_t), ("PagefileUsage", ctypes.c_size_t),
                        ("PeakPagefileUsage", ctypes.c_size_t)]
        def get_ws_mb(pid):
            hp = kernel32.OpenProcess(0x0400 | 0x0010, False, pid)
            if not hp:
                return 0.0
            pmc = PMC()
            pmc.cb = ctypes.sizeof(PMC)
            ok = psapi.GetProcessMemoryInfo(hp, ctypes.byref(pmc), pmc.cb)
            kernel32.CloseHandle(hp)
            return (pmc.WorkingSetSize / (1024 * 1024)) if ok else 0.0

        ff_name = pathlib.Path(ff).name
        for mode_lbl, excl_ff in [("excluded", True), ("unexcluded", False)]:
            out_mp4 = EVID / f"live_recorder_{mode_lbl}_v9_1_0.mp4"
            ff_proc = subprocess.Popen([
                ff, "-y", "-f", "gdigrab", "-framerate", "15", "-t", "5", "-i", "desktop",
                "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2",
                "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", str(out_mp4)
            ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(1.2)
            ws_b = get_ws_mb(ff_proc.pid)
            cfg_base = (
                "[General]\nMask=1023\nFast1sMode=1\nPermissionStage=2\nForceRing0WS_V3=1\n"
                + (f"[Excluded]\nCount=1\nItem0={ff_name}|{ff}|2026-12-08 00:00:00\n" if excl_ff else "[Excluded]\nCount=0\n")
            )
            (ROOT / "config.ini").write_text(cfg_base, encoding="utf-8")
            subprocess.run([str(ROOT / "SystemMemoryManager.exe"), "--clean"], cwd=str(ROOT), timeout=30)
            ws_a = get_ws_mb(ff_proc.pid)
            ff_proc.wait(timeout=45)
            sz_kb = out_mp4.stat().st_size // 1024 if out_mp4.exists() else 0
            ret_pct = (100.0 * ws_a / ws_b) if ws_b > 0 else 0.0
            log(f"[LIVE-RECORDER-{mode_lbl.upper()}] {ff_name} (PID {ff_proc.pid}) WS: {ws_b:.1f} MB -> {ws_a:.1f} MB (Retained={ret_pct:.1f}%) | Video={out_mp4.name} ({sz_kb} KB)")
        subprocess.run([
            ff, "-y", "-framerate", "2", "-i", str(v94_frames / "v_%03d.png"),
            "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2",
            "-c:v", "libx264", "-pix_fmt", "yuv420p", str(EVID / "v9_4_0_planner_and_hotkey.mp4")
        ], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        import shutil
        shutil.rmtree(frames_dir, ignore_errors=True)
        shutil.rmtree(v94_frames, ignore_errors=True)

        gdi_delta = gdi1 - gdi0
        usr_delta = usr1 - usr0
        hc_delta  = hc1 - hc0
        # 9. Issue #13 Live Verification: Simulate Explorer restart (TaskbarCreated broadcast) & verify tray auto-restore
        wm_tb = user32.RegisterWindowMessageW("TaskbarCreated")
        user32.SendMessageTimeoutW(hwnd, wm_tb, 0, 0, 0x0002, 1000, ctypes.byref(wt.DWORD(0)))
        time.sleep(0.5)
        log_txt = (ROOT / "system_memory_manager.log").read_text(encoding="utf-8", errors="replace") if (ROOT / "system_memory_manager.log").exists() else ""
        tray_ok = ("Explorer restarted (TaskbarCreated) -> restored system tray icon" in log_txt)
        log(f"[GUI-TRAY] Explorer Restart (TaskbarCreated) Auto-Recovery: {'PASS' if tray_ok else 'FAIL'}")
        if not tray_ok:
            raise RuntimeError("TaskbarCreated tray icon recovery did not trigger!")

        log(f"[GUI-STRESS] Pings={pings_ok}/{pings_tot} MaxPing={max_ping_ms:.1f}ms | Handles {hc0}->{hc1} (d={hc_delta}) | GDI {gdi0}->{gdi1} (d={gdi_delta}) | USER {usr0}->{usr1} (d={usr_delta}) | Video=after_fix_v9_1_0_stress.mp4")
        if pings_ok != pings_tot or max_ping_ms > 200.0 or gdi_delta > 30 or usr_delta > 30:
            raise RuntimeError(f"GUI Stress Gate failed: pings={pings_ok}/{pings_tot}, max_ping={max_ping_ms:.1f}ms, gdi_d={gdi_delta}, usr_d={usr_delta}")
    finally:
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(proc.pid)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["taskkill", "/F", "/T", "/IM", "SystemMemoryManager.exe"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["taskkill", "/F", "/T", "/IM", "smm_memhog.exe"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.5)

if __name__ == "__main__":
    main()
