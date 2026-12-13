"""DOGFIGHT targeted UI smoke test. Sends events only to the DOGFIGHT window."""
import sys,ctypes,time
from ctypes import wintypes
from PIL import ImageGrab
u=ctypes.windll.user32
u.SetProcessDPIAware()
h=u.FindWindowW(None,"DOGFIGHT - DX12 Infinite Ocean")
if not h:raise SystemExit("DOGFIGHT not running")
class RECT(ctypes.Structure):
 _fields_=[("left",ctypes.c_long),("top",ctypes.c_long),("right",ctypes.c_long),("bottom",ctypes.c_long)]
r=RECT()
u.GetWindowRect(h,ctypes.byref(r))
if sys.argv[1]=="click":
 x,y=int(sys.argv[2]),int(sys.argv[3])
 p=(y<<16)|x
 u.PostMessageW(h,0x0201,1,p)
 u.PostMessageW(h,0x0202,0,p)
 print("CLICK_GAME_CLIENT",x,y,flush=True)
elif sys.argv[1]=="f3":
 # Windows physical input only after explicitly focusing DOGFIGHT.
 u.ShowWindow(h,9)
 got=u.SetForegroundWindow(h)
 time.sleep(.2)
 if u.GetForegroundWindow()!=h:
  # Real click on the target game window grants keyboard focus on Windows.
  # Click empty game viewport, not an OS/app control.
  u.SetCursorPos(r.left+1030,r.top+490)
  u.mouse_event(2,0,0,0,0)
  u.mouse_event(4,0,0,0,0)
  time.sleep(.3)
 if u.GetForegroundWindow()!=h:raise SystemExit("DOGFIGHT foreground focus unavailable; no key sent")
 u.keybd_event(0x72,0,0,0)
 time.sleep(.12)
 u.keybd_event(0x72,0,2,0)
 print("F3_TO_GAME",got,flush=True)
elif sys.argv[1]=="focus":
 u.ShowWindow(h,9)
 u.SetForegroundWindow(h)
 time.sleep(.2)
 if u.GetForegroundWindow()!=h:
  u.SetCursorPos(r.left+1050,r.top+490)
  u.mouse_event(2,0,0,0,0)
  u.mouse_event(4,0,0,0,0)
  time.sleep(.3)
 print("FOCUSED_GAME",bool(u.GetForegroundWindow()==h),flush=True)
elif sys.argv[1]=="capture-target":
 # Briefly put only the DOGFIGHT test window above other windows for DX12 capture.
 flags=0x0001|0x0002|0x0040
 ok=u.SetWindowPos(h,-1,0,0,0,0,flags)
 time.sleep(.25)
 name=sys.argv[2] if len(sys.argv)>2 else "ship_target.png"
 ImageGrab.grab(bbox=(r.left,r.top,r.right,r.bottom),all_screens=True).save(name)
 u.SetWindowPos(h,-2,0,0,0,0,0x0001|0x0002)
 print("CAPTURED_TARGET",ok,name,flush=True)
elif sys.argv[1]=="capture":
 name=sys.argv[2] if len(sys.argv)>2 else "ship_screen.png"
 ImageGrab.grab(bbox=(r.left,r.top,r.right,r.bottom),all_screens=True).save(name)
 print("CAPTURED",name,flush=True)
