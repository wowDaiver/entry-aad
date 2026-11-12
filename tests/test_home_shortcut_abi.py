# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Offline-only check of the prototype's symbol addresses and vtable against a private copy of HmiMain3D.

No BMW bytes are printed, executed or copied into the repository. Requires LLVM readelf, not a running head unit.
"""

import argparse
import re
import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD_ID = "b5549e3078e3a347b8f1bf856a36e13c456547db"


def require(condition, message):
    if not condition:
        raise SystemExit("FAIL: " + message)


def mapped_bytes(data, va, size):
    require(data[:7] == b"\x7fELF\x01\x01\x01", "not little-endian ELF32")
    require(struct.unpack_from("<H", data, 18)[0] == 40, "not ARM")
    phoff = struct.unpack_from("<I", data, 28)[0]
    entsize, count = struct.unpack_from("<HH", data, 42)
    require(entsize == 32 and phoff + count * entsize <= len(data), "invalid program header table")
    matches = []
    for i in range(count):
        kind, offset, start, _, filesz, _, _, _ = struct.unpack_from("<8I", data, phoff + i * entsize)
        if kind == 1 and start <= va and va + size <= start + filesz and offset + filesz <= len(data):
            matches.append(data[offset + va - start : offset + va - start + size])
    require(len(matches) == 1, "vtable not uniquely file-backed")
    return matches[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("hmi", type=Path)
    parser.add_argument("--readelf", default="llvm-readelf")
    args = parser.parse_args()
    listing = subprocess.check_output([args.readelf, "--dyn-syms", "--wide", "--notes", str(args.hmi)], text=True)
    require(set(re.findall(r"Build ID: ([0-9a-f]+)", listing)) == {BUILD_ID}, "different HMI Build ID")
    symbols = {}
    for line in listing.splitlines():
        fields = line.split()
        if len(fields) >= 8 and fields[0].endswith(":") and fields[0][:-1].isdigit() and fields[6] != "UND":
            symbols[fields[7]] = (int(fields[1], 16), int(fields[2]))
    source = (ROOT / "hmiapp/home_shortcut_native.cpp").read_text()
    expected = re.search(r"const unsigned char expected\[\] = \{([^}]+)\}", source)
    require(expected is not None, "Build ID guard missing")
    encoded = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", expected[1]))
    require(encoded.hex() == BUILD_ID, "runtime Build ID guard differs")
    profile = re.findall(r'\bRESOLVE\([^;]*?"([^"]+)"\s*,\s*(0x[0-9a-f]+)\s*\)', source)
    require(len(profile) == 19, "incomplete symbol profile")
    for name, address in profile:
        require(name in symbols and symbols[name][0] == int(address, 16), "symbol mismatch: " + name)
    table_name = "_ZTV24CHmiCarPlayMainMenuEntry"
    va, size = symbols[table_name]
    require(size == 264, "native vtable extent changed")
    table = struct.unpack("<66I", mapped_bytes(args.hmi.read_bytes(), va, size))
    slots = {
        4: "_ZN24CHmiCarPlayMainMenuEntry7executeE14EExecuteReason",
        17: "_ZN13CHmiMenuEntry15setMenuEntrySIDERK18SHmiResourceHandleb",
        18: "_ZN13CHmiMenuEntry16setMenuEntryTextERK10THmiStringItEb",
        19: "_ZN13CHmiMenuEntry19setMenuEntryVariantERK14CHmiGfxVariantb",
    }
    for word, name in slots.items():
        require(table[word] == symbols[name][0], "vtable slot mismatch: " + name)
    rtti = symbols["_ZTI24CHmiCarPlayMainMenuEntry"][0]
    require(table[0] == 0 and table[1] == rtti and table[62:64] == (0xFFFFFFF8, rtti), "vtable headers differ")
    owned = (ROOT / "hmiapp/home_owned_native.cpp").read_text()
    own_profile = re.findall(r'OWN_RESOLVE\([^;]*?"([^"]+)"\s*,\s*(0x[0-9a-f]+)\s*\)', owned)
    require(len(own_profile) == 15, "owned-entry API profile incomplete")
    for name, address in own_profile:
        require(name in symbols and symbols[name][0] == int(address, 16), "owned symbol mismatch: " + name)
    va, size = symbols["_ZTV17CHmiMainMenuEntry"]
    require(size == 264, "owned vtable size changed")
    own_table = struct.unpack("<66I", mapped_bytes(args.hmi.read_bytes(), va, size))
    require(own_table[4] == symbols["_ZN17CHmiMainMenuEntry7executeE14EExecuteReason"][0], "owned execute slot")
    require(own_table[17:20] == table[17:20], "owned label setter slots")
    va, size = symbols["_ZTV20CHmiMenuProviderBase"]
    provider = struct.unpack("<38I", mapped_bytes(args.hmi.read_bytes(), va, size))
    require(provider[8] == symbols["_ZN20CHmiMenuProviderBase12getMenuEntryEj"][0], "provider get slot")
    dispatch = (ROOT / "hmiapp/home_dispatch.cpp").read_text()
    queue_profile = re.findall(r'homeSymbol146\("([^"]+)",\s*(0x[0-9a-f]+)\)', dispatch)
    require(len(queue_profile) == 6, "dispatcher symbol profile incomplete")
    for name, address in queue_profile:
        require(name in symbols and symbols[name][0] == int(address, 16), "dispatcher symbol mismatch: " + name)
    print("PASS 6 native dispatcher symbols including messenger and AppProcUnit vtables")
    print("PASS 146 Build ID, 19 named APIs, 66-word vtable and four replaced slots (static only)")
    print("PASS 15 owned-entry APIs, native main-menu vtable and provider get slot")


if __name__ == "__main__":
    main()
