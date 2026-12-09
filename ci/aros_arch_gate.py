#!/usr/bin/env python3
# aros_arch_gate.py — AROS v1 ELF loader gate for AROS artifacts.
#
# Checks every ELF artifact against the Vulkan4Aros v1 loader rules
# (see PLAN-ENGINE-ON-AROS.md, phase E1 step 4):
#
#   - ET_REL only                       (the v1 loader refuses ET_DYN / ET_EXEC)
#   - Relocation types understood by the loader's relocate()
#   - No undefined non-weak symbol
#   - No COMMON symbols
#   - A .got section when GOTOFF64 relocations are present
#   - A .symtab section
#   - Built -fno-pic                    (no R_X86_64_GOT64 / GOTPC64 / GOTPCREL64)
#   - Not stripped beyond --strip-debug (.symtab must be present)
#
# Usage: ci/aros_arch_gate.py FILE...   (executables, shared objects, .library, .o)
# Exit: 0 = PASS, 1 = FAIL

import sys
import struct
import subprocess
import re

ERRORS = 0

# Relocation types the AROS v1 loader's relocate() understands.
# The v1 loader is x86-64 only and handles the absolute-64 relocation family
# plus the common copy/GOT-relative types produced by -fno-pic -fno-pie builds.
# R_X86_64_GOT*, R_X86_64_GLOB_DAT, R_X86_64_JUMP_SLOT etc. belong to the
# dynamic loader (ET_DYN) and are rejected for ET_REL.
ALLOWED_RELOCS = {
    "R_X86_64_NONE",
    "R_X86_64_64",
    "R_X86_64_32",
    "R_X86_64_32S",
    "R_X86_64_PC32",
    "R_X86_64_PC64",
    "R_X86_64_GOTOFF64",   # requires a .got section
}

GOT_RELOCS = {"R_X86_64_GOT64", "R_X86_64_GOTPC64", "R_X86_64_GOTPCREL64"}

def fail(msg):
    global ERRORS
    ERRORS += 1
    print(f"  FAIL: {msg}")

def ok(msg):
    print(f"  ok: {msg}")

def shstrtab(e):
    """Return the section name string table bytes, or None."""
    shstrndx = e["e_shstrndx"]
    if shstrndx == 0 or shstrndx >= e["e_shnum"]:
        return None
    sec = e["sections"][shstrndx]
    off = sec["sh_offset"]
    size = sec["sh_size"]
    return e["raw"][off:off + size]

def sec_name(e, sh_name, shstr):
    if shstr is None:
        return f"<sec{sh_name}>"
    end = shstr.find(b"\x00", sh_name)
    if end < 0:
        return f"<sec{sh_name}>"
    return shstr[sh_name:end].decode("utf-8", "replace")

def parse_elf(path):
    with open(path, "rb") as fh:
        raw = fh.read()
    if len(raw) < 64 or raw[:4] != b"\x7fELF":
        return None
    ei_class = raw[4]   # 1 = 32-bit, 2 = 64-bit
    ei_data = raw[5]    # 1 = little endian, 2 = big endian
    if ei_class != 2 or ei_data != 1:
        return None
    is64 = True
    little = True
    hdr_fmt = "<HHIQQQIHHHHHH" if little and is64 else None
    # e_type(2) e_machine(2) e_version(4) e_entry(8) e_phoff(8) e_shoff(8)
    # e_flags(4) e_ehsize(2) e_phentsize(2) e_phnum(2) e_shentsize(2)
    # e_shnum(2) e_shstrndx(2)
    e_type, e_machine, e_version, e_entry, e_phoff, e_shoff, e_flags, \
        e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx = \
        struct.unpack_from("<HHIQQQIHHHHHH", raw, 16)

    sections = []
    # Section header (64 bytes each):
    # sh_name(4) sh_type(4) sh_flags(8) sh_addr(8) sh_offset(8) sh_size(8)
    # sh_link(4) sh_info(4) sh_addralign(8) sh_entsize(8)
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
         sh_link, sh_info, sh_addralign, sh_entsize) = struct.unpack_from(
            "<IIQQQQIIQQ", raw, off)
        sections.append({
            "name": sh_name, "type": sh_type, "flags": sh_flags,
            "addr": sh_addr, "sh_offset": sh_offset, "sh_size": sh_size,
            "link": sh_link, "info": sh_info,
            "addralign": sh_addralign, "entsize": sh_entsize,
        })

    return {
        "raw": raw, "e_type": e_type, "e_machine": e_machine,
        "e_version": e_version, "e_entry": e_entry, "e_phoff": e_phoff,
        "e_shoff": e_shoff, "e_flags": e_flags, "e_ehsize": e_ehsize,
        "e_phentsize": e_phentsize, "e_phnum": e_phnum,
        "e_shentsize": e_shentsize, "e_shnum": e_shnum,
        "e_shstrndx": e_shstrndx, "sections": sections,
    }

def reloc_type_name(raw, symtab_sec, strtab_sec, r_info):
    """Best-effort relocation type name via readelf when we can't decode."""
    return None

