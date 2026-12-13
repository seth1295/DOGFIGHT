import ctypes,sys,os
from ctypes import wintypes
from PIL import ImageGrab
u=ctypes.windll.user32
u.SetProcessDPIAware()
hwnd=u.FindWindowW(None,"DOGFIGHT - DX12 Infinite Ocean")
if not hwnd:raise SystemExit("DOGFIGHT_WINDOW_NOT_FOUND")
class RECT(ctypes.Structure):
    _fields_=[("left",ctypes.c_long),("top",ctypes.c_long),("right",ctypes.c_long),("bottom",ctypes.c_long)]
r=RECT()
if not u.GetWindowRect(hwnd,ctypes.byref(r)):raise SystemExit("GET_WINDOW_RECT_FAILED")
bbox=(r.left,r.top,r.right,r.bottom)
print("CAPTURE_WINDOW",int(hwnd),bbox,flush=True)
out=r"D:\GROK\DOGFIGHT\build\ship_screen_initial.png"
ImageGrab.grab(bbox=bbox,all_screens=True).save(out)
print("CAPTURE_SAVED",out,os.stat(out).st_size,flush=True)
