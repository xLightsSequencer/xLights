#!/usr/bin/env python3
"""Which moving-head wiring patterns in your sequences do the cases not cover yet?

Reduces every sequence package (.zip / .xsqz, or an unzipped folder holding an
xlights_rgbeffects.xml and an .xsq) to a set of wiring features: head model
types and attribute format, colour / dimmer / shutter layout, motors, rotation,
head count, frame time, start-channel style, and which effects sit where (on the
heads, their upper layers, their submodels, groups of heads or of submodels,
line models whose nodes are head channels - whole line, strand, node). The same
is done for the generated cases (work/cases); features that appear in your
packages but in no case are listed with the packages that have them.

  python coverage.py <folder of vendor packages> [<more folders>] [--json out.json]

Reads the packages only; prints package names, nothing is written into the repo.
"""

import argparse
import collections
import json
import re
import sys
import zipfile
import xml.etree.ElementTree as ET
from pathlib import Path

HERE = Path(__file__).resolve().parent

# Effects that only differ in look, folded so a new pattern isn't reported for every effect name.
FOLD = {"Color Wash": "Wash", "Shimmer": "Wash", "Bars": "Pattern", "Wave": "Pattern", "Spirals": "Pattern",
        "Shockwave": "Pattern", "Ripple": "Pattern", "Butterfly": "Pattern", "Plasma": "Pattern", "Fan": "Pattern",
        "Marquee": "Pattern", "Meteors": "Pattern", "Pinwheel": "Pattern", "Circles": "Pattern", "Curtain": "Pattern",
        "Galaxy": "Pattern", "Fire": "Pattern", "Garlands": "Pattern", "Kaleidoscope": "Pattern", "Morph": "Pattern",
        "Strobe": "Random", "Twinkle": "Random", "Snowflakes": "Random", "Lightning": "Random", "Fireworks": "Random",
        "Off": "On"}


def fold(e):
    return FOLD.get(e, e)


def bucket(n):
    return "1" if n == 1 else "2" if n == 2 else "3-7" if n < 8 else "8" if n == 8 else "9-16" if n <= 16 else ">16"


def head_features(m):
    f = set()
    a = m.attrib
    disp = a.get("DisplayAs", "")
    motors = [c for c in m if c.tag in ("PanMotor", "TiltMotor")]
    f.add(f"head {disp} {'motors' if motors else 'legacy-attrs'}")
    if len(motors) > 2:
        f.add("head second motor pair")
    if any(c.get("ChannelFine") not in (None, "", "0") for c in motors):
        f.add("head fine pan/tilt")
    if any(float(a.get(k, 0) or 0) != 0 for k in ("RotateX", "RotateY", "RotateZ")):
        f.add("head rotated in layout")
    ct = a.get("DmxColorType", "0")
    r, g, b = (a.get(k, "0") or "0" for k in ("DmxRedChannel", "DmxGreenChannel", "DmxBlueChannel"))
    pan = {c.get("ChannelCoarse") for c in motors} | {a.get("DmxPanChannel"), a.get("DmxTiltChannel")}
    if ct == "1":
        f.add("colour wheel" if a.get("DmxColorWheelChannel", "0") not in ("0", "") else "colour type wheel, no wheel channel")
    elif ct in ("2", "3"):
        f.add(f"colour type {ct}")
    elif r == "0" and g == "0" and b == "0":
        f.add("colour none")
    elif r == g == b:
        f.add("colour R=G=B one channel")
    else:
        f.add("colour RGB")
    if r in pan:
        f.add("colour channel on a motor channel")
    dim = a.get("MhDimmerChannel") or a.get("DmxDimmerChannel") or "0"
    sh = a.get("DmxShutterChannel", "0") or "0"
    cols = {r, g, b, a.get("DmxWhiteChannel", "0")} - {"0"}
    f.add("dimmer none" if dim == "0" else "dimmer is a colour channel" if dim in cols else "dimmer own channel")
    f.add("shutter none" if sh == "0" else "shutter is the dimmer" if sh == dim else "shutter is a colour channel" if sh in cols else "shutter own channel")
    if a.get("DmxShutterOpen") == "0":
        f.add("shutter open at 0")
    if any(c.tag == "subModel" for c in m):
        f.add("head submodels")
    st = a.get("StartChannel", "")
    f.add("start " + ("chained >" if st.startswith(">") else "controller !" if st.startswith("!") else "@" if st.startswith("@") else "absolute"))
    return f


