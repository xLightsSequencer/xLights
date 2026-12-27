# AGENTS.md — xLights Developer Guide

Single source of truth for AI agents working on the xLights codebase.

---

## 1. Project Overview

xLights is a cross-platform (Windows/macOS/Linux) C++20 show sequencer for
controlling lighting via USB/DMX/sACN/ArtNet/DDP. Built on wxWidgets 3.4
(custom fork: `xLightsSequencer/wxWidgets`).

**Minimum supported platforms:** macOS 12 (Monterey), Linux (Debian 12 /
Ubuntu 24.04), Windows 8.

### Repository layout

| Directory | Purpose |
|---|---|
| `src-core/` | wx-free C++ core — linked by **both** desktop and iPad |
| `src-ui-wx/` | wxWidgets desktop UI (Windows/macOS/Linux) |
| `src-iPad/` | SwiftUI iPad app + ObjC++ bridge layers |
| `macOS/` | Xcode project at `macOS/xLights.xcodeproj` |
| `xLights/` | Build system files (.cbp, .vcxproj, etc.) |
| `plans/platform-parity/` | Per-theme parity scorecards (see §3) |
| `ci_scripts/` | Include-boundary checks, CI tooling |
| `xlDo/` | Remaining sub-app in this repo |
| `common/` | Shared code (ARC-enabled `.mm` files) |

### The iPad app

This repo also contains the **iPad app** (SwiftUI, iOS 26+). It is **not a
port** — it's a second UI that shares the same wx-free C++ core (`src-core/`),
render engine, effect manager, sequence file/elements, and audio manager as the
desktop. The iPad app has **shipped to the App Store** and is now in
desktop-parity / ongoing-update mode (beyond MVP). Status and per-theme parity
plans live in [`iPad-xLights-Plan.md`](iPad-xLights-Plan.md) and
[`plans/platform-parity/`](plans/platform-parity/) (see §3).

### Companion apps

xSchedule, xCapture, xFade, xScanner live in their own repos under
`xLightsSequencer` on GitHub; `xlDo/` is the only sub-app in this repo.

---

## 2. Architecture Layers

### Core (`src-core/`) — wx-free, shared by both apps

| Package | Description |
|---|---|
| `effects/` | `FooEffect.cpp` per effect (render logic, `adjustSettings` migration). All inherit `RenderableEffect`. Desktop setting panels are UI, not core: most are built by `src-ui-wx/effectpanels/JsonEffectPanel` from `resources/effectmetadata/*.json`; a few effects have a hand-written `FooPanel.cpp` there. |
| `models/` | 20+ model types + 9 DMX models. All inherit `Model`. |
| `outputs/` | Protocol handlers + controller connection config (sACN, ArtNet, DDP, USB, etc.) |
| `controllers/` | Vendor upload handlers (Falcon, FPP, WLED, etc.) |
| `media/` | Audio decode/encode/playback. `AudioManager` with abstract `IAudioDecoder`/`IAudioOutput`. Apple: AudioToolbox (decode) + AVAudioEngine (playback). Linux/Windows: FFmpeg + SDL2. Also `xLightsVamp` (VAMP analysis), `AudioLoader` (FFmpeg loader). |
| `render/` | Rendering engine. `SequenceMedia.cpp` manages image cache/embed (`.xsq` base64 or external refs), resolves paths via `FixFile()`. `xLightsShowContext` is the wx-free show-state base (models/outputs/effects/sequence/render engine) that `xLightsFrame`, `iPadRenderContext`, and `HeadlessRenderContext` all derive from; `LoadSequenceElements` is the shared sequence-open path. `HeadlessRenderContext` powers `--headless` render (see §4). |
| `graphics/` | wx-free GPU abstraction (see below). |
| `discovery/` | Controller/output discovery data structures + API. |
| `XmlSerializer/` | XML (de)serialization for models, objects, RGB effects. Includes GDTF parser. Must not depend on wx/UI. |
| `lyrics/`, `utils/` | `utils/Color.h` (`xlColor`), `utils/FloatChecks.h` (`xl::isnan`/`isinf`/`isfinite`), etc. |

Entry points are in the desktop UI layer: `src-ui-wx/xLightsApp.cpp` (wxApp) →
`src-ui-wx/xLightsMain.cpp` (`xLightsFrame`, the main window).

**Core rule — strictly enforced:** Nothing in `src-core/` may include anything
from `src-ui-wx/`, `src-ui*/`, or any `wx/…` header — public headers and `.cpp`
alike. The goal: `src-core/` compiles and links without wxWidgets so the iPad
app (and any future non-wx host) reuses it unchanged. Enforced by
`ci_scripts/check_core_include_boundaries.sh` over these packages: `discovery/`,
`graphics/`, `lyrics/`, `media/`, `render/`, `effects/`, `models/`, `outputs/`,
`controllers/`, `utils/`, `XmlSerializer/`. New violations are blocked in strict
mode; approved exceptions live in `ci_scripts/include_policy_allowlist.txt`.

**`src-core/graphics/` — wx-free graphics abstraction:**

| Header | Role |
|---|---|
| `xlGraphicsContext.h` | Abstract GPU context — no wx types, no window pointer; pass context (e.g. `IModelPreview*`) via `setContextualValue`/`getContextualValue` |
| `xlGraphicsAccumulators.h` | Geometry/vertex accumulator interfaces |
| `IModelPreview.h` | wx-free pure-virtual model-preview interface (used by `models/`, `effects/`) |
| `xlFontInfo.h` | Font metadata using `xlImage` (no wxImage in public API) |
| `../utils/xlImage.h` | wx-free RGBA pixel class (lives in `utils/`, not `graphics/`) |
| `xlMesh.h/.cpp` | 3D mesh loading (std::filesystem, no wx) |

### Desktop UI (`src-ui-wx/`) — wxWidgets

| Component | Description |
|---|---|
| `xLightsApp.cpp` | wxApp entry point |
| `xLightsMain.cpp` | `xLightsFrame` — the main window |
| `sequencer/` | Timeline UI: `MainSequencer` widget, effect grid, layers, undo manager |
| `tabSequencer.cpp` | Sequencer event handlers on `xLightsFrame` |
| `graphics/` | wx-dependent canvas impls — **NOT core**: OpenGL (`opengl/xlGLCanvas`, `xlOGL3GraphicsContext`), Metal (`metal/xlMetalCanvas.mm`; the Metal graphics context itself is core — `src-core/graphics/metal/xlMetalGraphicsContext.mm`). `xlGraphicsBase.h` selects Metal vs OpenGL at compile time and defines `GRAPHICS_BASE_CLASS`. |
| `shared/utils/wxUtilities.h` | wx↔core conversion helpers (`wxImageToXlImage`, `wxImagesToXlImages`, `xlColorToWxColour`, `wxColourToXlColor`) |

### iPad UI (`src-iPad/`) — SwiftUI + ObjC++

