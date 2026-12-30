#!/usr/bin/env bash
# Automation harness: drive a running xLights over /xlDoAutomation and check what the
# commands do to the open sequence. That code is in src-ui-wx, which the Catch2 tests
# can't link.
#
#   tests/automation/run.sh --bin <xLights binary> [--data <xLights-test-data dir>]
#                           [--filter <substring>] [--keep] [--junit <file>]
#
# Linux only, on a display (xvfb-run). Each case starts its own xLights on port B, with a
# scratch home and a scratch copy of the basic show. They are deleted on exit; --keep leaves
# the last case's.
# A command that waits on a dialog gets no answer, and fails after 20 seconds.
# --junit <file> writes a JUnit XML report, one testcase per case below.
#
# Exit 0 = all passed; 1 = a case failed; 2 = setup error.
set -u
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BIN=""; DATA="${XL_TEST_DATA:-}"; FILTER=""; KEEP=0; JUNIT=""
while [ $# -gt 0 ]; do
    case "$1" in
        --bin) BIN="$2"; shift 2;;
        --data) DATA="$2"; shift 2;;
        --filter) FILTER="$2"; shift 2;;
        --keep) KEEP=1; shift;;
        --junit) JUNIT="$2"; shift 2;;
        *) echo "unknown argument: $1" >&2; exit 2;;
    esac
done
[ "$(uname)" = "Linux" ] || { echo "Linux only: elsewhere xLights would use your own settings" >&2; exit 2; }
[ -x "$BIN" ] || { echo "--bin <xLights executable> is required" >&2; exit 2; }
BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")"
if [ -z "$DATA" ]; then
    for d in "$HERE/../../../xLights-test-data" "$HOME/working/xLights-test-data"; do
        [ -d "$d/shows/basic" ] && DATA="$d" && break
    done
fi
SRC="$DATA/shows/basic"
[ -d "$SRC" ] || { echo "test show not found: $SRC (use --data)" >&2; exit 2; }

URL="http://127.0.0.1:49914/xlDoAutomation"
APP=""; CODE=""; BODY=""; MSG=""

# Stops only the xLights started here; its death also ends any request still waiting on it.
stop_app() {
    [ -n "$APP" ] || return 0
    kill -9 "$APP" 2>/dev/null
    wait 2>/dev/null
    APP=""
}
cleanup() {
    stop_app
    if [ $KEEP -eq 1 ]; then
        echo "NOTICE: --keep given; scratch left in $WORK -- delete it when done: rm -rf '$WORK'" >&2
    else
        rm -rf "$WORK"
    fi
}
WORK="$(mktemp -d "${XL_TEST_WORK:-${TMPDIR:-/tmp}}/xlights-automation-tests.XXXXXX")" || exit 2
trap cleanup EXIT
SHOW="$WORK/home/show"

# xLights keeps its settings under these, so point them all away from the user's own.
unset XDG_CONFIG_HOME XDG_DATA_HOME XDG_STATE_HOME XDG_CACHE_HOME
export HOME="$WORK/home" SDL_AUDIODRIVER=dummy

# Sends one command; leaves the HTTP status in CODE (000 = no answer) and the reply in BODY.
call() { # [-t seconds] cmd [name=value ...]
    local limit=20 json reply p
    if [ "$1" = "-t" ]; then limit="$2"; shift 2; fi
    json="{\"cmd\":\"$1\""; shift
    for p in "$@"; do json="$json,\"${p%%=*}\":\"${p#*=}\""; done
    reply="$(curl -s --noproxy '*' -m "$limit" -w '\n%{http_code}' -H 'Content-Type: application/json' -d "$json}" "$URL")"
    CODE="${reply##*$'\n'}"; BODY="${reply%$'\n'*}"
}
fail() { MSG="$*"; return 1; }
expect() { # status what
    [ "$CODE" = "$1" ] && return 0
    if [ "$CODE" = "000" ]; then fail "$2: expected $1, got no answer"
    else fail "$2: expected $1, got $CODE $BODY"; fi
}