def scan(rgb_bytes, xsq_bytes):
    f = set()
    r = ET.fromstring(rgb_bytes)
    models = r.find("models")
    heads = {m.get("name"): m for m in models if "MovingHead" in (m.get("DisplayAs") or "")}
    if not heads:
        return None
    for m in heads.values():
        f |= head_features(m)
    if len({m.get("DisplayAs") for m in heads.values()}) > 1 or len({m.get("parm1") or m.get("DmxChannelCount") for m in heads.values()}) > 1:
        f.add("heads of mixed types / channel counts")
    lines = {}
    for m in models:
        if m.get("name") in heads:
            continue
        refs = [v for k, v in m.attrib.items() if (k.startswith("String") and k[6:].isdigit()) or k == "StartChannel"]
        hit = {re.match(r"@(.+):", v).group(1) for v in refs if v.startswith("@") and re.match(r"@(.+):", v)} & set(heads)
        if hit:
            lines[m.get("name")] = m
            n = int(m.get("parm1") or m.get("NumStrings") or 1)
            f.add("line model " + ("one string (consecutive channels)" if not any(k.startswith("String") for k in m.attrib) or n > 1 and "String2" not in m.attrib else "per-head strings"))
            f.add(f"line model string type {m.get('StringType')}")
            if len(hit) != len(heads):
                f.add("line model over some heads only")
    groups = {}
    for g in (list(r.find("modelGroups")) if r.find("modelGroups") is not None else []):
        mem = [x.strip() for x in (g.get("models") or "").split(",") if x.strip()]
        kinds = {("sub" if "/" in x and x.split("/")[0] in heads else "head" if x in heads else "line" if x in lines else "other") for x in mem}
        kinds.discard("other")
        if kinds:
            groups[g.get("name")] = kinds
    f.add(f"head count {bucket(len(heads))}")

    s = ET.fromstring(xsq_bytes)
    f.add(f"frame {s.find('head').findtext('sequenceTiming')}")
    db = [e.text or "" for e in s.find("EffectDB")] if s.find("EffectDB") is not None else []
    timing_names = {el.get("name") for el in s.find("ElementEffects") if el.get("type") == "timing"}
    driven = False
    for el in s.find("ElementEffects"):
        n = el.get("name")
        if el.get("type") == "timing":
            continue
        where = "head" if n in heads else "line" if n in lines else None
        if where is None and n in groups:
            where = "group of " + "+".join(sorted(groups[n]))
        if where is None:
            continue
        li = 0
        for lay in el:
            if lay.tag == "EffectLayer":
                tag = where + (" upper layer" if li else "")
                li += 1
            elif lay.tag == "SubModelEffectLayer":
                tag = where + " submodel"
            elif lay.tag == "Strand":
                tag = where + " strand"
            else:
                continue
            for e in lay:
                t2 = tag + " node" if e.tag == "Node" else tag
                for ef in (e.iter("Effect") if e.tag == "Node" else [e]):
                    if ef.tag != "Effect":
                        continue
                    name = ef.get("name")
                    driven = True
                    f.add(f"{t2}: {fold(name)}")
                    ref = int(ef.get("ref", -1))
                    st = db[ref] if 0 <= ref < len(db) else ""
                    if "TimingTrack=" in st or "_Timing" in st:
                        mt = re.search(r"TimingTrack=([^,]+)", st)
                        if mt and mt.group(1) in timing_names:
                            f.add(f"{t2}: effect reading a timing track")
                    if "B_CUSTOM_SubBuffer=" in st and re.search(r"B_CUSTOM_SubBuffer=[^,]*x", st):
                        f.add(f"{t2}: sub-buffer")
                    if "BufferStyle=Per Model" in st and where.startswith("group"):
                        f.add(f"{t2}: per-model buffer")
                    if name == "Moving Head":
                        for cmd in ("Pattern", "Path", "Pan VC", "Tilt VC", "AutoShutter", "Shutter", "Dimmer", "Wheel", "Color"):
                            if re.search(r"(^|;|_Settings=)" + re.escape(cmd) + r": ", st):
                                f.add(f"Moving Head cmd {cmd}")
                        if "MHIgnorePan=1" in st or "MHIgnoreTilt=1" in st:
                            f.add("Moving Head ignore pan/tilt")
    return f if driven else None


