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
    tw = [182, 156, 108, 208, 204, 84, 142]
    tot = sum(tw)
    avail = max(400, cw - 28 - 6 * 6)
    if tot > avail:
        scale = avail / tot
        used = 0
        for i in range(7):
            tw[i] = max(60, avail - used) if i == 6 else max(58, int(tw[i] * scale))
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

    proc = subprocess.Popen([str(ROOT / "SystemMemoryManager.exe")], cwd=str(ROOT))
    try:
        hwnd = None
        for _ in range(40):
            hwnd = find_smm_hwnd()
            if hwnd:
                break
            time.sleep(0.25)
        if not hwnd:
            raise RuntimeError("SystemMemoryManager.exe window did not appear within 10s")
        time.sleep(2.0)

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

        # 6. Tab 5: Settings
        click_client(hwnd, tab_center_x(cw, 5), 128)
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "10_tab5_settings.png")

        # 7. Tab 6: TRACE Log Console
        click_client(hwnd, tab_center_x(cw, 6), 128)
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "11_tab6_trace_logs.png")
        log("[GUI] All 11 native Windows GUI screenshots captured cleanly.")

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
            "-c:v", "libx264", "-pix_fmt", "yuv420p", str(EVID / "after_fix_v9_0_0_stress.mp4")
        ], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        import shutil
        shutil.rmtree(frames_dir, ignore_errors=True)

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

        log(f"[GUI-STRESS] Pings={pings_ok}/{pings_tot} MaxPing={max_ping_ms:.1f}ms | Handles {hc0}->{hc1} (d={hc_delta}) | GDI {gdi0}->{gdi1} (d={gdi_delta}) | USER {usr0}->{usr1} (d={usr_delta}) | Video=after_fix_v9_0_0_stress.mp4")
        if pings_ok != pings_tot or max_ping_ms > 200.0 or gdi_delta > 30 or usr_delta > 30:
            raise RuntimeError(f"GUI Stress Gate failed: pings={pings_ok}/{pings_tot}, max_ping={max_ping_ms:.1f}ms, gdi_d={gdi_delta}, usr_d={usr_delta}")
    finally:
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(proc.pid)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["taskkill", "/F", "/T", "/IM", "SystemMemoryManager.exe"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.5)

if __name__ == "__main__":
    main()