start_app() { # [VAR=value ...] for its environment
    # Fresh for every case: xLights offers to recover what a killed one had autosaved.
    rm -rf "$HOME" && mkdir "$HOME" && cp -R "$WORK/show" "$SHOW" || return 1
    printf '%s\n' AutoSaveInterval=1 AutomationEditApproval=2 xLightsBackupOnLaunch=0 \
        xLightsUserEmail=noone@nowhere.xlights.org MinTipLevel=Off xLightsRenderOnSave="$RENDER_ON_SAVE" \
        xLightsSaveFseqOnSave="$SAVE_FSEQ_ON_SAVE" >"$HOME/.xLights"
    env "$@" "$BIN" -b -q -s "$SHOW" >>"$WORK/xLights.log" 2>&1 &
    APP=$!
    for _ in $(seq 60); do
        call -t 2 getVersion
        [ "$CODE" = "200" ] && { sleep 2; return 0; } # the show folder is still loading
        kill -0 "$APP" 2>/dev/null || break
        sleep 1
    done
    echo "xLights didn't start; the end of its output:" >&2
    tail -20 "$WORK/xLights.log" >&2
    return 1
}

open_edited() { # sequence: open it and leave it with an unsaved change
    call openSequence seq="$1" force=true reload=true; expect 200 "open $1" || return 1
    call addTimingTrack name=Unsaved; expect 200 "edit $1"
}
still_edited() { # sequence: it is still the open one, and closing it is refused
    call getOpenSequence
    [[ "$BODY" == *"/$1\""* ]] || { fail "$1 is no longer open: $BODY"; return 1; }
    call closeSequence; expect 504 "the unsaved changes are gone; closing without force"
}
rendered_and_saved() { # sequence: open it, render it and save it with its fseq
    call openSequence seq="$1"; expect 200 "open $1" || return 1
    call -t 60 renderAll; expect 200 "render $1" || return 1
    call saveSequence; expect 200 "save $1"
}
rendered() { # true|false: whether the frames of the open sequence count as rendered; else none are exported
    call exportModel model=Matrix format=fseq filename="$SHOW/exported.fseq"
    if [ "$1" = true ]; then expect 200 "export of rendered frames"; else expect 503 "export of dark or old frames"; fi
}
wait_for_autosave() { # file
    local deadline=$((SECONDS+100))
    until [ -e "$1" ] && [ -e "$1.json" ]; do
        [ $SECONDS -lt $deadline ] || { fail "xLights didn't autosave"; return 1; }
        sleep 0.2
    done
}
hashes() { "$BIN" --fseqhash "$SHOW/$1" 2>/dev/null | grep '^  model '; }

test_new_sequence_refusals_keep_the_edits() {
    open_edited effect_on.xsq || return 1
    call newSequence force=true; expect 503 "no audio or length" || return 1
    call newSequence force=true mediaFile="$SHOW/missing.mp3"; expect 503 "missing audio" || return 1
    still_edited effect_on.xsq || return 1
    call newSequence force=true durationSecs=5; expect 200 "with a length"
}

test_check_sequence_keeps_the_edits() {
    open_edited effect_on.xsq || return 1
    call checkSequence seq=effect_bars.xsq; expect 409 "another sequence" || return 1
    call checkSequence seq=effect_on.xsq; expect 200 "the open one" || return 1
    still_edited effect_on.xsq || return 1
    call checkSequence seq=effect_bars.xsq force=true; expect 200 "another one, forced"
}

test_run_script_runs_lua_and_python() {
    echo 'RunCommand("newSequence", { durationSecs = "5" })' >"$SHOW/make.lua"
    call runScript filename="$SHOW/make.lua"; expect 200 "a Lua script" || return 1
    call getOpenSequence; expect 200 "the Lua script's sequence" || return 1
    printf '%s\n' 'import xlights' 'xlights.RunCommand("addTimingTrack", name="Inner")' >"$SHOW/inner.py"
    # The outer script must still be able to use xLights after the inner one ends.
    printf '%s\n' 'import os, sys, xlights' \
        'xlights.RunCommand("runScript", filename=os.path.join(xlights.ShowFolder, "inner.py"))' \
        'xlights.RunCommand("addTimingTrack", name="Outer")' 'sys.exit(0)' >"$SHOW/outer.PY"
    call runScript filename="$SHOW/outer.PY"; expect 200 "a Python script that runs another" || return 1
    call getTimingTracks; expect 200 "the timing tracks" || return 1
    [[ "$BODY" == *'"Inner"'* ]] || { fail "the inner script did nothing: $BODY"; return 1; }
    [[ "$BODY" == *'"Outer"'* ]] || { fail "the outer script lost xLights: $BODY"; return 1; }
    echo 'raise SystemExit(3)' >"$SHOW/bad.py"
    call runScript filename="$SHOW/bad.py"; expect 503 "a script that fails"
}

