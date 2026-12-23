#!/usr/bin/env python3
"""Writes the texts that go beside kamata.exe in a Kamata RR2 release: LICENSE, THIRD_PARTY_NOTICES.txt, README.txt and LEIA-ME.txt.

  python scripts/release_texts.py <folder out> <link of the source>

It runs in the build workflow, after the configure (the notices are read out of local/deps), and refuses what scripts/package_release.py refuses about them.
"""
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import package_release as release   # noqa: E402


def main():
    out, source = sys.argv[1:]
    version = "%d.%d.%d" % release.read_version()
    os.makedirs(out, exist_ok=True)
    shutil.copyfile(os.path.join(release.ROOT, "LICENSE"), os.path.join(out, "LICENSE"))
    texts = {"THIRD_PARTY_NOTICES.txt": release.make_notices(os.path.join(release.ROOT, "local", "deps"), version)}
    for name in ("README.txt", "LEIA-ME.txt"):
        texts[name] = release.text_of(os.path.join(release.RELEASE_FILES, name)).replace("{version}", version).replace("{source_line}", source)
    for name, text in texts.items():
        with open(os.path.join(out, name), "wb") as f:
            f.write((b"\xef\xbb\xbf" if name == "LEIA-ME.txt" else b"") + release.crlf(text))


if __name__ == "__main__":
    main()
