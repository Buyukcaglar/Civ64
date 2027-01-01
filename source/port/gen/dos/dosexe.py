"""dosexe.py - the DOS executable layer of extension phase D0 (prompt 6.1): MZ headers and relocation
tables, the EXEPACK decoder of the root of CIV.EXE, and the directory of the MZ overlays appended to it.

Reads the hash-pinned DOS files (docs/dos/dos-hashes.txt; a copy in build/dosdata) and writes only under
build/dos/.  No DOS bytes are copied into the repository; this is a reader.

  python -B gen/dos/dosexe.py check [--dosdata build/dosdata] [--out build/dos]
      decodes CIV.EXE's EXEPACK root and compares the load module and the relocations with CIV_UNP.EXE
      (byte for byte; the relocations as a set and in order); lists the overlays; writes
      <out>/exe-map.json and prints EXEPACK_OK or EXEPACK_MISMATCH.

EXEPACK (Microsoft LINK /EXEPACK; the layout below is the one CIV.EXE carries, checked against
CIV_UNP.EXE, not assumed): the packed image's entry CS points at a 16-byte header
  real_IP, real_CS, mem_start, exepack_size, real_SP, real_SS, dest_len (paragraphs), signature "RB"
followed by the unpacker code, the message "Packed file is corrupt" and the packed relocation table
(16 groups, one per 64 KiB frame 0x0000..0xF000: a word count, then that many word offsets).  The
compressed data is the load module before that header; it is decoded backwards from its end (after
0xFF padding): a command byte (0xB0 fill: a word count and a byte value; 0xB2 copy: a word count and
that many bytes; bit 0 set on the last command).
"""
import argparse
import hashlib
import json
import os
import struct
import sys

PINNED = {  # docs/dos/dos-hashes.txt (extension prompt 3)
    "CIV.EXE": "22de2748e3089793644c7e501e2a95b553010ddec34a7ff42f4395cf779c9c2a",
}


class DosExeError(Exception):
    pass


def parse_mz(data, base=0):
    """The MZ header at data[base:]: a dict with the header fields, the header size, the image end
    (relative to base) and the relocations as (segment, offset) pairs in table order."""
    if data[base:base + 2] not in (b"MZ", b"ZM"):
        raise DosExeError("no MZ signature at %d" % base)
    (sig, last, pages, nrel, hdrpar, minalloc, maxalloc, ss, sp, csum, ip, cs, relofs,
     ovl) = struct.unpack_from("<2s13H", data, base)
    size = pages * 512 - ((512 - last) if last else 0)
    rel = [struct.unpack_from("<HH", data, base + relofs + 4 * i)[::-1] for i in range(nrel)]
    return {
        "base": base, "header_size": hdrpar * 16, "image_end": size, "relocations": rel,
        "minalloc": minalloc, "maxalloc": maxalloc, "ss": ss, "sp": sp, "ip": ip, "cs": cs,
        "checksum": csum, "relocation_offset": relofs, "overlay_number": ovl,
    }


def load_module(data, h):
    return data[h["base"] + h["header_size"]:h["base"] + h["image_end"]]


def exepack_unpack(root_data):
    """Decodes an EXEPACK root: (load module, relocations [(seg, off)], header dict)."""
    h = parse_mz(root_data)
    lm = load_module(root_data, h)
    cs = h["cs"] * 16
    (real_ip, real_cs, mem_start, exepack_size, real_sp, real_ss, dest_len,
     sig) = struct.unpack_from("<8H", lm, cs)
    if sig != 0x4252:  # "RB"
        raise DosExeError("no EXEPACK signature at CS:0000 (%04X)" % sig)
    src = lm[:cs]
    dst = bytearray(dest_len * 16)
    dst[:len(src)] = src
    s = len(src) - 1
    while s >= 0 and src[s] == 0xFF:
        s -= 1
    d = len(dst) - 1
    commands = 0
    while True:
        if s < 2:
            raise DosExeError("compressed data exhausted")
        cmd = src[s]
        count = src[s - 1] << 8 | src[s - 2]
        s -= 3
        if cmd & 0xFE == 0xB0:
            value = src[s]
            s -= 1
            if count > d + 1:
                raise DosExeError("fill beyond the start of the image")
            dst[d - count + 1:d + 1] = bytes([value]) * count
            d -= count
        elif cmd & 0xFE == 0xB2:
            if count > d + 1 or count > s + 1:
                raise DosExeError("copy beyond the start")
            dst[d - count + 1:d + 1] = src[s - count + 1:s + 1]
            d -= count
            s -= count
        else:
            raise DosExeError("bad EXEPACK command %02X at %d" % (cmd, s + 3))
        commands += 1
        if cmd & 1:
            break
    marker = b"Packed file is corrupt"
    k = lm.find(marker, cs)
    if k < 0:
        raise DosExeError("no packed relocation table")
    p = k + len(marker)
    rel = []
    for group in range(16):
        n = struct.unpack_from("<H", lm, p)[0]
        p += 2
        for _ in range(n):
            rel.append((group * 0x1000, struct.unpack_from("<H", lm, p)[0]))
            p += 2
    info = {"real_cs": real_cs, "real_ip": real_ip, "real_ss": real_ss, "real_sp": real_sp,
            "mem_start": mem_start, "exepack_size": exepack_size, "dest_paragraphs": dest_len,
            "commands": commands, "header_at": cs, "relocation_table_end": p,
            "packed_image_bytes": cs, "unpacked_bytes": len(dst)}
    return bytes(dst), rel, info