test_export_video_preview_refuses_bad_options() {
    call openSequence seq=effect_on.xsq; expect 200 "open" || return 1
    call exportVideoPreview look=bright; expect 400 "an unknown look" || return 1
    call exportVideoPreview look=vivid glowSize=50; expect 400 "a glow that is too large" || return 1
    call exportVideoPreview lightSize=big; expect 400 "a light size that isn't a number" || return 1
    call exportVideoPreview range=wide; expect 400 "an unknown range"
}

test_check_sequence_does_not_ask_to_save() {
    # A row under the model's old name is renamed on opening, which marks the sequence changed.
    call checkSequence seq=renamed.xsq promptIssues=true; expect 200 "renamed model"
}

test_check_sequence_on_a_backup_does_not_warn() {
    call checkSequence seq=backup.xbkp; expect 200 "backup"
}

test_open_sequence_forced_does_not_ask_to_save() {
    open_edited effect_on.xsq || return 1
    call openSequence seq=effect_bars.xsq promptIssues=true; expect 409 "without force" || return 1
    call openSequence seq=effect_bars.xsq promptIssues=true force=true; expect 200 "forced"
}

test_a_backup_is_opened_when_its_sequence_is_there() {
    cp "$SHOW/effect_on.xsq" "$SHOW/effect_on.xbkp" || return 1
    call openSequence seq=effect_on.xbkp; expect 200 "backup" || return 1
    [[ "$BODY" == *"/effect_on.xbkp\""* ]] || fail "another file was opened: $BODY"
}

test_nothing_closes_the_sequence_during_a_batch_render() {
    local rendering command
    call -t 120 batchRender seqs_0=long.xsq seqs_1=long.xsq seqs_2=long.xsq seqs_3=long.xsq seqs_4=long.xsq &
    rendering=$!
    for command in "closeSequence force=true" "newSequence force=true durationSecs=5" "checkSequence seq=effect_on.xsq" "openSequence seq=effect_on.xsq"; do
        # Only the batch's own refusal counts: a 503 also means that no sequence is open yet,
        # or that the batch is between two sequences.
        while :; do
            # shellcheck disable=SC2086 # the command and its parameters are separate words
            call $command
            [[ "$BODY" == *"batch render is running"* ]] && break
            expect 503 "$command" || return 1
            kill -0 "$rendering" 2>/dev/null || { fail "the batch ended without refusing $command"; return 1; }
            sleep 0.02
        done
        expect 503 "$command" || return 1
    done
    wait "$rendering"
}

test_nothing_closes_the_sequence_during_a_check() {
    local checking first=""
    open_edited long.xsq || return 1
    { call -t 60 checkSequence seq=long.xsq; printf '%s\n%s' "$CODE" "$BODY" >"$WORK/check"; } &
    checking=$!
    # The first yield is well inside the check, and a close sent before it is answered then.
    sleep 0.05
    while kill -0 "$checking" 2>/dev/null; do
        call closeSequence force=true
        [ -n "$first" ] || first="$CODE"
        [ "$CODE" = "200" ] && break
    done
    wait "$checking"
    CODE="$(head -n 1 "$WORK/check")"; BODY="$(tail -n +2 "$WORK/check")"
    expect 200 "check" || return 1
    [ "$first" = "503" ] || fail "closeSequence during the check: expected 503, got ${first:-no chance to try}"
}