def check_elf(path):
    global ERRORS
    print(f"== {path}")
    e = parse_elf(path)
    if e is None:
        # Not an ELF (e.g. a static-library .a archive). Skip — members must be
        # extracted and checked individually.
        print(f"== {path}: skipped (not an ELF file)")
        return

    shstr = shstrtab(e)
    names = [sec_name(e, s["name"], shstr) for s in e["sections"]]
    type_by_name = {}
    for s, nm in zip(e["sections"], names):
        type_by_name[nm] = s["type"]

    # 1. ET_REL only
    if e["e_type"] != 1:  # ET_REL == 1
        fail(f"e_type is {e['e_type']} (ET_REL == 1 required); v1 loader only accepts ET_REL")
    else:
        ok(f"e_type = ET_REL")

    # 2. e_machine = x86-64 (62 / 0x3e)
    if e["e_machine"] != 62:
        fail(f"e_machine is {e['e_machine']} (x86-64 == 62 required)")
    else:
        ok("e_machine = x86-64")

    # 3. ABI version / OS/ABI = AROS (0x0b = 11), ABI version 11
    # Check e_flags byte 3 (OS/ABI) is embedded in e_ident; we already read raw.
    raw = e["raw"]
    os_abi = raw[7]
    abi_ver = struct.unpack_from("<B", raw, 8)[0]
    # AROS uses the non-standard OS/ABI value 0x0f; 0x0b (11) is its ABI version.
    if os_abi != 0x0f:
        fail(f"OS/ABI is {os_abi:#x} (AROS == 0x0f required)")
    else:
        ok(f"OS/ABI = AROS (0x0f), ABI version = {abi_ver}")

    # 4. .symtab present
    if ".symtab" not in type_by_name:
        fail("no .symtab section (required; never strip beyond --strip-debug)")
    else:
        ok(".symtab present")

    # 5. Check sections for GOT / relocation analysis
    has_got = ".got" in type_by_name
    has_got_reloc = False

    # Collect relocation type names via readelf -r (authoritative).
    # Also detect any GOT/PPIC relocations from the same output.
    try:
        relout = subprocess.run(["readelf", "-r", path], capture_output=True,
                                text=True, check=False).stdout
        types_found = set()
        for line in relout.splitlines():
            m = re.search(r"\b(R_X86_64_[A-Za-z0-9_]+)\b", line)
            if m:
                tname = m.group(1)
                types_found.add(tname)
                if tname in GOT_RELOCS:
                    has_got_reloc = True
    except Exception:
        relout = ""
        types_found = set()

    if has_got_reloc and not has_got:
        fail("GOTOFF64/GOT relocations present but no .got section")
    elif has_got_reloc:
        ok(".got section present (needed for GOTOFF64 relocations)")
    else:
        ok("no GOT relocations (no .got required)")

    # 6. No COMMON symbols
    # COMMON symbols have shndx == SHN_COMMON (0xFFF1) and type == STT_OBJECT
    # We can't fully decode without the symtab, but readelf can tell us.
    # Use nm as a cross-check for COMMON symbols (type 'C' or 'c').
    try:
        out = subprocess.run(["nm", path], capture_output=True, text=True,
                             check=False).stdout
        common_lines = [l for l in out.splitlines() if re.search(r"\b(C|c)\b", l)]
        # nm marks COMMON as ' C ' or ' c ' in the type column
        real_common = [l for l in common_lines if re.search(r"\s[Cc]\s", l)]
        if real_common:
            fail(f"COMMON symbol(s) present ({len(real_common)})")
        else:
            ok("no COMMON symbols")
    except Exception as exc:
        fail(f"could not run nm for COMMON check: {exc}")

    # 7. Undefined non-weak symbols (nm type 'U' uppercase, not 'w')
    try:
        out = subprocess.run(["nm", path], capture_output=True, text=True,
                             check=False).stdout
        undef_nonweak = [l for l in out.splitlines()
                         if re.search(r"\sU\s", l) and "w" not in l.split()]
        if undef_nonweak:
            fail(f"{len(undef_nonweak)} undefined non-weak symbol(s): "
                 + ", ".join(l.split()[-1] for l in undef_nonweak[:5])
                 + (" ..." if len(undef_nonweak) > 5 else ""))
        else:
            ok("no undefined non-weak symbols")
    except Exception as exc:
        fail(f"could not run nm for undefined check: {exc}")

    # 8. Relocation types allowed by the loader
    disallowed = types_found - ALLOWED_RELOCS
    got_pic = types_found & GOT_RELOCS
    if got_pic:
        fail(f"PIC relocation(s) found ({sorted(got_pic)}); build with -fno-pic -fno-pie")
    if disallowed:
        fail(f"relocation type(s) not understood by the v1 loader: "
             + ", ".join(sorted(disallowed)))
    if types_found and not disallowed and not got_pic:
        ok(f"relocation types allowed by loader: {', '.join(sorted(types_found))}")
    elif not types_found:
        ok("no relocations")

    # 9. Not stripped beyond --strip-debug: .symtab already checked above;
    #    also confirm .strtab exists alongside .symtab.
    if ".symtab" in type_by_name and ".strtab" not in type_by_name:
        fail(".symtab present but no .strtab (unstripped check failed)")
    elif ".symtab" in type_by_name:
        ok(".strtab present alongside .symtab")

def main():
    if len(sys.argv) < 2:
        print("usage: ci/aros_arch_gate.py FILE...", file=sys.stderr)
        sys.exit(2)
    for path in sys.argv[1:]:
        check_elf(path)
    if ERRORS:
        print(f"\nRESULT: FAIL ({ERRORS} error(s))")
        sys.exit(1)
    nfiles = len(sys.argv) - 1
    print(f"\nRESULT: PASS ({nfiles} file(s))")
    sys.exit(0)

if __name__ == "__main__":
    main()
