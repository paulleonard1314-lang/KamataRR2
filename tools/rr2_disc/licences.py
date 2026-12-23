"""python licences.py <folder out>: the licence texts of Python and of every package rr2_setup.exe is made with, one folder each (the workflow puts them beside it)."""
import importlib.metadata
import os
import shutil
import sys


def main():
    out = sys.argv[1]
    texts = [("Python", os.path.join(sys.base_prefix, "LICENSE.txt"))]
    for package in importlib.metadata.distributions():
        name = f"{package.metadata['Name']} {package.version}"
        for file in package.files or []:
            if any(word in file.name.lower() for word in ("licen", "copying", "notice")) and not file.name.endswith((".py", ".pyc")):
                texts.append((name, str(package.locate_file(file))))
    for name, path in texts:
        folder = os.path.join(out, name)
        os.makedirs(folder, exist_ok=True)
        to = os.path.join(folder, os.path.basename(path))
        k = 1
        while os.path.exists(to):
            k += 1
            to = os.path.join(folder, f"{k} {os.path.basename(path)}")
        shutil.copyfile(path, to)
    for needed in ("Python", "bsdiff4", "imagequant", "numpy", "onnxruntime", "opencv", "pillow", "scipy"):
        if not any(name.lower().startswith(needed.lower()) for name, _ in texts):
            raise SystemExit("no licence text for " + needed)


if __name__ == "__main__":
    main()