test_check_sequence_lets_a_render_finish() {
    local rendering after_check
    call openSequence seq=long.xsq force=true; expect 200 "open" || return 1
    call -t 120 renderAll &
    rendering=$!
    sleep 0.5
    kill -0 "$rendering" 2>/dev/null || { fail "the render was over before the check"; return 1; }
    call -t 120 checkSequence seq=long.xsq; expect 200 "check" || return 1
    wait "$rendering"
    call -t 120 saveSequence; expect 200 "save" || return 1
    after_check="$(hashes long.fseq)"
    call -t 120 renderAll; expect 200 "render" || return 1
    call -t 120 saveSequence; expect 200 "save" || return 1
    [ -n "$after_check" ] || { fail "no hashes for long.fseq"; return 1; }
    [ "$after_check" = "$(hashes long.fseq)" ] || fail "the check left the sequence partly rendered"
}

test_a_forced_close_removes_the_autosave() {
    local backup="$SHOW/effect_on.xbkp" command
    for command in "closeSequence" "newSequence durationSecs=5" "checkSequence seq=effect_bars.xsq"; do
        open_edited effect_on.xsq || return 1
        wait_for_autosave "$backup" || return 1
        # shellcheck disable=SC2086 # the command and its parameters are separate words
        call $command force=true; expect 200 "$command" || return 1
        [ ! -e "$backup" ] || { fail "$command left the autosave"; return 1; }
    done
}

test_a_forced_close_removes_the_autosave_of_an_unsaved_sequence() {
    local backup="$SHOW/__.xbkp"
    call newSequence durationSecs=5; expect 200 "new" || return 1
    call addTimingTrack name=Unsaved; expect 200 "edit" || return 1
    wait_for_autosave "$backup" || return 1
    call closeSequence force=true; expect 200 "close" || return 1
    [ ! -e "$backup" ] || fail "the autosave was left"
}

test_a_save_keeps_an_fseq_that_could_not_be_loaded() {
    local fseq="$SHOW/effect_on.fseq" copy="$SHOW/copied.fseq"
    echo "not an fseq" >"$fseq"
    cp "$fseq" "$WORK/damaged"
    echo "of another sequence" >"$copy"
    call openSequence seq=effect_on.xsq; expect 200 "open" || return 1
    [[ "$BODY" == *"without its saved render"* ]] || { fail "opening didn't say that the fseq was not loaded: $BODY"; return 1; }
    call exportModel model=Matrix format=fseq filename="$SHOW/exported.fseq"; expect 503 "export of blank frames" || return 1
    call saveSequence; expect 200 "save" || return 1
    [[ "$BODY" == *"not updated"* ]] || { fail "the save didn't say that the fseq was kept: $BODY"; return 1; }
    cmp -s "$fseq" "$WORK/damaged" || { fail "the save replaced the fseq"; return 1; }
    call saveSequence seq=copied.xsq; expect 200 "save as" || return 1
    cmp -s "$copy" "$WORK/damaged" || { fail "the new name has another sequence's fseq"; return 1; }
    call -t 60 renderAll; expect 200 "render" || return 1
    call saveSequence; expect 200 "save after the render" || return 1
    [[ "$BODY" != *"not updated"* ]] || { fail "the fseq was kept after a full render: $BODY"; return 1; }
    [ -n "$(hashes copied.fseq)" ] || { fail "no fseq after the render"; return 1; }
    call exportModel model=Matrix format=fseq filename="$SHOW/exported.fseq"; expect 200 "export after the render"
}

test_a_save_keeps_the_fseq_when_its_frames_were_not_read() {
    local fseq="$SHOW/effect_on.fseq"
    rendered_and_saved effect_on.xsq || return 1
    cp "$fseq" "$WORK/good" || return 1
    call openSequence seq=effect_on.xsq reload=true fseq=false; expect 200 "open without the frames" || return 1
    [[ "$BODY" == *'"framesRead":false'* ]] || { fail "opening didn't say that the frames were not read: $BODY"; return 1; }
    rendered false || return 1
    call saveSequence; expect 200 "save before the render" || return 1
    [[ "$BODY" == *"not updated"* ]] || { fail "the save didn't say that the fseq was kept: $BODY"; return 1; }
    cmp -s "$fseq" "$WORK/good" || { fail "the save replaced the fseq with dark frames"; return 1; }
    call openSequence seq=effect_on.xsq reload=true; expect 200 "open what was saved" || return 1
    rendered false || return 1
    call -t 60 renderAll; expect 200 "render" || return 1
    rendered true || return 1
    rm "$fseq"
    call saveSequence; expect 200 "save after the render" || return 1
    "$BIN" --fseqcmp "$fseq" "$WORK/good" >/dev/null 2>&1 || fail "the render differs from the one saved before"
}

