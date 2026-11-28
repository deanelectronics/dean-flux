# SPDX-License-Identifier: CERN-OHL-P-2.0
# Copyright (c) 2026 Dean Electronics
"""Load KiCad symbol library symbols, resolve `extends`, report pin geometry."""
import copy
import math
import os
from sexp import parse, find, findall, Sym

SYMDIR = "/usr/share/kicad/symbols"
_cache = {}


def _lib(libname):
    if libname not in _cache:
        path = os.path.join(SYMDIR, libname + ".kicad_sym")
        tree = parse(open(path, encoding="utf-8").read())
        _cache[libname] = {s[1]: s for s in findall(tree, "symbol")}
    return _cache[libname]


def load_symbol(lib_id, new_name=None):
    """Return a flattened symbol tree named lib_id (e.g. 'Device:R')."""
    libname, name = lib_id.split(":")
    syms = _lib(libname)
    s = copy.deepcopy(syms[name])
    ext = find(s, "extends")
    if ext:
        parent = load_symbol(libname + ":" + ext[1])
        pname = parent[1].split(":")[1]
        # Start from parent body, override properties from child
        merged = copy.deepcopy(parent)
        merged[1] = name
        child_props = {p[1]: p for p in findall(s, "property")}
        for i, item in enumerate(merged):
            if isinstance(item, list) and item and item[0] == "property" and item[1] in child_props:
                merged[i] = child_props.pop(item[1])
        for p in child_props.values():
            merged.append(p)
        # rename sub-symbols parent_X_Y -> name_X_Y
        for item in merged:
            if isinstance(item, list) and item and item[0] == "symbol":
                item[1] = name + item[1][len(pname):]
        s = merged
    full = lib_id if new_name is None else new_name
    short = full.split(":")[1]
    old = s[1]
    s[1] = full
    for item in s:
        if isinstance(item, list) and item and item[0] == "symbol":
            item[1] = short + item[1][len(old):]
    return s


def pins(symtree):
    """List of dicts: number, name, type, x, y, angle, length, unit."""
    out = []
    short = symtree[1].split(":")[-1]
    for sub in findall(symtree, "symbol"):
        suffix = sub[1][len(short) + 1:]
        unit = int(suffix.split("_")[0])
        style = int(suffix.split("_")[1])
        if style not in (0, 1):
            continue
        for p in findall(sub, "pin"):
            at = find(p, "at")
            out.append(dict(
                number=find(p, "number")[1], name=find(p, "name")[1],
                type=str(p[1]), x=float(at[1]), y=float(at[2]),
                angle=float(at[3]) if len(at) > 3 else 0.0,
                length=float(find(p, "length")[1]), unit=unit))
    return out


def unit_count(symtree):
    short = symtree[1].split(":")[-1]
    units = set()
    for sub in findall(symtree, "symbol"):
        units.add(int(sub[1][len(short) + 1:].split("_")[0]))
    units.discard(0)
    return max(units) if units else 1


def bbox(symtree, unit=1):
    """Rough bounding box (lib coords, y up) of pins for a unit."""
    ps = [p for p in pins(symtree) if p["unit"] in (0, unit)]
    if not ps:
        return (-2.54, -2.54, 2.54, 2.54)
    xs = [p["x"] for p in ps]
    ys = [p["y"] for p in ps]
    return (min(xs), min(ys), max(xs), max(ys))
