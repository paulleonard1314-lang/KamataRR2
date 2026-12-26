# PyInstaller: rr2_setup.exe (window.py). The tools run each other as from a command line, so they go along as they are, and what they import is named here.
import glob
import os

root = os.path.abspath(os.path.join(SPECPATH, ".."))
tools = [(f, os.path.join("tools", d)) for d in ("rr2_disc", "rr2_tracks", "rr2_cars", "team_career") for f in glob.glob(os.path.join(root, d, "*.py"))]
folders = [os.path.join(root, d) for d in ("rr2_disc", "rr2_cars", "rr2_tracks", "team_career")]
a = Analysis([os.path.join(root, "rr2_disc", "window.py")], pathex=folders, datas=tools,
             hiddenimports=["bsdiff4", "cv2", "imagequant", "numpy", "onnxruntime", "PIL.Image", "PIL.ImageDraw", "PIL.ImageFilter", "scipy.ndimage", "scipy.spatial", "tkinter"])
exe = EXE(PYZ(a.pure), a.scripts, exclude_binaries=True, name="rr2_setup", console=False)
COLLECT(exe, a.binaries, a.datas, name="rr2_setup")