test_the_fseq_is_read_unless_told_not_to() {
    local value
    rendered_and_saved effect_on.xsq || return 1
    for value in "" null true 1; do
        call openSequence seq=effect_on.xsq reload=true fseq="$value"; expect 200 "open with fseq=$value" || return 1
        [[ "$BODY" != *framesRead* && "$BODY" != *'"msg"'* ]] || { fail "fseq=$value skipped the frames: $BODY"; return 1; }
        rendered true || return 1
    done
    # One of under 30 s, the length of a new sequence, is dropped either way.
    mv "$SHOW/effect_on.fseq" "$SHOW/short_only.fseq" || return 1
    call openSequence seq=short_only.fseq fseq=false; expect 200 "open a short fseq with no sequence" || return 1
    [[ "$BODY" != *framesRead* && "$BODY" != *'"msg"'* ]] || { fail "a render was asked for that has nothing to render: $BODY"; return 1; }
    call closeSequence force=true; expect 200 "close it" || return 1
    rendered_and_saved long.xsq || return 1
    mv "$SHOW/long.fseq" "$SHOW/frames_only.fseq" || return 1
    call openSequence seq=frames_only.fseq fseq=false; expect 200 "open an fseq with no sequence" || return 1
    [[ "$BODY" != *framesRead* ]] || { fail "frames that no render can replace were not read: $BODY"; return 1; }
    open_edited effect_on.xsq || return 1
    call openSequence seq=effect_on.xsq reload=true force=true fseq=maybe; expect 400 "a mistyped fseq" || return 1
    still_edited effect_on.xsq
}

test_a_save_without_the_fseq_leaves_it_out_of_date() {
    local fseq="$SHOW/effect_on.fseq"
    call openSequence seq=effect_on.xsq; expect 200 "open" || return 1
    call -t 60 renderAll; expect 200 "render" || return 1
    call saveSequence fseq=false; expect 200 "save" || return 1
    [[ "$BODY" == *'"fseqWritten":false'* ]] || { fail "the save didn't say that it wrote no fseq: $BODY"; return 1; }
    [ ! -e "$fseq" ] || { fail "the fseq was written"; return 1; }
    call saveSequence; expect 200 "full save" || return 1
    cp "$fseq" "$WORK/good" || { fail "the full save wrote no fseq"; return 1; }
    call addTimingTrack name=Later; expect 200 "edit" || return 1
    call saveSequence fseq=false; expect 200 "save" || return 1
    cmp -s "$fseq" "$WORK/good" || { fail "the fseq was written"; return 1; }
    call closeSequence; expect 200 "close without unsaved changes" || return 1
    # Whichever of the two files is newer.
    touch "$fseq"
    call openSequence seq=effect_on.xsq; expect 200 "open again" || return 1
    rendered false || return 1
    call uploadSequence ip=127.0.0.1 seq=effect_on.xsq media=false format=v2std; expect 503 "upload of old frames" || return 1
    [[ "$BODY" == *"older than the sequence"* ]] || { fail "the upload was refused for another reason: $BODY"; return 1; }
    call saveSequence; expect 200 "save before the render" || return 1
    cmp -s "$fseq" "$WORK/good" || { fail "the save wrote old frames as those of the sequence"; return 1; }
    call openSequence seq=effect_on.xsq reload=true; expect 200 "open after that save" || return 1
    rendered false || return 1
    rendered_and_saved effect_on.xsq || return 1
    ! cmp -s "$fseq" "$WORK/good" || { fail "the save after the render kept the old fseq"; return 1; }
    call openSequence seq=effect_on.xsq reload=true; expect 200 "open the rendered one" || return 1
    rendered true
}

