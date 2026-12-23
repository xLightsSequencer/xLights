#!/usr/bin/env python3
"""Drives a running xLights over /xlDoAutomation, for what the commands do to the open
sequence (src-ui-wx, which the Catch2 tests can't link).

  tests/automation/run.py --bin <xLights binary> --data <xLights-test-data dir>

Linux, on a display (xvfb-run). It starts its own xLights on port B with a scratch home
and a scratch copy of the basic show, and stops it afterwards. A request that waits on a
dialog fails after 20 seconds.
Exit 0 = all passed.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request

PORT = 49914
CONFIG = """AutoSaveInterval=1
AutomationEditApproval=2
xLightsBackupOnLaunch=0
xLightsUserEmail=noone@nowhere.xlights.org
MinTipLevel=Off
"""


class App:
    def __init__(self, binary, data):
        self.binary = os.path.abspath(binary)
        self.root = tempfile.mkdtemp(prefix="xl_automation_")
        self.show = os.path.join(self.root, "show")
        shutil.copytree(os.path.join(data, "shows", "basic"), self.show)
        self.env = dict(os.environ, HOME=self.root, SDL_AUDIODRIVER="dummy")
        self.process = None

    def path(self, name):
        return os.path.join(self.show, name)

    def read(self, name):
        with open(self.path(name), encoding="utf-8") as f:
            return f.read()

    def write(self, name, text):
        with open(self.path(name), "w", encoding="utf-8") as f:
            f.write(text)

    def run(self, cmd, timeout=20, **params):
        body = json.dumps(dict(params, cmd=cmd)).encode()
        request = urllib.request.Request(f"http://127.0.0.1:{PORT}/xlDoAutomation", body, {"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(request, timeout=timeout) as reply:
                return dict(json.loads(reply.read()), res=reply.status)
        except urllib.error.HTTPError as e:
            return dict(json.loads(e.read()), res=e.code)
        except OSError as e:
            return {"res": 0, "msg": f"no answer ({e})"}

    def start(self):
        self.stop()
        with open(os.path.join(self.root, ".xLights"), "w") as f:
            f.write(CONFIG)
        with open(os.path.join(self.root, "xLights.log"), "a") as log:
            self.process = subprocess.Popen([self.binary, "-b", "-q", "-s", self.show], env=self.env, stdout=log, stderr=log)
        for _ in range(60):
            if self.run("getVersion", timeout=2)["res"] == 200:
                time.sleep(2)  # the show folder is still loading
                return
            time.sleep(1)
        sys.exit("xLights didn't start")

    def stop(self):
        if self.process is not None:
            self.process.kill()
            self.process.wait()

    def open_edited(self, name):
        """Open a sequence and leave it with an unsaved change."""
        reply = self.run("openSequence", seq=name, force="true", reload="true")
        assert reply["res"] == 200, reply
        reply = self.run("addTimingTrack", name="Unsaved")
        assert reply["res"] == 200, reply

    def open_name(self):
        return os.path.basename(self.run("getOpenSequence").get("fullseq", ""))

    def is_unsaved(self):
        return self.run("closeSequence")["res"] == 504

    def hashes(self, name):
        out = subprocess.run([self.binary, "--fseqhash", self.path(name)], env=self.env, capture_output=True, text=True).stdout
        return re.findall(r"^  model .*", out, re.M)


def expect(what, reply, code):
    assert reply["res"] == code, f"{what}: expected {code}, got {reply}"


def test_new_sequence_refusals_keep_the_edits(app):
    app.open_edited("effect_on.xsq")
    expect("no audio or length", app.run("newSequence", force="true"), 503)
    expect("missing audio", app.run("newSequence", force="true", mediaFile=app.path("missing.mp3")), 503)
    assert app.open_name() == "effect_on.xsq" and app.is_unsaved(), "the edits are gone"
    expect("with a length", app.run("newSequence", force="true", durationSecs=5), 200)


def test_check_sequence_keeps_the_edits(app):
    app.open_edited("effect_on.xsq")
    expect("another sequence", app.run("checkSequence", seq="effect_bars.xsq"), 409)
    expect("the open one", app.run("checkSequence", seq="effect_on.xsq"), 200)
    assert app.open_name() == "effect_on.xsq" and app.is_unsaved(), "the edits are gone"
    expect("another one, forced", app.run("checkSequence", seq="effect_bars.xsq", force="true"), 200)


def test_check_sequence_does_not_ask_to_save(app):
    # A row under the model's old name is renamed on opening, which marks the sequence changed.
    expect("renamed model", app.run("checkSequence", seq="renamed.xsq", promptIssues="true"), 200)


def test_check_sequence_on_a_backup_does_not_warn(app):
    expect("backup", app.run("checkSequence", seq="backup.xbkp"), 200)


def test_nothing_closes_the_sequence_during_a_check(app):
    app.open_edited("long.xsq")
    check, closes = {}, []

    def run_check():
        check.update(app.run("checkSequence", timeout=60, seq="long.xsq"))

    checking = threading.Thread(target=run_check)
    # The first yield is well inside the check, and a close sent before it is answered then.
    checking.start()
    time.sleep(0.05)
    while checking.is_alive():
        closes.append(app.run("closeSequence", force="true")["res"])
        if closes[-1] == 200:
            break
    checking.join()
    expect("check", check, 200)
    assert closes and closes[0] == 503, f"closeSequence during the check answered {closes}"


def test_check_sequence_lets_a_render_finish(app):
    expect("open", app.run("openSequence", seq="long.xsq", force="true"), 200)
    rendering = threading.Thread(target=app.run, args=("renderAll", 120))
    rendering.start()
    time.sleep(0.5)
    assert rendering.is_alive(), "the render was over before the check"
    expect("check", app.run("checkSequence", timeout=120, seq="long.xsq"), 200)
    rendering.join()
    expect("save", app.run("saveSequence", timeout=120), 200)
    after_check = app.hashes("long.fseq")
    expect("render", app.run("renderAll", timeout=120), 200)
    expect("save", app.run("saveSequence", timeout=120), 200)
    assert after_check and after_check == app.hashes("long.fseq"), "the check left the sequence partly rendered"


def test_a_forced_close_removes_the_autosave(app):
    backup = [app.path("effect_on.xbkp"), app.path("effect_on.xbkp.json")]
    for command in ({"cmd": "closeSequence"}, {"cmd": "newSequence", "durationSecs": 5}, {"cmd": "checkSequence", "seq": "effect_bars.xsq"}):
        app.open_edited("effect_on.xsq")
        for _ in range(100):
            if all(map(os.path.exists, backup)):
                break
            time.sleep(1)
        else:
            raise AssertionError("xLights didn't autosave")
        expect(command["cmd"], app.run(force="true", **command), 200)
        assert not os.path.exists(backup[0]), f"{command['cmd']} left the autosave"


def prepare_show(app):
    """Add what the tests need to the basic show: an alias, a backup and a long sequence."""
    # 100 x 100, so that the long sequence takes a second or more to render
    layout, found = re.subn(r'parm1="20" parm2="20"([^>]*name="Matrix") ?/>',
                            r'parm1="100" parm2="100"\1><Aliases><alias name="oldname:matrixold"/></Aliases></model>',
                            app.read("xlights_rgbeffects.xml"))
    assert found == 1, "no 20 x 20 Matrix in the test show"
    app.write("xlights_rgbeffects.xml", layout)
    app.write("renamed.xsq", app.read("effect_on.xsq").replace('name="Matrix"', 'name="MatrixOld"'))
    app.write("backup.xbkp", app.read("effect_on.xsq"))
    app.write("long.xsq", app.read("effect_butterfly.xsq").replace("2.000", "300.000").replace('endTime="2000"', 'endTime="300000"'))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--bin", required=True)
    parser.add_argument("--data", required=True)
    parser.add_argument("--filter", default="")
    args = parser.parse_args()
    app = App(args.bin, args.data)
    if app.run("getVersion", timeout=2)["res"] != 0:
        sys.exit(f"something already answers on port {PORT}")
    failed = 0
    try:
        prepare_show(app)
        for name, test in list(globals().items()):
            if not name.startswith("test_") or args.filter not in name:
                continue
            app.start()
            try:
                test(app)
                print(f"PASS {name}", flush=True)
            except AssertionError as e:
                failed += 1
                print(f"FAIL {name}: {e}", flush=True)
    finally:
        app.stop()
        shutil.rmtree(app.root, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
