"""Compare source head channels with the imported heads' channels.

compare(source_rgbeffects, target_rgbeffects, outdir) reads outdir/import.json
(heads: target -> source) and the per-head exports src_<head>.eseq /
dst_<head>.eseq, and returns one row per mapped target head:

  frames, srcLit, dstLit, litMiss, litExtra  - frames the beam is on (source
      dimmer > 0 and shutter open; target dimmer x colour > 0 and shutter open)
  pan50/pan95/panMax, tilt50/tilt95/tiltMax  - degrees, on the source's lit
      frames, as movement around each head's own offset (the two heads are set
      up differently, so absolute degrees don't line up); the better sign is used
  bright95/brightMax                         - |source dimmer - target brightness|
  aim50/aim95/aimMax                         - degrees between the source's and the target's
      beam in the layout (preview angles turned by each prop's rotation), no fitting;
      (old flat DmxPan*/DmxTilt* attributes are read as xLights migrates them)
  panOff/tiltOff                             - the fitted constant (source - sign*target);
      heads turned differently in their layouts should show different offsets

Pan/tilt are physical degrees from each head's own motor (coarse/fine channel,
range of motion, reverse), so a flipped (over-the-top) move shows as an error
here even when the beam points the same way.
"""

import json
import math
import struct
import xml.etree.ElementTree as ET
from pathlib import Path