| Directory | Purpose |
|---|---|
| `App/` | SwiftUI views + `@Observable SequencerViewModel` (SequencerView, SequencerGridV2View, EffectsMetalGridView, RowHeaderViews, …) |
| `Bridge/` | ObjC++ bridges: `XLSequenceDocument`, `iPadRenderContext`, `XLiPadInit`, `CoreGraphicsTextDrawingContext`, `XLValueCurve` |
| `Metal/` | `xlStandaloneMetalCanvas`, `iPadModelPreview`, `XLMetalBridge`, `iPadGridPreview`, `XLGridMetalBridge` |
| `Metadata/` | `EffectMetadata.swift` (JSON model for `effectmetadata/*.json`) |

Key iPad patterns:
- **`XLSequenceDocument`** (`Bridge/`): ObjC++ bridge callable from Swift. Use
  `NS_SWIFT_NAME(…)` to control the imported Swift name. When the desktop adds a
  new mutating op on `Effect`/`EffectLayer`/`Element`/`SequenceElements`, this
  bridge usually needs a matching wrapper.
- **`iPadRenderContext`** (`Bridge/`): subclasses `xLightsShowContext` from
  `src-core/render/`, mirroring `xLightsFrame`'s role on desktop.
- **`SequencerViewModel`** (`App/`): single `@Observable` class SwiftUI reads.
  All mutating ops go through it so undo registration + row reloads happen in
  one place.
- **Metal grid**: `EffectsMetalGridView` / `TimingEffectsMetalGridView` /
  `TopChromeMetalGridView` render via `XLGridMetalBridge` →
  `xlStandaloneMetalCanvas` → `xlMetalGraphicsContext`. The iPad grid is
  Metal-only; desktop uses `xlGraphicsBase`'s OpenGL/Metal switch.

### Include conventions

| Situation | Right include | Wrong include |
|---|---|---|
| Core file needs model preview | `graphics/IModelPreview.h` | `layout/ModelPreview.h` (wx subclass) |
| Canvas/UI file needs graphics base | `graphics/xlGraphicsBase.h` (resolves to `src-ui-wx/graphics/…` — `src-core/graphics/` has no such file) | — |
| wx↔core conversion needed | `shared/utils/wxUtilities.h` | Manual wx→core conversion inline |

---

## 3. Desktop ↔ iPad Parity (Mandatory)

**Every desktop change must be accounted for on the iPad side.** This is the
single most important rule in this project. A change to `src-ui-wx/` or
`src-core/` is **not done** until one of two states is reached:

### State A — Reflected immediately

When the iPad has (or easily can have) an equivalent surface:

1. Apply the matching change to `src-iPad/` in the **same PR**.
2. Build `xLights-iPadLib` to verify (see §4).
3. Update the relevant `plans/platform-parity/` scorecard row to ✅ / 🟡.

### State B — Captured in parity plans

When immediate porting isn't straightforward (large SwiftUI/Metal work, bridge
extraction needed, genuinely infeasible/restricted):

1. Add/update a scorecard row in the matching `plans/platform-parity/` theme doc
   with `file:line` evidence for **both** platforms.
2. Pick the row status: ✅ parity / 🟡 partial / ❌ missing on iPad /
   🚫 infeasible-restricted (reason required) / 🔵 iPad-only.
3. If adding a sizable new gap, bump `00-overview.md` headline counts + roadmap.
4. Infeasible/restricted items go in that doc's *Infeasible / restricted*
   section with the reason.

**Never** leave a desktop change unaccounted-for — "I'll track it later" loses
the change. Core-only (`src-core/`) changes that need no iPad UI work still
warrant a one-line note on the relevant scorecard row that the behavior is
shared/auto-applied. The decision of which state applies, and the supporting
analysis, belong in the PR description.

### Concrete guidance by layer

| Change touches | iPad action |
|---|---|
| `src-core/` | Auto-applied (both link same core). Review **both** code paths for edge cases. |
| `src-ui-wx/` UI feature with iPad counterpart | Update matching `src-iPad/App/` view in same PR (e.g. a new row-heading right-click entry → `ModelRowHeader.contextMenu`) |
| `src-ui-wx/` adds mutating op on Effect/EffectLayer/Element/SequenceElements | Add matching wrapper in `src-iPad/Bridge/` (`XLSequenceDocument`) |
| iPad-only feature (two-finger marquee, long-press menus, trackpad scroll) | Fine — touch idioms without desktop equivalents |
| Desktop-only by platform limit (FFmpeg-only audio filters, raw serial/DMX, proprietary-firmware uploads) | Record in plans' *Infeasible / restricted* section with the reason |

When unsure, err toward matching — cheaper to add a parallel UI entry than to
ship a behavior gap users discover when switching clients.

### Automation / MCP

A new or changed feature that edits the show or sequence, produces output, or
reports state must be callable through automation and MCP in the **same PR**,
with the same options as the UI. Extend an existing command before adding a new
one; every extra tool makes it harder for an AI to pick the right one. Keep the
logic in `src-core/`, and update the command's tool schema and description, its
tests, and `documentation/xlDo Commands.txt` if it is listed there. Sequence and
layout commands live in `src-core/render/SeqAutomation*.cpp` (shared with the
iPad); the older desktop commands are in `src-ui-wx/automation/`
(`xLightsAutomations.cpp`, with their MCP schemas in `xLightsMCPServer.cpp`).

Purely interactive UI (dialogs, pane layout, hover, view state) is exempt. If
you leave something else out, say why in the PR description.

### Parity plan docs

Start at [`plans/platform-parity/README.md`](plans/platform-parity/README.md). The
overview ([`00-overview.md`](plans/platform-parity/00-overview.md)) holds the live
headline numbers, the severity-grouped gap inventory, the P1–P3 roadmap, recorded
product decisions, and the desktop cross-OS summary — read parity numbers there,
not from a copy.

The 15 theme docs:

| # | Theme |
|---|---|
| `00-overview` | Headline numbers, gap inventory, P1–P3 roadmap, decisions |
| `01-file-lifecycle` | File & show lifecycle, backups, packaging, media manager |
| `02-sequencer-grid` | Sequencer grid & effect editing |
| `03-timing-audio` | Timing tracks, lyrics & audio |
| `04-effects-catalog` | Effects catalog & effect setting panels |
| `05-color-value-curves` | Color panel, palettes & value/color curves |
| `06-layout-models` | Layout: models, groups, previews, 3D, submodels/DMX |
| `07-controllers-setup-upload` | Setup, controllers, outputs & upload |
| `08-import-export` | Import & export |
| `09-render-playback` | Render & playback |
| `10-presets-views-perspectives` | Presets, jukebox, display elements, views & perspectives |
| `11-preferences-settings` | Preferences, settings & keyboard shortcuts |
| `12-ai-automation-scripting` | AI, automation & scripting |
| `13-tools-diagnostics-help` | Tools, diagnostics & help |
| `14-reverse-parity-ipad-only` | Reverse-parity — iPad-only features |
| `15-desktop-platform-matrix` | Desktop cross-OS matrix (macOS vs Windows vs Linux) |

