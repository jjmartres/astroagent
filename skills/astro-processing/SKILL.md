---
name: astro-processing
description: >-
  Process an astrophotography campaign end to end, with any rig described by an equipment profile (colour or mono
  camera, broadband, single-line or multi-band filters), from the Nebulis library (or local
  folders of lights and calibration frames, without Nebulis) to a finished image in PixInsight, through the `pixinsight` MCP server (pixinsight-connector): sub review,
  calibration plan, WBPP stacking, narrowband channels from the filters' lines (dual-band extraction or mono
  masters) with HOO/SHO palettes, broadband colour or LRGB, starless stretch, finishing, export, processing log, and publish back to Nebulis when it is there.
  Step by step (every stage measures, proposes, shows a preview and waits for approval) or autonomous (stops only
  at the user's checkpoints and on a failed gate); every decision goes to recipe.json, the inputs are locked in
  inputs.json, so a session resumes from files and gives the same image again. Use for "process
  Sh2-105", "stack and process my last campaign", "HOO from my D1 data", "post-process this
  Nebulis object", or any request to process my astro data in PixInsight.
license: MIT
metadata:
  author: jjmartres
  version: "0.10.0"
---

# Astro processing

You drive PixInsight through the `pixinsight` MCP server for the rig of the session's **equipment profile** (`astro-project` § Equipment profiles): its sensor (colour or mono) and the lines its filters pass decide the processing path, not the filter names. The reference rig (Askar 91F, ZWO ASI585MC Air, D1/D2 dual-band filters) ships as the example profile and is the worked example in these files. The data comes from **Nebulis** through the `nebulis` skill: the Nebulis connector's `NebulisAPI`, called with `run_pjsr` inside PixInsight. Your job is to take each processing stage with numbers and a preview, step by step with the user's approval or on your own in autonomous mode, and record every decision in files that let the session resume and give the same image again.

Before the first stage, read these files next to this one, once per session:

| File | What it holds |
|---|---|
| `reference/rig.md` | The reference rig in full (the example profile): optics, camera, filters, gains, image scale, capture settings |
| `reference/calibration-rules.md` | Calibration rules of the setup and how to read the Nebulis plan against them |
| `reference/quality-gates.md` | Every gate, its measurement and its threshold |
| `reference/narrowband-dualband.md` | Narrowband: channels from `channels.json` (dual-band extraction on a colour camera, or mono masters), one channel from several filters, palette expressions |
| `reference/mosaic.md` | Mosaics: panels from the names or the pointings, WBPP per panel, linear work per panel, the join (canvas, reprojection, level match, GradientMergeMosaic), gates G10–G12 |
| `reference/subframe-selection.md` | Stage 4b: SubframeSelector measurements, robust outlier flags, WBPP input without touching the data |
| `reference/broadband.md` | Broadband: colour camera (SPFC, MGC, SPCC), mono LRGB, H-alpha into RGB |
| `reference/stretch-and-finish.md` | Star separation, stretch bracketing, finishing, star recombination |
| `reference/processing-log.md` | `PROCESSING.md`, built from the recipe, the inputs and the call log |

## Ground rules

1. **Approval, by mode.** The session runs in one of two modes, chosen at Stage 0 and switched whenever the user asks (`recipe <WS> mode step|autonomous`):
   - **Step by step**: every message that asks for a decision has the frame below, then one closing question; stop and wait. A stage the user lets run alone ("stack without asking") runs without waiting: record it with `"auto": true`.
   - **Autonomous**: take the recommended option and go on. After each stage, report in at most five lines: what was measured, what was done with which parameters, the gates, the preview JSON. Stop and use the full frame below only when a gate fails, when there is no clear recommendation (two options within the measurement noise), at the user's checkpoints (`recipe.json` `checkpoints`: palette and finish at Stage 10, stretch at 9, crop, publish at 12), and before anything that leaves the workspace (Nebulis review, upload or publication). The user's preferences (`preferences` in `recipe.json`) are the starting values of every recommendation.

   The decision frame:
   - *Measured*: the numbers that decide, in one small table when channels or candidates are compared.
   - *Options*: usually two or three (include "leave it as is" when that is a real choice), each with its **pros** and **cons**, one short line each. When only one sensible option exists, say so and give its cons anyway.
   - *Recommendation*: the option you pick and **why**, tied to a measured number, a gate or what the user said they want. Give the tool and the parameters of that option in one line.
   - *Preview*: the images tiled in PixInsight (`showInPixInsight`, below), with 1:1 previews for detail; `save_preview` for the record.

   **Teach, briefly.** The user may be learning PixInsight. The first time a process or a measure appears in the session, say in one sentence what it does or what its number means ("MAD: background noise, lower is smoother"; "SCNR removes the green cast that SHO puts in the background"). Do not repeat an explanation already given.
   **Keep it short**: about 15 lines outside the tables. No recap of earlier stages, no number repeated between a table and the text, no log notes unless they need a decision. Full parameters go in `recipe.json` and `PROCESSING.md`; the message names only the ones the user may want to change.
   **Show every image in PixInsight.** The user looks at what you put before them in PixInsight itself, not in a JPEG viewer. Each image of a decision (the candidates, a before/after pair, the final image) is an open view with a clear id (`cand_A_t012`, `before_scnr`, `after_scnr`), and one call to `showInPixInsight(ids, o)` (`scripts/pjsr/astro-helpers.js`) lays them out: shown, tiled side by side in reading order, zoomed to fit, linear views with one linked auto-STF (`stfFrom` gives them all the same one, so candidates compare fairly), stretched views with none. For 1:1 detail, pass `crops: [{name: "core", rect: [x0, y0, x1, y1]}]`: the same PixInsight preview is created on every view and the user clicks its tab. Use `hideOthers: true` to hide the other image windows (they stay open). In the message, name the views in the order they are tiled and the previews to click. `save_preview` still writes the JPEG that `recipe add` keeps for the report, but open it on the user's screen only when `preferences.previews` is `pixinsight+jpeg` (`open <path>` on macOS, `xdg-open` on Linux, `start ""` on Windows). Close a candidate's view only once the user has chosen, and close the views of a stage before tiling the next one.
2. **One PixInsight call at a time**, never several in parallel: the connector runs one script at a time and parallel calls can all fail together. Read every result. `FAILED`, `REFUSED`, `BLOCKED`, `View not found` or `STOPPED BY USER` needs a decision, not a blind retry. After `STOPPED BY USER`, stop; call `resume_bridge` only when the user says so. If every call fails with "Watcher did not start", PixInsight is usually blocked by a modal dialog (for example "Unable to read the directory …"): ask the user to close it, then make one test call. In PJSR, process constants such as `SubframeSelector.prototype.MeasureSubframes` or `Convolution.prototype.Parametric` can be undefined: use the numeric value (`describe_process` lists them), and check a numeric enum against its static name (`ICCProfileTransformation.RelativeColorimetric` is 2, not 1). If the `pixinsight-connector-troubleshooting` skill is installed, use it for tool pitfalls.
3. **Raw data is read-only.** Never write, move or delete anything under `<workspace>/data/`, a Nebulis library path or the user's own data folders; only `NebulisAPI.download` (Stage 4) or `astro_project.py local` (local source, links only) fill `data/<OBJECT>/`. Working files go to `<workspace>/agentic/work/`, deliverables to `<workspace>/output/`. The connector already refuses other paths for its own writes; keep shell writes to the same two folders.
4. **Checkpoint before every destructive step**: `clone_image` to `<view>_cp<stage>`; reject = `restore_from_clone`. Keep at most the last two checkpoints per view, close older ones.
5. **Never invent a value.** Rig facts come from `<workspace>/output/rig.json` once the `astro-project` skill has built it (it is read from this data's FITS headers and wins), then from the session's equipment profile, and from `reference/rig.md` only for the reference rig; data facts from FITS headers, `scan_workspace` or the download's `manifest.json`; everything else from the user. Ask once, in one message, for what is missing.
6. **Do not retype measured numbers by hand when a tool can carry them**; when you must (OIII weights, crop amounts), write the arithmetic in the log.
7. **Record as you go**: after each stage, `astro_project.py recipe <WS> add` with the stage's step (below). The call log is the connector's own (`agentic/**/*.jsonl`): do not keep another by hand.
8. Tool names are bare here; the host may prefix them (`mcp__pixinsight__run_bxt`).

## Session files

The files are the contract of a session: the same inputs and the same decisions give the same image, and a session resumes from them, never from what PixInsight has open. `astro_project.py` (the `astro-project` skill's script) writes them; never edit them by hand.

| File | Written | Holds |
|---|---|---|
| `output/recipe.json` | `recipe <WS> init` at Stage 0, then `recipe <WS> add` after each stage | Mode, checkpoints, preferences, every stage's decision; `output/report.json` is derived from it on every write |
| `output/inputs.json` | `inputs <WS>` at the end of phase 1, then locked | The exact frames stacked (lights kept, calibration, rejects), with a fingerprint |
| `$ASTROAGENT_ROOT/preferences.json` | `prefs --set`, only with the user's OK | The user's taste, for every project |

**A step** is one JSON object per stage, piped to `recipe <WS> add` (`--file F` or stdin), with the fields of `astro-project` `reference/report.md`: `n` (`0`–`12`, `4b`, `7b`), `status` (`done` default, `skipped`), `summary`, `measured`, `proposal`, `why`, `decision` (free text: what was decided, in the user's words when they adjusted), `outcome` (one word: `accepted`, `adjusted` or `rejected`), `params` (the values applied), `gates`, `preview` (any path, `agentic/scratch/…` from `save_preview` included: `recipe add` copies it to `output/doc/previews/` and records it relative to `output/doc/`), `auto`; plus `rule` when a value was derived from a target (`{"target_median": 0.18}`: re-applied if the stage runs again) and `inputs`/`outputs` (views or files). Adding a stage again replaces it and keeps the earlier decision in `previous`. Other session facts go with `recipe <WS> set KEY=VALUE` (`source`, `path`, `palette`, `summary`, `notes`, `outputs`, `environment`, `integration`).

**Phases** group the stages; each ends on files, recorded with `recipe <WS> phase <name> --outputs <files>`:

| Phase | Stages | Ends with |
|---|---|---|
| 1 Prepare | 0–4b | `inputs.json` locked (`inputs <WS>`), then `recipe <WS> phase prepare` |
| 2 Stack | 5 | the masters (`output/wbpp/master/…`) |
| 3 Linear | 6–8 (7b for a mosaic) | each finished linear view exported to `agentic/work/linear/<view>.xisf` |
| 4 Look and deliver | 9–12 | `output/final/<NAME>.*` |

**Resume** ("continue Sh2-105"): `astro_project.py status <WS>` prints the mode, the phases, the next stage and the files to reopen. Open them (`open_image`, `rename_view` to the names the steps use) and go on; say in one line where the session stands. When `status` says the inputs changed, the stages after phase 1 must run again.

**Go back** ("the stretch was too strong"): `recipe <WS> rerun-from <stage>`. The stages from there are marked `stale`, and the command prints the files of the phase before. Reopen them, run the stages again, and propose first each stale step's `rule` and parameters, adjusted as the user asked.

## Phase 1 — Prepare (Stages 0–4b)

### Stage 0 — Setup

1. Workspace: `$ASTROAGENT_ROOT/<OBJECT>` (default `ASTROAGENT_ROOT=~/Astro/Processing`). Create it if needed, then `set_workspace` to it. Raw data will live in `<workspace>/data/`.
2. `list_open_images`: record ids already open; never touch them.
3. Preflight: if the `pixinsight-preflight` skill is installed, run it (it writes `agentic/preflight.json`); otherwise `pixinsight_info` and `inspect_environment`. Note the PixInsight build, BXT/NXT/SXT versions, MARS. Gaia: `inspect_environment` of pixinsight-connector up to 2.5.6 does not list DR4, so ask PixInsight with `gaiaReleases()` from `scripts/pjsr/astro-helpers.js` (`run_pjsr`, `include`): plate solving needs one release, SPFC and SPCC one with `spectra` (DR4/SP or DR3/SP). `list_processes` and check for `GeneralizedHyperbolicStretch`.
4. **Data source.** Try Nebulis: load the API as the `nebulis` skill says ("Loading the API") and call `NebulisAPI.status()`.
   - It answers with version 2 or more: source `nebulis`. Note the role (`review`, `publish` and `uploadProject` need `admin`) and the connector's `features`.
   - Anything else (no `NebulisCore.js`, not set up, server unreachable, version under 2): source `local`. Say why in one line and how to use Nebulis later (the `nebulis` skill's message), and go on: never stop the session for this. Ask the user for the folder(s) of lights and of calibration frames (darks, flats, flat-darks, bias; a dark library counts), and the object's name.
   - The user can ask for `local` anyway (data not in Nebulis): then do not load the connector.

   Record it with `recipe <WS> set source=nebulis|local` (after step 5). Each stage below says what it does in each case.
5. **Mode.** `astro_project.py prefs` shows the user's preferences (defaults when there is no file). In one message, with the data source, ask: step by step or autonomous (the preference first), in autonomous mode which checkpoints wait for them (the preference's list), and the look to aim for (`look` in the preferences, `warm` by default): `natural` (SPCC colour, a darker background), `warm` (darker neutral background, warmer mid-tones and dust, more saturation), `vivid` (more of both), or a reference image whose look they like (their own best image, a professional image of the object: `intent` `reference` and its path). A different look for this session only: `recipe <WS> set preferences.look.intent=<intent>` after `init`. Then `astro_project.py recipe <WS> init --mode <mode> --object <OBJECT>`. With an existing `recipe.json`, `init` keeps it: resume instead (§ Session files).

### Stage 1 — Target and nights

**Local source**: `astro_project.py local <workspace> --lights <dirs> --calibration <dirs> [--object <name>]` reads the headers (never the pixels) and prints the nights, filters, exposures and lights per group; that is also the calibration plan of Stage 3. Several objects or cameras in the folders: it asks for `--object` or `--camera`. No signal-to-noise figure without Nebulis: give the integration per filter instead. Propose the nights and the path as below. Approval.

**Nebulis source**: `NebulisAPI.objects("<name>")`, then `NebulisAPI.sessions(<OBJECT>, { dest: "<workspace>/data/<OBJECT>" })` and `NebulisAPI.snr(<OBJECT>)`. Propose the nights to process and the path from `profile plan` (above): **narrowband** when every filter passes emission lines, **broadband** when they pass colour or luminance, **mixed** when both (HaRGB, LRGB with SHO). Mixed object: ask which. Give each filter's signal-to-noise against the goal and the hours left (`snr`), so the user can decide whether to process now or shoot more; say the figure is in Nebulis' Frame Analysis units, not PixInsight's. Nights marked `downloaded` are already in `data/`. Approval.

**Equipment profile and path.** Local source: `astro_project.py profile match <workspace>` after `local`. Nebulis source: the camera and filters `sessions` reports against `profile list`, confirmed with `profile match` once the lights are downloaded (Stage 4). One profile fits: say which. Several: ask. None: run the interview (`astro-project` § Equipment profiles) before going on; with a local source pass `--profile` to `local` again, so the calibration follows the rig's habits. Then `astro_project.py profile plan <workspace>` writes `agentic/work/channels.json` and prints the path (`narrowband`, `broadband` or `mixed`), the channels each filter gives, the palettes they allow and the notes (lines that cannot be separated, one channel from several filters). Propose the path from it; a filter the profile does not know stops here: add it to the profile.

**Mosaic**: once the data is in `data/<OBJECT>/` (after `local`, or after the Stage 4 download), run `astro_project.py panels <workspace>`. With several panels, follow `reference/mosaic.md` from here: show the layout, hours per panel and the warnings, and get approval. One panel: nothing changes.

### Stage 2 — Sub review

**Local source**: there is no Frame Analysis; the review is the SubframeSelector measurement of `reference/subframe-selection.md`, done here on `data/<OBJECT>/lights` (the links `local` made), and Stage 4b is then already done. Approved exclusions go to `agentic/work/rejected.txt` (one path per line); `astro_project.py local … --reject agentic/work/rejected.txt` (the same folders as Stage 1) rebuilds the layout and the counts without them. The files are never touched.

**Nebulis source**: `nebulisAnalysisSummary(<OBJECT>, { dates: [...], dest: "<workspace>/data/<OBJECT>" }, "<workspace>/agentic/work/nebulis-analysis.json")` (the `nebulis` skill; async with many nights). Report per night: measured/total, kept, grade counts, flags (clouds, trails, soft, streak…), the typical FWHM (`reference`), and kept integration time per filter (kept × exposure). Unmeasured frames count as kept: say so, and suggest measuring them in Nebulis first if there are many. Propose changes to the verdicts (keep a `fair` frame, reject a `good` one with a visible problem). Apply only approved changes with `NebulisAPI.review(<OBJECT>, [{ frame: <path>, keep: true|false|null }, …])` (admin key), and check `unmatched` is empty. Nothing is deleted: a reject only leaves the frame out of the plan and the download.

### Stage 3 — Calibration plan

**Local source**: the plan is in `data/<OBJECT>/manifest.json`, which `local` wrote with the same groups and issue codes as Nebulis (see "Local calibration plan" in `reference/calibration-rules.md`); the exit code is 2 when it has errors. Read it the same way. The fix of an error is a folder: point `--calibration` at the missing darks or flats, or shoot them, then run `local` again.

**Nebulis source**: `NebulisAPI.plan(<OBJECT>, { dates: [...] })`. Read it against `reference/calibration-rules.md`: every group has a dark (same gain, exposure, binning; |ΔT| ≤ 2 °C), a flat **of the same filter** (D1 never with D2), and a flat-dark or bias; list every issue, with what `nearest` says for a missing dark or flat. Errors block: explain what to fix in Nebulis (usually: attach the flat set to the object, or shoot/import the missing dark; Nebulis' *Calibrations → What's missing* lists them). Warnings need an explicit acknowledgement each. Approval.

Lights that are already calibrated (Telescope.live and other remote observatories deliver `*_cal.fits`) raise `no_dark` and `no_flat` on every group: confirm with the user that they are calibrated, then call `plan` and `download` with `precalibrated: true` and follow "Pre-calibrated lights" in `reference/calibration-rules.md`.

### Stage 4 — Download

**Local source**: nothing to download, the layout of Stage 1 is the data. Check that `data/<OBJECT>/lights` and `calibrations` hold the links (`find -L … -type f | wc -l` against the manifest's totals) and that PixInsight follows them (`run_pjsr`: `searchDirectory("<workspace>/data/<OBJECT>/lights/*.fit*", true).length`). Free space: about 4 × the lights' size for WBPP. Then bootstrap the project as below; `scan` reads the local manifest. On Windows, links need Developer Mode: if `local` cannot make them, run it with `--no-links` and give WBPP the user's folders, after checking with the user that they hold only the matched calibration.

**Nebulis source**: check the free disk space first: the download, plus about 4 × the lights' size for WBPP's intermediate files. With feature `estimate` (Stage 0), `NebulisAPI.estimate("<OBJECT>", { dest, dates, ... })` with the options of the download gives the files and bytes still to fetch and each disk's room (`enough`); otherwise sum the sizes from `subframes`. Show the user the size, and stop if the disk is short. Then, as an async `run_pjsr` job (the `nebulis` skill):

```js
JSON.stringify(NebulisAPI.download("<OBJECT>", nebulisHooks({ dest: "<workspace>/data/<OBJECT>", dates: [...] })))
```

with `precalibrated: true` for calibrated lights. Poll `job_status`; one call fetches every night, skips the files already there and resumes cut ones, so a stopped or failed download is simply run again. Then check: `lights.failed` empty, `lights.downloaded + lights.skipped` equal to the plan's kept lights, `issues` the same as those accepted in Stage 3, and `calibration.failed` empty. Read `<workspace>/data/<OBJECT>/manifest.json`; put nights, groups and integration per filter in the stage's `measured`. With several rigs, ask which rig to process: each `RIG_<rig>/` folder has its own lights, calibration and manifest.

Then bootstrap the project with the `astro-project` skill: § 1 builds and validates `output/rig.json` from the manifest, the FITS headers and Nebulis (ask the user, once, only for what it reports missing), § 3 writes `output/project.json`. Do § 2 (object research, `output/research.json`) while WBPP runs in Stage 5.

### Stage 4b — Subframe selection

Local source: done at Stage 2, skip. Nebulis source: follow `reference/subframe-selection.md`: measure every light with SubframeSelector, flag outliers per metric (robust z > 3 in the bad direction), cross them with the Nebulis `clouds` flags, and propose the exclusion list. After approval, build `agentic/work/wbpp_input/` (symbolic links to the kept lights and the calibration frames; hard links on Windows without Developer Mode, data and workspace on the same drive) and stack from there. The raw data stays untouched.

**End of phase 1.** `astro_project.py inputs <WS> [--reject agentic/work/ss_flagged.txt]` locks the frames (the reject file holds the Stage 2 and 4b exclusions, one name per line; for a mosaic, the same file as `panels --reject`), then `recipe <WS> phase prepare`. A different set of frames later (`inputs --force`) means stacking again.

## Phase 2 — Stack (Stage 5)

### Stage 5 — Stack (WBPP)

**Mosaic**: the input is `agentic/work/wbpp_input` from `astro_project.py panels <workspace> --link`, with the `PANEL` keyword (`post`) and `reference: "auto_by_keyword"`, `reference_keyword: "PANEL"` (`reference/mosaic.md` § 2). One master per filter and panel.

`run_wbpp` with `input_dirs: ["<workspace>/agentic/work/wbpp_input"]` (Stage 4b; when no frame was excluded, the download's `lightsFolder` and `calibrationsFolder`, or with a local source `data/<OBJECT>/lights` and `data/<OBJECT>/calibrations`, never the object folder), `output_dir: "wbpp"`, `keywords: [{name: "NIGHT", mode: "pre"}]` when there are several nights **and** several flat sets (one flat set for the whole campaign needs no keyword), `weights: "PSFSignal"`, `local_normalization: true`, `autocrop: false` (the crop is done once, identically, in Stage 6), and `extra_params: {autoIntegrationMode: false, rejection_4: 8}`:
- `autoIntegrationMode: false`: WBPP 3.x switches a light group of more than 200 frames to **FastIntegration** on its own (no local normalization, no weights, no rejection); the master is then named `…_fastIntegration.xisf`.
- `rejection_4: 8` is ESD (Generalized Extreme Studentized Deviate), right for large groups. Do **not** pass `rejection: "Auto"`: the connector sends `rejection_4=5`, which WBPP 3.2 reads as the ImageIntegration enumeration, Averaged Sigma Clipping. Other values: 4 Winsorized Sigma, 6 Linear Fit, 9 RCR.

After the run, read the WBPP log (`output/wbpp/logs/*.log`): the light integration must say `Pixel rejection ... Generalized extreme Studentized deviate`, `Weighting mode ... PSF Signal Weight` and `Output normalization ... Local`; record the total rejection percentage. A second run writes `_c_1`, `master…_(1)` copies next to the first one's files: delete the previous run's `calibrated/`, `debayered/` and masters first (they are regenerated), and once the master is accepted delete `calibrated/` and `debayered/`; keep `registered/` until the end (a re-integration needs it). Drizzle only if the user asks (`drizzle_scale`). Poll `wbpp_status` every few minutes; report progress, never start a second run. **Gate G2** (`reference/quality-gates.md`). Colour camera (`channels.json` `camera: "osc"`): if a master is mono (one channel), WBPP did not debayer: stop, ask the user to enable CFA/debayer in the WBPP dialog once (saved settings apply to automation), then re-run. Mono camera: one-channel masters are expected; CFA must be off.

**End of phase 2**, once G2 passes: `recipe <WS> phase stack --outputs <each master file>`.

## Phase 3 — Linear (Stages 6–8)

### Stage 6 — Masters: open, crop, correct, solve

1. `open_image` each master from `<workspace>/output/wbpp/master/` (it opens with its rejection maps: close them, or use the low-rejection map first, see step 2); `rename_view` to the master's name in `channels.json` `masters` (the filter → view map: `D1`, `D2` on the reference rig; `RGB` for a colour broadband master; the channel itself, `Ha`, `OIII`, `L`, `R`…, for a mono master). `get_image_dimensions`: all masters of one target must match; if not, `align_to_reference` onto `D1` (or the deepest master).
2. Common crop: `run_pjsr` with `include: ["<this skill's folder>/scripts/pjsr/astro-helpers.js"]` and code `JSON.stringify(commonBorders(["D1","D2"]))`. With local normalization the borders are not black, so `commonBorders` can return 0: then read the edge depth from the master's low-rejection map (`rejection_low`, the fraction of frames missing there) and crop where it falls under 2 %. `crop_image` every master with the same amounts.
3. `run_bxt` with `correct_only: true` on each master.
4. `run_plate_solve` each master with the focal length and pixel size from `output/rig.json` (or the equipment profile: its focal length or the reducer matching `FOCALLEN`; for the reference rig, `reference/rig.md`) and the target's catalogue position (state it, the user confirms). The tool is fixed to Gaia DR3/SP: when `gaiaReleases()` (Stage 0) does not list it, use `JSON.stringify(solveGaia({ id, ra, dec, focal, pixel, starsDir: "<workspace>/agentic/scratch/stars" }))` from `astro-helpers.js` instead (degrees, mm, µm; it takes the best release installed). `verify_astrometry`. **Gate G3**.
5. `export_image` each master to `agentic/work/<Target>_s06_<view>.xisf`.

### Stage 6–7 with a mosaic

Each panel goes through Stage 6 (crop, BXT correct, plate solve, G3) and Stage 7 (gradient, G4) on its own, as `<filter>_<panel>` views (`reference/mosaic.md` § 3). Then **Stage 7b — Join**: canvas, reprojection, level match (G10 overlap, G11 levels), GradientMergeMosaic, level and solution back, seam crops, G12 (`reference/mosaic.md` § 4). Approval. Stages 8–12 then run on the joined view, named like a single field's master.

### Stage 7 — Gradient

Narrowband: `run_gradient_correction` on each master; for a master listed in `channels.json` `mgc_dual_narrowband` (colour camera, Ha + OIII filter), MGC's dual narrowband mode is a second candidate (`reference/narrowband-dualband.md` § 0). Broadband: follow `reference/broadband.md` (SPFC + MGC when MARS covers the field, otherwise GradientCorrection). ABE (`run_abe`) only as a fallback the user accepts. Measure before and after with the helpers in `astro-helpers.js`: `radialProfile` (a centre-bright or blue-edged pattern from flats or vignetting), `bgBlocks` (uniformity over the whole field, 64 and 256 px) and `colProfile` (vertical and horizontal bands), with the subject excluded by an ellipse; plus `get_image_stats`. `measure_uniformity` compares four corners only and is blind to a radial pattern: report it, never decide on it alone. **Gate G4**. Approval.

### Stage 8 — Linear processing

- **Narrowband**: follow `reference/narrowband-dualband.md`: the channels of `channels.json` (extracted from a colour master with their expressions, or a mono master as it is), one channel from several filters combined by noise, then per channel BXT sharpening and NXT. **Gates G5, G6**.
- **Broadband**: follow `reference/broadband.md`: colour camera, SPCC, BXT sharpening, NXT; mono, R, G and B combined first (§ 5), L on its own. **Gates G5, G6**.
- **Mixed**: both, then the line channels go into the colour image at Stage 10 (`reference/broadband.md` § 4).

Show 1:1 before/after crops for deconvolution and for noise reduction. Approval after each of the two.

**End of phase 3.** `export_image` each finished linear view (the channels of `channels.json`: `Ha`, `OIII`, `SII`, `RGB`, `L`…) to `agentic/work/linear/<view>.xisf`, then `recipe <WS> phase linear --outputs <those files>`. Phase 4, and any re-run of it, starts from these files.

## Phase 4 — Look and deliver (Stages 9–12)

### Stage 9 — Stars out, stretch

Follow `reference/stretch-and-finish.md`: StarXTerminator on linear data, stars kept as a separate view; then check the **starless** background again (`bgBlocks`, `colProfile`): without stars, residual gradients and flat bands are easy to model and to see, and every one of them grows with the stretch. Fix them on the linear starless (`reference/broadband.md` § 3) before stretching. Then three stretch candidates side by side with their numbers (a colour image: the colour-preserving stretch, so bright cores keep their colour); **Gate G7** rejects a candidate that clips or flattens the subject. The user picks one; discard the other two.

### Stage 10 — Composition and finishing

Narrowband: build the palettes the user wants among those `channels.json` allows (HOO, SHO, Foraxx-style…) from `reference/narrowband-dualband.md`, show them side by side, keep one. LRGB, HaRGB: `reference/broadband.md` § 3b and § 4. Then finishing and star recombination from `reference/stretch-and-finish.md`: local contrast, then the **look** of `preferences.look` (`applyLook`, § 3), then each further change under a mask, with a before/after preview and a checkpoint. **Gates G13, G8**.

### Stage 11 — Export

**Gate G9** first: pixel medians from `get_image_stats` must show a stretched image (a still-linear image exports black). Convert to sRGB (`ICCProfileTransformation`, `targetProfile "sRGB IEC61966-2.1"`, `renderingIntent` 2 = relative colorimetric). File names come from `astro_project.py names <workspace>` (`<NAME>` = `<OBJECT>_<PALETTE>_<YYYY-MM-DD>`, Nebulis object id, palette, processing day; record the palette first with `recipe <WS> set palette=<PALETTE>`). `export_image` to `final/<NAME>` as `.xisf` (32-bit) and `.tif` (16-bit); for the web JPEG, `resample_image` with `mode: "scale"`, `factor` = 2048 / long side and `output_id: "web"`, export that copy as `final/<NAME>_web.jpg`, close it. PixInsight's JPEG is strongly compressed and carries no date: make `final/<NAME>.jpg`, the image for AstroBin and Reddit, as a quality-95 JPEG from the 16-bit TIFF (`sips -s format jpeg -s formatOptions 95` on macOS) and write its EXIF date with `exiftool -DateTimeOriginal=… -CreateDate=… -ImageDescription=…` (the date the user wants: processing day by default; the description holds the acquisition nights and the integration). Nebulis gets the image from the view itself at Stage 12. Keep the sRGB final view open.

### Stage 12 — Log and publish

Record `outputs` and `environment` (`recipe <WS> set`), then `astro_project.py log <WS>` writes `<workspace>/output/PROCESSING.md` (`reference/processing-log.md`). Then follow `astro-project` § 4: the session report (`report.json` is already derived from the recipe), the documentation page, the process icons (`.xpsm`), `project.json` again, and `astrobin.json` or `reddit.json` (r/astrophotography) only if the user wants them. Ask the user to save the PixInsight project as `output/pixinsight/<NAME>.pxiproject`. Then `astro_project.py bundle <workspace>` builds **one** project archive, `output/<NAME>_processing.zip`, always with the same layout (`astro-project` § 4): no raw data, no WBPP intermediates, no scratch. It also holds `nebulis/report.json`, which Nebulis shows on the object page (stages, previews, finals, log).

**Local source**: the archive stays in `output/`; tell the user where, and that it can be sent to Nebulis later with `NebulisAPI.uploadProject` once the connector is set up. Skip the rest of this stage but the last paragraph.

**Nebulis source**: after the user approves, with the `nebulis` skill (admin key), one async call at a time:

1. `NebulisAPI.projects(<OBJECT>)`: if an archive of the same name is already stored, ask before sending another.
2. The archive: the `NebulisAPI.uploadProject(...)` call that `bundle` prints, with `nebulisHooks({...})` as its options. Large archives are fine: from 64 MB up it goes in parts with its sha256 checked. If it stops (`{ stopped: true }`, a failed part, a cut network), run the same call again: it sends only the missing parts. Never run `bundle` again for it.
3. The image: `NebulisAPI.publish("<final sRGB view>", <OBJECT>, nebulisHooks({ title: "<palette> final", nights: [<the nights stacked>], format: "jpeg", markProcessed: true }))`. Several nights create a processing run that ties the image to them. With feature `publishHistory` the image's notes list the processes applied to the view; with `publishObjectCheck` a solved view that does not show the object is refused with `OTHER_OBJECT`: check the object picked and the view, tell the user, and publish with `allowOtherObject: true` only if they confirm (a mosaic panel or a wide field around the object). Check `NebulisAPI.images(<OBJECT>)` first, and ask before publishing a second image of the same run. Never zip a JPEG into a project archive: it would show as a second project.

Close every view this session created (never save views opened from files), leave only the final image open. `recipe <WS> phase look --outputs output/final/<NAME>.xisf …`.

**Preferences.** When the user changed a recommended value the same way more than once (a weaker denoise, a lower stretch), or said they always want something, offer to keep it: `astro_project.py prefs --set KEY=VALUE` (keys: `reference` of the `astro-project` skill, `preferences.schema.json`). Never change preferences without their OK.
