#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
# Copyright (c) 2026 clang-retro contributors
"""Measure how much of the AIX C library API the sysroot has.

Two steps:

  completeness.py ref ISO OUT.tsv
      Read an AIX install CD (ISO9660 image) and write the reference
      list: each public function that AIX's libc.a and libm.a export and
      that a header in /usr/include declares, with its area. Use your own
      copy of the CD. Do not commit the list: it comes from IBM's files.

  completeness.py measure REF.tsv SYSROOT [--nm llvm-nm] [--markdown]
      Compare the reference list with the functions that the sysroot's
      libraries define. Print the result for each area and the total.

Only the Python standard library is necessary. Refer to
docs/completeness.md for the method.
"""
import argparse
import os
import re
import struct
import subprocess
import sys

AREAS = [
    "ISO C headers",
    "Math library (libm)",
    "POSIX and X/Open headers",
    "Networking and RPC",
    "AIX and other extensions",
]

ISO_C = {
    "assert.h", "ctype.h", "errno.h", "float.h", "limits.h", "locale.h",
    "math.h", "setjmp.h", "signal.h", "stdarg.h", "stddef.h", "stdio.h",
    "stdlib.h", "string.h", "time.h", "wchar.h", "wctype.h",
}

POSIX = {
    "aio.h", "cpio.h", "dirent.h", "dlfcn.h", "fcntl.h", "fmtmsg.h",
    "fnmatch.h", "ftw.h", "glob.h", "grp.h", "iconv.h", "langinfo.h",
    "libgen.h", "monetary.h", "mqueue.h", "ndbm.h", "nl_types.h", "poll.h",
    "pwd.h", "regex.h", "sched.h", "search.h", "semaphore.h", "strings.h",
    "stropts.h", "syslog.h", "tar.h", "termios.h", "ucontext.h", "ulimit.h",
    "unistd.h", "utime.h", "utmpx.h", "wordexp.h",
    "sys/ipc.h", "sys/mman.h", "sys/msg.h", "sys/poll.h", "sys/resource.h",
    "sys/select.h", "sys/sem.h", "sys/shm.h", "sys/signal.h", "sys/stat.h",
    "sys/statvfs.h", "sys/syslog.h", "sys/time.h", "sys/timers.h",
    "sys/times.h", "sys/types.h", "sys/ucontext.h", "sys/uio.h",
    "sys/utsname.h", "sys/wait.h",
}

NET_PREFIX = ("arpa/", "net/", "netinet/", "rpc/", "rpcsvc/")
NET = {"netdb.h", "resolv.h", "sys/socket.h"}


def area_of(lib, headers):
    """Return the area of a function from its library and its headers.

    The area with the lowest index in AREAS wins when more than one
    header declares the function.
    """
    if lib == "libm":
        return AREAS[1]
    if any(h in ISO_C for h in headers):
        return AREAS[0]
    if any(h in POSIX for h in headers):
        return AREAS[2]
    if any(h in NET or h.startswith(NET_PREFIX) for h in headers):
        return AREAS[3]
    return AREAS[4]


# --- ISO9660 -----------------------------------------------------------