test_a_save_without_the_fseq_under_a_new_name() {
    local copy="$SHOW/copied.fseq"
    rendered_and_saved effect_on.xsq || return 1
    call openSequence seq=effect_on.xsq reload=true fseq=false; expect 200 "open without the frames" || return 1
    call saveSequence seq=copied.xsq fseq=false; expect 200 "save as" || return 1
    [ ! -e "$copy" ] || { fail "the fseq was written"; return 1; }
    call saveSequence; expect 200 "full save before the render" || return 1
    cmp -s "$copy" "$SHOW/effect_on.fseq" || { fail "the new name has no copy of the saved render"; return 1; }
    call openSequence seq=copied.xsq reload=true; expect 200 "open the new name" || return 1
    rendered false || return 1
    call openSequence seq=effect_on.xsq; expect 200 "open the old name" || return 1
    rendered true
}

test_the_fseq_of_the_new_name_stays_out_of_date_with_fseq_on_save_off() {
    call -t 60 batchRender seqs_0=effect_on.xsq seqs_1=effect_butterfly.xsq; expect 200 "batch render" || return 1
    call openSequence seq=effect_on.xsq; expect 200 "open" || return 1
    call saveSequence seq=effect_butterfly.xsq fseq=false; expect 200 "save as" || return 1
    call addTimingTrack name=Later; expect 200 "edit" || return 1
    call saveSequence; expect 200 "save by the settings" || return 1
    call openSequence seq=effect_butterfly.xsq reload=true; expect 200 "open the new name" || return 1
    rendered false || return 1
    # Also when only the open left the fseq out.
    call -t 60 batchRender seqs_0=effect_bars.xsq; expect 200 "another batch render" || return 1
    call openSequence seq=effect_on.xsq fseq=false; expect 200 "open without the frames" || return 1
    call saveSequence seq=effect_bars.xsq; expect 200 "save as by the settings" || return 1
    call openSequence seq=effect_bars.xsq reload=true; expect 200 "open that name" || return 1
    rendered false || return 1
    # Once it was written again, a save by the settings doesn't touch it.
    call -t 60 batchRender seqs_0=effect_bars.xsq; expect 200 "render it again" || return 1
    call openSequence seq=effect_bars.xsq; expect 200 "open the rendered one" || return 1
    call saveSequence; expect 200 "save by the settings again" || return 1
    call openSequence seq=effect_bars.xsq reload=true; expect 200 "open it once more" || return 1
    rendered true
}

test_a_batch_render_after_a_save_without_the_fseq() {
    rendered_and_saved effect_on.xsq || return 1
    call saveSequence fseq=false; expect 200 "save" || return 1
    call openSequence seq=effect_on.xsq reload=true; expect 200 "open" || return 1
    rendered false || return 1
    call -t 60 batchRender seqs_0=effect_on.xsq; expect 200 "batch render" || return 1
    call openSequence seq=effect_on.xsq; expect 200 "open after the batch render" || return 1
    rendered true
}

test_render_on_save_is_left_out_with_the_fseq() {
    rm -f "$SHOW/long.fseq"
    call openSequence seq=long.xsq; expect 200 "open" || return 1
    call saveSequence fseq=false; expect 200 "save" || return 1
    sleep 5
    [ ! -e "$SHOW/long.fseq" ] || { fail "the save rendered and wrote the fseq"; return 1; }
    call -t 120 saveSequence; expect 200 "full save" || return 1
    [ -n "$(hashes long.fseq)" ] || { fail "the full save wrote no fseq"; return 1; }
    call saveSequence fseq=false; expect 200 "save" || return 1
    call openSequence seq=long.xsq reload=true; expect 200 "open again" || return 1
    rendered false || return 1
    call -t 120 saveSequence; expect 200 "save that renders" || return 1
    call openSequence seq=long.xsq reload=true; expect 200 "open what it wrote" || return 1
    rendered true
}

test_render_on_save_answers_once_the_fseq_is_written() {
    local saved
    rm -f "$SHOW/long.fseq"
    call openSequence seq=long.xsq; expect 200 "open" || return 1
    call -t 120 saveSequence; expect 200 "save" || return 1
    saved="$(hashes long.fseq)"
    [ -n "$saved" ] || { fail "no fseq when the save was answered"; return 1; }
    sleep 5
    [ "$saved" = "$(hashes long.fseq)" ] || fail "the fseq was still being written"
}