def packages(roots):
    for root in roots:
        root = Path(root)
        items = [root] if root.is_file() else sorted(root.iterdir())
        for p in items:
            try:
                if p.is_file() and p.suffix.lower() in (".zip", ".xsqz"):
                    z = zipfile.ZipFile(p)
                    names = [n for n in z.namelist() if "__MACOSX" not in n]
                    rgb = [n for n in names if n.lower().endswith("xlights_rgbeffects.xml")]
                    xsq = [n for n in names if n.lower().endswith(".xsq") and "/backup" not in n.lower()]
                    if rgb and xsq:
                        yield p.name, (lambda z=z, a=rgb[0]: z.read(a)), [(lambda z=z, x=x: z.read(x)) for x in xsq]
                elif p.is_dir():
                    rgb = sorted(p.rglob("xlights_rgbeffects.xml"))
                    xsq = [x for x in p.rglob("*.xsq") if "backup" not in str(x).lower()]
                    if rgb and xsq:
                        yield p.name + "/", rgb[0].read_bytes, [x.read_bytes for x in xsq]
            except (zipfile.BadZipFile, OSError) as e:
                print(f"skip {p.name}: {e}", file=sys.stderr)


def scan_package(rgb, xsqs):
    best = None
    for x in xsqs:
        try:
            f = scan(rgb(), x())
        except (ET.ParseError, zipfile.BadZipFile, OSError, ValueError, AttributeError):
            continue
        if f and (best is None or len(f) > len(best)):
            best = f
    return best


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("roots", nargs="+")
    ap.add_argument("--work", type=Path, default=HERE / "work")
    ap.add_argument("--json", type=Path)
    args = ap.parse_args()

    covered = collections.Counter()
    for d in sorted((args.work / "cases").iterdir()):
        if d.is_dir():
            f = scan_package((d / "xlights_rgbeffects.xml").read_bytes, [(d / f"{d.name}.xsq").read_bytes])
            covered.update(f or ())
    found = collections.defaultdict(list)
    n = 0
    for name, rgb, xsqs in packages(args.roots):
        f = scan_package(rgb, xsqs)
        if not f:
            continue
        n += 1
        for k in f:
            found[k].append(name)
    missing = {k: v for k, v in found.items() if k not in covered}
    print(f"{n} packages with sequenced moving heads; {len(found)} features, {len(found) - len(missing)} covered by the cases\n")
    print("NOT COVERED (feature: packages)")
    for k, v in sorted(missing.items(), key=lambda kv: -len(kv[1])):
        print(f"  {len(v):3}  {k}")
        for p in v[:4]:
            print(f"         {p}")
        if len(v) > 4:
            print(f"         ... {len(v) - 4} more")
    if args.json:
        args.json.write_text(json.dumps(dict(covered=sorted(covered), missing=missing, packages=n), indent=1))


if __name__ == "__main__":
    main()
