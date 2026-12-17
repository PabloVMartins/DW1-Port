#!/usr/bin/env python3
"""Gera discos ISO9660 minimos para testar o leitor.

Uso: make_test_disc.py <saida_dir>
Cria test2048.iso e test2352.bin (MODE2/Form1) com os mesmos arquivos e
escreve expected/<nome> com o conteudo esperado de cada arquivo.
"""
import os
import struct
import sys

SECTOR = 2048


def both32(v):
    return struct.pack("<I", v) + struct.pack(">I", v)


def both16(v):
    return struct.pack("<H", v) + struct.pack(">H", v)


def dir_record(name, lba, size, is_dir):
    nb = name if isinstance(name, bytes) else name.encode()
    n = len(nb)
    length = 33 + n
    if length % 2:
        length += 1
    rec = bytearray(length)
    rec[0] = length
    rec[2:10] = both32(lba)
    rec[10:18] = both32(size)
    rec[18:25] = bytes([126, 1, 1, 0, 0, 0, 0])
    rec[25] = 2 if is_dir else 0
    rec[28:32] = both16(1)
    rec[32] = n
    rec[33:33 + n] = nb
    return bytes(rec)


def pad(b, mult=SECTOR):
    return b + b"\0" * (-len(b) % mult)


def build_iso(files):
    """files: dict caminho -> bytes. Suporta so 1 nivel de subpasta."""
    dirs = {}
    for path in files:
        parts = path.strip("/").split("/")
        if len(parts) == 1:
            dirs.setdefault("", []).append((parts[0], path))
        else:
            dirs.setdefault(parts[0], []).append((parts[1], path))

    # layout: 16 PVD, 17 terminador, 18 raiz, 19.. outras pastas, depois arquivos
    subdirs = [d for d in dirs if d]
    lba = 18
    dir_lba = {"": lba}
    lba += 1
    for d in subdirs:
        dir_lba[d] = lba
        lba += 1
    file_lba = {}
    for path, data in files.items():
        file_lba[path] = lba
        lba += max(1, (len(data) + SECTOR - 1) // SECTOR)
    total = lba

    def dir_sector(d):
        self_lba = dir_lba[d]
        recs = dir_record(b"\x00", self_lba, SECTOR, True) + dir_record(b"\x01", dir_lba[""], SECTOR, True)
        if d == "":
            for sd in subdirs:
                recs += dir_record(sd, dir_lba[sd], SECTOR, True)
        for name, path in dirs.get(d, []):
            recs += dir_record(name + ";1", file_lba[path], len(files[path]), False)
        assert len(recs) <= SECTOR
        return pad(recs)

    img = bytearray(total * SECTOR)
    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[80:88] = both32(total)
    pvd[156:190] = dir_record(b"\x00", dir_lba[""], SECTOR, True)[:34]
    img[16 * SECTOR:17 * SECTOR] = pvd
    term = bytearray(SECTOR)
    term[0] = 255
    term[1:6] = b"CD001"
    term[6] = 1
    img[17 * SECTOR:18 * SECTOR] = term
    for d in dir_lba:
        o = dir_lba[d] * SECTOR
        img[o:o + SECTOR] = dir_sector(d)
    for path, data in files.items():
        o = file_lba[path] * SECTOR
        img[o:o + len(data)] = data
    return bytes(img)


def to_raw_mode2(iso):
    sync = b"\x00" + b"\xff" * 10 + b"\x00"
    out = bytearray()
    for i in range(len(iso) // SECTOR):
        header = bytes([0, 2, i // 75 % 60, i % 75, 2])[:4]
        subheader = bytes([0, 0, 0x08, 0, 0, 0, 0x08, 0])
        data = iso[i * SECTOR:(i + 1) * SECTOR]
        out += sync + header + subheader + data + b"\0" * 280  # EDC/ECC fake
    assert len(out) == len(iso) // SECTOR * 2352
    return bytes(out)


def main():
    out = sys.argv[1]
    os.makedirs(os.path.join(out, "expected", "BIN"), exist_ok=True)
    files = {
        "/SYSTEM.CNF": b"BOOT = cdrom:\\SLUS_010.32;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n",
        "/SLUS_010.32": b"PS-X EXE" + b"\0" * 8 + struct.pack("<IIIIII", 0x80010000, 0x8013BB2C, 0x80010000, 0x800, 0, 0)
                        + b"\0" * 8 + struct.pack("<I", 0x801FFFF0) + b"\0" * (0x800 - 0x34) + bytes(range(256)) * 20,
        "/BIN/DOO2.BIN": os.urandom(5000),            # nao multiplo de 2048
        "/BIN/EMPTYISH.BIN": b"x",                    # 1 byte
        "/BIN/EXACT.BIN": os.urandom(4096),           # multiplo exato
    }
    iso = build_iso(files)
    open(os.path.join(out, "test2048.iso"), "wb").write(iso)
    open(os.path.join(out, "test2352.bin"), "wb").write(to_raw_mode2(iso))
    for path, data in files.items():
        dest = os.path.join(out, "expected", path.lstrip("/"))
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        open(dest, "wb").write(data)
    print("ok:", len(files), "arquivos,", len(iso) // SECTOR, "setores")


if __name__ == "__main__":
    main()