# What the cases need beyond the basic show: a model with an old name, a backup, and a
# sequence that takes a second or more to render (300 s on a 100 x 100 matrix).
cp -R "$SRC" "$WORK/show" || exit 2
sed -E 's|parm1="20" parm2="20"([^>]*name="Matrix") ?/>|parm1="100" parm2="100"\1><Aliases><alias name="oldname:matrixold"/></Aliases></model>|' \
    "$SRC/xlights_rgbeffects.xml" >"$WORK/show/xlights_rgbeffects.xml"
[ "$(grep -c 'oldname:matrixold' "$WORK/show/xlights_rgbeffects.xml")" = "1" ] || { echo "no 20 x 20 Matrix in the test show" >&2; exit 2; }
sed 's/name="Matrix"/name="MatrixOld"/g' "$SRC/effect_on.xsq" >"$WORK/show/renamed.xsq"
cp "$SRC/effect_on.xsq" "$WORK/show/backup.xbkp"
sed -e 's/2\.000/300.000/g' -e 's/endTime="2000"/endTime="300000"/g' "$SRC/effect_butterfly.xsq" >"$WORK/show/long.xsq"

CASES="$(declare -F | awk '{print $3}' | grep '^test_' | grep -F -- "$FILTER")"
[ -n "$CASES" ] || { echo "no cases match '$FILTER'" >&2; exit 2; }
call -t 2 getVersion
[ "$CODE" = "000" ] || { echo "something already answers on $URL" >&2; exit 2; }

xesc() { sed -e 's/&/\&amp;/g' -e 's/</\&lt;/g' -e 's/>/\&gt;/g' -e 's/"/\&quot;/g'; }
NTEST=0; NFAIL=0; T0=$SECONDS
result() { # name seconds [failure]
    NTEST=$((NTEST+1))
    if [ $# -eq 2 ]; then
        echo "PASS $1 ($2 s)"
        printf '    <testcase classname="automation" name="%s" time="%s"/>\n' "$1" "$2" >>"$WORK/cases.xml"
    else
        NFAIL=$((NFAIL+1))
        echo "FAIL $1: $3"
        printf '    <testcase classname="automation" name="%s" time="%s"><failure message="%s"/></testcase>\n' \
            "$1" "$2" "$(printf %s "$3" | tr '\n' ' ' | xesc)" >>"$WORK/cases.xml"
    fi
}
report() {
    echo "$((NTEST-NFAIL)) of $NTEST passed in $((SECONDS-T0)) s"
    [ -n "$JUNIT" ] || return 0
    mkdir -p "$(dirname "$JUNIT")"
    {
        echo '<?xml version="1.0" encoding="UTF-8"?>'
        printf '<testsuites>\n  <testsuite name="automation" tests="%s" failures="%s" errors="0" skipped="0" time="%s">\n' "$NTEST" "$NFAIL" "$((SECONDS-T0))"
        cat "$WORK/cases.xml"
        printf '  </testsuite>\n</testsuites>\n'
    } >"$JUNIT"
    echo "wrote $JUNIT"
}

for name in $CASES; do
    T1=$SECONDS
    # Only these cases wait for an autosave; in the others it would be a surprise.
    APP_ENV=()
    [[ "$name" == *autosave* ]] && APP_ENV=(XL_AUTOSAVE_SECONDS=1)
    RENDER_ON_SAVE=0
    [[ "$name" == test_render_on_save* ]] && RENDER_ON_SAVE=1
    SAVE_FSEQ_ON_SAVE=1
    [[ "$name" == *fseq_on_save_off* ]] && SAVE_FSEQ_ON_SAVE=0
    # In the report too: the nightly only looks there.
    start_app ${APP_ENV[@]+"${APP_ENV[@]}"} || { result "$name" $((SECONDS-T1)) "xLights didn't start"; report; exit 2; }
    MSG=""; T1=$SECONDS
    if "$name"; then result "$name" $((SECONDS-T1)); else result "$name" $((SECONDS-T1)) "$MSG"; fi
    stop_app
done
report
[ $NFAIL -eq 0 ]
