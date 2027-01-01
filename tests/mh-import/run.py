#!/usr/bin/env python3
"""Run the synthetic moving head import cases through a real xLights and compare.

For each case: open the target show, new sequence, importSequence the .xsqz with
movingHeads and auto, render, export every converted head; open the source show,
render, export the heads they follow; compare the two (mhcompare.py). Results go
to <work>/out/<case>/ and are checked against baseline.json.

  python run.py                      run every case against the xLights listening on --port
  python run.py ppd-wide-moves jav-mh-effects-and-strips
  python run.py --exe path/to/xLights.exe   start that build with -a and scratch settings, stop it at the end
  python run.py --update             write the results as the new baseline.json

Needs a build with the automation API; xLights started with -a listens on
49913 (an installed copy usually holds 49914; leave that one alone). Run
gen_cases.py first (run.py does it when <work> has no cases). Pip package
'zstandard' is needed to read the compressed exports.
Exit code: 0 no regressions, 1 regressions against the baseline, 2 errors.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import mhcompare  # noqa: E402

# A head is worse when one of these grows by more than the given amount.
LIMITS = dict(aim95=5.0, pan95=5.0, tilt95=5.0, litMiss=20, litExtra=20, bright95=20)


class XL:
    def __init__(self, port):
        self.base = f"http://127.0.0.1:{port}/xlDoAutomation"

    def __call__(self, cmd, timeout=3600, **kw):
        body = json.dumps(dict(cmd=cmd, **kw)).encode()
        req = urllib.request.Request(self.base, data=body, headers={"Content-Type": "application/json"})
        t = time.time()
        for _ in range(5):
            try:
                with urllib.request.urlopen(req, timeout=timeout) as r:
                    txt = r.read().decode("utf-8", "replace")
            except urllib.error.HTTPError as e:
                txt = e.read().decode("utf-8", "replace")
            if "dialog is open" in txt.lower():
                time.sleep(5)
                continue
            break
        print(f"  [{time.time() - t:6.1f}s] {cmd}: {txt[:160]}", flush=True)
        try:
            return json.loads(txt)
        except ValueError:
            return {"raw": txt}

    def alive(self):
        try:
            self("getVersion", timeout=5)
            return True
        except (urllib.error.URLError, OSError):
            return False


def scratch_settings(home):
    """An environment whose xLights settings are its own, never the user's."""
    settings = dict(AutomationEditApproval=2, MinTipLevel="Off", xLightsBackupOnLaunch=False, xLightsRenderOnSave=False,
                    xLightsUserEmail="noone@nowhere.xlights.org")
    shutil.rmtree(home, ignore_errors=True)
    for d in (home / "xLights", home / ".config" / "xLights"):
        d.mkdir(parents=True)
        (d / "settings.json").write_text(json.dumps(dict(main=settings)))
    env = dict(os.environ, APPDATA=str(home), SDL_AUDIODRIVER="dummy")
    if sys.platform != "win32":
        env.update(HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"), XDG_STATE_HOME=str(home / ".state"))
    return env


def run_case(xl, work, name, meta, save=False):
    source = meta.get("source", name)
    src = work / "cases" / source
    tgt = work / "targets" / meta["target"]
    out = work / "out" / name
    out.mkdir(parents=True, exist_ok=True)
    for f in out.glob("*.eseq"):
        f.unlink()
    print(f"===== {name}", flush=True)
    xl("closeSequence", quiet="true", force="true")
    xl("changeShowFolder", folder=str(tgt), force="true")
    xl("newSequence", force="true", mediaFile="", durationSecs=str(meta["duration_ms"] // 1000),
       frameMS=str(meta["frame_ms"]), view="All Models")
    package = str(work / "cases" / f"{source}.xsqz")
    preview = xl("previewImport", file=package)
    if "suggestions" not in preview:
        xl("closeSequence", quiet="true", force="true")
        return None, f"preview failed: {preview.get('msg') or preview.get('raw')}"
    offered = preview.get("movingHeads", {})
    if not offered.get("suggested") or offered.get("stops"):
        # Nothing to convert: that it stays so is all there is to check.
        xl("closeSequence", quiet="true", force="true")
        notes = offered.get("stops", []) + [offered[k] for k in ("problem",) if k in offered]
        print("no conversion offered", notes, flush=True)
        return dict(summary=dict(converted=False), notes=notes, heads={}), None
    res = xl("importSequence", file=package, auto=True, movingHeads=True)
    (out / "reply.json").write_text(json.dumps(dict(offered=offered, reply=res), indent=1))
    if "movingHeads" not in res:
        xl("closeSequence", quiet="true", force="true")
        return None, f"import failed: {res.get('msg') or res.get('raw')}"
    converted = res["movingHeads"]
    notes = converted["warnings"] + converted["notes"]
    (out / "import.json").write_text(json.dumps(converted, indent=1))
    xl("renderAll")
    for t in converted["heads"]:
        xl("exportModel", filename=str(out / f"dst_{t}.eseq"), model=t, format="eseqcompressed")
    if save:
        # A sequence is saved inside its show folder, then moved next to the results.
        saved = tgt / f"{name}.xsq"
        r = xl("saveSequence", seq=str(saved))
        if saved.exists():
            saved.replace(out / "imported.xsq")
        else:
            print(f"  imported sequence not saved: {r}", flush=True)
    xl("closeSequence", quiet="true", force="true")

    xl("changeShowFolder", folder=str(src), force="true")
    xl("loadSequence", seq=str(src / f"{source}.xsq"), promptIssues="false")
    xl("renderAll")
    for h in sorted(set(converted["heads"].values())):
        xl("exportModel", filename=str(out / f"src_{h}.eseq"), model=h, format="eseqcompressed")
    xl("closeSequence", quiet="true", force="true")

    rows, unmapped = mhcompare.compare(src / "xlights_rgbeffects.xml", tgt / "xlights_rgbeffects.xml", out)
    summary = dict(converted=True, row=converted["row"], effects=converted["effects"], mappedRows=res["mappedRows"])
    text = f"{summary}\n" + "".join(f" - {n}\n" for n in notes) + mhcompare.table(rows, unmapped) + "\n"
    (out / "cmp.txt").write_text(text)
    print(text, flush=True)
    return dict(summary=summary, notes=notes, heads={r["target"]: r for r in rows}), None


def check(results, baseline):
    worse, better, missing = [], [], []
    for name, r in results.items():
        b = baseline.get(name)
        if b is None:
            missing.append(name)
            continue
        if r is None:
            worse.append(f"{name}: did not run")
            continue
        if r["summary"]["converted"] != b["summary"]["converted"]:
            worse.append(f"{name}: converted {b['summary']['converted']} -> {r['summary']['converted']}")
        if set(r["heads"]) != set(b["heads"]):
            worse.append(f"{name}: mapped heads {sorted(b['heads'])} -> {sorted(r['heads'])}")
        for t in sorted(set(r["heads"]) & set(b["heads"])):
            x, y = b["heads"][t], r["heads"][t]
            if "error" in y:
                worse.append(f"{name} {t}: {y['error']}")
                continue
            if x.get("source") != y.get("source"):
                worse.append(f"{name} {t}: source {x.get('source')} -> {y.get('source')}")
            deltas = {k: y.get(k, 0) - x.get(k, 0) for k in LIMITS}
            txt = f"{name:34} {t:6} " + " ".join(f"{k} {x.get(k)}->{y.get(k)}" for k in LIMITS if deltas[k])
            if any(deltas[k] > LIMITS[k] for k in LIMITS):
                worse.append(txt)
            elif any(deltas[k] < -LIMITS[k] for k in LIMITS):
                better.append(txt)
    return worse, better, missing


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cases", nargs="*")
    ap.add_argument("--port", type=int, default=49913)
    ap.add_argument("--work", type=Path, default=HERE / "work")
    ap.add_argument("--exe", help="start this xLights with -a and close it at the end")
    ap.add_argument("--save", action="store_true", help="also keep each imported sequence, as out/<case>/imported.xsq")
    ap.add_argument("--update", action="store_true", help="write the results as baseline.json")
    args = ap.parse_args()
    work = args.work.resolve()
    if not (work / "cases.json").exists():
        subprocess.run([sys.executable, str(HERE / "gen_cases.py"), str(work)], check=True)
    meta = json.loads((work / "cases.json").read_text())
    names = args.cases or list(meta)
    unknown = [n for n in names if n not in meta]
    if unknown:
        sys.exit(f"unknown case(s): {unknown}; known: {list(meta)}")

    xl = XL(args.port)
    proc = None
    if args.exe:
        if xl.alive():
            sys.exit(f"another xLights is already listening on port {args.port}")
        proc = subprocess.Popen([args.exe, "-a", "-q", "-s", str(work / "targets" / "qa8")], env=scratch_settings(work / "home"))
        for _ in range(120):
            if xl.alive():
                break
            time.sleep(2)
    if not xl.alive():
        sys.exit(f"no xLights automation on port {args.port} (start a build with -a, or pass --exe)")

    results, errors = {}, []
    try:
        for n in names:
            r, err = run_case(xl, work, n, meta[n], args.save)
            results[n] = r
            if err:
                errors.append(f"{n}: {err}")
    finally:
        if proc:
            xl("closeSequence", quiet="true", force="true")
            proc.terminate()

    (work / "results.json").write_text(json.dumps(results, indent=1))
    bpath = HERE / "baseline.json"
    baseline = json.loads(bpath.read_text()) if bpath.exists() else {}
    if args.update:
        if not args.cases:
            baseline = {}
        baseline.update({k: v for k, v in results.items() if v is not None})
        bpath.write_text(json.dumps(baseline, indent=1, sort_keys=True) + "\n")
        print(f"baseline updated: {len(results)} case(s)")
    worse, better, missing = check(results, baseline)
    print("\n===== summary")
    print(f"{len(results)} case(s); worse {len(worse)}, better {len(better)}, no baseline {len(missing)}, errors {len(errors)}")
    for title, lines in (("ERRORS", errors), ("WORSE", worse), ("BETTER", better), ("NO BASELINE", missing)):
        if lines:
            print(f"--- {title}")
            print("\n".join(lines))
    sys.exit(2 if errors else 1 if worse and not args.update else 0)


if __name__ == "__main__":
    main()