def overlays(data, start):
    """The MZ images appended after `start` (zero padding skipped): a list of parse_mz dicts, each
    with its index (1..) and file offset."""
    out = []
    p = start
    while p < len(data):
        while p < len(data) and data[p] == 0:
            p += 1
        if p >= len(data):
            break
        h = parse_mz(data, p)
        h["index"] = len(out) + 1
        out.append(h)
        p += h["image_end"]
    return out


def linear(rel):
    return [s * 16 + o for s, o in rel]


def cmd_check(args):
    dd = args.dosdata
    civ = open(os.path.join(dd, "CIV.EXE"), "rb").read()
    unp = open(os.path.join(dd, "CIV_UNP.EXE"), "rb").read()
    if hashlib.sha256(civ).hexdigest() != PINNED["CIV.EXE"]:
        print("EXEPACK_ERROR CIV.EXE is not the pinned file")
        return 2
    root = parse_mz(civ)
    lm, rel, info = exepack_unpack(civ)
    u = parse_mz(unp)
    ulm = load_module(unp, u)
    diffs = sum(1 for a, b in zip(lm, ulm) if a != b) + abs(len(lm) - len(ulm))
    same_set = sorted(linear(rel)) == sorted(linear(u["relocations"]))
    same_order = linear(rel) == linear(u["relocations"])
    entry_ok = (info["real_cs"], info["real_ip"], info["real_ss"], info["real_sp"]) == (
        u["cs"], u["ip"], u["ss"], u["sp"])
    ovl = overlays(civ, root["image_end"])
    tail_same = civ[root["image_end"]:] == unp[u["image_end"]:]
    report = {
        "civ_exe": {"size": len(civ), "sha256": PINNED["CIV.EXE"],
                    "load_module_end": root["image_end"], "header_size": root["header_size"],
                    "header_relocations": len(root["relocations"]), "exepack": info},
        "civ_unp": {"size": len(unp), "load_module_end": u["image_end"],
                    "header_size": u["header_size"], "relocations": len(u["relocations"]),
                    "cs_ip": "%04X:%04X" % (u["cs"], u["ip"]),
                    "ss_sp": "%04X:%04X" % (u["ss"], u["sp"])},
        "compare": {"load_module_bytes": len(lm), "differing_bytes": diffs,
                    "relocations": len(rel), "same_relocation_set": same_set,
                    "same_relocation_order": same_order, "same_entry": entry_ok,
                    "same_overlay_tail": tail_same},
        "overlays": [{"index": h["index"], "offset": h["base"], "header_size": h["header_size"],
                      "image_end": h["image_end"], "relocations": len(h["relocations"]),
                      "overlay_number_field": h["overlay_number"],
                      "cs_ip": "%04X:%04X" % (h["cs"], h["ip"])} for h in ovl],
        "overlays_end_at_eof": bool(ovl) and ovl[-1]["base"] + ovl[-1]["image_end"] == len(civ),
    }
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "exe-map.json"), "w", encoding="utf-8") as f:
        json.dump(report, f, indent=1)
    ok = diffs == 0 and same_set and same_order and entry_ok and tail_same and len(ovl) == 23
    print("load module %d bytes, %d differing; relocations %d, same set %s, same order %s; entry %s;"
          " overlays %d (end at EOF %s)" % (len(lm), diffs, len(rel), same_set, same_order, entry_ok,
                                             len(ovl), report["overlays_end_at_eof"]))
    print("EXEPACK_OK" if ok else "EXEPACK_MISMATCH")
    return 0 if ok else 1


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    port = os.path.dirname(os.path.dirname(here))
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("check")
    c.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    c.add_argument("--out", default=os.path.join(port, "build", "dos"))
    args = ap.parse_args(argv)
    return cmd_check(args)


if __name__ == "__main__":
    sys.exit(main())