---

## 4. Build Commands

### macOS — Desktop

```bash
# Fast iterative (Debug, single native arch, uses PCH)
xcodebuild -configuration Debug

# Normal release build (Release, universal arm64+x86_64, optimized, uses PCH)
xcodebuild

# Final verification only (no PCH — catches missing #include the PCH masks)
xcodebuild GCC_PREPROCESSOR_DEFINITIONS='$(inherited) NO_PCH '
```

Requires Xcode 26.3+. Dependencies auto-download with a matching Xcode version.
Libraries install to `/opt/local/lib` (release) / `/opt/local/libdbg` (debug).
`NO_PCH` significantly slows the build — use it only for final verification, not
iterative work.

### macOS — iPad library

```bash
xcodebuild -project macOS/xLights.xcodeproj \
           -scheme xLights-iPadLib \
           -configuration Debug \
           -destination 'generic/platform=iOS' build
```

`xLights-iPadLib` is the static library the `xLights-iPad` app target links
against. Prefer this scheme for fast iterative checks — it skips the app-bundle
wrap and catches the vast majority of errors. Use the `xLights-iPad` scheme only
when deploying to device/simulator.

**Build the iPad library when** your change touches `src-core/` or `src-iPad/` —
the desktop build won't surface iOS-specific breaks (e.g. `#ifdef __APPLE__`
paths, ObjC++ bridge compilation, Swift interop). iPad deps live at
`/opt/xLights-macOS-dependencies/lib-ios/`.

### Headless render mode (render regression testing)

`--headless` renders `.xsq` sequences to `.fseq` with **no window** and exits
(`0` = success, `1` = render/write error, `2` = bad args) — the way to render
from a script/CI/agent loop. It's driven by `HeadlessRenderContext`
(`src-core/render/`), a concrete wx-free `xLightsShowContext` (the same
show-state base the desktop `xLightsFrame` and the iPad derive from), so it
exercises the real render engine, effects, and the shared `LoadSequenceElements`
open path — nothing is stubbed.

```bash
# Render one or more sequences (glob works; quote it so the shell doesn't pre-expand)
xLights --headless -s <showdir> <seq.xsq> [<seq2.xsq> ...]
xLights --headless -s <showdir> "<showdir>/*.xsq"
# --outputdir (-od) sets the output dir (default: the show's configured fseq
# folder); it also applies to the desktop -r (render-and-exit) mode.
xLights --headless -s <showdir> --outputdir <dir> "<showdir>/*.xsq"
```

**Same-binary diff — the core technique.** Build ONE **Release** binary and run
it both `-r` (desktop render) and `--headless`; compare the two `.fseq` with
`--fseqcmp`. One binary ⇒ build config isn't a confound, and headless
run-1-vs-run-2 is the noise floor, so a real bug shows as `hl-vs-desktop` ≫
`hl-run2run`.

```bash
xLights --fseqcmp <a.fseq> <b.fseq>              # exit 0 iff identical
xLights --fseqcmp -s <showdir> <a.fseq> <b.fseq> # + per-model diffs + frame-offset probe
XL_FSEQCMP_DUMPCH=<ch> xLights --fseqcmp -s <showdir> <a.fseq> <b.fseq>  # dump one 1-based channel's A/B series
```

**Gotchas:**
- **Use Release** (`xcodebuild` with no `-configuration`); Debug is ~5–10× slower
  and skews timing.
- **Sandbox:** the binary can only read paths it has a bookmark for (the show /
  fseq dirs opened in the GUI), NOT `/private/tmp`. Headless and `--fseqcmp` call
  `ObtainAccessToURL`; stage comparison fseqs under the show dir, the configured FSEQ output
  directory, or another machine-specific location.
- **`-r` overwrites** fseqs in the configured folder — use `--outputdir` to redirect.
- **Expected (non-bug) diffs vs desktop:** GPU shaders (separate GL context, small
  per-channel float) and physics effects (LiquidFun/Box2D). Video effects are
  deterministic; if that regresses, `XLDBG_VID=1` logs every served frame's
  requested time / pts / pixel hash and every null return. Random/sparkle effects are deterministic (per-`RenderBuffer`
  RNG). Headless-to-headless determinism is the regression baseline, not
  desktop byte-parity.

**Determinism-bisect env vars** (all builds; no cost when unset): `XL_SERIAL=1`
forces every `parallel_for` serial (isolates CPU thread-order races);
`XL_NO_GPU_COMPUTE=1` disables GPU compute; `XL_NO_GPU_BLEND`/`_BLUR`/`_ROTO`/`_TRANS`
disable one Metal stage each; `XL_NO_METAL_FX=ALL` (or `Name,Name`) forces effects
to CPU; `XL_EFFSUM=1` prints per-stage checksums to stderr (`SUM C`=canvas preload,
`SUM L`=layer, `SUM O`=post-blend) — sort two runs and diff to name the first
divergent model/layer/stage; `XL_HEADLESS_NO_GL=1` forces the shader solid-colour
fallback. The 2×2 matrix (`XL_SERIAL` × `XL_NO_GPU_COMPUTE`) splits a diff into
CPU-parallel vs GPU sources; serial+noGPU byte-identical ⇒ the scheduler/blend
chain isn't involved.

