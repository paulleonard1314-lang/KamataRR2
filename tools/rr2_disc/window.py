"""The window of the Ridge Racer 2 setup, which kamata.exe opens at its first start: rr2_setup.exe <game folder> <the unpacked Ridge Racer V disc>."""
import multiprocessing
import os
import queue
import sys
import threading
import tkinter
import traceback
from tkinter import filedialog, messagebox, ttk

import install

TITLE = "Kamata: Ridge Racer 2"
WELCOME = """This version of Kamata adds the cars, courses and music of Ridge Racer 2 for the PSP. They come from your own disc: the European release (UCES-00422), as an ISO or CSO image.

It is done once. It takes about an hour with a recent graphics card and several hours without one. You can close this window and go on later."""
UPDATE = """This version of Kamata has new cars. The setup makes what is missing out of what it has already made: it takes a few seconds and needs no disc."""
OWN = os.path.dirname(os.path.abspath(sys.executable if getattr(sys, "frozen", False) else __file__))


class Window:
    def __init__(self, game, disc):
        self.game, self.disc, self.news, self.stopping, self.worker = game, disc, queue.Queue(), False, None
        self.root = root = tkinter.Tk()
        root.title(TITLE)
        root.resizable(False, False)
        frame = ttk.Frame(root, padding=20)
        frame.grid()
        update = not install.Setup(None, game, disc, OWN, None).needs_disc()
        ttk.Label(frame, text=UPDATE if update else WELCOME, wraplength=460, justify="left").grid(columnspan=2, sticky="w")
        self.words = tkinter.StringVar(value="")
        self.bar = ttk.Progressbar(frame, length=460, maximum=1)
        self.bar.grid(columnspan=2, pady=(16, 4))
        ttk.Label(frame, textvariable=self.words).grid(columnspan=2, sticky="w")
        self.choose = ttk.Button(frame, text="Choose the disc image", command=self.begin)
        self.choose.grid(row=3, column=0, sticky="w", pady=(16, 0))
        self.later = ttk.Button(frame, text="Not now", command=self.close)
        self.later.grid(row=3, column=1, sticky="e", pady=(16, 0))
        root.protocol("WM_DELETE_WINDOW", self.close)
        if update:
            self.choose.config(text="Try again", command=lambda: self.start(None))
            self.start(None)

    def begin(self):
        given = filedialog.askopenfilename(parent=self.root, title="Your Ridge Racer 2 (Europe) disc image", filetypes=[("PSP disc image", "*.iso *.cso"), ("All files", "*.*")])
        if given:
            self.start(given)

    def start(self, given):
        self.choose.state(["disabled"])
        self.later.config(text="Stop")
        self.worker = threading.Thread(target=self.work, args=(given,), daemon=True)
        self.worker.start()
        self.root.after(100, self.look)

    def work(self, given):
        try:
            install.Setup(given, self.game, self.disc, OWN, self.said).run()
            self.news.put(("end", None))
        except install.Stopped:
            self.news.put(("stopped", None))
        except (ValueError, OSError, SystemExit) as why:
            self.news.put(("failed", str(why)))
        except Exception as why:
            traceback.print_exc()
            self.news.put(("failed", f"{type(why).__name__}: {why}"))

    def said(self, part, words):
        self.news.put(("part", (part, words)))
        return not self.stopping

    def look(self):
        while not self.news.empty():
            kind, what = self.news.get()
            if kind == "part":
                self.bar["value"] = what[0]
                if not self.stopping:
                    self.words.set(what[1])
            elif kind == "failed":
                messagebox.showerror(TITLE, what, parent=self.root)
                self.words.set("")
                self.stopping = False
                self.choose.state(["!disabled"])
                self.later.config(text="Not now")
                return
            else:
                self.root.destroy()
                return
        self.root.after(100, self.look)

    def close(self):
        if self.worker is None or not self.worker.is_alive():
            self.root.destroy()
        else:   # what is made so far is kept
            self.stopping = True
            self.words.set("Stopping after this step...")


if __name__ == "__main__":
    multiprocessing.freeze_support()
    if sys.argv[1:] == ["--check"]:   # that the program holds all it needs (the build runs it)
        install.check(OWN)
        raise SystemExit
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    Window(*sys.argv[1:]).root.mainloop()
