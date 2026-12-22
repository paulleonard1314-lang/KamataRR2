"""The files the setup reads: Ridge Racers 2's out of the player's image of the UMD (ISO or CSO) or its unpacked PSP_GAME folder, and two entries of Ridge Racer V's archive out of the unpacked disc."""
import hashlib
import os
import struct
import zlib

SECTOR = 2048
WANTED = "SYSDIR/BOOT.BIN", "USRDIR/DATA/RRP.DAT", "USRDIR/DATA/SOUND/BGM_NPS_PACK.BIN"
BOOT_SHA256 = "a0d5e898cf83db745c6cff22df68035dbd4d8994371715972ae7df5751a881d4"   # of UCES-00422 v1.00
NOT_IT = "This is not Ridge Racer 2 for the PSP, the European release (UCES-00422)."
R5_TABLE, R5_ENTRIES = 0x10D258, 1135   # in SLUS_200.02 (src/assets/release.cpp)
COURSE_PACK, COURSE_CARD = 253, 810


class Iso:
    def __init__(self, path):
        self.file = open(path, "rb")

    def read(self, at, length):
        self.file.seek(at)
        return self.file.read(length)


class Cso(Iso):
    """An ISO in deflated blocks."""

    def __init__(self, path):
        super().__init__(path)
        _, _, whole, self.block, _, self.align = struct.unpack("<4sIQIBB2x", super().read(0, 24))
        count = -(-whole // self.block) + 1
        self.index = struct.unpack(f"<{count}I", super().read(24, 4 * count))

    def one(self, k):
        first, last = self.index[k], self.index[k + 1]
        at, end = ((x & 0x7FFFFFFF) << self.align for x in (first, last))
        data = super().read(at, end - at)
        return data[:self.block] if first >> 31 else zlib.decompressobj(-15).decompress(data, self.block)

    def read(self, at, length):
        first, last = at // self.block, -(-(at + length) // self.block)
        return b"".join(self.one(k) for k in range(first, last))[at % self.block:][:length]


def files_of(image):
    """name in capitals: (its first byte, its length), of everything under PSP_GAME."""
    volume = image.read(16 * SECTOR, SECTOR)
    if volume[:6] != b"\x01CD001":
        raise ValueError(NOT_IT)
    out, folders = {}, [("", *struct.unpack_from("<I4xI", volume, 156 + 2))]
    while folders:
        name, sector, length = folders.pop()
        data, at = image.read(sector * SECTOR, length), 0
        while at < length:
            size = data[at]
            if not size:                       # the records do not cross a sector
                at = (at // SECTOR + 1) * SECTOR
                continue
            first, bytes_, flags = *struct.unpack_from("<I4xI", data, at + 2), data[at + 25]
            own = data[at + 33:at + 33 + data[at + 32]].decode("latin-1").split(";")[0].upper()
            at += size
            if own in ("\0", "\1"):
                continue
            path = f"{name}/{own}".lstrip("/")
            if flags & 2:
                folders.append((path, first, bytes_))
            else:
                out[path] = first * SECTOR, bytes_
    return {k[len("PSP_GAME/"):]: v for k, v in out.items() if k.startswith("PSP_GAME/")}


def unpack_rr2(given, folder, said):
    """The three files the setup reads as a PSP_GAME folder: `given` itself when it is one, else `folder`, written out of the image. `said(done, whole)` in bytes."""
    if os.path.isdir(given):
        for place in (given, os.path.join(given, "PSP_GAME")):
            if os.path.exists(os.path.join(place, "SYSDIR", "BOOT.BIN")):
                check_boot(os.path.join(place, "SYSDIR", "BOOT.BIN"))
                return place
        raise ValueError(NOT_IT)
    with open(given, "rb") as f:
        head = f.read(4)
    image = (Cso if head == b"CISO" else Iso)(given)
    files = files_of(image)
    if any(name not in files for name in WANTED):
        raise ValueError(NOT_IT)
    places = {"SYSDIR/BOOT.BIN": "SYSDIR/BOOT.BIN", "USRDIR/DATA/RRP.DAT": "USRDIR/Data/RRP.DAT", "USRDIR/DATA/SOUND/BGM_NPS_PACK.BIN": "USRDIR/Data/Sound/bgm_nps_pack.bin"}
    whole, done = sum(files[n][1] for n in WANTED), 0
    for name in WANTED:
        first, length = files[name]
        path = os.path.join(folder, *places[name].split("/"))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            for at in range(0, length, 1 << 24):
                data = image.read(first + at, min(1 << 24, length - at))
                if len(data) != min(1 << 24, length - at):
                    raise ValueError("The disc image ends before its files do.")
                f.write(data)
                done += len(data)
                said(done, whole)
        if name == "SYSDIR/BOOT.BIN":
            check_boot(path)
    return folder


def check_boot(path):
    with open(path, "rb") as f:
        if hashlib.sha256(f.read()).hexdigest() != BOOT_SHA256:
            raise ValueError(NOT_IT)


def rr5_entry(disc, number):
    """An entry of R5.ALL, unpacked (src/assets/r5_compression.cpp)."""
    with open(os.path.join(disc, "SLUS_200.02"), "rb") as f:
        f.seek(R5_TABLE + 16 * number)
        sector, _, stored, size = struct.unpack("<4I", f.read(16))
    with open(os.path.join(disc, "R5.ALL"), "rb") as f:
        f.seek(sector * SECTOR)
        data = f.read(stored)
    if stored == size:
        return data
    bits, group, unpacked, _ = struct.unpack_from("<BBII", data)
    if unpacked != size:
        raise ValueError("The unpacked Ridge Racer V disc is damaged.")
    out, at = bytearray(), 10
    while len(out) < size:
        flags = int.from_bytes(data[at:at + group], "little")
        at += group
        for _ in range(group * 8):
            if len(out) >= size:
                break
            if flags & 1:
                out.append(data[at])
                at += 1
            else:
                word = data[at] << 8 | data[at + 1]
                at += 2
                length, distance = word >> bits or 1 << 16 - bits, word & (1 << bits) - 1 or 1 << bits
                start = len(out) - distance
                if distance >= length:
                    out += out[start:start + length]
                else:
                    for k in range(length):
                        out.append(out[start + k])
            flags >>= 1
    return bytes(out)