Automation pictures (`exportFrame` / `exportLayoutImage` / `exportClip`) are drawn
by `OffscreenPreview` (`src-core/render/`) — the house preview's model drawing into
an offscreen GPU surface (`src-core/graphics/xlOffscreenSurface.h`: Metal, Vulkan,
or the desktop's OpenGL) — unless the request says `"renderer":"cpu"`.
`XL_NO_GPU_PREVIEW=1` turns the GPU path off, so they fall back to CPU dots.

**Doing render performance work?** Read
[`plans/render-benchmarking.md`](plans/render-benchmarking.md) first — it is the
full guide: every benchmarking/profiling/determinism env var with its real
meaning, the `XL_RENDER_PROFILE` per-effect timing tables and how to read them
without drawing the wrong conclusion about GPU effects, frame-parallel telemetry
(`XL_PARALLEL_WINDOWS` / `XL_PARALLEL_BLOCKERS` / `XL_VERIFY_STATELESS`),
`--fseqcmp` divergence localisation, and the timing methodology that makes a
number trustworthy (which metric to quote, why process wall-clock is often the
wrong one, and how noisy a machine has to be before a result is meaningless).

### Render regression tests

`tests/render/run.sh --bin <xLights> [--data <xLights-test-data>]` renders the
synthetic show in the separate `xLights-test-data` repo headlessly on the
CPU-only path, hashes each `.fseq` with `xLights --fseqhash` (per-model with
`-s`; ignores the header uniqueId), renders twice for a determinism check, and
compares against `tests/render/manifest-<show>.txt`. `--update` rewrites the
manifest and `data.version` (the pinned data revision) — commit both with the
change that caused the new output. On macOS the sandboxed app can only touch
bookmarked folders and its own container, so the harness stages the show and
renders inside the container (`~/Library/Containers/<bundle-id>/Data/tmp/`;
`XL_TEST_BUNDLE_ID` / `XL_TEST_WORK` override). **The container must be left
clean:** the script deletes everything it created on exit (pass, fail or error).
Use `--save <dir>` to copy the hash reports, manifest diff and rendered fseqs to
a normal working directory first; `--keep` skips cleanup and then you must
`rm -rf` the printed scratch dir yourself. Any ad-hoc render or `--fseqcmp` you
stage in the container outside this script gets the same treatment: copy results
out, then delete the staged files. The script refuses a binary that predates
`--fseqhash` (an old build pops an "unrecognized option" dialog instead of failing).
Sequences listed in `tests/render/determinism-only-<show>.txt` (Plasma and Butterfly: their SIMD
kernels differ by one level on a few channels between CPU types) are still rendered twice and must be
identical and not blank, but are not compared to the manifest. Keep that list short and give a reason.
`--junit <file>` writes a JUnit XML report (one testcase per sequence) for CI; `.github/workflows/Render_Tests.yml`
runs the harness on Linux x64 and Windows x64 and uploads each report with the rendered output.
`.github/workflows/Nightly_Tests.yml` runs the Catch2 and render suites on every platform each night,
aggregates the JUnit reports (`ci_scripts/nightly_report.py`) and publishes a dashboard to GitHub Pages
(`ci_scripts/build_dashboard.py`, history carried in the site's `history.json`). Its `coverage` job runs the unit
tests once more in a Linux `-O0 --coverage` build and `ci_scripts/coverage_report.py` (gcovr, `src-core` only)
turns the counts into the dashboard's coverage cards and tables plus a line-by-line report under `coverage/`.
Every Pages deploy replaces the whole site, so `ci_scripts/stage_coverage.sh` carries the published report
(`coverage.tar.gz`) over into any deploy that did not produce one (the Xcode Cloud results, a failed coverage run).
The Xcode Cloud nightly (the TestFlight build) also runs the unit tests and the render regression on macOS:
`ci_post_xcodebuild.sh` calls `ci_scripts/xcode_cloud_tests.sh` after the archive action when the workflow sets
`XL_NIGHTLY_TESTS=1`; it pushes the results to GitHub (a `repository_dispatch`, handled by `Xcode_Cloud_Results.yml`)
using the secret `XL_DISPATCH_TOKEN` and adds a one-line summary to the TestFlight notes. Do not run its render
step on a developer Mac (it launches a re-signed copy of the app that shares the real bundle id).
A bad dashboard entry is removed with a manual run of `Xcode_Cloud_Results.yml` (`drop_run` = the run id of the run that made it).
Never md5 `.fseq` files; use `--fseqhash` / `--fseqcmp`.

### Automation command tests

`tests/automation/run.sh --bin <xLights> [--data <xLights-test-data>]` starts its own xLights (Linux, on a
display such as `xvfb-run`) with a scratch home and a scratch copy of the same show, and sends it `/xlDoAutomation`
commands. It covers what the commands do to the open sequence, which is in `src-ui-wx`, where the Catch2 tests
can't reach. Each `test_*` function is a case; `--filter <substring>` picks some of them. Cases with
`autosave` in their name run xLights with `XL_AUTOSAVE_SECONDS=1`, which shortens the autosave wait (the setting's minimum
is a minute). The Linux job of
`Render_Tests.yml` runs it, so its results are in the nightly report.

### Moving head import cases

`tests/mh-import/run.py --exe <xLights>` imports generated vendor-style shows with moving heads through a real
xLights, renders both sides and compares where the beams point and when they are lit against `baseline.json`. Run it after
changing `src-core/import_export/MovingHeadImport*`; it is run by hand, not by CI. The baseline records some known
gaps as they are: see `tests/mh-import/README.md`.

### Unit tests (Catch2)

`tests/unit/` holds Catch2 tests for `src-core`. Every `tests/unit/test_*.cpp` is
compiled into one executable; tests that need the real core (models, XML
serialization, effects...) live in `tests/unit/core/`. Keep tests wx-free — the
same rule as `src-core/`. Shared helpers are in `tests/unit/support/`
(`TempDir.h`).

**Every `src-core/` change needs a unit test.** A bug fix gets a test that fails
without the fix and passes with it (run that control). A new feature or behavior
change gets tests for the new behavior. Add the test in the same commit/PR as
the change, under `tests/unit/` (or `tests/unit/core/` if it needs the real
core). The only exceptions are changes a unit test can't reasonably reach:
render-output changes covered by the render regression harness (update its
manifest instead), GPU-only (Metal/Vulkan) paths, and pure refactors already
covered by existing tests. If you skip the test, say why in the PR description.

**macOS (primary): Xcode.** Use the **`xLights-unit-tests`** scheme in
`macOS/xLights.xcodeproj` (Cmd-R runs every test; edit the scheme's arguments for
Catch2 filters such as `"[color]"`). It compiles `tests/unit/**` plus Catch2 from
the `dependencies/Catch2` submodule and links `libxLights-core.a`,
`libxLights-Apple-core.a` and `libISPCEffectComputeFunctions.a` with the same
non-wx libraries and frameworks the app links. A new test file is picked up
automatically; a test that needs a library the target doesn't link yet needs it
added to that target's link settings.

**Linux / CI: CMake.**

```bash
git submodule update --init            # spdlog pugixml nanosvg liquidfun midifile Catch2...
cmake -S tests/unit -B build-tests -G Ninja -DXL_TEST_FULL_CORE=ON
cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
```

`-DXL_TEST_FULL_CORE=ON` builds the real `src-core` + effects as the static library
`xlights_core` (`tests/unit/XLightsCoreLib.cmake`) from the same source list the root
build uses (`cmake/XLightsCoreSources.cmake` — edit that file, not a copy, when a core
`.cpp` is added or excluded). It needs the distro dev packages listed in
`XLightsCoreLib.cmake` and **ISPC 1.32** (`Makefile` pins `ISPC_VERSION`; the distro
`ispc` is too old — pass `-DCMAKE_ISPC_COMPILER=<path>`). Without the option, a lean
build of a few leaf files (`core_sources.cmake`) needs no third-party libraries but
skips `core/` tests; `-G Xcode`/Visual Studio generators work too.
`-DXL_BUILD_TESTS=ON` on the root build adds `tests/unit` as a subdirectory. Windows
full-core builds only that way, reusing the root build's dependency-bundle discovery
(`tests/unit/XLightsCoreLibWindows.cmake`; run `ci_scripts/fetch_dependencies.ps1` first):
`cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DXL_BUILD_TESTS=ON -DXL_TEST_FULL_CORE=ON`,
then `cmake --build build --target xlights_unit_tests` and `ctest --test-dir build/tests/unit`.
The nightly runs it via `.github/workflows/Unit_Tests_Windows.yml`. CI runs
this in the Ubuntu build container (`.github/workflows/Unit_Tests.yml`), which already has
the dev packages and the pinned ISPC.
On Linux the full core is built with the Vulkan backend (`HAVE_VULKAN`, as the app is;
needs `glslc` and `glslang-dev`). The `[gpu]` tests render a show on the CPU and on the
GPU and compare (`tests/unit/core/test_gpu_common.h`): `test_gpu_effects.cpp` (every GPU
effect, blur, blend, transitions) and `test_gpu_rotozoom.cpp` run on Metal (Mac Xcode
scheme, which builds `EffectComputeFunctions.metallib` next to the test binary) and on
Vulkan (Linux). A quiet CPU fallback fails them: each case checks that the backend's
`GPURenderUtils::stats` counter moved, so a new Metal effect must encode its kernel through
`MetalRenderBufferComputeData::encodeEffect`. `test_vulkan.cpp` holds GLSL→SPIR-V tests that
need no device. The `[gpu]` tests skip without a GPU compute backend. A software Vulkan
device (lavapipe) only takes compute work with `XL_VULKAN_ALLOW_CPU=1`, so on Linux run
them as `XL_VULKAN_ALLOW_CPU=1 ./xlights_unit_tests "[gpu]" --order decl` (ctest sets the variable; CI
installs `mesa-vulkan-drivers`). Don't set it for the other tests, which expect CPU paths.
`test_float_checks.cpp` is compiled with `-ffast-math` on purpose (see §6). Xcode and
CMake both build Catch2 from the `dependencies/Catch2` submodule. When you move it, bring
`tests/unit/catch_config/catch2/catch_user_config.hpp` (Xcode only) in line with its
`catch_user_config.hpp.in`. The test program runs the tests in random order unless you pass
`--order decl`. Render regressions are covered by the harness above, not here.

### Linux

```bash
make                     # Full build (wxWidgets + deps + all apps)
make debug               # Debug build of all apps
make clean               # Clean all
make xLights             # Build just xLights (release)
```

Output binaries → `bin/`. Build uses Code::Blocks `.cbp` → makefiles via
`cbp2make`. Objects → `.objs_debug/` or `.objs_release/`.

### Windows

```bash
msbuild -restore -m:10 xLights.sln -p:Configuration="Release" -p:Platform="x64"
```

Open in Visual Studio (`.vcxproj`) or Code::Blocks.

### CMake (cross-platform — alternative)

```bash
cmake -S . -B build      # Configure
cmake --build build      # Build
```

Top-level `CMakeLists.txt`, primarily used on Windows as an alternative to the
`.sln`/`.vcxproj` files (out-of-source build dir). This is what the **Windows
CMake CI job** builds, so a `CMakeLists.txt` source-list gap breaks CI even
though every local build passes. Source files come from a mix of directory
globs and file-by-file entries — **adding a new `.cpp` often requires editing
`CMakeLists.txt` too**; see §5 for which directories need it.

### wxSmith generated code

Some dialogs/panels use the wxSmith RAD tool. Generated code is guarded by
`//(* ... //*)` markers in `.cpp`/`.h` files. **Changes within these guards MUST
also be reflected in the corresponding `.wxs` file** in `src-ui-wx/wxsmith/` —
otherwise they're overwritten next time the `.wxs` is opened in wxSmith. New
controls, event handlers, or modifications inside the guards require matching
`.wxs` XML edits.

### Verifying changes

After making code changes (especially during code reviews), always build to make
sure nothing is broken. When a change touches `src-core/` or `src-iPad/`, also
build the iPad library (above). See the [build checklist](#build-checklist-for-changes)
in §11.

---

## 5. Adding New Source Files

Place files in one of:
- `src-core/` — wx-free core (linked by both apps)
- `src-ui-wx/` — wxWidgets desktop UI
- `src-iPad/` — SwiftUI iPad app + ObjC++ bridge

### Project files that need manual updates

| File | What to add |
|---|---|
| `xLights/xLights.cbp` | `<Unit filename="...">` with path relative to `xLights/` (e.g. `../src-core/render/Foo.cpp`) |
| `xLights/xLights.vcxproj` | `<ClCompile>` for `.cpp`, `<ClInclude>` for `.h`, path relative to `xLights/` (e.g. `..\src-core\render\Foo.cpp`) |
| `xLights/xLights.vcxproj.filters` | Filter entries for VS folder organization |
| `CMakeLists.txt` | A `.cpp` line in `SRC_CORE` / `SRC_EFFECTS` / `SRC_UI` **unless** the file's directory is already covered by a `*.cpp` glob — see below |

### CMake: check whether your directory is globbed

`CMakeLists.txt` does **not** glob `src-core/` and `src-ui-wx/` wholesale. The
source lists mix directory globs with file-by-file entries, so whether a new
`.cpp` is picked up depends on which directory it lands in:

| Directory | Covered by | New `.cpp` needs a CMake edit? |
|---|---|---|
| `src-core/media/`, `src-core/graphics/`, `src-ui-wx/graphics/` | explicit per-file entries | **Yes** — add the file to `SRC_CORE` / `SRC_UI` |
| `src-core/effects/` | `file(GLOB …)`, **not** `GLOB_RECURSE` | No (but new *subdirectories* need a pattern) |
| `src-core/models/`, `render/`, `outputs/`, `utils/`, `src-ui-wx/layout/`, `sequencer/`, … | `dir/*.cpp` glob | No |
| A brand-new directory anywhere | nothing | **Yes** — add a `dir/*.cpp` pattern |

Symptom of getting this wrong: the macOS/Xcode and `.cbp`/`.vcxproj` builds are
fine, and only the **Windows CMake CI job** fails — at *link* time, with
`LNK2019: unresolved external symbol` for the new file's functions. Grep the
glob lists in `CMakeLists.txt` for a sibling file in the same directory: if the
sibling is listed by name, yours must be too.

### Auto-discovered (no manual edit needed)

| Platform | Mechanism |
|---|---|
| macOS (Xcode) | `PBXFileSystemSynchronizedRootGroup` for `src-core/`, `src-ui-wx/`, `src-iPad/` — files auto-discovered, no pbxproj edit |
| CMake build | Only for files landing inside an existing `dir/*.cpp` glob pattern (see the table above). |

Windows/Linux builds intentionally don't compile `src-iPad/` — new iPad files
never need `.cbp`/`.vcxproj` entries.

### ISPC kernels (`src-core/effects/ispc/*.ispc`) — extra steps

A new SIMD kernel `FooFunctions.ispc` is **not** auto-discovered anywhere and is
**gitignored** (`.gitignore`'s bare `ispc` pattern matches the whole `ispc/`
dir). Every one of these is required:

| File | What to add |
|---|---|
| the `.ispc` + generated `.ispc.h` | `git add -f` both (gitignored). Commit the `.ispc.h` (checked in; build regenerates + overwrites only on change). |
| `macOS/xLights.xcodeproj/project.pbxproj` | Add `effects/ispc/FooFunctions.ispc,` to the `PBXFileSystemSynchronizedGroupBuildPhaseMembershipExceptionSet` for the **`ISPCEffectComputeFunctions`** target. Not auto-discovered; missing it fails the x86_64 link (arm64 / static-lib iPad hide it). **`macOS/` is a git submodule** — commit there + bump the pointer. |
| `build_scripts/linux/ispc.mak` | Add the `OBJ_LINUX_DEBUG +=` / `OBJ_LINUX_RELEASE += …/FooFunctions.o` pair. |
| `xLights/xLights.cbp` | `<Unit>` for the `.ispc` (with `<Option link="1"/>`) and the `.ispc.h`. |
| `xLights/xLights.vcxproj` (+ `.filters`) | `<CustomBuild>` for the `.ispc` (copy an existing kernel's ispc.exe block) and `<ClInclude>` for the `.ispc.h`. |
| CMake | Auto-globs `*.ispc` — no edit. |

Generate the committed header with the same flags the build's header step uses:
`ispc --target-os=macos --target=avx1-i32x16 --arch=x86_64 -h Foo.ispc.h Foo.ispc`,
then `sed -i '' '/.ispc.h/d' Foo.ispc.h`.

**x86 multi-target must be ONE comma-separated `--target=` list**
(`--target=avx512icl-x8,avx2-i32x8,avx1-i32x8,sse4.2-i32x8,sse2-i32x8`). ispc silently
keeps only the last of repeated `--target=` flags, which builds SSE2 only with no
dispatch. The comma form writes a dispatcher object plus
`_avx512icl`/`_avx2`/`_avx`/`_sse4`/`_sse2` objects, and all six must be linked: the
vcxproj lists them in the block's `<Outputs>`, while `ispc_compile` and `ispc.mak` merge
them into the one declared object with `ld -r`. The list is in four places: `IspcTargets`
in the vcxproj, `ispc.mak`, `CMakeLists.txt` and `tests/unit/XLightsCoreLib.cmake`. macOS
has no AVX-512 target: ispc's dispatcher does not check the OS for it there. ispc 1.31
builds wrong AVX-512 code without an error, so `LayerBlendingFunctions.ispc` stops the
build with anything older than 1.32.

### Metal kernels (`src-core/effects/metal/*.metal` + `Metal*Effect.mm`) — Apple only

A GPU effect is a `.metal` shader + a `Metal<Foo>Effect.mm` wrapper that **subclasses**
the CPU effect and overrides `Render` (fall back to the base `Render` when Metal
isn't viable — no GPU, buffer < `metalBufferSizeThreshold`, or unsupported options).
Neither file is gitignored (plain `git add`). Metal is Apple-only — **no** `.cbp`,
`.vcxproj`, or `ispc.mak` edits.

| Piece | What to do |
|---|---|
| `FooFunctions.metal` | Compute kernel `kernel void FooEffect(constant MetalFooData&, device uchar4*, uint index)`. **Auto-compiled** into `EffectComputeFunctions.metallib` by the `EffectComputeFunctions` target (it syncs all of `src-core`, no per-file list). |
| `MetalEffectDataTypes.h` | Add `MetalFooData` struct (shared by `.mm` and `.metal`). |
| `MetalEffects.hpp` | Declare `class MetalFooEffect : public FooEffect` + `class MetalFooEffectData;`. |
| `MetalFooEffect.mm` | Wrapper: `data->fn = FindComputeFunction("FooEffect")`, fill the struct, dispatch one thread/pixel. Auto-discovered by `xLights-core`. |
| `MetalEffectManager.mm` | Add `case eff_FOO: return new MetalFooEffect(eff);` (the `#ifdef __APPLE__ CreateMetalEffect` factory). |
| `macOS/.../project.pbxproj` | Add `effects/metal/FooFunctions.metal,` to the **`xLights-core`** target's membership-exception list (so xLights-core doesn't also compile it). Verify the symbol landed: `xcrun metal-nm .../EffectComputeFunctions.metallib \| grep FooEffect`. `macOS/` is a submodule. |

---

## 6. Code Conventions & Gotchas

### C++ style

- C++20 with GNU extensions (`-std=gnu++20`)
- 4-space indentation, no tabs (`.clang-format` configured)
- No column limit (`ColumnLimit: 0`)
- Opening braces on same line (K&R style)
- Match the style of nearby code (the codebase is not perfectly consistent)
- **Avoid purely cosmetic changes** in PRs

### Comments

Default to **no comments**. Only add one when the WHY is non-obvious: a hidden
constraint, a subtle invariant, a workaround for a specific bug, or behavior that
would surprise a reader. Don't explain what the code does (well-named identifiers
do that). Don't reference the current task or fix (that belongs in the commit
message).

### Prefer `std::*` over wx types in core

| wx type | Prefer | Notes |
|---|---|---|
| `wxString` | `std::string` | Convert at wx boundaries: `.ToStdString()` / `wxString(str)` |
| `wxArrayString`, `wxList` | `std::vector`, `std::map`, `std::unordered_map` | |
| `wxColour` | `xlColor` (`src-core/utils/Color.h`) | `xlColor` is wx-free |
| wx↔std conversions | `shared/utils/wxUtilities.h` | `xlColorToWxColour()`, `wxColourToXlColor()` |

When a wx API accepts a wx constant directly (e.g. `*wxBLACK`, `*wxWHITE` for
`SetTextForeground`), use the wx constant rather than converting an `xl*`
constant through `xlColorToWxColour`.

### Exception safety

xLights has nearly non-existent exception handling. **Do not** use
`std::stoi`/`std::stol`/`std::stod` — they throw on invalid input. Use
`std::strtol`, `std::strtod` (and friends), which return 0/default on bad input
without throwing.

### File existence checks

Use `FileExists()` from `ExternalHooks.h` instead of `std::filesystem::exists()`
or `wxFile::Exists()` directly. On macOS, `FileExists()` triggers iCloud
downloads for files evicted to the cloud (which `std::filesystem::exists()` does
not). For directory existence, use `std::filesystem::exists()` with the
`std::error_code` overload (to avoid exceptions).

### macOS sandbox: `ObtainAccessToURL`

Call `ObtainAccessToURL(path, enforceWritable)` before reading/writing files on
macOS — it handles App Sandbox security-scoped bookmarks. Declared in
`macOS/src-apple-core/osxUtils/ExternalHooksApple.h`, implemented in Swift
(`xlAppleUtils.swift`). Returns `bool` (`true` = access granted). Pass
`enforceWritable=true` when writing. Bookmarks persist in UserDefaults (survive
restarts); no explicit release call. On non-macOS it's a no-op. Call whenever a
path comes from user input (file dialogs, drag-and-drop, text fields) so
persistent bookmarks get created/updated.

### Objective-C++ ARC

**Every Xcode target uses ARC** (`CLANG_ENABLE_OBJC_ARC = YES`):
`xLights-Apple-core`, `xLights-core`, `xLights-macOSLib-UI`, `xLights-iPadLib`,
`xLights-iPad`, and the desktop `xLights` app. Every `.mm` file in
`macOS/src-apple-core/`, `src-core/`, `macOS/src-mac-ui/`, `src-ui-wx/`, `src-iPad/`, and
`common/` compiles under ARC.

**Do NOT write** `retain` / `release` / `autorelease` / `[obj release]; obj = nil;`
/ `[super dealloc]` in any `.mm` file — manual retain/release is a compile error.
An explicit `-dealloc` is allowed only to clean up non-ObjC state (e.g. `delete
_bgTexture` for a C++ object in an ObjC ivar); never call `[super dealloc]`.

ARC rules:
- ObjC pointers in C++ classes/structs default to `__strong` — retained on
  assignment, released on destruction (ARC understands C++ destructors). Just
  declare `id<MTLTexture> texture = nil;`. Same for `std::vector<NSFoo*>`,
  `std::map`, etc. (element types default to `__strong`).
- Pass ObjC pointers **by value**, not by `id<…>&` reference — reference params
  default to `__autoreleasing` under ARC, which doesn't bind to `__strong` ivars
  at the call site and risks name-mangling mismatches across ARC↔MRC.
- Use `[NSData dataWithBytes:…]`, `[NSString stringWithUTF8String:…]` freely.
- For blocks capturing `self` via an ivar (`_foo->bar()`), prefer explicit
  `self->_foo->bar()` to silence `-Wimplicit-retain-self` when intentional.
- Cross-language refcounting (CF↔ObjC): use `CFBridgingRetain` /
  `CFBridgingRelease` and `__bridge` / `__bridge_retained` / `__bridge_transfer`
  casts. Casts between `id` and `void*` require explicit `(__bridge void*)obj`.
- For `NS_RETURNS_RETAINED` blocks (like `MPSCopyAllocator`), annotate the block
  literal with `__attribute__((ns_returns_retained))` after the return type.
- Prefer `__unsafe_unretained` over `__weak` for the long-lived parent-reference
  pattern (documented lifetime guarantee, no zero-out overhead).

### wxWidgets ARC boundary gotchas

wxWidgets is an external MRC library; the ARC↔MRC boundary has two gotchas:

**+1 ownership transfer.** When you pass an NSView to `wxWidgetCocoaImpl(this,
view, …)`, wx takes +1 ownership (stores the pointer without an extra retain,
balances with `[release]` in its destructor). Under ARC the `__strong` local
holding the alloc/init result consumes that +1 and auto-releases at end of
scope, so wx's later destructor `release` over-releases (zombie crash on the
next autorelease-pool drain). **Fix:** call `CFBridgingRetain(view)` (discard the
`CFTypeRef` return) right after `alloc`/`init` to add an extra retain ARC won't
release. Used in `wxMetalCanvas::Create` for `wxCustomMTKView`. Apply to any new
site handing an NSView/NSObject to wx with MRC-style ownership.

**Reference-param mangling.** A function with an `id<…>&` or `NSFoo*&` parameter
shared between our ARC headers and wx MRC code mangles differently (ARC adds
`__autoreleasing` implicitly; the wx MRC TU doesn't) → link failure. **Fix:** pass
by value (preferred) or pin the qualifier with `__unsafe_unretained` (a no-op
under MRC).

### Fast math everywhere — on purpose

xLights compiles **every** compute path with fast math, deliberately, for
performance. This is policy, not an oversight to be corrected:

| Path | Fast-math setting |
|---|---|
| CPU C++ (desktop + iPad Release, Linux Release) | `-ffast-math` (details below) |
| ISPC kernels (`*.ispc`) | `--math-lib=fast` in every build (Xcode rule, `ispc.mak`, `CMakeLists.txt`, vcxproj) |
| Metal effect kernels (`*.metal` → `EffectComputeFunctions.metallib`) | `MTL_FAST_MATH = YES` |
| Metal Shader effect (ISF GLSL → MSL, compiled at runtime by `newLibraryWithSource`) | Metal's default fast math (`options:nil`) |
| Vulkan (`.comp` kernels via `glslc -O`; Shader effect via glslang) | Vulkan's default float semantics — no inf/NaN/signed-zero preservation is requested (`SignedZeroInfNanPreserve` / float-controls stay off) |

**Do not turn fast math off** — not globally, not per target, and not for one
backend to make it match another (e.g. `MTLMathModeSafe`, `fastMathEnabled = NO`,
`mathFloatingPointFunctions = Precise`, dropping `--math-lib=fast`, adding
`SignedZeroInfNanPreserve`). Safe math cost ~4.6× GPU time on a math-heavy ISF
shader. If an effect, kernel or ISF shader produces inf/NaN (or a different
result) only under fast math, **fix that code or shader** so it stays finite:
clamp or bias the argument (`log(max(x, 1e-6))`, not `log(1e-6 + x)`, which
fast math may regroup), avoid dividing by values that can reach 0, don't depend
on `fract`/`mod` of a large `sin()` landing off an exact integer, and use a
precise function locally (`precise::divide`, `precise::sqrt` in Metal) only where
a measured parity bug needs it. For user-supplied ISF shaders, the fix belongs
in the shader (or a translation-time rewrite of the offending pattern), not in
the compile options.

### `-ffast-math` release builds (CPU)

Release builds on macOS desktop **and iPad** use `-ffast-math` (`GCC_FAST_MATH =
YES` plus an explicit `-ffast-math` in `OTHER_CFLAGS` on the Release/Archive
configs), at `-O3` with `LLVM_LTO=YES_THIN`. `xLights-iPadLib` inherits these via
`$(inherited)`. This affects every `.cpp`/`.mm` in `src-core/`, `src-ui-wx/`,
`src-iPad/`. The Linux release build (`xLights.cbp` `Linux_Release`) sets it too;
Windows may not — write code that doesn't depend on its absence.

`-ffast-math` implies `-ffinite-math-only` (optimizer assumes no `inf`/`NaN`).
Under `-O3` + LTO this silently breaks two source-correct patterns:

| Pattern | Problem | Fix |
|---|---|---|
| `float best = std::numeric_limits<float>::infinity()` as a max-so-far sentinel | `infinity()` folded to 0; first `if (v < best)` fails, value silently dropped | Use `std::numeric_limits<float>::max()` (or `::lowest()` for `-inf`). The legacy `1000000000.0f` idiom is also fine. Same for `HUGE_VALF`, `INFINITY`, `1.0f/0.0f`. |
| `std::isnan(x)` / `std::isinf(x)` / `std::isfinite(x)` as defensive guards | Folded to `false`/`false`/`true` — guard becomes a no-op | Use `xl::isnan` / `xl::isinf` / `xl::isfinite` from `src-core/utils/FloatChecks.h`. Do **not** call `__builtin_isnan`/`__builtin_isfinite` directly: MSVC lacks them, *and* clang folds them to constants under `-ffast-math` exactly like the `std::` forms — so does the naive bit-pattern rewrite. `FloatChecks.h` launders the bits through an empty `__asm__` so the optimizer has no value fact left to fold against; that barrier is the whole point of the header, don't "simplify" it away. |
| Hoisting a loop-invariant factor out of a float expression to save work (`v*k` per step instead of recomputing `k`) | Algebraically exact, but fast-math reassociates/fuses the shortened chain differently, so results drift by an ulp — enough to shift a `lround(x*255.0f)` channel by ±1 | Fine for integers. For floats, don't assume byte-identity from an algebraically-equal rewrite: prove it with a sweep compiled **with** `-ffast-math` (compiling without it hides the whole failure mode), or verify end-to-end with `--fseqcmp`. See the note in `MeteorsEffect.cpp` for a worked example. |

Don't write code depending on NaN propagation, `-0.0` sign preservation, or inf
arithmetic surviving — fast-math may reorder, fuse, or eliminate those. The
same holds in ISPC, Metal and Vulkan code (see the table above). Vendored
third-party headers we've patched carry a `// xLights local patch:` marker —
preserve them across upstream merges.

---

## 7. Key Patterns & Idioms

| Pattern | Description |
|---|---|
| **Settings/SettingsMap** | Effects store settings as string key-value pairs (e.g. `E_TEXTCTRL_Pictures_Filename`). Prefixes: `E_` (effect), `T_` (transition), `B_` (buffer), `C_` (color). |
| **`adjustSettings()`** | Called on each effect when loading sequences — migrates old settings to the current format. **NOT** called for newly created effects (e.g. drag-and-drop). |
| **`FixFile()`** | Resolves file paths by searching show directory, media directories, and common locations. Used throughout for portable path resolution. |
| **`MakeRelativePath()` / `IsInShowOrMediaFolder()`** | Convert absolute paths to relative (portability); check file location. Relative paths are relative to the show directory or a media directory. |
| **Show directory vs Media directories** | Show directory = primary project folder. Additional media directories can be configured. Both are searched when resolving relative paths. |
| **`ObtainAccessToURL()`** | macOS sandbox access (see §6). Call before file I/O when a path comes from user input. |

---

## 8. Data Formats

| Extension | Description |
|---|---|
| `.xsq` | Sequence files — XML-based, can embed images as base64 |
| `.fseq` | Binary playback format for Falcon Player |
| `.xtiming` | Standalone timing-track export (`<timing>` or `<timings>` wrapper XML, read/written by both desktop and iPad) |
| `.pgo` | Papagayo lipsync file (desktop import only today) |
| Sequence settings | Stored as XML attributes with typed prefixes (see §7) |

---

## 9. Key Dependencies

| Dependency | Notes |
|---|---|
| wxWidgets 3.4 | Custom fork: `xLightsSequencer/wxWidgets` |
| spdlog | Logging (bundles fmt — include `<spdlog/fmt/fmt.h>`) |
| nlohmann/json | JSON parsing |
| FFmpeg | Media decode/encode (Linux/Windows) |
| SDL2 | Audio output (Linux/Windows) |
| Lua 5.4 | Scripting |
| libcurl | HTTP networking |
| zstd | Compression |
| LiquidFun / Box2D | Physics simulation |
| libxlsxwriter | Excel export |
| nanosvg | SVG rasterization |
| ISPC | SIMD kernels (`*.ispc` files, separate compile flags) |

---

## 10. Release Notes

`README.txt` contains ongoing release notes at the top of the file. When
implementing new features or fixing bugs, add a single very brief summary line
(no code) to the current release section:

```
    -enh (author)                Description of the enhancement
    -bug (author)                Description of the bug fix
    -change (author)             Description of the change
```

Keep descriptions brief (1-2 lines). Indent continuation lines to align with the
description start. If the release at the top has a concrete date with no `?` in
it, start a new release above it.

### iPad entries

The iPad app ships to real users, so its changes belong in `README.txt` too.
Prefix an iPad-only entry with `iPad - `:

```
    -enh (author)                iPad - Description of the enhancement
    -bug (author)                iPad - Description of the bug fix
```

Which prefix to use:

| Change | Entry |
|---|---|
| iPad-only (`src-iPad/`) | One entry, prefixed `iPad - ` |
| Desktop-only (`src-ui-wx/`) | One entry, no prefix |
| Shared (`src-core/`) affecting both, same user-visible behavior | One entry, no prefix — don't split it in two |
| Shared, but the platforms surface it differently | Separate entries so each reads correctly for its audience |

Write the entry for the user of that platform, not for the diff: describe what
changed for someone using the app, not which files moved. A pure refactor with
no user-visible effect on either platform still gets no entry at all.

### Don't log fixes to unreleased work

Users only see released versions. A bug in a feature or code path that first
appears in the current, unreleased section never reached them, so its fix gets
**no** `-bug` entry. Fix it, and if needed reword that feature's existing entry
so it describes the finished behavior. Before adding a `-bug` entry, check that
the bug exists in the last release tag (`git show <tag>:<file>`, or
`git log <tag>..HEAD` to see whether the code is new). The same goes for a
`-change` that only adjusts something new this release. Fold it into that
feature's entry instead. A fix that is partly to old behavior and partly to
new work gets an entry covering only the old part.

This does **not** replace the parity plans (§3) — a change still updates the
matching scorecard row. `README.txt` says what shipped; the scorecards say where
the two platforms stand relative to each other.

---

## 11. Quick Reference

### Build checklist for changes

| Change affects | Must build |
|---|---|
| `src-core/` only | macOS desktop (Debug) + iPad library |
| `src-ui-wx/` only | macOS desktop (Debug); Linux/Windows if relevant |
| `src-iPad/` only | iPad library (Debug) |
| `src-core/` + `src-ui-wx/` | macOS desktop (Debug) + iPad library |
| `src-core/` + `src-iPad/` | macOS desktop (Debug) + iPad library |
| Cross-platform (`.cbp`/`.vcxproj`/`CMakeLists.txt`) | macOS + Linux + Windows |

Any change to `src-core/` also adds or updates a unit test in `tests/unit/` and runs
the `xLights-unit-tests` scheme (see §4, *Unit tests*).

A feature that edits, outputs or reports something is also callable through
automation and MCP (see §3, *Automation / MCP*).

### Common pitfalls

- **Missing include in core** → build with `NO_PCH` to catch it
- **wx include leaked into core** → `check_core_include_boundaries.sh` blocks it
- **ARC manual retain/release** → compile error in `.mm` files
- **`infinity()` sentinel under `-ffast-math`** → silently 0, use `::max()`
- **`std::isnan` under `-ffast-math`** → folded to false, use `xl::isnan`
- **inf/NaN only under fast math (any backend)** → fix the code/shader; never disable fast math
- **wxSmith guard edit** → also update the `.wxs` file
- **iPad parity gap** → must be reflected or captured before the PR is complete
- **macOS sandbox** → call `ObtainAccessToURL` for user-supplied paths
- **Exception-throwing parsers** → use `strtol`/`strtod`, not `stoi`/`stod`
- **`FileExists()`** → use it (not `std::filesystem::exists`) so iCloud files download
