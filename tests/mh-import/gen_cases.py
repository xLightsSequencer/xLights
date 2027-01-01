#!/usr/bin/env python3
"""Generate the synthetic moving head import regression cases.

Each case is a small source show (xlights_rgbeffects.xml, xlights_networks.xml,
<case>.xsq, packaged as <case>.xsqz) that reproduces one way vendors wire up and
drive their moving heads: the head model types and channel maps, line models
whose nodes are head channels, submodels and groups, and which rows carry the
effects. Nothing is copied from a vendor package: the models, names, timings,
colours and moves are all written here, and the sequences are animations with
no audio. cases.json records which vendor's style each case stands for and
what it guards.

A target show (the import destination) is generated too.

Usage: gen_cases.py [<out-dir>]      (default: tests/mh-import/work)

The output is deterministic.
"""

import json
import math
import sys
import zipfile
from pathlib import Path
from xml.sax.saxutils import escape, quoteattr

HERE = Path(__file__).resolve().parent


def attrs(d):
    return " ".join(f"{k}={quoteattr(str(v))}" for k, v in d.items())


# ------------------------------------------------------------ value curves

class Curve:
    """A value curve in real units; rendered with the id/min/max of the
    setting it lands on."""

    def __init__(self, kind, *args):
        self.kind, self.args = kind, args

    def render(self, vid, lo, hi, scale=1.0):
        if self.kind == "ramp":
            a, b = self.args
            return (f"Active=TRUE|Id=ID_VALUECURVE_{vid}|Type=Ramp|Min={lo * scale:.2f}|Max={hi * scale:.2f}|"
                    f"P1={a * scale:.2f}|P2={b * scale:.2f}|RV=TRUE|")
        pts = self.args[0]
        vals = ";".join(f"{x:.2f}:{min(1.0, max(0.0, (v - lo) / (hi - lo))):.2f}" for x, v in pts)
        return f"Active=TRUE|Id=ID_VALUECURVE_{vid}|Type=Custom|Min={lo * scale:.2f}|Max={hi * scale:.2f}|RV=TRUE|Values={vals}|"


def ramp(a, b):
    return Curve("ramp", a, b)


def pts(*p):
    return Curve("pts", list(p))


def wave(lo, hi, cycles, steps=24, phase=0.0):
    """Sine-like custom curve (vendors use Sine; the import samples any curve)."""
    return Curve("pts", [(i / steps, lo + (hi - lo) * (0.5 + 0.5 * math.sin(2 * math.pi * (cycles * i / steps + phase))))
                         for i in range(steps + 1)])


def square(lo, hi, cycles):
    p = []
    for i in range(cycles):
        a, m = i / cycles, (i + 0.5) / cycles
        p += [(a, lo), (m - 0.01, lo), (m, hi), ((i + 1) / cycles - 0.01, hi)]
    p.append((1.0, lo))
    return Curve("pts", p)


# ------------------------------------------------------------ effect settings

def dmx(**ch):
    """DMX effect: dmx(c9=120, c11=ramp(20, 200))."""
    s = {}
    for k, v in ch.items():
        c = int(k[1:])
        if isinstance(v, Curve):
            s[f"E_VALUECURVE_DMX{c}"] = v.render(f"DMX{c}", 0, 255)
            s[f"E_SLIDER_DMX{c}"] = "0"
        else:
            s[f"E_SLIDER_DMX{c}"] = str(int(v))
    return s


def on(start=100, end=100, shimmer=False):
    s = {}
    if start != 100:
        s["E_TEXTCTRL_Eff_On_Start"] = str(start)
    if end != 100:
        s["E_TEXTCTRL_Eff_On_End"] = str(end)
    if shimmer:
        s["E_CHECKBOX_On_Shimmer"] = "1"
    return s


def mh_cmd(**cmd):
    parts = []
    for k, v in cmd.items():
        k = k.replace("_", " ")
        if isinstance(v, Curve):
            v = v.render("MH" + k.split()[0], -180 if k.startswith("Pan") else -180, 180, 10.0)
        parts.append(f"{k}: {v}")
    return ";".join(parts)


def mh(fixtures, heads=None, buffer=None, **cmd):
    """Moving Head effect. fixtures: fixture numbers the effect carries settings
    for; heads: the 'Heads' list (defaults to fixtures)."""
    heads = heads or fixtures
    s = {f"E_TEXTCTRL_MH{f}_Settings": mh_cmd(**cmd, Heads=",".join(str(h) for h in heads)) for f in fixtures}
    if buffer:
        s["B_CHOICE_BufferStyle"] = buffer
    return s


def hsv(r, g, b):
    import colorsys
    h, s, v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
    return f"{h:.6f},{s:.6f},{v:.6f}"


def pal(*colors):
    """Palette with the given colours checked (the rest white, unchecked)."""
    buttons = list(colors) + ["#FFFFFF"] * (8 - len(colors))
    p = [f"C_BUTTON_Palette{i + 1}={c}" for i, c in enumerate(buttons)]
    p += [f"C_CHECKBOX_Palette{i + 1}=1" for i in range(len(colors))]
    return ",".join(p)


WHITE = pal("#FFFFFF")


# ------------------------------------------------------------ layout

def motor(tag, c, f=0, rom=540, zero=0, home=None, rev=0, lo=None, hi=None, slew=0):
    a = dict(ChannelCoarse=c, ChannelFine=f, RangeOfMotion=f"{rom:.6f}", OrientZero=zero)
    if home is not None:
        a["OrientHome"] = home
    if lo is not None:
        a["MinLimit"], a["MaxLimit"] = lo, hi
    a.update(SlewLimit=f"{slew:.6f}", SpeedChannel=0, Reverse=rev, UpsideDown=0)
    return f"<{tag} {attrs(a)} />"


def wheel(ch, slots):
    a = dict(DmxColorType=1, DmxColorWheelChannel=ch, DmxColorWheelDelay=0)
    for i, (v, c) in enumerate(slots):
        a[f"DmxColorWheelColor{i}"] = c
        a[f"DmxColorWheelDMX{i}"] = v
    return a


WHEEL5 = [(0, "#ffffff"), (20, "#ff0000"), (40, "#00ff00"), (60, "#0000ff"), (80, "#ffff00")]


def sub(name, *chans):
    return f'<subModel name={quoteattr(name)} layout="horizontal" type="ranges" bufferstyle="Default" line0="{",".join(str(c) for c in chans)}" />'


class Layout:
    def __init__(self, controller="Moving Heads"):
        self.controller = controller
        self.models = []  # (name, display, attrs, kids, channels)
        self.groups = []
        self.next = 1
        self.starts = {}

    def add(self, name, display, a, chans, kids=(), start=None, x=0.0, y=0.0):
        base = dict(name=name, DisplayAs=display, StartSide="B", Dir="L", Antialias=1, PixelSize=2,
                    Transparency=0, LayoutGroup="Default", versionNumber=7,
                    WorldPosX=f"{x:.4f}", WorldPosY=f"{y:.4f}", WorldPosZ="0.0000")
        base.update(a)
        if start is None:
            base["StartChannel"] = str(self.next)
            self.starts[name] = self.next
            self.next += chans
        else:
            base["StartChannel"] = start
        self.models.append((name, display, base, list(kids)))

    def head(self, name, display, chans, a, kids=(), start=None, x=0.0, y=300.0, chained=None):
        a = dict(dict(parm1=chans, parm2=1, parm3=1, StringType="Single Color White",
                      ScaleX="1.0000", ScaleY="1.0000", ScaleZ="1.0000",
                      RotateX="0.00000000", RotateY="0.00000000", RotateZ="0.00000000"), **a)
        if chained is not None:
            start = f">{chained}:1" if chained else str(self.next)
            self.starts[name] = self.next
            self.next += chans
        self.add(name, display, a, chans, kids, start, x, y)

    def strip(self, name, refs, string_type="Single Color Red", x=0.0, y=0.0, start=None, node_names=True, subs=()):
        """Line model whose nodes are head channels: refs = [(head, channel), ...]."""
        a = dict(parm1=len(refs), parm2=1, parm3=1, Advanced=1, StringType=string_type,
                 X2="150.000000", Y2="0.000000", Z2="0.000000")
        for i, (h, c) in enumerate(refs):
            a[f"String{i + 1}"] = f"@{h}:{c}"
        if node_names:
            a["NodeNames"] = ",".join(h for h, _ in refs)
        self.add(name, "Single Line", a, 0, list(subs), start or f"@{refs[0][0]}:{refs[0][1]}", x, y)

    def group(self, name, members, layout="minimalGrid"):
        self.groups.append((name, members, layout))

    def write(self, d):
        d.mkdir(parents=True, exist_ok=True)
        out = ['<?xml version="1.0" encoding="UTF-8"?>', "<xrgb>", '  <models type="rgb_effects">']
        for name, display, a, kids in self.models:
            if kids:
                out.append(f"    <model {attrs(a)}>")
                out += [f"      {k}" for k in kids]
                out.append("    </model>")
            else:
                out.append(f"    <model {attrs(a)} />")
        out += ["  </models>", '  <modelGroups type="rgb_effects">']
        for name, members, layout in self.groups:
            out.append(f'    <modelGroup name={quoteattr(name)} DisplayAs="ModelGroup" DefaultCamera="2D" GridSize="400" '
                       f'layout={quoteattr(layout)} LayoutGroup="Default" models={quoteattr(",".join(members))} />')
        out += ["  </modelGroups>", "  <view_objects />", "  <layoutGroups />", "  <perspectives />", "  <settings />", "</xrgb>"]
        (d / "xlights_rgbeffects.xml").write_text("\n".join(out) + "\n", encoding="utf-8")
        total = max(self.next - 1, 512)
        (d / "xlights_networks.xml").write_text(f"""<?xml version="1.0" encoding="UTF-8"?>
<Networks computer="mh-import-tests">
  <Controller Id="1" Name={quoteattr(self.controller)} Description="" Type="Ethernet" Vendor="" Model="" Variant="" AutoSize="0" ActiveState="Active" AutoLayout="0" AutoUpload="0" SuppressDuplicates="0" Monitor="0" IP="127.0.0.1" Protocol="DDP" Priority="100" Version="1">
    <network ChannelsPerPacket="1440" KeepChannelNumbers="1" ComPort="127.0.0.1" BaudRate="1" NetworkType="DDP" MaxChannels="{total}" Enabled="Yes" />
  </Controller>
</Networks>
""", encoding="utf-8")