def read_eseq(p):
    b = Path(p).read_bytes()
    if b[:4] == b"ESEQ":
        stride, _, size = struct.unpack("<III", b[8:20])
        return [b[20 + i * stride: 20 + i * stride + size] for i in range((len(b) - 20) // stride)]
    import zlib
    off = struct.unpack("<H", b[4:6])[0]
    ch = struct.unpack("<I", b[10:14])[0]
    nf = struct.unpack("<I", b[14:18])[0]
    comp = b[20] & 0x0F
    nblk = b[21] | ((b[20] >> 4) << 8)
    blocks = [struct.unpack("<II", b[32 + 8 * i:40 + 8 * i]) for i in range(nblk)]
    if comp == 0:
        return [b[off + k * ch: off + (k + 1) * ch] for k in range(nf)]
    if comp == 1:
        import zstandard  # pip install zstandard
    out, p = [], off
    for _, size in blocks:
        if size == 0:
            continue
        raw = b[p:p + size]
        p += size
        data = zstandard.ZstdDecompressor().decompressobj().decompress(raw) if comp == 1 else zlib.decompress(raw)
        out += [data[k * ch:(k + 1) * ch] for k in range(len(data) // ch)]
    return out[:nf]


def frame_ms(p):
    return Path(p).read_bytes()[18]


def heads(rgb):
    return {m.get("name"): m for m in ET.parse(rgb).getroot().find("models") if "MovingHead" in (m.get("DisplayAs") or "")}


def motor(m, axis):
    n = m.find(f"{axis}Motor")
    if n is not None:
        return dict(c=int(n.get("ChannelCoarse", 0)), f=int(n.get("ChannelFine", 0) or 0),
                    rng=float(n.get("RangeOfMotion", 180)), rev=n.get("Reverse", "0") == "1")
    rng = float(m.get(f"Dmx{axis}DegOfRot", 540 if axis == "Pan" else 180))
    return dict(c=int(m.get(f"Dmx{axis}Channel", 0)), f=0, rng=abs(rng), rev=rng < 0)


def deg(mo, fr):
    if mo["c"] == 0:
        return 0.0
    v = fr[mo["c"] - 1] * 256 + (fr[mo["f"] - 1] if mo["f"] else 0)
    a = v / 65535.0 * mo["rng"]
    return -a if mo["rev"] else a


def preview(m, axis, fr):
    """The angle the layout preview draws the head at (MovingHeadImport::PreviewAngle,
    without the prop's turn), or None for a head without that motor."""
    n = m.find(f"{axis}Motor")
    if n is not None:
        c, f = int(n.get("ChannelCoarse", 0)), int(n.get("ChannelFine", 0) or 0)
        rng = float(n.get("RangeOfMotion", 180))
        rev = -1 if n.get("Reverse", "0") == "1" else 1
        zero = float(n.get("OrientZero", 0))
    else:
        # pre-2024 flat attributes, as MigrateFlatDmxMotors reads them
        c, f = int(m.get(f"Dmx{axis}Channel", 1) or 0), 0
        deg = float(m.get(f"Dmx{axis}DegOfRot", 540 if axis == "Pan" else 180))
        rng, rev = abs(deg), (-1 if deg < 0 else 1)
        zero = (360 - float(m.get(f"Dmx{axis}Orient", 0) or 0)) % 360
    if c == 0:
        return None
    v = fr[c - 1] * 256 + fr[f - 1] if f else fr[c - 1]
    a = -(v / (65535.0 if f else 255.0)) * rev * rng + zero
    adv = m.get("DisplayAs") == "DmxMovingHeadAdv"
    if not adv:
        a = -a
    if axis == "Pan" and adv:
        a += float(m.get("DmxBeamOrient", 0) or 0)
    return a


def beam(m, fr):
    """The unit beam direction in the layout, as the preview draws it (y up)."""
    p, t = preview(m, "Pan", fr), preview(m, "Tilt", fr)
    if p is None or t is None:
        return None
    p, t = math.radians(p), math.radians(t)
    v = [math.cos(t) * math.cos(p), math.sin(t), math.cos(t) * math.sin(p)]
    if m.get("DisplayAs") == "DmxMovingHeadAdv":
        # DmxMovingHeadAdv multiplies its pan/tilt matrices the other way round
        # (row vector), which turns by minus each angle.
        v = [v[0], -v[1], -v[2]]
    for axis, key in ((0, "RotateX"), (1, "RotateY"), (2, "RotateZ")):
        r = math.radians(float(m.get(key, 0) or 0))
        c, s = math.cos(r), math.sin(r)
        x, y, z = v
        v = ([x, c * y - s * z, s * y + c * z] if axis == 0 else
             [c * x + s * z, y, -s * x + c * z] if axis == 1 else
             [c * x - s * y, s * x + c * y, z])
    return v


def dimmer(m):
    return int(m.get("MhDimmerChannel") or m.get("DmxDimmerChannel") or m.get("DmxRedChannel") or 0)


def q(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(p * len(v)))] if v else 0.0


def shutter(m):
    ch = int(m.get("DmxShutterChannel", 0) or 0)
    o = m.get("DmxShutterOpen")
    return ch, int(o) if o not in (None, "") else 1


def compare(source_rgb, target_rgb, d):
    d = Path(d)
    S, T = heads(source_rgb), heads(target_rgb)
    mapping = json.loads((d / "import.json").read_text()).get("heads", {})
    rows = []
    for t, s in sorted(mapping.items()):
        sm, tm = S.get(s), T.get(t)
        row = dict(target=t, source=s)
        try:
            A, B = read_eseq(d / f"src_{s}.eseq"), read_eseq(d / f"dst_{t}.eseq")
            sa, sb = frame_ms(d / f"src_{s}.eseq"), frame_ms(d / f"dst_{t}.eseq")
            if sa and sb and sa != sb:
                A = [A[min(len(A) - 1, k * sb // sa)] for k in range(len(A) * sa // sb)]
        except OSError as e:
            row["error"] = str(e)
            rows.append(row)
            continue
        n = min(len(A), len(B))
        sd, td = dimmer(sm), dimmer(tm)
        ssh, sopen = shutter(sm)
        tsh, topen = shutter(tm)
        lit = [k for k in range(n) if (A[k][sd - 1] > 0 if sd else True) and not (ssh and A[k][ssh - 1] < sopen)]
        rgb = []
        if tm.get("DmxColorType", "1") == "0":
            rgb = [c for c in (int(tm.get(a, 0) or 0) for a in ("DmxRedChannel", "DmxGreenChannel", "DmxBlueChannel", "DmxWhiteChannel")) if c > 0]

        def tbright(fr):
            if tsh and fr[tsh - 1] < topen:
                return 0
            v = fr[td - 1] if td else 255
            if rgb:
                v = v * max(fr[c - 1] for c in rgb) // 255
            return v

        slit = set(lit)
        dlit = {k for k in range(n) if tbright(B[k]) > 0}
        row.update(frames=n, srcLit=len(slit), dstLit=len(dlit), litMiss=len(slit - dlit), litExtra=len(dlit - slit))
        for axis in ("Pan", "Tilt"):
            ms, mt = motor(sm, axis), motor(tm, axis)
            a = [deg(ms, A[k]) for k in lit]
            b = [deg(mt, B[k]) for k in lit]
            best = None
            for sign in (1, -1):
                diff = [(x - sign * y) for x, y in zip(a, b)]
                c = q([((v - diff[0] + 180) % 360 - 180) for v in diff], .5) + (diff[0] if diff else 0)
                e = [abs((v - c + 180) % 360 - 180) for v in diff]
                if best is None or q(e, .5) < q(best[1], .5):
                    best = (sign, e, (c + 180) % 360 - 180)
            sign, e, off = best
            k = axis.lower()
            row.update({f"{k}50": round(q(e, .5), 1), f"{k}95": round(q(e, .95), 1), f"{k}Max": round(max(e or [0]), 1),
                        f"{k}Sign": "+" if sign > 0 else "-", f"{k}Off": round(off, 1)})
        aims = []
        for k in lit:
            u, w = beam(sm, A[k]), beam(tm, B[k])
            if u is None or w is None:
                aims = []
                break
            aims.append(math.degrees(math.acos(max(-1.0, min(1.0, sum(x * y for x, y in zip(u, w)))))))
        if aims:
            row.update(aim50=round(q(aims, .5), 1), aim95=round(q(aims, .95), 1), aimMax=round(max(aims), 1))
        dd = [abs(A[k][sd - 1] - tbright(B[k])) for k in range(n)] if sd else [0]
        row.update(bright95=int(q(dd, .95)), brightMax=int(max(dd)))
        rows.append(row)
    unmapped = sorted(set(T) - set(mapping))
    return rows, unmapped


def table(rows, unmapped=()):
    out = [f"{'target <- source':28} {'frames':>6} {'srcLit':>6} {'dstLit':>6} {'miss':>5} {'extra':>5} | "
           f"{'pan p50/p95/max':>17}  | {'tilt p50/p95/max':>17}  | {'bright p95/max':>14} | {'aim p50/p95/max':>17}"]
    for r in rows:
        name = f"{r['target']} <- {r['source']}"
        if "error" in r:
            out.append(f"{name:28} ERROR {r['error']}")
            continue
        out.append(f"{name:28} {r['frames']:6} {r['srcLit']:6} {r['dstLit']:6} {r['litMiss']:5} {r['litExtra']:5} | "
                   f"{r['pan50']:5} {r['pan95']:5} {r['panMax']:5} {r['panSign']} | "
                   f"{r['tilt50']:5} {r['tilt95']:5} {r['tiltMax']:5} {r['tiltSign']} | {r['bright95']:6} {r['brightMax']:6} | "
                   + (f"{r['aim50']:5} {r['aim95']:5} {r['aimMax']:5}" if "aim50" in r else "    -"))
    if unmapped:
        out.append("unmapped target heads (should stay dark): " + ", ".join(unmapped))
    return "\n".join(out)


if __name__ == "__main__":
    import sys
    r, u = compare(*sys.argv[1:4])
    print(table(r, u))
