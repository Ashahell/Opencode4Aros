#!/usr/bin/env python3
"""catcomp.py - a small FlexCat stand-in for OpenCode for AROS.

  catcomp.py header  OpenCode.cd strings.h          C header: ids, defaults, oc_tr()
  catcomp.py catalog OpenCode.cd lang.ct out.catalog   IFF CTLG for locale.library
  catcomp.py check   OpenCode.cd lang.ct            every id translated, same printf directives

.cd: "MSG_X (n//)" then the text, then ";". .ct: "## version", "## language", "## codeset"
lines, then "MSG_X", the text, ";". Escapes: \\n \\t \\e \\33 (octal) \\\\. A .ct is UTF-8;
the catalog holds ISO-8859-1, the AROS system codeset.
"""
import re
import struct
import sys


def unescape(s):
    out, i = [], 0
    while i < len(s):
        c = s[i]
        if c != "\\" or i + 1 == len(s):
            out.append(c)
            i += 1
            continue
        n = s[i + 1]
        if n == "n":
            out.append("\n"); i += 2
        elif n == "t":
            out.append("\t"); i += 2
        elif n == "e":
            out.append("\x1b"); i += 2
        elif n in "01234567":
            m = re.match(r"[0-7]{1,3}", s[i + 1:])
            out.append(chr(int(m.group(0), 8))); i += 1 + len(m.group(0))
        else:
            out.append(n); i += 2
    return "".join(out)


def read_text(path):
    """.cd and .ct files are ISO-8859-1, as AROS's FlexCat expects for "## codeset 0" (it copies the
    bytes into the catalog); UTF-8 is still read."""
    data = open(path, "rb").read()
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError:
        return data.decode("iso-8859-1")


def read_cd(path):
    entries, lines = [], read_text(path).split("\n")
    i = 0
    while i < len(lines):
        ln = lines[i]
        m = re.match(r"^(MSG_[A-Z0-9_]+)\s*\((\d*)/\d*/\d*\)\s*$", ln)
        if m:
            text = []
            i += 1
            while i < len(lines) and lines[i] != ";":
                text.append(lines[i]); i += 1
            ident = int(m.group(2)) if m.group(2) else len(entries) + 1
            entries.append((m.group(1), ident, unescape("\n".join(text))))
        i += 1
    return entries


def read_ct(path):
    meta, tr, lines = {}, {}, read_text(path).split("\n")
    i = 0
    while i < len(lines):
        ln = lines[i]
        if ln.startswith("##"):
            k, _, v = ln[2:].strip().partition(" ")
            meta[k] = v.strip()
        elif re.match(r"^MSG_[A-Z0-9_]+\s*$", ln):
            key, text = ln.strip(), []
            i += 1
            while i < len(lines) and lines[i] != ";":
                text.append(lines[i]); i += 1
            tr[key] = unescape("\n".join(text))
        i += 1
    return meta, tr


def directives(s):
    return re.findall(r"%[-+ #0]*\d*(?:\.\d+)?[hlLqjzt]*[diouxXeEfgGcsp%]", s)


def c_string(s):
    out = []
    for ch in s:
        o = ord(ch)
        if ch == "\\": out.append("\\\\")
        elif ch == '"': out.append('\\"')
        elif ch == "\n": out.append("\\n")
        elif o < 32 or o > 126: out.append("\\%03o" % o)
        else: out.append(ch)
    return '"' + "".join(out) + '"'


def header(cd, out):
    e = read_cd(cd)
    with open(out, "w") as f:
        f.write("/* strings.h - made by tools/catcomp.py from app/aros/catalogs/OpenCode.cd; do not edit. */\n")
        f.write("#ifndef OC_STRINGS_H\n#define OC_STRINGS_H\n\n")
        for k, n, _ in e:
            f.write("#define %s %d\n" % (k, n))
        f.write("\n#define OC_STRINGS_COUNT %d\n\n" % len(e))
        f.write("/* the built-in (English) text of each id, in id order */\n")
        f.write("static const struct { long id; const char *text; } oc_strings[] = {\n")
        for k, n, t in e:
            f.write("    { %s, %s },\n" % (k, c_string(t)))
        f.write("};\n\n#endif\n")


def check(cd, ct):
    e, (meta, tr) = read_cd(cd), read_ct(ct)
    bad = []
    for k, _, t in e:
        if k not in tr: bad.append("missing " + k)
        elif directives(t) != directives(tr[k]): bad.append("%s: %s vs %s" % (k, directives(t), directives(tr[k])))
    for k in tr:
        if k not in {x[0] for x in e}: bad.append("unknown " + k)
    for k in ("version", "language"):
        if k not in meta: bad.append("no ## " + k)
    return bad


def chunk(cid, data):
    pad = b"\0" if len(data) & 1 else b""
    return cid + struct.pack(">I", len(data)) + data + pad


def catalog(cd, ct, out):
    bad = check(cd, ct)
    if bad:
        sys.exit("catcomp: " + "; ".join(bad))
    e, (meta, tr) = read_cd(cd), read_ct(ct)
    strs = b""
    for k, n, _ in sorted(e, key=lambda x: x[1]):
        s = tr[k].encode("iso-8859-1") + b"\0"
        strs += struct.pack(">II", n, len(s)) + s + b"\0" * (-len(s) % 4)
    body = b"CTLG"
    body += chunk(b"FVER", meta["version"].encode("iso-8859-1") + b"\0")
    body += chunk(b"LANG", meta["language"].encode("iso-8859-1") + b"\0")
    body += chunk(b"STRS", strs)
    open(out, "wb").write(b"FORM" + struct.pack(">I", len(body)) + body)


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 3 and a[0] == "header":
        header(a[1], a[2])
    elif len(a) == 4 and a[0] == "catalog":
        catalog(a[1], a[2], a[3])
    elif len(a) == 3 and a[0] == "check":
        b = check(a[1], a[2])
        print("\n".join(b) if b else "ok")
        sys.exit(1 if b else 0)
    else:
        sys.exit(__doc__)