# ------------------------------------------------------------ sequence

class Sequence:
    """Rows in display order. A row is a model or group name, 'Model/Sub' for a
    submodel layer, 'Model#S' for a strand layer or 'Model#S.N' for a node."""

    def __init__(self, frame_ms=25, duration_ms=24000):
        self.frame_ms, self.duration = frame_ms, duration_ms
        self.rows = []
        self.fx = {}  # key -> list of (layer, effect, settings, start, end, palette)
        self.timing = {}

    def row(self, *names):
        for n in names:
            if n not in self.rows:
                self.rows.append(n)

    def add(self, target, effect, settings, start, end, layer=0, palette=WHITE):
        top = target.split("/")[0].split("#")[0]
        self.row(top)
        start = int(round(start / self.frame_ms)) * self.frame_ms
        end = int(round(end / self.frame_ms)) * self.frame_ms
        if end > start:
            self.fx.setdefault(target, []).append((layer, effect, settings, start, end, palette))

    def add_timing(self, name, marks):
        self.timing[name] = [(lbl, int(round(a / self.frame_ms)) * self.frame_ms, int(round(b / self.frame_ms)) * self.frame_ms) for lbl, a, b in marks]

    def write(self, path):
        db, dbi, pals = [], {}, [WHITE]

        def ref(settings):
            key = ",".join(f"{k}={str(v).replace(',', '&comma;')}" for k, v in sorted(settings.items()))
            if key not in dbi:
                dbi[key] = len(db)
                db.append(key)
            return dbi[key]

        def pref(p):
            if p not in pals:
                pals.append(p)
            return pals.index(p)

        def effects(items, indent):
            out = []
            for _, effect, settings, a, b, p in sorted(items, key=lambda i: i[3]):
                out.append(f'{indent}<Effect ref="{ref(settings)}" name={quoteattr(effect)} startTime="{a}" endTime="{b}" palette="{pref(p)}" />')
            return out

        body = []
        for t, marks in self.timing.items():
            body.append(f'    <Element type="timing" name={quoteattr(t)}>')
            body.append("      <EffectLayer>")
            body += [f'        <Effect label={quoteattr(l)} startTime="{a}" endTime="{b}" />' for l, a, b in marks]
            body.append("      </EffectLayer>")
            body.append("    </Element>")
        for r in self.rows:
            body.append(f'    <Element type="model" name={quoteattr(r)}>')
            own = self.fx.get(r, [])
            for layer in range(max([i[0] for i in own], default=0) + 1):
                body.append("      <EffectLayer>")
                body += effects([i for i in own if i[0] == layer], "        ")
                body.append("      </EffectLayer>")
            for k in sorted(k for k in self.fx if k.startswith(r + "/")):
                body.append(f'      <SubModelEffectLayer name={quoteattr(k.split("/", 1)[1])}>')
                body += effects(self.fx[k], "        ")
                body.append("      </SubModelEffectLayer>")
            strands = sorted({int(k.split("#")[1].split(".")[0]) for k in self.fx if k.startswith(r + "#")})
            for s in strands:
                body.append(f'      <Strand index="{s}">')
                body += effects(self.fx.get(f"{r}#{s}", []), "        ")
                nodes = sorted(int(k.split(".")[1]) for k in self.fx if k.startswith(f"{r}#{s}."))
                for n in nodes:
                    body.append(f'        <Node index="{n}">')
                    body += effects(self.fx[f"{r}#{s}.{n}"], "          ")
                    body.append("        </Node>")
                body.append("      </Strand>")
            body.append("    </Element>")

        out = ['<?xml version="1.0" encoding="UTF-8"?>',
               '<xsequence BaseChannel="0" ChanCtrlBasic="0" ChanCtrlColor="0" FixedPointTiming="1" ModelBlending="true">',
               "  <head>", "    <version>2026.1</version>", "    <author>mh-import-tests</author>",
               f"    <sequenceTiming>{self.frame_ms} ms</sequenceTiming>", "    <sequenceType>Animation</sequenceType>",
               "    <mediaFile></mediaFile>", f"    <sequenceDuration>{self.duration / 1000:.3f}</sequenceDuration>", "  </head>",
               "  <ColorPalettes>"]
        effects_xml = body  # build db/palettes first
        out += [f"    <ColorPalette>{escape(p)}</ColorPalette>" for p in pals]
        out += ["  </ColorPalettes>", "  <EffectDB>"]
        out += [f"    <Effect>{escape(s)}</Effect>" for s in db]
        out += ["  </EffectDB>", "  <DisplayElements>"]
        out += [f'    <Element collapsed="false" type="timing" name={quoteattr(t)} visible="true" active="false" />' for t in self.timing]
        out += [f'    <Element collapsed="false" type="model" name={quoteattr(r)} visible="true" />' for r in self.rows]
        out += ["  </DisplayElements>", "  <ElementEffects>"] + effects_xml + ["  </ElementEffects>", "  <lastView>0</lastView>", "</xsequence>"]
        path.write_text("\n".join(out) + "\n", encoding="utf-8")


# ------------------------------------------------------------ choreography helpers

SEG = 4000  # ms per movement segment


def segments(n):
    return [(i * SEG, (i + 1) * SEG) for i in range(n)]


def pulses(seq, targets, start, end, step, effect="On", settings=None, layer=0, palette=WHITE, width=None):
    """Chase: one pulse per target in turn."""
    t, i = start, 0
    width = width or step
    while t < end:
        seq.add(targets[i % len(targets)], effect, settings or on(end=0), t, min(end, t + width), layer, palette)
        t += step
        i += 1


