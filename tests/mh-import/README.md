# Moving head import: synthetic regression cases

Regression suite for the moving head conversion of **Import Effects**
(`src-core/import_export/MovingHeadImport*`). Each case is a small generated
source show that reproduces one way sequence vendors wire up and drive moving
heads; `run.py` imports it into a generated target show through a real xLights
(`importSequence` with `movingHeads` and `auto`) and compares the rendered head
channels with the source's.

The unit tests (`tests/unit/core/test_mh_import.cpp`) check each rule of the
conversion on small shows. This suite is the other half: whole layouts, where a
rule that is right on its own can still leave heads dark.

`baseline.json` records what the importer **does**, not what it should do. Some
cases are recorded with heads that are dark or aim elsewhere; see *Known gaps*.

## Why synthetic

Vendor packages can't go in the repo. These cases copy nothing from them: every
model, name, timing, colour and move is written by `gen_cases.py`, and the
sequences are animations with no audio. What a case takes from a vendor is only
the *structure* that matters to the importer: head model type and attribute
format, channel map, motor setup, whether heads are driven by Moving Head
effects, DMX effects, line models whose nodes are head channels, submodels or
groups, and the row order. `cases.json` (generated) records each case's vendor
style, the pattern and what it guards.

## Cases

| Case | Style of | Guards |
|---|---|---|
| `ppd-dmx-pan-tilt` | PPD | legacy `DmxMovingHead3D` attributes, DMX pan/tilt conversion, intensity submodel On chases |
| `ppd-wide-moves` | PPD | pan wrap past ±180, over-the-top tilt, stepped tilt (`Reduce()` jumps), uniform submodel-group effect |
| `ppd-intensity-effects` | PPD | Twinkle / Color Wash / shimmer / timing-track VU Meter on one-node intensity submodels (Twinkle is a known limit) |
| `ppd-group-dmx` | PPD | DMX on the head group rendered per head, SingleStrand/Shimmer on the submodel group |
| `adv-wheel-mix` | Billy Idol / ZZ Top family | wheel head + fine channels + own dimmer next to R=G=B=W heads, square tilt |
| `jav-mh-effects-and-strips` | Jav | Moving Head effects per head and on a group, `@MH1:8` line models with node/strand/line effects below the heads |
| `bfl-strip-only` | BFL | everything through line models: pan fan from On levels, strand DMX curves, node dimmer chases |
| `bfl-strip-only-legacy3d` | BFL (2023) | the same behind legacy `DmxMovingHead3D` heads |
| `mls-strip-bars` | MLS | old `DmxMovingHead`, chained start channels, Bars on a dimmer line, 10 ms frames |
| `pps-old-mover` | PPS | reversed motors + a second default motor pair, dimmer = White channel, overlapping dimmer lines |
| `hhl-shutter-only-two-families` | HHL | shutter-only heads, two head families on the same channels |
| `vls-group-mh-4-heads` | VLS | 4 heads onto 8, group Moving Head effects, Color Wash / SingleStrand on a dimmer line, 20 ms |
| `vls-vu-timing-8-heads` | VLS | VU Meter timing events on a dimmer line using its own timing track |
| `shadow-lines-two-families` | Blinky | two head families with different channel maps, group DMX moves under line-model moves, 10 heads onto 8, 10 ms |
| `group-mh-layers` | SSL / IS | stacked group Moving Head layers, On fades on a dimmer line |
| `rotated-heads` | synthetic | source heads turned RotateY 90 / RotateZ 180 in their layout |
| `partial-moves` | synthetic | pan-only / tilt-only / colour-only Moving Head effects over a full move |
| `mh-over-dmx-base` | synthetic | dimmer and shutter from a base DMX layer under Moving Head effects (known gap) |
| `count-1-onto-8`, `count-2-onto-8` | synthetic | fewer source heads than targets: how heads are spread |
| `count-12-onto-8`, `count-16-onto-8` | synthetic | more than 8 source heads (fixture numbers 9-16 reuse MH1-8), picking 8 |
| `count-8-onto-2` | synthetic | 2-head target |
| `count-8-onto-16`, `count-16-onto-16` | synthetic | 16-head target (target fixtures 9-16 reuse MH1-8) |

The `count-*` cases share one choreography: per-head DMX moves that differ by
head (so a wrong pairing shows), a group Moving Head effect, a dimmer fade.

