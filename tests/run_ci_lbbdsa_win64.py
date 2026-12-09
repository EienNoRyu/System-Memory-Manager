import ctypes
import ctypes.wintypes as wt
import os
import pathlib
import subprocess
import sys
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
    # Bring to front and capture using PrintWindow (PW_RENDERFULLCONTENT=2) with ImageGrab fallback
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

def client_to_screen(hwnd, cx, cy):
    pt = POINT(cx, cy)
    user32.ClientToScreen(hwnd, ctypes.byref(pt))
    return pt.x, pt.y

def click_client(hwnd, cx, cy):
    sx, sy = client_to_screen(hwnd, cx, cy)
    user32.SetCursorPos(sx, sy)
    time.sleep(0.08)
    user32.mouse_event(0x0002, 0, 0, 0, 0)  # LEFTDOWN
    time.sleep(0.05)
    user32.mouse_event(0x0004, 0, 0, 0, 0)  # LEFTUP

def hover_client(hwnd, cx, cy, sec=1.35):
    sx, sy = client_to_screen(hwnd, cx, cy)
    user32.SetCursorPos(sx, sy)
    time.sleep(sec)

def send_ctrl_a_and_type(text: str):
    # Ctrl+A
    user32.keybd_event(0x11, 0, 0, 0)
    user32.keybd_event(0x41, 0, 0, 0)
    user32.keybd_event(0x41, 0, 2, 0)
    user32.keybd_event(0x11, 0, 2, 0)
    time.sleep(0.05)
    # Backspace
    user32.keybd_event(0x08, 0, 0, 0)
    user32.keybd_event(0x08, 0, 2, 0)
    time.sleep(0.05)
    for ch in text:
        vk = ord(ch.upper())
        user32.keybd_event(vk, 0, 0, 0)
        user32.keybd_event(vk, 0, 2, 0)
        time.sleep(0.03)

def main():
    # Seed isolated CI config.ini (with v8.8-style disabled 0| rules to prove v8.9 auto-recovery!)
    (ROOT / "config.ini").write_text(
        "[General]\nMask=1023\nMaskMonitored=283\nMaskAutoClean=1023\nFast1sMode=1\nPermissionStage=2\n"
        "[Window]\nX=20\nY=20\nW=1440\nH=860\nMaximized=0\n"
        "[Monitored]\nEnabled=1\nCount=3\n"
        "Item0=0|svchost.exe|C:\\Windows\\System32\\svchost.exe|250|30\n"
        "Item1=0|explorer.exe|C:\\Windows\\explorer.exe|250|30\n"
        "Item2=0|brave.exe|C:\\Program Files\\BraveSoftware\\Brave-Browser\\Application\\brave.exe|250|30\n"
        "[Excluded]\nCount=2\n"
        "Item0=explorer.exe|C:\\Windows\\explorer.exe|2026-12-04 12:00:00\n"
        "Item1=ffmpeg.exe|C:\\tools\\ffmpeg.exe|2026-12-04 12:01:00\n",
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

        # 1. Tab 0 All
        capture_hwnd(hwnd, EVID / "01_tab0_all.png")
        log("[GUI] Captured 01_tab0_all.png")

        # 2. Tab 0 Monitored Process sub-tab
        click_client(hwnd, 900, 198)
        time.sleep(0.8)
        capture_hwnd(hwnd, EVID / "02_tab0_mon_subtab.png")

        # 3. Tab 1 Process Memory + 1.35s IP Hover Popup
        click_client(hwnd, 265, 126)
        time.sleep(1.5)
        capture_hwnd(hwnd, EVID / "03_tab1_processes.png")
        hover_client(hwnd, cw - 162, 202, 1.4)
        capture_hwnd(hwnd, EVID / "04_tab1_ip_hover_popup.png", include_popups=True)
        # Toggle IP glow ON
        click_client(hwnd, cw - 162, 202)
        time.sleep(0.4)

        # 4. Tab 2 Performance
        click_client(hwnd, 410, 126)
        time.sleep(1.2)
        capture_hwnd(hwnd, EVID / "05_tab2_performance.png")

        # 5. Tab 3 Monitored Auto-Clean + Select All + Bulk Cooldown 75s
        click_client(hwnd, 575, 126)
        time.sleep(1.2)
        click_client(hwnd, 90, 230)  # Select All (Ctrl+A)
        time.sleep(0.8)
        click_client(hwnd, 680, 199)  # Cooldown edit box
        time.sleep(0.2)
        send_ctrl_a_and_type("75")
        time.sleep(0.2)
        click_client(hwnd, 790, 199)  # + Add / Update
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "06_tab3_monitored_selall_bulk.png")

        # Verify config.ini persisted bulk cooldown 75 and enabled=1
        cfg_txt = (ROOT / "config.ini").read_text(encoding="utf-8", errors="replace")
        ok_bulk = ("|250|75" in cfg_txt and "Item0=1|" in cfg_txt and "Item1=1|" in cfg_txt and "Item2=1|" in cfg_txt)
        log(f"[GUI] Tab 3 Select All + Bulk Cooldown 75s persistence: {'PASS' if ok_bulk else 'FAIL'}")
        if not ok_bulk:
            raise RuntimeError("Bulk cooldown 75s or auto-enabled recovery did not persist to config.ini!")

        # 6. Tab 4 Excluded
        click_client(hwnd, 775, 126)
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "07_tab4_excluded.png")

        # 7. Tab 5 Settings
        click_client(hwnd, 920, 126)
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "08_tab5_settings.png")

        # 8. Tab 6 TRACE Log Console
        click_client(hwnd, 1040, 126)
        time.sleep(1.0)
        capture_hwnd(hwnd, EVID / "09_tab6_trace_logs.png")
        log("[GUI] All 9 native Windows GUI screenshots captured cleanly.")
    finally:
        # Strict Anti-Spam / Privacy Process-Tree Teardown
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(proc.pid)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["taskkill", "/F", "/T", "/IM", "SystemMemoryManager.exe"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.5)

if __name__ == "__main__":
    main()