def beat_marks(end, step=500, label=""):
    return [(label, t, t + step // 2) for t in range(0, end, step)]


# ------------------------------------------------------------ cases

CASES = {}


def case(name, vendor, pattern, guards, frame_ms=25, known=None, target="qa8", also_on=()):
    """also_on: more targets the same source is imported onto; each runs as '<name>--<target>'."""
    def deco(fn):
        CASES[name] = dict(fn=fn, vendor=vendor, pattern=pattern, guards=guards, frame_ms=frame_ms, known=known or [],
                           target=target, also_on=also_on)
        return fn
    return deco


def legacy3d_heads(L, n, prefix="MH", display="DmxMovingHead3D", style="Moving Head Top", subs=True):
    """Pre-motor attribute format (DmxPanChannel/DmxPanDegOfRot...), R=G=B=W=dimmer ch1."""
    names = []
    for i in range(n):
        nm = f"{prefix}{i + 1}"
        a = dict(DmxStyle=style, DmxPanChannel=9, DmxPanDegOfRot=540, DmxPanOrient=90, DmxPanSlewLimit="120.0000",
                 DmxTiltChannel=11, DmxTiltDegOfRot=220, DmxTiltOrient=341, DmxTiltSlewLimit="120.0000",
                 DmxRedChannel=1, DmxGreenChannel=1, DmxBlueChannel=1, DmxWhiteChannel=1,
                 DmxShutterChannel=2, DmxShutterOpen=0,
                 NodeNames="Dimmer,Strobe,Color Wheel,Gobo Wheel,Frost,Prism,Prism Rotate,Focus,Pan,Pan Fine,Tilt,Tilt Fine,PT Speed,Control")
        kids = [sub("MH Intensity", 1), sub("MH Color Wheel", 3), sub("MH Gobo Wheel", 4), sub("MH Pan", 9), sub("MH Tilt", 11)] if subs else []
        L.head(nm, display, 14, a, kids, x=60.0 * i)
        names.append(nm)
    return names


def ppd_layout(L, heads):
    L.group("ALL MH", heads)
    L.group("MH Intensity", [f"{h}/MH Intensity" for h in heads], "Single Line")
    L.group("MH Pan", [f"{h}/MH Pan" for h in heads])
    L.group("MH Tilt", [f"{h}/MH Tilt" for h in heads])


def ppd_base(S, heads, end):
    for h in heads:
        S.add(h, "DMX", dmx(c3=0, c13=0), 0, end, layer=1)


@case("ppd-dmx-pan-tilt", "PPD", "DmxMovingHead3D in the old attribute format (DmxPanChannel...), 14 ch, pan 9 / tilt 11, "
      "R=G=B=W=ch1 dimmer, shutter ch2 open at 0; pan/tilt by DMX effects on the heads, intensity by On chases on an "
      "'MH Intensity' submodel per head; base DMX layer under the moves",
      "DMX pan/tilt conversion, legacy head format, intensity submodel copy", frame_ms=50)
def c_ppd_dmx(S):
    L = Layout()
    H = legacy3d_heads(L, 6)
    ppd_layout(L, H)
    ppd_base(S, H, S.duration)
    for i, h in enumerate(H):
        k = i - 2.5
        moves = [dmx(c9=110 + 8 * k, c11=70),
                 dmx(c9=ramp(60, 200), c11=90),
                 dmx(c9=wave(90, 170, 2, phase=i / 6), c11=ramp(40, 150)),
                 dmx(c9=128, c11=128),
                 dmx(c9=128 + 14 * k, c11=wave(60, 140, 1.5)),
                 dmx(c9=wave(80, 180, 4), c11=wave(80, 140, 4, phase=0.25))]
        for (a, b), m in zip(segments(6), moves):
            S.add(h, "DMX", m, a, b)
    subs = [f"{h}/MH Intensity" for h in H]
    pulses(S, subs, 0, 8000, 250, settings=on(end=0))
    for h in subs:
        S.add(h, "On", on(), 8000, 16000)
        S.add(h, "On", on(start=100, end=0), 16000, 20000)
    pulses(S, subs, 20000, 24000, 125, settings=on())
    return L


@case("ppd-wide-moves", "PPD", "same heads as ppd-dmx-pan-tilt; full-range pan sweeps (past +-180), tilt over the top, "
      "stepped (square) tilt and pan jumps across the wrap; intensity from one On on the submodel group",
      "pan wrap, over-the-top tilt flip, Reduce() keeping both sides of jumps, uniform group effect follows head mapping",
      frame_ms=50)
def c_ppd_wide(S):
    L = Layout()
    H = legacy3d_heads(L, 6)
    ppd_layout(L, H)
    ppd_base(S, H, S.duration)
    for i, h in enumerate(H):
        moves = [dmx(c9=ramp(0, 255), c11=110),
                 dmx(c9=ramp(255, 20), c11=ramp(60, 250)),
                 dmx(c9=128, c11=square(50, 200, 4)),
                 dmx(c9=square(30, 225, 3), c11=100),
                 dmx(c9=wave(10, 245, 1, phase=i / 12), c11=wave(150, 250, 2)),
                 dmx(c9=200 if i % 2 else 55, c11=230)]
        for (a, b), m in zip(segments(6), moves):
            S.add(h, "DMX", m, a, b)
    S.add("MH Intensity", "On", on(), 0, S.duration)
    return L


@case("ppd-intensity-effects", "PPD", "same heads; Twinkle, Color Wash, shimmering On and a timing-track VU Meter on "
      "the per-head 'MH Intensity' submodels, plus Twinkle/On on the submodel group row",
      "non-uniform intensity effects on one-node submodels; timing track copied for VU Meter",
      frame_ms=50, known=["Twinkle on a one-node intensity submodel cannot light RGB targets the same way (random draw / one-pixel buffer)"])
def c_ppd_intensity(S):
    L = Layout()
    H = legacy3d_heads(L, 6)
    ppd_layout(L, H)
    ppd_base(S, H, S.duration)
    S.add_timing("Hits", [(str(i), t, t + 250) for i, t in enumerate(range(16000, 20000, 500))])
    for i, h in enumerate(H):
        S.add(h, "DMX", dmx(c9=wave(90, 170, 2, phase=i / 6), c11=wave(80, 130, 3)), 0, S.duration)
        s = f"{h}/MH Intensity"
        S.add(s, "Twinkle", {"E_SLIDER_Twinkle_Count": "50", "E_SLIDER_Twinkle_Steps": "20", "E_CHOICE_Twinkle_Style": "New Render Method"}, 0, 4000)
        S.add(s, "Color Wash", {"E_TEXTCTRL_ColorWash_Cycles": "2.0"}, 4000, 8000, palette=pal("#000000", "#FFFFFF"))
        S.add(s, "On", on(shimmer=True), 8000, 12000)
        S.add(s, "On", on(start=20, end=100), 12000, 16000)
        S.add(s, "VU Meter", {"E_CHOICE_VUMeter_Type": "Timing Event Jump", "E_CHOICE_VUMeter_TimingTrack": "Hits", "E_SLIDER_VUMeter_Bars": "6"}, 16000, 20000)
    S.add("MH Intensity", "Twinkle", {"E_SLIDER_Twinkle_Count": "30", "E_SLIDER_Twinkle_Steps": "30"}, 20000, 22000)
    S.add("MH Intensity", "On", on(shimmer=True), 22000, 24000)
    return L


@case("ppd-group-dmx", "PPD", "same heads; DMX effect on the whole-head group (Per Model), SingleStrand chase and "
      "Shimmer on the intensity submodel group laid out as a single line",
      "group DMX rendered per member head; per-pixel group effects placed on the user's group", frame_ms=50,
      known=["SingleStrand chase copied to a line of a different length changes the chase timing"])
def c_ppd_group(S):
    L = Layout()
    H = legacy3d_heads(L, 6)
    ppd_layout(L, H)
    S.row(*H, "ALL MH", "MH Intensity")
    ppd_base(S, H, S.duration)
    S.add("ALL MH", "DMX", dict(dmx(c9=ramp(70, 190), c11=wave(60, 150, 2)), B_CHOICE_BufferStyle="Per Model Default"), 0, 8000)
    S.add("ALL MH", "DMX", dict(dmx(c9=128, c11=ramp(150, 60)), B_CHOICE_BufferStyle="Per Model Default"), 16000, 24000)
    for i, h in enumerate(H):
        S.add(h, "DMX", dmx(c9=100 + 12 * i, c11=wave(70, 140, 2, phase=i / 6)), 8000, 16000)
    S.add("MH Intensity", "SingleStrand", {"E_NOTEBOOK_SSEFFECT_TYPE": "Chase", "E_CHOICE_Chase_Type1": "Left-Right",
                                           "E_SLIDER_Number_Chases": "1", "E_SLIDER_Color_Mix1": "2", "E_TEXTCTRL_Chase_Rotations": "4"}, 0, 8000)
    S.add("MH Intensity", "Shimmer", {"E_SLIDER_Shimmer_Duty_Factor": "50", "E_TEXTCTRL_Shimmer_Cycles": "8"}, 8000, 12000)
    S.add("MH Intensity", "On", on(), 12000, 24000)
    S.add("MH Intensity", "SingleStrand", {"E_NOTEBOOK_SSEFFECT_TYPE": "Chase", "E_CHOICE_Chase_Type1": "Bounce from Left",
                                           "E_SLIDER_Number_Chases": "1", "E_SLIDER_Color_Mix1": "1"}, 18000, 22000, layer=1)
    return L


def adv_mixed_heads(L, n, controller_start=True):
    """Adv heads, 14 ch: pan 9 (ROM 540, zero 270), tilt 11 (ROM 220, zero 19), shutter 2 open at 0.
    Head 1 is a colour-wheel head with fine channels and its own dimmer (wheel on ch 4 while its
    'MH Color Wheel' submodel says 3); the rest are R=G=B=W=ch1."""
    names = []
    start = 1
    for i in range(n):
        nm = f"MH{i + 1}"
        a = dict(DmxRedChannel=1, DmxGreenChannel=1, DmxBlueChannel=1, DmxWhiteChannel=1, DmxShutterChannel=2,
                 DmxShutterOpen=0, DmxTiltSlewLimit="120.0000")
        f9, f11 = (10, 12) if i == 0 else (0, 0)
        if i == 0:
            a.update(wheel(4, [(0, "#ffffff"), (10, "#ff0000"), (20, "#ff8000"), (30, "#00ff00"), (40, "#0000ff")]),
                     MhDimmerChannel=1, DmxDimmerChannel=0)
        kids = [motor("PanMotor", 9, f9, 540, 270), motor("TiltMotor", 11, f11, 220, 19),
                sub("MH Intensity", 1), sub("MH Color Wheel", 3), sub("MH Pan", 9), sub("MH Tilt", 11)]
        L.head(nm, "DmxMovingHeadAdv", 14, a, kids, start=f"!{L.controller}:{start}", x=60.0 * i)
        start += 14
        names.append(nm)
    L.next = start
    return names


@case("adv-wheel-mix", "xLights vendor (Billy Idol / ZZ Top / Flowers family)",
      "Adv heads on '!Controller:n' start channels; head 1 colour wheel + fine pan/tilt + own dimmer, heads 2-6 "
      "R=G=B=W=ch1; DMX moves incl. a square-wave tilt; intensity by shimmering On on submodels and on the group",
      "wheel source onto RGB target (resting colour), fine channels, stepped tilt", frame_ms=25)
def c_adv_wheel(S):
    L = Layout("Moving Heads Programming")
    H = adv_mixed_heads(L, 6)
    L.group("ALL MH", H)
    L.group("MH Intensity", [f"{h}/MH Intensity" for h in H], "Single Line")
    for h in H:
        S.add(h, "DMX", dmx(c3=0, c4=0), 0, S.duration, layer=1)
    for i, h in enumerate(H):
        moves = [dmx(c9=120 + 6 * i, c11=80),
                 dmx(c9=ramp(80, 180), c11=square(60, 160, 6)),
                 dmx(c9=wave(100, 160, 3), c11=wave(60, 120, 3, phase=0.25)),
                 dmx(c4=20 if i == 0 else 0, c9=140, c11=100),
                 dmx(c9=ramp(180, 80), c11=ramp(140, 60)),
                 dmx(c4=40 if i == 0 else 0, c9=square(100, 160, 4), c11=90)]
        for (a, b), m in zip(segments(6), moves):
            S.add(h, "DMX", m, a, b)
        S.add(f"{h}/MH Intensity", "On", on(shimmer=i % 2 == 1), 0, 12000)
        S.add(f"{h}/MH Intensity", "On", on(end=0), 16000, 20000)
        if i in (2, 3):
            S.add(h, "On", on(), 21000, 22000, layer=2)
    S.add("MH Intensity", "On", on(shimmer=True), 12000, 16000)
    S.add("MH Intensity", "On", on(), 20000, 24000)
    return L


def jav_heads(L, n):
    names = []
    for i in range(n):
        nm = f"MH{i + 1}"
        a = dict(DmxRedChannel=9, DmxGreenChannel=6, DmxBlueChannel=7, MhDimmerChannel=8, DmxShutterChannel=7,
                 DmxShutterOnValue=125, DmxFixture=f"MH{i + 1}",
                 NodeNames="Pan,Tilt,Pan Fine,Tilt Fine,Speed,Frost,Shutter,Dimmer,Color Wheel,Color Step,Gobo,Gobo Jitter,Focus,Prism 1,Prism 2,Lamp")
        a.update(wheel(9, [(0, "#ffffff"), (8, "#ff0000"), (16, "#ff8000"), (24, "#ffff00"), (32, "#00ff00"), (40, "#0000ff")]))
        kids = [motor("PanMotor", 1, 3, 540, 0, home=270, rev=1), motor("TiltMotor", 2, 4, 270, 45, home=135)]
        L.head(nm, "DmxMovingHeadAdv", 16, a, kids, start=f"!{L.controller}:{L.next}", x=60.0 * i)
        L.starts[nm] = L.next
        L.next += 16
        names.append(nm)
    return names


@case("jav-mh-effects-and-strips", "Jav", "8 Adv wheel heads driven by Moving Head effects (per head and on a group), "
      "plus line models whose nodes are one channel of each head (Dimmers/Shutters/Pan/Tilt/Color) carrying node, "
      "strand and whole-line effects; the line models sit below the heads",
      "line-model ('@MH1:8') parsing, node effects onto target nodes or converted per head, row order on shared channels",
      frame_ms=25, also_on=("qa8-heads-only",))
def c_jav(S):
    L = Layout("Falcon 1")
    H = jav_heads(L, 8)
    for j, (nm, ch) in enumerate([("MH Dimmers", 8), ("MH Shutters", 7), ("MH Pan", 1), ("MH Tilt", 2), ("MH Color", 9)]):
        L.strip(nm, [(h, ch) for h in H], y=-60.0 * j)
    L.group("MH GRP", H)
    S.row("MH GRP", *H, "MH Dimmers", "MH Shutters", "MH Pan", "MH Tilt", "MH Color")
    fx = list(range(1, 9))
    red, blue = hsv(255, 0, 0), hsv(0, 0, 255)
    S.add("MH GRP", "Moving Head", mh(fx, buffer="Per Model Default", Pan="0.0", Tilt="20.0", PanOffset="15.0", Groupings="1", Color=red), 0, 4000)
    S.add("MH GRP", "Moving Head", mh(fx, buffer="Per Model Default", Pattern="Circle", PatternWidth="60", PatternHeight="30", Cycles="2", Color=blue), 16000, 20000)
    for i, h in enumerate(H):
        f = [i + 1]
        S.add(h, "Moving Head", mh(f, Pan_VC=ramp(-60, 60), Tilt="30.0", Color=red, Dimmer="0.0,1.0,1.0,1.0"), 4000, 8000)
        S.add(h, "Moving Head", mh(f, Pan=f"{-40 + 10 * i:.1f}", Tilt_VC=ramp(10, 70), Wheel=hsv(0, 255, 0)), 8000, 12000)
        S.add(h, "Moving Head", mh(f, Pan="0.0", Tilt="45.0", Color=hsv(255, 255, 255), Dimmer="0.0,0.0,0.5,1.0,1.0,0.0"), 12000, 16000)
        S.add(h, "Moving Head", mh(f, Pan_VC=wave(-90, 90, 1, phase=i / 8), Tilt="60.0", Color=red), 20000, 24000)
    # dimmer line: node chase, whole-line On, strand Shockwave
    for n in range(8):
        for t in range(0, 8000, 2000):
            S.add(f"MH Dimmers#0.{n}", "On", on(end=0), t + 250 * n, t + 250 * n + 500)
    S.add("MH Dimmers", "On", on(shimmer=True), 8000, 12000)
    S.add("MH Dimmers#0", "Shockwave", {"E_SLIDER_Shockwave_Cycles": "2", "E_SLIDER_Shockwave_Start_Radius": "1",
                                       "E_SLIDER_Shockwave_End_Radius": "10"}, 12000, 16000)
    S.add("MH Dimmers#0", "On", on(), 16000, 24000)
    S.add("MH Dimmers#0.2", "Bars", {"E_CHOICE_Bars_Direction": "Up", "E_SLIDER_Bars_BarCount": "1"}, 8000, 12000, palette=pal("#FFFFFF", "#000000"))
    S.add("MH Shutters", "On", on(), 0, 20000)
    S.add("MH Shutters", "SingleStrand", {"E_NOTEBOOK_SSEFFECT_TYPE": "Chase", "E_CHOICE_Chase_Type1": "Bounce from Left",
                                          "E_SLIDER_Number_Chases": "2", "E_SLIDER_Color_Mix1": "1"}, 20000, 24000)
    return L


def bfl_heads(L, n, legacy=False):
    names = []
    for i in range(n):
        nm = f"MH-{i + 1}"
        if legacy:
            a = dict(DmxStyle="Moving Head 3D", DmxPanChannel=10, DmxPanDegOfRot=540, DmxPanOrient=180,
                     DmxTiltChannel=12, DmxTiltDegOfRot=250, DmxTiltOrient=38,
                     DmxRedChannel=3, DmxGreenChannel=3, DmxBlueChannel=3, DmxWhiteChannel=0, DmxShutterChannel=3)
            L.head(nm, "DmxMovingHead3D", 16, a, x=60.0 * i)
        else:
            a = dict(DmxRedChannel=3, DmxGreenChannel=3, DmxBlueChannel=3, DmxWhiteChannel=0, DmxShutterChannel=3,
                     DmxTiltSlewLimit="150.0000")
            kids = [motor("PanMotor", 10, 0, 540, 180, home=270), motor("TiltMotor", 12, 0, 250, 38, home=128)]
            L.head(nm, "DmxMovingHeadAdv", 16, a, kids, x=60.0 * i)
        names.append(nm)
    return names


def bfl_strips(L, H):
    for j, (nm, ch) in enumerate([("MH Color", 1), ("MH Shutters", 2), ("MH Dimmers", 3), ("MH Pan", 10), ("MH Tilt", 12)]):
        L.strip(nm, [(h, ch) for h in H], y=-60.0 * j)


def bfl_effects(S):
    S.row("MH Shutters", "MH Dimmers", "MH Pan", "MH Tilt")
    S.add("MH Shutters", "On", on(), 0, S.duration)
    # pan fan from per-node On levels, then strand DMX with curves
    for n in range(8):
        S.add(f"MH Pan#0.{n}", "On", on(start=30 + 6 * n, end=30 + 6 * n), 0, 6000)
        S.add(f"MH Tilt#0.{n}", "On", on(start=35, end=35), 0, 6000)
    S.add("MH Pan#0", "DMX", dmx(**{f"c{n + 1}": wave(70, 180, 2, phase=n / 16) for n in range(8)}), 6000, 14000)
    S.add("MH Tilt#0", "DMX", dmx(**{f"c{n + 1}": ramp(40, 160) for n in range(8)}), 6000, 14000)
    S.add("MH Pan#0", "DMX", dmx(**{f"c{n + 1}": 128 for n in range(8)}), 14000, 24000)
    for n in (0, 7):
        S.add(f"MH Pan#0.{n}", "DMX", dmx(c1=ramp(100, 200) if n else ramp(150, 60)), 20000, 24000)
        S.add(f"MH Tilt#0.{n}", "DMX", dmx(c1=70), 20000, 24000)
    S.add("MH Tilt#0", "DMX", dmx(**{f"c{n + 1}": (60 if n < 4 else 120) + 10 * (n % 4) for n in range(8)}), 14000, 18000)
    S.add("MH Tilt#0", "DMX", dmx(**{f"c{n + 1}": square(40, 140, 3) for n in range(8)}), 18000, 24000)
    # dimmers: node chases, whole strand
    for n in range(8):
        for t in range(0, 12000, 3000):
            S.add(f"MH Dimmers#0.{(n if t % 6000 == 0 else 7 - n)}", "On", on(end=0), t + 300 * n, t + 300 * n + 700)
    S.add("MH Dimmers#0", "On", on(start=100, end=40), 12000, 18000)
    S.add("MH Dimmers", "On", on(), 18000, 24000)


@case("bfl-strip-only", "BFL", "8 Adv heads with R=G=B=Shutter on one channel, every channel driven only through line "
      "models: a pan fan from per-node On levels, strand DMX curves on pan/tilt, node dimmer chases",
      "moves and dimmer rebuilt from line models alone, position conversion between different motors", frame_ms=25, also_on=("qa8-heads-only",))
def c_bfl(S):
    L = Layout()
    bfl_strips(L, bfl_heads(L, 8))
    bfl_effects(S)
    return L


@case("bfl-strip-only-legacy3d", "BFL (2023 layouts)", "as bfl-strip-only but the heads are DmxMovingHead3D in the old "
      "attribute format", "legacy head format behind line models", frame_ms=25)
def c_bfl_legacy(S):
    L = Layout()
    bfl_strips(L, bfl_heads(L, 8, legacy=True))
    bfl_effects(S)
    return L


@case("mls-strip-bars", "MLS", "8 old DmxMovingHead ('Moving Head 3D' style, legacy attributes), heads chained "
      "'>prev:1', Single Color Custom line models; Bars on the dimmer line, Off/On on its strand, whole-line DMX on "
      "pan/tilt, 10 ms frames", "shutter opened when the source has no separate shutter, chained start channels, 10 ms timing",
      frame_ms=10)
def c_mls(S):
    L = Layout()
    H = []
    prev = ""
    for i in range(8):
        nm = f"MH{i + 1}"
        a = dict(DmxStyle="Moving Head 3D", DmxPanChannel=10, DmxPanOrient=0, DmxPanSlewLimit="150.0000",
                 DmxTiltChannel=12, DmxTiltOrient=322, DmxTiltDegOfRot=250, DmxTiltSlewLimit="150.0000",
                 DmxRedChannel=3, DmxGreenChannel=3, DmxBlueChannel=3, DmxShutterChannel=2)
        L.head(nm, "DmxMovingHead", 16, a, x=60.0 * i, chained=prev)
        prev = nm
        H.append(nm)
    for j, (nm, ch) in enumerate([("MH Dimmers", 3), ("MH Tilt", 12), ("MH Pan", 10), ("MH Shutters", 2)]):
        L.strip(nm, [(h, ch) for h in H], string_type="Single Color Custom", y=-60.0 * j)
    S.duration = 16000
    S.row("MH Dimmers", "MH Pan", "MH Shutters", "MH Tilt")
    S.add("MH Shutters", "On", on(), 0, 16000)
    S.add("MH Dimmers", "Bars", {"E_CHOICE_Bars_Direction": "Left", "E_SLIDER_Bars_BarCount": "2", "E_TEXTCTRL_Bars_Cycles": "2.0"}, 0, 4000, palette=pal("#FFFFFF", "#000000"))
    S.add("MH Dimmers", "Bars", {"E_CHOICE_Bars_Direction": "expand", "E_SLIDER_Bars_BarCount": "1", "E_CHECKBOX_Bars_Gradient": "1"}, 4000, 8000, layer=1)
    S.add("MH Dimmers", "Color Wash", {"E_TEXTCTRL_ColorWash_Cycles": "1.0"}, 10000, 12000, layer=1, palette=pal("#FFFFFF", "#202020"))
    S.add("MH Dimmers#0", "On", on(), 8000, 12000)
    S.add("MH Dimmers#0", "Off", {}, 12000, 13000)
    S.add("MH Dimmers#0", "On", on(end=0), 13000, 16000)
    S.add("MH Pan", "DMX", dmx(**{f"c{n + 1}": 100 + 8 * n for n in range(8)}), 0, 6000)
    S.add("MH Pan", "DMX", dmx(**{f"c{n + 1}": wave(80, 170, 2, phase=n / 8) for n in range(8)}), 6000, 16000)
    S.add("MH Tilt", "DMX", dmx(**{f"c{n + 1}": 90 for n in range(8)}), 0, 8000)
    S.add("MH Tilt", "DMX", dmx(**{f"c{n + 1}": ramp(60, 150) for n in range(8)}), 8000, 16000)
    S.add("MH Tilt", "DMX", dmx(**{f"c{n + 1}": 40 for n in range(8)}), 14000, 15000, layer=1)
    return L


@case("pps-old-mover", "PPS", "8 old DmxMovingHead 'Mover' heads, 16 ch, reversed pan 10 / tilt 12 motors (tilt zero 140, "
      "ROM 270) followed by a second default motor pair on ch1, dimmer = the White channel, chained start channels; "
      "two overlapping dimmer line models (all 8 and middle 4), pan/tilt/shutter lines",
      "first motor pair wins, dimmer that is a colour channel (resting colour), overlapping line models",
      frame_ms=25, known=["old DmxMovingHead type: tilt beyond the target's limits clamps (no over-the-top flip)"])
def c_pps(S):
    L = Layout()
    H = []
    prev = ""
    for i in range(8):
        nm = f"Mover{i + 1}"
        a = dict(DmxStyle="Moving Head 3D", DmxRedChannel=1, DmxGreenChannel=1, DmxBlueChannel=1, DmxWhiteChannel=3,
                 DmxShutterChannel=2, DmxShutterOpen=0, MhDimmerChannel=3, DmxTiltSlewLimit="130.0000",
                 NodeNames="Color,Strobe,Dimmer,Gobo,Prism,Prism Rotate,NA,Frost,Focus,Pan,Pan Fine,Tilt,Tilt Fine,Speed,Reset,Lamp")
        kids = [motor("PanMotor", 10, 0, 540, 90, rev=1), motor("TiltMotor", 12, 0, 270, 140, rev=1),
                motor("PanMotor", 1, 0, 540, 0), motor("TiltMotor", 1, 0, 180, 0)]
        L.head(nm, "DmxMovingHead", 16, a, kids, x=60.0 * i, chained=prev)
        prev = nm
        H.append(nm)
    L.strip("MH-Dimmers 8", [(h, 3) for h in H], "Single Color Intensity", start=f">{H[3]}:1")
    L.strip("MH-Pan", [(h, 10) for h in H], "Single Color Intensity", start=">MH-Dimmers 8:1", y=-60)
    L.strip("MH-Shutters", [(h, 2) for h in H], "Single Color Intensity", start=">MH-Pan:1", y=-120)
    L.strip("MH-Tilt", [(h, 12) for h in H], "Single Color Intensity", start=">MH-Shutters:1", y=-180)
    L.strip("MH-Dimmers 4", [(h, 3) for h in H[2:6]], "Single Color Intensity", y=-240)
    L.group("Movers", H)
    S.row(*H, "MH-Shutters", "MH-Dimmers 8", "MH-Dimmers 4")
    for i, h in enumerate(H):
        S.add(h, "DMX", dmx(c1=0, c13=0), 0, S.duration, layer=1)
        moves = [dmx(c10=120 + 5 * i, c12=150), dmx(c10=ramp(90, 170), c12=ramp(170, 120)),
                 dmx(c10=wave(100, 160, 2, phase=i / 8), c12=140), dmx(c10=128, c12=wave(110, 170, 2)),
                 dmx(c10=ramp(160, 100), c12=130), dmx(c10=128 + (8 if i % 2 else -8) * 3, c12=180)]
        for (a, b), m in zip(segments(6), moves):
            S.add(h, "DMX", m, a, b)
    S.add("MH-Shutters", "On", on(), 0, S.duration)
    for n in range(8):
        for t in range(0, 16000, 4000):
            S.add(f"MH-Dimmers 8#0.{n}", "On", on(end=0), t + 400 * n, t + 400 * n + 800)
    S.add("MH-Dimmers 8#0", "SingleStrand", {"E_NOTEBOOK_SSEFFECT_TYPE": "Chase", "E_CHOICE_Chase_Type1": "From Middle",
                                             "E_SLIDER_Number_Chases": "1", "E_SLIDER_Color_Mix1": "3"}, 16000, 20000)
    S.add("MH-Dimmers 4", "On", on(), 20000, 22000)
    S.add("MH-Dimmers 8#0", "Color Wash", {"E_TEXTCTRL_ColorWash_Cycles": "2.0"}, 22000, 24000, palette=pal("#FFFFFF", "#000000"))
    for n in (1, 6):
        S.add(f"MH-Dimmers 8#0.{n}", "Color Wash", {"E_TEXTCTRL_ColorWash_Cycles": "3.0"}, 12000, 16000, palette=pal("#000000", "#FFFFFF"))
    S.row("Movers")
    S.add("Movers", "Color Wash", dict(B_CHOICE_BufferStyle="Per Model Default"), 20000, 22000, layer=0, palette=pal("#FFFFFF"))
    return L


@case("hhl-shutter-only-two-families", "HHL", "two head families on the same channels: 8 'DMX Head' (old DmxMovingHead, "
      "legacy pan 2 / tilt 1, shutter 7, no dimmer or colour) and 8 'DmxMovingHeadAdv' (motors, RGB 5-7 marked as a "
      "wheel with no wheel channel); identical DMX effects on both; a 'DMX Timing' track",
      "shutter-only heads (shutter becomes dimmer + white), duplicate head families picked by name/count", frame_ms=25)
def c_hhl(S):
    L = Layout()
    A, B = [], []
    prev = ""
    for i in range(8):
        nm = f"DMX Head {i + 1}"
        a = dict(DmxStyle="Moving Head 3D", DmxPanChannel=2, DmxPanOrient=90, DmxTiltChannel=1, DmxTiltDegOfRot=180,
                 DmxShutterChannel=7)
        L.head(nm, "DmxMovingHead", 16, a, x=60.0 * i, chained=prev)
        prev = nm
        A.append(nm)
    for i in range(8):
        nm = f"DmxMovingHeadAdv{i + 1}"
        a = dict(DmxRedChannel=5, DmxGreenChannel=6, DmxBlueChannel=7, DmxColorType=1, DmxShutterChannel=7)
        kids = [motor("PanMotor", 2, 0, 540, 270, home=0), motor("TiltMotor", 1, 0, 180, 0, home=0, lo=-180, hi=180)]
        L.head(nm, "DmxMovingHeadAdv", 16, a, kids, start=str(L.starts[A[i]]), x=60.0 * i, y=400.0)
    B = [f"DmxMovingHeadAdv{i + 1}" for i in range(8)]
    S.add_timing("DMX Timing", beat_marks(S.duration, 1000))
    for fam in (A, B):
        for i, h in enumerate(fam):
            moves = [dmx(c2=60 + 10 * i, c1=40, c7=255), dmx(c2=ramp(40, 120), c1=ramp(30, 90), c7=255),
                     dmx(c2=wave(50, 110, 2, phase=i / 8), c1=60, c7=square(0, 255, 8)),
                     dmx(c2=85, c1=wave(20, 100, 2), c7=255), dmx(c2=ramp(120, 40), c1=70, c7=0),
                     dmx(c2=85 + (i - 3.5) * 6, c1=50, c7=255)]
            for (a, b), m in zip(segments(6), moves):
                S.add(h, "DMX", m, a, b)
    return L


def vls_heads(L, n, names, dimmer, shutter, chans, wheel_ch, tilt_lims=None):
    out = []
    for i in range(n):
        nm = names(i)
        a = dict(DmxRedChannel=5, DmxGreenChannel=6, DmxBlueChannel=7, DmxDimmerChannel=dimmer, MhDimmerChannel=dimmer,
                 DmxShutterChannel=shutter, DmxTiltSlewLimit="80.0000", DmxFixture=f"MH{i + 1}")
        a.update(wheel(wheel_ch, WHEEL5))
        lo, hi = tilt_lims or (None, None)
        if chans == 20:
            kids = [motor("PanMotor", 1, 2, 540, 0, home=266, rev=1), motor("TiltMotor", 3, 4, 270, 46, home=132)]
        else:
            kids = [motor("PanMotor", 1, 3, 540, 0, home=270, rev=1, lo=-180, hi=180),
                    motor("TiltMotor", 2, 4, 270, 45, home=135, lo=lo, hi=hi)]
        L.head(nm, "DmxMovingHeadAdv", chans, a, kids, x=60.0 * i)
        out.append(nm)
    return out


@case("vls-group-mh-4-heads", "VLS", "4 Adv heads (20 ch, wheel 6, dimmer 17, shutter 16) moved only by Moving Head "
      "effects on their group; Color Wash and SingleStrand on a dimmer line model; 20 ms frames",
      "4 source heads spread onto 8 targets, group Moving Head effects, line-model intensity", frame_ms=20, also_on=("qa8-heads-only",))
def c_vls4(S):
    L = Layout()
    H = vls_heads(L, 4, lambda i: f"MOVING HEAD {i + 1}", 17, 16, 20, 6)
    for j, (nm, ch) in enumerate([("MH - DIMMER", 17), ("MH - SHUTTER", 16), ("MH - PAN", 1), ("MH - TILT", 3), ("MH - COLOR", 6)]):
        L.strip(nm, [(h, ch) for h in H], y=-60.0 * j)
    L.group("GROUP - MOVING HEADS", H)
    fx = [1, 2, 3, 4]
    S.row("GROUP - MOVING HEADS", "MH - DIMMER", "MH - SHUTTER")
    S.add("MH - SHUTTER", "On", on(), 0, S.duration)
    g = "GROUP - MOVING HEADS"
    S.add(g, "Moving Head", mh(fx, buffer="Per Model Default", Pan="-30.0", Tilt="30.0", PanOffset="20.0", Groupings="1", Wheel=hsv(255, 0, 0)), 0, 6000)
    S.add(g, "Moving Head", mh(fx, buffer="Per Model Default", Pattern="Eight", PatternWidth="80", PatternHeight="40", Cycles="2", Wheel=hsv(0, 0, 255)), 6000, 12000)
    S.add(g, "Moving Head", mh(fx, buffer="Per Model Default", Pan_VC=ramp(-90, 90), Tilt_VC=ramp(20, 60), Wheel=hsv(255, 255, 255)), 12000, 18000)
    S.add(g, "Moving Head", mh(fx, buffer="Per Model Default", Pan="0.0", Tilt="10.0", PanOffset="-25.0", Groupings="2", Wheel=hsv(0, 255, 0)), 18000, 24000)
    S.add("MH - DIMMER", "Color Wash", {"E_TEXTCTRL_ColorWash_Cycles": "3.0"}, 0, 8000, palette=pal("#000000", "#FFFFFF"))
    S.add("MH - DIMMER", "SingleStrand", {"E_NOTEBOOK_SSEFFECT_TYPE": "Chase", "E_CHOICE_Chase_Type1": "Bounce from Middle",
                                          "E_SLIDER_Number_Chases": "1", "E_SLIDER_Color_Mix1": "2"}, 8000, 16000)
    S.add("MH - DIMMER", "On", on(), 16000, 24000)
    return L


@case("vls-vu-timing-8-heads", "VLS", "8 Adv heads (16 ch, wheel 9, dimmer 8, shutter 7, tilt limits +-180) moved by "
      "Moving Head effects on a group; VU Meter timing-event effects on the dimmer line model reading their own "
      "'DMX Timing' track, with a sub-buffer; SingleStrand and On", "timing tracks copied with the effects that use them",
      frame_ms=25, also_on=("qa8-heads-only",))
def c_vls8(S):
    L = Layout("Moving Heads")
    H = vls_heads(L, 8, lambda i: f"MH-{i + 1}", 8, 7, 16, 9, tilt_lims=(-180, 180))
    L.strip("MH Dimmers", [(h, 8) for h in H], "Single Color White")
    L.strip("MH Shutters", [(h, 7) for h in H], y=-60)
    L.strip("MH Pan", [(h, 1) for h in H], y=-120)
    L.strip("MH Tilt", [(h, 2) for h in H], y=-180)
    L.strip("MH-Color", [(h, 9) for h in H], y=-240)
    L.group("Moving Heads", H)
    S.add_timing("DMX Timing", beat_marks(S.duration, 600))
    fx = list(range(1, 9))
    S.row("Moving Heads", "MH Dimmers", "MH Shutters")
    S.add("MH Shutters", "On", on(), 0, S.duration)
    S.add("Moving Heads", "Moving Head", mh(fx, buffer="Per Model Default", Pan="0.0", Tilt="40.0", PanOffset="10.0", Wheel=hsv(255, 0, 0)), 0, 8000)
    S.add("Moving Heads", "Moving Head", mh(fx, buffer="Per Model Default", Pan_VC=wave(-60, 60, 2), Tilt="50.0", Wheel=hsv(0, 0, 255)), 8000, 16000)
    S.add("Moving Heads", "Moving Head", mh(fx, buffer="Per Model Default", Pattern="Circle", PatternWidth="40", PatternHeight="40", Cycles="3", Wheel=hsv(255, 255, 255)), 16000, 24000)
    S.add("MH Dimmers", "VU Meter", {"E_CHOICE_VUMeter_Type": "Timing Event Jump", "E_CHOICE_VUMeter_TimingTrack": "DMX Timing",
                                     "E_SLIDER_VUMeter_Bars": "8", "B_CUSTOM_SubBuffer": "0x0x100x100"}, 0, 8000)
    S.add("MH Dimmers", "SingleStrand", {"E_NOTEBOOK_SSEFFECT_TYPE": "Chase", "E_CHOICE_Chase_Type1": "Left-Right",
                                         "E_SLIDER_Number_Chases": "2", "E_SLIDER_Color_Mix1": "1"}, 8000, 16000)
    S.add("MH Dimmers", "SingleStrand", {"E_NOTEBOOK_SSEFFECT_TYPE": "Chase", "E_CHOICE_Chase_Type1": "From Middle",
                                         "E_SLIDER_Number_Chases": "1", "E_SLIDER_Color_Mix1": "1", "B_CUSTOM_SubBuffer": "0x0x50x100"}, 9000, 11000, layer=1)
    S.add("MH Dimmers", "VU Meter", {"E_CHOICE_VUMeter_Type": "Timing Event Jump", "E_CHOICE_VUMeter_TimingTrack": "DMX Timing",
                                     "E_SLIDER_VUMeter_Bars": "8", "B_CUSTOM_SubBuffer": "50x0x100x100"}, 13000, 15000, layer=1)
    S.add("MH Dimmers", "VU Meter", {"E_CHOICE_VUMeter_Type": "Timing Event Bars", "E_CHOICE_VUMeter_TimingTrack": "DMX Timing",
                                     "E_SLIDER_VUMeter_Bars": "4"}, 16000, 20000)
    S.add("MH Dimmers", "On", on(), 20000, 24000)
    return L


@case("shadow-lines-two-families", "Blinky (B)", "10 Adv heads in two families with different channel maps (3 'MAX' "
      "20 ch: dimmer 17, shutter 16; 7 standard 14 ch: dimmer 6, shutter 7), family groups carrying DMX moves on two "
      "layers, 'shadow' line models across all 10 heads pointing at each family's own channel, pan/tilt on the "
      "lines layered over the group moves, 10 ms frames",
      "line-model moves over the heads' own moves (row order, mixing), per-family channel roles, 10 heads onto 8",
      frame_ms=10)
def c_shadow(S):
    L = Layout("F16-21")
    H, fam = [], {}
    for i in range(10):
        big = i + 1 in (1, 6, 10)
        nm = f"Spot MAX {i + 1}" if big else f"Spot {i + 1}"
        if big:
            a = dict(DmxColorType=1, DmxShutterOnValue=255, DmxRedChannel=5, DmxGreenChannel=6, DmxBlueChannel=7,
                     MhDimmerChannel=17, DmxShutterChannel=16, DmxShutterOpen=1)
            a.update(wheel(6, WHEEL5))
            kids = [motor("PanMotor", 1, 2, 540, 0, home=360, rev=1, lo=-180, hi=180),
                    motor("TiltMotor", 3, 4, 270, 45, home=135, lo=-180, hi=180),
                    sub("Intensity", 17), sub("Color Wheel", 6), sub("Pan", 1), sub("Tilt", 3)]
            ch = 20
        else:
            a = dict(DmxColorType=1, DmxShutterOnValue=255, DmxShutterChannel=7, DmxShutterOpen=1, MhDimmerChannel=6,
                     DmxDimmerChannel=0, DmxRedChannel=5, DmxGreenChannel=6, DmxBlueChannel=7)
            a.update(wheel(8, WHEEL5))
            kids = [motor("PanMotor", 1, 2, 540, 0, home=360, rev=1, lo=-180, hi=180),
                    motor("TiltMotor", 3, 4, 270, 45, home=135, lo=-180, hi=180),
                    sub("Intensity", 6), sub("Color Wheel", 8), sub("Pan", 1), sub("Tilt", 3)]
            ch = 14
        L.head(nm, "DmxMovingHeadAdv", ch, a, kids, start=f"!{L.controller}:{L.next}", x=60.0 * i)
        L.starts[nm] = L.next
        L.next += ch
        fam[nm] = big
        H.append(nm)
    role = {"Pan": (1, 1), "Tilt": (3, 3), "Dimmer": (17, 6), "Shutter": (16, 7), "Color": (6, 8)}
    for j, (r, (cb, cs)) in enumerate(role.items()):
        L.strip(f"Shadow MH {r}", [(h, cb if fam[h] else cs) for h in H], "Single Color Intensity", y=-60.0 * j)
    big = [h for h in H if fam[h]]
    std = [h for h in H if not fam[h]]
    L.group("All Spots", H)
    L.group("Spots Standard", std)
    L.group("Spots MAX", big)
    S.duration = 16000
    S.row("Spots Standard", "Spots MAX", "Shadow MH Color", "Shadow MH Dimmer", "Shadow MH Pan", "Shadow MH Shutter", "Shadow MH Tilt")
    for g, wch in (("Spots Standard", 8), ("Spots MAX", 6)):
        S.add(g, "DMX", dict(dmx(c1=ramp(100, 150), c3=wave(90, 140, 2)), B_CHOICE_BufferStyle="Per Model Default"), 0, 8000, layer=1)
        S.add(g, "DMX", dict(dmx(c1=128, c3=110), B_CHOICE_BufferStyle="Per Model Default"), 8000, 16000, layer=1)
        S.add(g, "DMX", dict(dmx(**{f"c{wch}": 20}), B_CHOICE_BufferStyle="Per Model Default"), 0, 16000, layer=2)
    S.add("Shadow MH Shutter", "On", on(), 0, 16000)
    for n in range(10):
        for t in range(0, 6000, 2000):
            S.add(f"Shadow MH Dimmer#0.{n}", "On", on(end=0), t + 150 * n, t + 150 * n + 400)
    S.add("Shadow MH Dimmer", "On", on(), 6000, 12000, layer=1)
    S.add("Shadow MH Dimmer", "Off", {}, 12000, 12500)
    S.add("Shadow MH Dimmer", "On", on(start=100, end=30), 12500, 16000)
    S.add("Shadow MH Pan", "DMX", dmx(**{f"c{n + 1}": wave(80, 170, 1, phase=n / 10) for n in range(10)}), 4000, 10000)
    S.add("Shadow MH Tilt", "DMX", dmx(**{f"c{n + 1}": ramp(80, 150) for n in range(10)}), 10000, 14000, layer=1)
    S.add("Shadow MH Color", "DMX", dmx(**{f"c{n + 1}": 40 for n in range(10)}), 8000, 12000)
    return L


@case("group-mh-layers", "SSL / IS", "8 Adv heads moved by Moving Head effects on their group on two layers (the "
      "upper one a short override), dimmer and shutter line models with whole-line and strand On fades",
      "stacked group Moving Head layers, On fades on a dimmer line", frame_ms=25, also_on=("qa8-heads-only",))
def c_group_layers(S):
    L = Layout()
    H = vls_heads(L, 8, lambda i: f"MH{i + 1} - Spot", 8, 7, 16, 9, tilt_lims=(-180, 180))
    L.strip("MH Dimmers", [(h, 8) for h in H])
    L.strip("MH Shutters", [(h, 7) for h in H], y=-60)
    g = "MH - ALL"
    L.group(g, H)
    fx = list(range(1, 9))
    S.row(g, "MH Dimmers", "MH Shutters")
    S.add("MH Shutters", "On", on(), 0, S.duration)
    S.add(g, "Moving Head", mh(fx, buffer="Per Model Default", Pan_VC=ramp(-45, 45), Tilt="30.0", Groupings="1", Wheel=hsv(255, 255, 255)), 0, 12000, layer=1)
    S.add(g, "Moving Head", mh(fx, buffer="Per Model Default", Pattern="Line", PatternWidth="90", PatternHeight="20", Cycles="2", Wheel=hsv(0, 255, 0)), 12000, 20000, layer=1)
    S.add(g, "Moving Head", mh(fx, buffer="Per Model Default", Path="0.3,0.4@L0.7,0.4@L0.5,0.6@L0.3,0.4", PathScale="0.0", Tilt="30.0",
                               Wheel=hsv(255, 255, 255)), 20000, 24000, layer=1)
    S.add(g, "Moving Head", mh(fx, buffer="Per Model Default", Pan="60.0", Tilt="60.0", Wheel=hsv(255, 0, 0)), 5000, 7000, layer=0)
    S.add(g, "Moving Head", mh(fx, buffer="Per Model Default", Pan="-60.0", Tilt="20.0", Wheel=hsv(0, 0, 255)), 17000, 19000, layer=0)
    for i in range(8):
        S.add(f"MH Dimmers#0.{i}", "On", on(start=0, end=100), 500 * i, 500 * i + 3000)
    S.add("MH Dimmers", "On", on(start=100, end=0), 8000, 12000)
    S.add("MH Dimmers#0", "On", on(), 12000, 24000)
    return L


@case("no-shutter-heads", "IS / AUS / VLS (xmas layout)", "8 Adv wheel heads with no shutter channel (dimmer 6, wheel 8), "
      "moved by Moving Head effects on their group; dimmer line model with On, shimmer and SingleStrand; 25 ms",
      "source with no shutter: target shutter held open, dimmer decides", frame_ms=25)
def c_no_shutter(S):
    L = Layout()
    H = []
    for i in range(8):
        nm = f"MH{i + 1}"
        a = dict(DmxRedChannel=5, DmxGreenChannel=6, DmxBlueChannel=7, MhDimmerChannel=6, DmxDimmerChannel=0, DmxFixture=f"MH{i + 1}")
        a.update(wheel(8, WHEEL5))
        kids = [motor("PanMotor", 1, 0, 540, 0, home=270, rev=1, lo=-180, hi=180), motor("TiltMotor", 3, 0, 270, 40, home=128, lo=-180, hi=180)]
        L.head(nm, "DmxMovingHeadAdv", 14, a, kids, x=60.0 * i)
        H.append(nm)
    L.strip("MH - Dimmers", [(h, 6) for h in H])
    L.strip("MH - Pan", [(h, 1) for h in H], y=-60)
    L.strip("MH - Tilt", [(h, 3) for h in H], y=-120)
    L.group("MH - All", H)
    fx = list(range(1, 9))
    S.row("MH - All", "MH - Dimmers")
    S.add("MH - All", "Moving Head", mh(fx, buffer="Per Model Default", Pan="0.0", Tilt="30.0", PanOffset="12.0", Wheel=hsv(255, 255, 255)), 0, 8000)
    S.add("MH - All", "Moving Head", mh(fx, buffer="Per Model Default", Pattern="Circle", PatternWidth="50", PatternHeight="30", Cycles="2", Wheel=hsv(255, 0, 0)), 8000, 16000)
    S.add("MH - All", "Moving Head", mh(fx, buffer="Per Model Default", Pan_VC=ramp(-70, 70), Tilt="45.0", Wheel=hsv(0, 0, 255)), 16000, 24000)
    S.add("MH - Dimmers", "On", on(), 0, 8000)
    S.add("MH - Dimmers", "On", on(shimmer=True), 8000, 12000)
    S.add("MH - Dimmers", "SingleStrand", {"E_NOTEBOOK_SSEFFECT_TYPE": "Chase", "E_CHOICE_Chase_Type1": "Left-Right",
                                           "E_SLIDER_Number_Chases": "1", "E_SLIDER_Color_Mix1": "2"}, 12000, 18000)
    S.add("MH - Dimmers", "On", on(start=100, end=0), 18000, 24000, layer=1)
    return L


def plain_adv(L, n, rot=None):
    names = []
    for i in range(n):
        nm = f"Head {i + 1}"
        a = dict(DmxColorType=0, DmxRedChannel=6, DmxGreenChannel=7, DmxBlueChannel=8, DmxWhiteChannel=9,
                 MhDimmerChannel=5, DmxShutterChannel=10, DmxShutterOpen=1, DmxShutterOnValue=255, DmxFixture=f"MH{i + 1}")
        if rot and rot(i):
            a.update(rot(i))
        kids = [motor("PanMotor", 1, 2, 540, 0, home=90, lo=-180, hi=180), motor("TiltMotor", 3, 4, 180, 0, home=90, lo=-90, hi=90)]
        L.head(nm, "DmxMovingHeadAdv", 12, a, kids, x=60.0 * i)
        names.append(nm)
    return names


@case("rotated-heads", "synthetic", "6 Adv RGBW heads, two turned RotateY 90 and two RotateZ 180 (hung upside down) in "
      "the source layout; per-head Moving Head positions, a pattern and a pan sweep",
      "aim in world space when source heads are turned in their layout (AimInLayout)", frame_ms=25)
def c_rotated(S):
    L = Layout()
    H = plain_adv(L, 6, rot=lambda i: {"RotateY": "90.00000000"} if i in (1, 2) else ({"RotateZ": "180.00000000"} if i in (3, 4) else None))
    L.group("Heads", H)
    for i, h in enumerate(H):
        f = [i + 1]
        S.add(h, "Moving Head", mh(f, Pan="30.0", Tilt="40.0", Color=hsv(255, 255, 255), Shutter="On", Dimmer="0.0,1.0,1.0,1.0"), 0, 6000)
        S.add(h, "Moving Head", mh(f, Pan_VC=ramp(-80, 80), Tilt="20.0", Color=hsv(255, 0, 0), Shutter="On", Dimmer="0.0,1.0,1.0,1.0"), 6000, 12000)
        S.add(h, "Moving Head", mh(f, Pattern="Circle", PatternWidth="50", PatternHeight="30", Cycles="2", Tilt="30.0", Color=hsv(0, 0, 255), Shutter="On", Dimmer="0.0,1.0,1.0,1.0"), 12000, 18000)
        S.add(h, "Moving Head", mh(f, Pan="-45.0", Tilt_VC=ramp(-60, 60), Color=hsv(0, 255, 0), Shutter="On", Dimmer="0.0,1.0,1.0,1.0"), 18000, 24000)
    return L


@case("partial-moves", "synthetic (HHL / Jav patterns)", "6 Adv RGBW heads with a full-position Moving Head layer "
      "under short pan-only and tilt-only Moving Head effects and an ignore-pan/tilt colour-only effect",
      "pan-only / tilt-only moves keep the other axis from the layer below", frame_ms=25,
      known=["a Moving Head effect with Pan but no Tilt still writes tilt"])
def c_partial(S):
    L = Layout()
    H = plain_adv(L, 6)
    L.group("Heads", H)
    for i, h in enumerate(H):
        f = [i + 1]
        S.add(h, "Moving Head", mh(f, Pan_VC=wave(-60, 60, 2, phase=i / 6), Tilt_VC=wave(10, 60, 3), Color=hsv(255, 255, 255), Shutter="On", Dimmer="0.0,1.0,1.0,1.0"), 0, S.duration, layer=1)
        S.add(h, "Moving Head", mh(f, Pan="70.0"), 4000, 8000)
        S.add(h, "Moving Head", mh(f, Tilt="-40.0"), 12000, 16000)
        S.add(h, "Moving Head", dict(mh(f, Color=hsv(255, 0, 0)), E_CHECKBOX_MHIgnorePan="1", E_CHECKBOX_MHIgnoreTilt="1"), 18000, 22000)
    return L


@case("mh-over-dmx-base", "synthetic", "6 Adv RGBW heads: Moving Head effects set position and colour only; a DMX "
      "effect on the layer below holds the dimmer and opens the separate shutter",
      "dimmer/shutter from a base DMX layer under Moving Head effects reach the target", frame_ms=25,
      known=["the dimmer and shutter of the base DMX layer are not carried over, so every head is dark"])
def c_mh_over_dmx(S):
    L = Layout()
    H = plain_adv(L, 6)
    L.group("Heads", H)
    for i, h in enumerate(H):
        f = [i + 1]
        S.add(h, "Moving Head", mh(f, Pan="20.0", Tilt="30.0", Color=hsv(255, 255, 255)), 0, 8000)
        S.add(h, "Moving Head", mh(f, Pan_VC=ramp(-60, 60), Tilt="40.0", Color=hsv(255, 0, 0)), 8000, 16000)
        S.add(h, "Moving Head", mh(f, Pattern="Eight", PatternWidth="60", PatternHeight="30", Color=hsv(0, 0, 255)), 16000, 24000)
        S.add(h, "DMX", dmx(c5=255, c10=255), 0, S.duration, layer=1)
    return L


def count_heads(L, n):
    """n Adv heads, 16 ch: pan 1/3 reversed, tilt 2/4, wheel 9, dimmer 8, shutter 7. Fixture numbers are
    capped at MH1..MH8 (the Moving Head effect has 8 slots), so heads 9-16 reuse them."""
    names = []
    for i in range(n):
        nm = f"Mover {i + 1}"
        a = dict(DmxRedChannel=5, DmxGreenChannel=6, DmxBlueChannel=7, MhDimmerChannel=8, DmxDimmerChannel=8,
                 DmxShutterChannel=7, DmxFixture=f"MH{i % 8 + 1}")
        a.update(wheel(9, WHEEL5))
        kids = [motor("PanMotor", 1, 3, 540, 0, home=270, rev=1, lo=-180, hi=180),
                motor("TiltMotor", 2, 4, 270, 45, home=135, lo=-180, hi=180)]
        L.head(nm, "DmxMovingHeadAdv", 16, a, kids, x=50.0 * i)
        names.append(nm)
    return names


def count_case(n):
    """Each head gets its own moves (so a wrong head pairing shows), then all heads share a group
    Moving Head effect, then a DMX chase across the dimmers."""
    def fn(S):
        L = Layout()
        H = count_heads(L, n)
        L.group("All Movers", H)
        S.row("All Movers", *H)
        for i, h in enumerate(H):
            f = i / max(1, n - 1)
            S.add(h, "DMX", dmx(c1=int(40 + 170 * f), c2=60, c7=255, c8=255), 0, 6000)
            S.add(h, "DMX", dmx(c1=wave(60, 190, 1 + i % 3, phase=f), c2=ramp(40 + 5 * (i % 4), 140), c7=255, c8=255), 6000, 12000)
            S.add(h, "DMX", dmx(c7=255, c8=ramp(255, 0) if i % 2 else 255, c1=128, c2=100), 18000, 24000)
        fixtures = sorted({i % 8 + 1 for i in range(n)})
        S.add("All Movers", "Moving Head", mh(fixtures, heads=fixtures, buffer="Per Model Default", Pan_VC=ramp(-45, 45),
                                              Tilt="30.0", PanOffset="10.0", Wheel=hsv(255, 0, 0), Dimmer="0.0,1.0,1.0,1.0"), 12000, 18000)
        return L
    return fn


_FRAME = {1: 40, 12: 15}
for _n in (1, 2, 12, 16):
    _ms = _FRAME.get(_n, 25)
    case(f"count-{_n}-onto-8", "synthetic", f"{_n} source head{'s' if _n > 1 else ''} (Adv, wheel) onto the 8-head target; "
         f"per-head DMX moves, a group Moving Head effect, a dimmer fade; {_ms} ms frames",
         "how heads are spread when counts differ" + (", fixture numbers 9-16 reusing MH1-8" if _n > 8 else ""),
         frame_ms=_ms)(count_case(_n))
for _n, _t in ((8, "qa2"), (8, "qa16"), (16, "qa16")):
    case(f"count-{_n}-onto-{_t[2:]}", "synthetic", f"{_n} source heads onto the {_t[2:]}-head target",
         "how heads are spread when counts differ" + (", target fixtures 9-16 reusing MH1-8" if _t == "qa16" else ""),
         target=_t)(count_case(_n))


# ------------------------------------------------------------ target show

def target_qa(n, lines=True):
    """Mirror of the QA destination: Adv heads, 16 ch; MH-1, MH-4 (and MH-9, MH-12) RGB (14-16) with
    dimmer 8, the rest colour wheel on ch5 with dimmer 8; shutter 7 open from 1; pan 1/2 reversed, ROM 540,
    limits +-180; tilt 3/4 ROM 180, limits +-90; a 'Dimmer' submodel on each. Fixtures MH1..MH8, reused
    past 8. With lines, the QA show's line models (Color/Dimmers/Pan/Shutter/Tilt across all heads)."""
    def fn(d):
        L = Layout("Target")
        names = []
        for i in range(n):
            nm = f"MH-{i + 1}"
            a = dict(DmxChannelCount=16, DmxFixture=f"MH{i % 8 + 1}", DmxShutterChannel=7, DmxShutterOnValue=255,
                     DmxShutterOpen=1, MhDimmerChannel=8, DmxBeamLength="25.500000", DmxBeamWidth="1.000000",
                     versionNumber=8)
            if i % 8 in (0, 3):
                a.update(DmxColorType=0, DmxRedChannel=14, DmxGreenChannel=15, DmxBlueChannel=16, DmxWhiteChannel=0)
            else:
                a.update(wheel(5, [(10, "#ffffff"), (30, "#ff0000"), (50, "#00ff00"), (70, "#0000ff")]), DmxDimmerChannel=0)
            kids = [motor("PanMotor", 1, 2, 540, 90, home=145, rev=1, lo=-180, hi=180, slew=100),
                    motor("TiltMotor", 3, 4, 180, 0, home=90, lo=-90, hi=90, slew=100),
                    sub("Dimmer", 8)]
            L.head(nm, "DmxMovingHeadAdv", 16, a, kids, x=40.0 * i, y=260.0)
            names.append(nm)
        if lines:
            # the QA show's line models: one channel of every head each
            for j, (nm, ch) in enumerate([("MH - Color", 5), ("MH - Dimmers", 8), ("MH - Pan", 1), ("MH - Shutter", 7), ("MH - Tilt", 3)]):
                L.strip(nm, [(h, ch) for h in names], "Single Color White", y=-60.0 * j)
        L.group("Group - Moving Heads", names)
        L.write(d)
    return fn


TARGETS = {"qa8": target_qa(8), "qa2": target_qa(2), "qa16": target_qa(16), "qa8-heads-only": target_qa(8, lines=False)}


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / "work"
    meta = {}
    for name, c in CASES.items():
        S = Sequence(frame_ms=c["frame_ms"])
        L = c["fn"](S)
        d = out / "cases" / name
        L.write(d)
        S.write(d / f"{name}.xsq")
        pkg = d.parent / f"{name}.xsqz"
        with zipfile.ZipFile(pkg, "w", zipfile.ZIP_DEFLATED) as z:
            for f in ("xlights_rgbeffects.xml", "xlights_networks.xml", f"{name}.xsq"):
                z.write(d / f, f"{name}/{f}")
        for t in (c["target"], *c["also_on"]):
            meta[name if t == c["target"] else f"{name}--{t}"] = dict(
                source=name, vendor=c["vendor"], pattern=c["pattern"], guards=c["guards"], known=c["known"],
                frame_ms=S.frame_ms, duration_ms=S.duration, target=t)
    for t, fn in TARGETS.items():
        fn(out / "targets" / t)
    (out / "cases.json").write_text(json.dumps(meta, indent=1) + "\n", encoding="utf-8")
    print(f"{len(CASES)} sources, {len(meta)} runs, {len(TARGETS)} target(s) -> {out}")


if __name__ == "__main__":
    main()