The targets mirror the QA show: Adv heads, MH-1 and MH-4 RGB with a dimmer, the
rest colour wheel, shutter 7, pan ±180, tilt ±90, plus its five line models
(`MH - Color`, `MH - Dimmers`, `MH - Pan`, `MH - Shutter`, `MH - Tilt`) that
vendor line-model effects map onto. `targets/qa8` has 8 heads (the default);
`qa2` and `qa16` have 2 and 16 (MH-9 and MH-12 RGB, fixtures reused past 8);
`qa8-heads-only` is `qa8` without the line models, so line-model effects have
to be converted onto the heads.

A case can be imported onto more than one target (`also_on` in `gen_cases.py`);
the extra runs are named `<case>--<target>`. The line-model cases (`jav-*`,
`bfl-strip-only`, `vls-*`, `group-mh-layers`) also run onto `qa8-heads-only`.

## Running

```bash
python gen_cases.py                 # writes work/ (git-ignored); run.py does this if work/ is empty
python run.py                       # every case, against xLights on port 49913
python run.py ppd-wide-moves        # one or more cases
python run.py --exe ../../xLights/x64/Release/xLights.exe   # start that build with -a, stop it after
python run.py --update              # accept the current results as baseline.json
```

- `--exe` starts that build on port 49913 with settings of its own in
  `work/home`, so yours are not read or changed. Without it, the xLights that is
  listening is used: its show folder is changed, and it may ask you to allow the edits.
- All cases take about ten minutes. Name the ones you need while working.
- `--save` keeps each imported sequence as `work/out/<case>/imported.xsq`.
- `pip install zstandard` (the head exports are zstd-compressed).
- Results: `work/out/<case>/cmp.txt` (table + import notes), `reply.json`, the
  per-head `.eseq` exports; `work/results.json` for all.

Cases whose heads are moved only by Moving Head effects have nothing to convert.
For those the suite checks just that no conversion is offered.

## Reading the numbers

Per mapped target head (`mhcompare.py`): lit frames (source dimmer > 0 and
shutter open vs target dimmer × colour > 0 and shutter open) and the frames that
differ (`miss`/`extra`); pan and tilt error p50/p95/max in degrees, measured as
movement around each head's own offset on the source's lit frames;
brightness difference p95/max. A flipped (over-the-top) move counts as a pan and
tilt error even though the beam points the same way.

`aim` is the angle in degrees between the source's beam and the target's beam in
the layout: each head's preview angles turned by its prop's rotation, with no
fitting. It is the number to read, except where the importer turned or mirrored
the moves to face the audience (it says so in the notes): there it is large on
purpose, and pan and tilt are the ones to read. A move that is wider than the
head can go waits at the limit, which also shows as a large error.

`run.py` compares with `baseline.json` and calls a head *worse* when pan/tilt
p95 grows by more than 5°, missed/extra lit frames by more than 20, or
brightness p95 by more than 20, or when the head mapping changes. Exit code 1 on
any worse head. After an intended change, check the cases that moved and run
`--update`.

## Known gaps

Recorded in the baseline as they are. When one is fixed, `run.py` lists the heads
as *better*; then run `--update`.

- `mh-over-dmx-base`: every head is dark. The source aims its heads with Moving
  Head effects, and a DMX effect on the layer below holds the dimmer and shutter
  open. That light is not carried over.
- `adv-wheel-mix`: heads that use one channel for all their colors and are dimmed
  by a submodel on it lose their dimming. The RGB head following one (MH-4) stays
  dark and the color wheel heads stay on.
- `bfl-strip-only`, `bfl-strip-only-legacy3d`: 108 of 588 lit frames are dark on
  every head, and no note says so.
- `hhl-shutter-only-two-families`, MH-5..8: not a gap. The source heads' dimmer
  can't be told from their layout, so the comparison counts them as never lit.

## Adding a case

Add a function decorated with `@case(...)` in `gen_cases.py`: build the source
layout with `Layout` (`head`, `strip`, `group`) and add effects to the
`Sequence` it is given (`S.add(row, effect, settings, start, end, layer)`, where
a row is a model or group, `Model/Sub` for a submodel, `Line#0` for a strand and
`Line#0.3` for a node). Keep names and moves generic; take only the wiring from
the package that showed the problem. Then `python run.py <case> --update`.