def iso_files(f):
    """Return {path: (lba, size)} for every file in an ISO9660 image.

    The Rock Ridge NM entry gives the name when it is there.
    """
    def block(lba, n):
        f.seek(lba * 2048)
        return f.read(n)

    out = {}

    def walk(lba, size, path):
        data = block(lba, size)
        i = 0
        while i < len(data):
            ln = data[i]
            if ln == 0:
                i = (i // 2048 + 1) * 2048
                continue
            r = data[i:i + ln]
            i += ln
            elba = struct.unpack("<I", r[2:6])[0]
            esz = struct.unpack("<I", r[10:14])[0]
            nl = r[32]
            name = r[33:33 + nl]
            if name in (b"\0", b"\1"):
                continue
            name = name.decode("latin1").split(";")[0]
            su = r[33 + nl + ((nl + 1) % 2):]
            j = 0
            while j + 4 <= len(su):
                sl = su[j + 2]
                if sl == 0:
                    break
                if su[j:j + 2] == b"NM":
                    name = su[j + 5:j + sl].decode("latin1")
                j += sl
            p = path + "/" + name
            if r[25] & 2:
                walk(elba, esz, p)
            else:
                out[p] = (elba, esz)

    root = block(16, 2048)[156:190]
    walk(struct.unpack("<I", root[2:6])[0],
         struct.unpack("<I", root[10:14])[0], "")
    return out


def iso_read(f, ent):
    """Return the contents of one file of an ISO9660 image."""
    f.seek(ent[0] * 2048)
    return f.read(ent[1])


# --- AIX backup-by-name (BFF) installp images ----------------------------

def unpack(data, size):
    """Decode a packed BFF record (Huffman code of the pack(1) type).

    The first byte is the number of tree levels. Then each level has a
    count of leaves (the last one less 2), then the leaf bytes, without
    the end mark, then the code.
    """
    maxlev = data[0]
    cnt = [0] + list(data[1:1 + maxlev])
    cnt[maxlev] += 2
    total = sum(cnt)
    first = [0] * (maxlev + 1)
    t = 0
    for lev in range(1, maxlev + 1):
        first[lev] = t
        t += cnt[lev]
    p = 1 + maxlev
    leaves = data[p:p + total - 1]
    p += total - 1
    eof = total - 1
    inner = [0] * (maxlev + 1)
    n = 0
    for lev in range(maxlev, 0, -1):
        n //= 2
        inner[lev] = n
        n += cnt[lev]
    out = bytearray()
    lev, i = 1, 0
    for b in data[p:]:
        for k in range(7, -1, -1):
            i = i * 2 + ((b >> k) & 1)
            j = i - inner[lev]
            if j < 0:
                lev += 1
                continue
            q = first[lev] + j
            if q == eof or len(out) >= size:
                return bytes(out)
            out.append(leaves[q])
            lev, i = 1, 0
    return bytes(out)


def bff_files(d):
    """Yield (path, contents) for each regular file in a BFF image."""
    o = 0
    while o + 64 <= len(d):
        if d[o + 2:o + 4] not in (b"\x6b\xea", b"\x6c\xea"):
            o += 8
            continue
        packed = d[o + 2] == 0x6c
        usize = struct.unpack("<I", d[o + 24:o + 28])[0]
        csize = struct.unpack("<I", d[o + 56:o + 60])[0] if packed else usize
        e = d.find(b"\0", o + 64)
        name = d[o + 64:e].decode("latin1")
        if d[o + 1] != 0x0b or not name.startswith("./"):
            o += max(d[o] * 8, 8)
            continue
        ds = (e + 1 + 7) // 8 * 8 + 40
        raw = d[ds:ds + csize]
        if usize:
            data = unpack(raw, usize) if packed else raw
            if len(data) != usize:
                raise ValueError("cannot decode " + name)
            yield name[1:], data
        o = (ds + csize + 7) // 8 * 8


# --- XCOFF and AIX archives ---------------------------------------------

def xcoff_exports(d):
    """Return the names of the functions that a 32-bit XCOFF object exports.

    The names come from the loader section. A function is an exported
    symbol in the XMC_DS (descriptor) storage class.
    """
    nscns, opth = struct.unpack(">H", d[2:4])[0], struct.unpack(">H", d[16:18])[0]
    off = None
    for k in range(nscns):
        s = d[20 + opth + 40 * k:20 + opth + 40 * (k + 1)]
        if struct.unpack(">I", s[36:40])[0] & 0xffff == 0x1000:
            off = struct.unpack(">I", s[20:24])[0]
    if off is None:
        return set()
    hdr = struct.unpack(">8I", d[off:off + 32])
    nsyms, stoff = hdr[1], hdr[7]
    out = set()
    for k in range(nsyms):
        e = d[off + 32 + 24 * k:off + 56 + 24 * k]
        if e[:4] == b"\0\0\0\0":
            p = off + stoff + struct.unpack(">I", e[4:8])[0]
            n = struct.unpack(">H", d[p - 2:p])[0]
            name = d[p:p + n].rstrip(b"\0").decode("latin1")
        else:
            name = e[:8].rstrip(b"\0").decode("latin1")
        if e[14] & 0x10 and e[15] == 10:
            out.add(name)
    return out


def bigaf_functions(d):
    """Return the function names in the global symbol table of an archive.

    The archive is in the AIX big format (<bigaf>). A function has a
    symbol for its descriptor (name) and one for its code (.name).
    """
    if d[:8] != b"<bigaf>\n":
        raise ValueError("not an AIX big archive")
    g = int(d[28:48])
    namlen = int(d[g + 108:g + 112])
    co = g + 112 + namlen
    co += (co & 1) + 2
    n = struct.unpack(">Q", d[co:co + 8])[0]
    names = set(x.decode("latin1") for x in d[co + 8 + 8 * n:].split(b"\0")[:n])
    return {x[1:] for x in names if x.startswith(".") and x[1:] in names}


# --- The two steps -------------------------------------------------------

def make_ref(iso, out):
    """Write the reference list from an AIX install CD."""
    with open(iso, "rb") as f:
        files = iso_files(f)
        images = "/usr/sys/inst.images/"
        libc_bff = [p for p in files if p.startswith(images + "bos.rte.libc_")]
        adt_bff = [p for p in files if p == images + "bos.adt"
                   or p.startswith(images + "bos.adt.include")
                   or p.startswith(images + "bos.adt.libm")]
        if not libc_bff or not adt_bff:
            sys.exit("%s: no bos.rte.libc or bos.adt image" % iso)
        libc, libm, headers = set(), set(), {}
        for p in libc_bff + adt_bff:
            for name, data in bff_files(iso_read(f, files[p])):
                if name.endswith("/libc.a/shr.o"):
                    libc |= xcoff_exports(data)
                elif name == "/usr/ccs/lib/libm.a":
                    libm |= bigaf_functions(data)
                elif name.startswith("/usr/include/"):
                    text = data.decode("latin1")
                    headers[name[len("/usr/include/"):]] = re.sub(
                        r"/\*.*?\*/", " ", text, flags=re.S)
    if not libc or not libm:
        sys.exit("%s: libc.a or libm.a not found" % iso)
    rows = []
    for lib, names in (("libc", libc), ("libm", libm)):
        for n in sorted(names):
            if n.startswith("_"):
                continue
            pat = re.compile(r"(?<![\w.])" + re.escape(n) + r"\s*\(")
            decl = sorted(h for h, t in headers.items() if pat.search(t))
            if not decl:
                continue
            rows.append((n, lib, area_of(lib, decl)))
    # A function in libc.a and in libm.a is counted once, in libm.
    seen = {n for n, lib, _ in rows if lib == "libm"}
    rows = [r for r in rows if r[1] == "libm" or r[0] not in seen]
    with open(out, "w") as f:
        for r in sorted(rows):
            f.write("%s\t%s\t%s\n" % r)
    print("%d functions written to %s" % (len(rows), out))


def defined_functions(sysroot, nm):
    """Return the names of the functions that the sysroot's libraries define."""
    names = set()
    lib = os.path.join(sysroot, "usr", "lib")
    for a in ("libc.a", "libm.a", "libclang_rt.builtins.a"):
        p = os.path.join(lib, a)
        if not os.path.exists(p):
            continue
        r = subprocess.run([nm, "-g", "--defined-only", p],
                           capture_output=True, text=True, check=True)
        for line in r.stdout.splitlines():
            f = line.split()
            if len(f) == 3 and f[1] in "TW":
                names.add(f[2].lstrip("."))
    return names


def measure(ref, sysroot, nm, markdown):
    """Print the coverage of the reference list for each area and in total."""
    have = defined_functions(sysroot, nm)
    count = {a: [0, 0] for a in AREAS}
    missing = []
    with open(ref) as f:
        for line in f:
            name, _, area = line.rstrip("\n").split("\t")
            count[area][1] += 1
            if name in have:
                count[area][0] += 1
            else:
                missing.append((area, name))
    hit = sum(c[0] for c in count.values())
    tot = sum(c[1] for c in count.values())
    if markdown:
        print("| Area | Present | Reference | Completeness |")
        print("|---|---:|---:|---:|")
        for a in AREAS:
            h, t = count[a]
            print("| %s | %d | %d | %d%% |" % (a, h, t, round(100 * h / t) if t else 0))
        print("| **Total** | **%d** | **%d** | **%d%%** |" % (hit, tot, round(100 * hit / tot)))
    else:
        for a in AREAS:
            h, t = count[a]
            print("%-26s %5d / %5d  %3d%%" % (a, h, t, round(100 * h / t) if t else 0))
        print("%-26s %5d / %5d  %3d%%" % ("Total", hit, tot, round(100 * hit / tot)))
        for area, name in sorted(missing):
            print("missing\t%s\t%s" % (area, name), file=sys.stderr)


def main():
    """Parse the command line and run one step."""
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("ref", help="write the reference list from an AIX CD")
    r.add_argument("iso")
    r.add_argument("out")
    m = sub.add_parser("measure", help="compare a sysroot with the reference list")
    m.add_argument("ref")
    m.add_argument("sysroot")
    m.add_argument("--nm", default="llvm-nm")
    m.add_argument("--markdown", action="store_true")
    a = ap.parse_args()
    if a.cmd == "ref":
        make_ref(a.iso, a.out)
    else:
        measure(a.ref, a.sysroot, a.nm, a.markdown)


if __name__ == "__main__":
    main()
