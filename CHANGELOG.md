# Changelog

## 1.0.9 (2026-12-31)

- **Gate G14, `measure_colour`: the colour and the noise as a jury sees them.** An AstroBin jury found an HOO of Sh2-112 processed in the panel "pale brown" and "noisy in the faint areas". The new tool measures a stretched colour view per luminance band (background, faint, mid, lit: colour, hue, saturation, brightness), how the subject's colours share out among seven hues, and the noise of the faint areas, and flags what the jury saw: `background_lifted`, `background_cast`, `noisy_faint`, and for a palette `brown_faint`, `brown_mid`, `one_hue`, `pale`. The agent measures each palette candidate and the finished image, and never shows an image as finished with a flag you have not accepted. On that HOO it raises all six flags; on the SHO redone the next day, the noise and the background pass.
- **Narrowband processing, from that review**: an HOO with no Ha in the green by default (it made the nebula orange, then brown), OIII raised above its background up to Ha before the palette, Ha as the luminance for a colour camera through a dual-band filter, gentler stretch targets (0.08 to 0.12 instead of 0.12 to 0.25), a second noise reduction on the stretched channels, no local contrast in noisy faint areas, and no warm look on a palette (`apply_look` leaves the warmth out by itself for a view named after one, such as `HOO` or `SHO_v2`).
- **The filters as sold, not the filter wheel's names.** The capture records each filter's `product` (*Askar ColourMagic D1, 6 nm*) and the lines it `passes` (Ha + OIII); the agent asks for them at stage 1. The processing notes open with *Filters: H = …, SII = …*, and `astrobin.json` and `reddit_post.md` tie each sub count to its filter. A state recorded before says what the filters pass in its stage-1 decision (*H = dual-band Ha/OIII*), which is read too.
- `make test` also runs the colour gate on synthetic images.

## 1.0.8 (2026-12-29)

- **Each picture published to Nebulis carries its own processing notes**, one step a line, in processing order: stacking (or *lights precalibrated by* the provider), masters, the mosaic join, gradient removal, colour calibration, deconvolution, noise reduction, stars, stretch, palette (that of the view published, when one session made several), finishing, export. They are built from the object's state, only what was applied (no rejected candidate, gate, measurement, file, folder, view name or coordinate), in the object's publishing language, and shown in the approval before anything is sent. Nebulis's AstroBin and Reddit guide writes its *Processing* part from them; until now Nebulis got the final view's own history, nearly empty when the view was built by PixelMath or a script (*Processed in PixInsight: Script x2 > ICCProfileTransformation*).
- **`processing_notes`** shows the notes for an object and a view; **`nebulis_set_notes`** replaces the notes of a picture already published (approved in the panel), for one published with a short PixInsight history.
- Needs a Nebulis connector with processing notes (nebulis-app/nebulis#211). With an older one, `nebulis_publish` sends what it sent before and says the connector should be updated; `nebulis_set_notes` is refused.
- `make test` runs the module's tests and a Node test of the Nebulis tools against a fake connector.

## 1.0.7 (2026-12-27)

- **The conversation no longer freezes on screen** after a long tool (a large project archive, copying the finals): the panel redraws its page after any tool that held PixInsight for more than 1.5 s, when a job ends and at the end of each of the agent's turns, as it already did when shown again. Resizing the window by hand is no longer needed.
- **`reddit_post.md` reads like a post**: the processing lines leave out file and folder paths, raw JSON and long decimals; a stage's note naming your folders is left out too. The guide asks the agent for a one-sentence note when a stage is done.

## 1.0.6 (2026-12-27)

- **Local export, as before.** Settings: *Export folder* (`{year}` allowed, e.g. `~/Astro/library/{year}`). At stage 11, `export_local` copies the finals (XISF, TIFF, full-size and web JPEG) to `<folder>/<object>/` with `astrobin.json` (AstroBin's form fields) and `reddit_post.md` (an r/astrophotography post), built from the object's state: no site coordinates, no mention of Astroagent. Files already there are kept unless the user agrees to replace them.
- **`export_image` `quality`** for a JPEG: the full-size JPEG is written at 95.
- The site no longer mentions the consent box removed in 1.0.3.

## 1.0.5 (2026-12-27)

- **No Astroagent in what is published.** Nebulis (the archive's notes and software, the report's tool), the PixInsight project's description, its documentation page and the archived conversation now say *Processed in PixInsight*; the agent is told never to name Astroagent, the panel or itself in titles, notes, history, archive names or the state. The display state of a view is the `Display:Stretch` property (`Astroagent:Display` is read and replaced).

## 1.0.4 (2026-12-26)

- **Publishing language**: what Nebulis shows (the image's title and history, the archive's title and notes) is in English, or in the conversation's language if you choose it. The agent asks once per object, before the first publication, and records the answer (`publish_language`) in the object's state. The state itself, and so the project's description, documentation page and Nebulis report, stay in English.

## 1.0.3 (2026-12-26)

Back to the panel of 25 December evening, without the changes made for PixInsight's CPD rules.

- **`run_pjsr` is offered again**, as before: the agent writes a script when no tool does what is needed. With *Astroagent's tools only*, the first one waits for your approval (*Run once*, *Allow for this conversation*, *Decline*). The *Let the agent write scripts* setting is gone.
- **No consent box** before the first conversation, and previews always go to the agent (the *Send image previews* setting is gone). What changes your Nebulis library still waits for your *Approve*.
- **`solve_image` `distortion`**: `false` solves without a distortion model, needed for a mosaic's central panel, since the canvas extends it; `mosaic_canvas` says so when the canvas loses its solution.

## 1.0.2 (2026-12-26)

- **Linear views are stretched on screen again.** Every view a tool opens, creates or changes gets PixInsight's auto-STF while it is linear (shadows clipping −2.8 σ, background 0.25, linked, zero borders left out), and none once a stretch tool has run or for a mask; the pixels never change. An STF you set yourself, or one saved in the file, is kept. `save_preview` previews a view with its own STF by default (`raw` for the pixels as they are).
- **`set_stf`**: one stretch for several candidates (`from_view_id`), per channel before colour calibration (`linked: false`), or none.

## 1.0.1 (2026-12-26)

Mosaics end to end, without scripts.

- **Mosaic tools**: `mosaic_panels` finds the panels (ASIAIR and NINA names, or the pointings), reports hours per panel and filter, the overlaps and the warnings, and builds a WBPP input of links with one folder per panel; `mosaic_canvas` builds the canvas from the central panel; `reproject_to_reference` puts each panel on it through the astrometric solutions; `mosaic_level` levels the panels on their overlaps (gates G10 and G11, with a dry run); `mosaic_merge` joins them with GradientMergeMosaic, brings the result back to the reference's level and gives it the canvas's solution. The `mosaic` topic of the guide uses them; `run_pjsr` is no longer needed for a mosaic.
- **The panel stays opaque when inactive** (PixInsight 1.9.6 build 1721 or later): the conversation stays readable while you work on an image.

## 1.0.0 (2026-12-26)

astroagent becomes a PixInsight module: a panel inside PixInsight where you talk with the AI agent you chose, which processes the session with PixInsight's own processes while PixInsight stays usable. The Claude Code plugin that drove PixInsight through pixinsight-connector (0.1.0 to 0.10.0) is archived as [astroagent-classic](https://github.com/jjmartres/astroagent-classic).

- **The panel** (C++, PCL): a conversation with any agent that speaks the Agent Client Protocol (Claude through `claude-agent-acp`, Codex through `codex-acp`, Pi and fw through `pi-acp`), kept to Astroagent's tools by default (no shell, no file access), with Web access as an option for Claude. Choice cards, a status badge with the agent's reasoning on hover, a chime when it waits, a maximize button, Help, Settings and a Sessions page.
- **61 tools** through an MCP server inside the module: environment check, Nebulis (object, frame analysis, plan, download; review, publish and project upload, each approved in the panel), local folders and subframe measurements, WBPP run in the same PixInsight as a job, plate solving with ImageSolver's engine, common crop, gradient, colour calibration, BXT, NXT, SXT, PixelMath, channels, star recombination, the colour-preserving stretch, MAS, GHS, looks (intent or reference image), masks, the quality gates, ICC conversion, resampling, star alignment, export, `fetch_url`, and a self-test.
- **Long work as jobs**: WBPP, downloads and long processes run as jobs; the panel sends their result to the agent when they end; the stop button cancels them.
- **Sessions that resume**: a per-object state (stages, decisions, the capture, processing time), the PixInsight project saved with its author, a description and a documentation page, *File → Load Project* detected, and a Sessions page to resume or delete conversations.
- **Delivery**: the finals, a web JPEG (`long_side`), side-by-side comparison images, and a project archive (ZIP64) with the PixInsight project, the finals, the documentation page, the conversation and a report for Nebulis.
- **What leaves your computer**: asked once before the first conversation, with or without image previews; scripts written by the agent (`run_pjsr`) are off by default and each one waits for approval when on; the agent's ACP adapter you installed is used first, otherwise it is fetched with `npx -y` (Node.js needed). Listed in `docs/CONNECTIONS.md`.
- **Built and signed by you**: no binary is published. `docs/BUILD.md` builds PCL and the module and signs it with your local signing identity.
- **Tests in CI**: the MCP server, jobs, project state and archive are tested on Ubuntu (libstdc++), the PJSR libraries and tools are parsed and loaded, and the site is built.
- The repository: the module at the root, the processing guide in `guide/`, the PJSR libraries in `lib/`. The skills, `astro_project.py`, `install.sh` and the plugin manifests are in astroagent-classic.

## 0.10.0 (2026-12-22)

Images are shown in PixInsight, not in a JPEG viewer: no more back and forth between the chat, a viewer and PixInsight.

- `astro-processing`: new helper `showInPixInsight(ids, o)` in `astro-helpers.js`. It shows the views of a decision (candidates, a before/after pair, the final image) tiled side by side in reading order, zoomed to fit, linear views with one linked auto-STF (or the STF of a given view, so candidates compare fairly), stretched views with none. `crops` puts the same named PixInsight preview on every view for 1:1 detail; `hideOthers` hides the other image windows.
- The JPEGs from `save_preview` are still written for the session report, but only opened on screen with the new preference `previews: "pixinsight+jpeg"` (default `"pixinsight"`).

## 0.9.0 (2026-12-22)

A warmer, deeper look by default: images came out flat, grey and cold.

- `astro-processing`, new helpers in `astro-helpers.js`:
  - `stretchColourPreserving`: the default stretch for colour images. It stretches each pixel's brightest channel and keeps the linear colour ratios in the bright parts, so cores keep their colour and no channel clips. On M78 the blue core stayed blue (R:G:B 0.56:0.73:0.95) where the per-channel stretch made it milky white (0.89:0.93:1).
  - `measureLook` and `applyLook`: a look applied in Stage 10, chosen at the start of the session. Intents `natural`, `warm` (the default) and `vivid`, or the look of a reference image (background, contrast, colour per brightness band, saturation). The tone curve runs on the brightest channel, colour ratios kept.
  - Stretch targets lowered (broadband 0.10 / 0.12 / 0.15, from 0.15 / 0.20 / 0.25); local contrast on three scales is now a default step; Gate G13 checks the look (background 0.05 to 0.10, no clipped core).
  - Measured on M78 (Telescope.live, LRGB): the old defaults gave a background at 0.14 and a mid-tone saturation of 0.15. `warm`, in one pass, gave 0.07 and 0.30. Matched to the ESO image of M78, background 0.08 against 0.075 and dust R/G 1.30 against 1.21. The session that made that image had needed six rounds of feedback to get there.
  - `broadband.md`: SPCC's background neutralisation greys the dust when a nebula fills the field.
- `astro-project`: `look` in `preferences.json` (`intent`, `reference`, `strength`), `warm` by default.
- README and site (four languages): the look, the colour-preserving stretch, thirteen gates.

## 0.8.0 (2026-12-19)

PixInsight 1.9.6 (#29), checked on build 1725. PixInsight 1.9.5 stays supported.

- `astro-processing`, new helpers in `astro-helpers.js`:
  - `gaiaReleases` and `solveGaia`: plate solving against the best Gaia release installed, DR4 included. `run_plate_solve` of pixinsight-connector (up to 2.5.6) is fixed to DR3/SP and fails without it.
  - `runMgc`: MultiscaleGradientCorrection with automatic scale factors, which `run_mgc` leaves off, and the correlation per channel. On M42 the factors were 3.7 to 5.1: the flux scales did not match.
  - `spfcDualNarrowband` and `runMgc` with `dualNarrowband`: MGC's dual narrowband mode for a colour master through an Ha + OIII filter, as a second candidate next to GradientCorrection in Stage 7. Not yet run on real dual-band data.
- `astro-project`: `profile plan` lists the masters that mode fits (`mgc_dual_narrowband` in `channels.json`).
- README and site (four languages): a local Gaia database (DR3 or DR4) in the requirements, and the Windows Security exclusions PixInsight 1.9.6 advises when folder searches are slow.

## 0.7.1 (2026-12-14)

Fixes from a first session on Windows 11 (#25), checked on Windows by the tester who reported them (symbolic links refused: hard links made, then rebuilt).

- `astro-project`:
  - `scan --profile` no longer stops with `KeyError: 'lights_read'` (the loop over the profile's filters reused the variable of the scan counts).
  - `rig.json`: `tec_setpoint_c` is optional, for uncooled cameras; with a cooled profile and no `SET-TEMP` read, `scan` says to pass it.
  - The script prints on a console that cannot show `→` or `°` (Windows cp1252): such characters are replaced, the command no longer fails after its files are written.
  - `recipe add` takes a step's `preview` from anywhere (the JPEG `save_preview` writes under `agentic/scratch/`), copies it to `output/doc/previews/s<stage>_<file>` and records it relative to `output/doc/`, so the session report and the archive show it. An `outcome` other than `accepted`, `adjusted` or `rejected` is refused with a message that says the sentence goes in `decision`; `SKILL.md` and `reference/report.md` say so too (the example in `report.md` had a preview outside `output/doc/`).
  - `icons` leaves out the calls undone by `restore_from_clone` (on the restored view, between its `clone_image` and the restore) and lists them; `--exclude-seq N …` leaves out single calls.
  - `local` and `panels --link`: where symbolic links are not allowed (Windows without Developer Mode), hard links instead, listed in `.astroagent-links` so a rebuild removes them and nothing else.
- `nebulis`: `publish` sends the view's own history as notes; a view created by PixelMath as a new image starts with an empty one. The skill says so, and `stretch-and-finish.md` recombines the stars in place.
- README and site (four languages): Windows requirement, Developer Mode or the raw data on the same drive as the processing folder.

## 0.7.0 (2026-12-11)

Five changes in one release. Nebulis is reached through its own PixInsight connector, and becomes optional: local folders work without it. Mosaics are processed panel by panel, then joined. A session is fixed in files, and runs step by step or autonomously. Any rig can be described once in an equipment profile. When Nebulis is used, it needs Nebulis 2.3.3 or later, the first release that ships the connector's script API (version 2).

astroagent talks to Nebulis only through the Nebulis Connector, the PixInsight script Nebulis ships, and its script API (`NebulisAPI`, nebulis-app/nebulis#133 and #135). The agent calls it with `run_pjsr` of the pixinsight MCP server. The Python client is gone: the server address and the API key stay in the connector's Settings, and astroagent no longer reads them.

- `nebulis`: the skill describes how to load `NebulisCore.js` (from PixInsight's `src/scripts/Nebulis/`) and call `NebulisAPI` version 2 or later: status, objects, sessions, signal-to-noise and hours left per filter (`snr`), Frame Analysis (`analysis`) and keep/reject decisions (`review`, by library path or by the downloaded file's path), the stacking plan (with `nearest` for a missing dark or flat), `download` (lights and matched calibration in `lights/<night>/<filter>/` and `calibrations/<type>/<set>/`, one `RIG_<rig>/` folder each with several rigs, `manifest.json`; resumable, as an async job with progress and stop), `publish` of a PixInsight view under its nights, and `uploadProject` (in parts, sha256 checked, resumable). New `scripts/nebulis-io.js`: `nebulisSaveContext` (object, telescopes, site and signal-to-noise saved as JSON), `nebulisAnalysisSummary`, `nebulisHooks` (wires `mcpProgress` and `mcpCancelRequested`), `nebulisWriteJSON`, `nebulisError`, and `nebulisFeatures`: the additions that came after version 2 without a version change, checked by presence. With them, Stage 4 sizes the download and checks the disk with `estimate`, the skill can list and download the new nights of every object already downloaded (`newNights`, `fetchNewNights`), and Stage 12 handles `publish` refusing a plate-solved view that does not show the object (`OTHER_OBJECT`, published anyway only when the user confirms) and sending the processing history as the image's notes (nebulis-app/nebulis#143, #145, #146, #147).
- Removed: `scripts/nebulis.py`, its API reference, the mock server and their tests, `config/astroagent.env.example` and the `ASTROAGENT_NEBULIS_URL`/`ASTROAGENT_NEBULIS_API_KEY` settings.
- `astro-processing`: Stage 1 gives each filter's signal-to-noise and hours left; Stage 2 reviews through `analysis` and `review`; Stage 3 explains a missing dark or flat with `nearest` and knows `flat_other_angle`; Stage 4 downloads every night in one resumable job (no more one night per call); Stage 4b crosses SubframeSelector with Frame Analysis by file path; Stage 12 uploads the archive and publishes the final view with its nights, which marks the object Processed.
- `astro-project`:
  - `scan` reads the connector's layout (`lights/<night>/<filter>/`, `RIG_<rig>/lights/`) as well as a Nebulis WBPP export, checks counts per night when the filter folder carries the files' own filter name (`Halpha` for the plan's `Ha`), takes `--lights DIR` for a lights folder renamed in the connector's Settings, and its Nebulis files come from `nebulisSaveContext` (`agentic/work/nebulis/`).
  - `bundle` writes `nebulis/report.json` in the archive, the run in Nebulis' processing-report format (version 1): each stage with its measurements and gates, proposal, decision and preview, the finals and `PROCESSING.md` as the log, which Nebulis shows on the object page (nebulis-app/nebulis#73). It then zips the archive itself into `output/<NAME>_processing.zip` (images, XISF and the PixInsight project stored, text deflated, ZIP64; free space checked; `--zip-dir`, `--no-zip`) and prints the `NebulisAPI.uploadProject` call.
  - `report.json` stages take an optional `outcome` (`accepted`, `adjusted`, `rejected`).
- Install (README, site in four languages, `install.sh`): step 3 is now the Nebulis Connector in PixInsight (integration turned on in Nebulis, repository added in PixInsight, server and key in the connector's Settings); the install prompt checks it with `NebulisAPI.status()`. The example session, the stages and the requirements follow.
- Nebulis is optional (#16). Stage 0 picks the data source: `nebulis` when the connector loads and answers, `local` otherwise (or when the user asks), with one line on why and never a stop.
  - New `astro_project.py local WS --lights DIR… --calibration DIR…` reads the FITS headers of the user's folders, never the pixels:
    - groups the lights per night × filter × exposure, with nights turning at local noon from `DATE-OBS` and the longitude;
    - matches darks, flats, flat-darks and bias with the setup's rules R1–R8, using the issue codes and `nearest` of the Nebulis plan;
    - writes `data/<OBJECT>/manifest.json` (`"source": "local"`) and the connector's layout as links to the files: nothing is copied and nothing is written next to them.
    - `--reject` leaves out the lights of a sub review; `--object`, `--camera`, `--longitude`, `--precalibrated` and `--no-links` cover the other cases.
    - It refuses to touch a Nebulis download, real files or a folder inside its own layout.
  - Without Nebulis, the sub review is SubframeSelector (Stage 4b moves to Stage 2), the calibration plan is the local manifest, there is no download, and the archive stays in `output/`.
  - `scan --from <previous rig.json>` fills the rig and site fields still empty, so the user is asked once across projects.
  - README and site in four languages: Nebulis is optional in the requirements, install step 3 and the install prompt.
- Equipment profiles (#21):
  - Any rig, described once: `$ASTROAGENT_ROOT/profiles/<name>.json` holds optics (focal length, reducers, rotator), camera (colour or mono, cooled or not, pixel size, sensor), the filters with the lines each passes, capture software, sites and calibration habits. There can be several, one per rig. Schema `profile.schema.json`. The reference rig ships as the example profile `askar91f-asi585mc`.
  - New `astro_project.py profile` command:
    - `detect` drafts a profile from the FITS headers and lists the questions left; filters are suggested from their names (dual, tri and quad-band, single lines, LRGB, light-pollution) for the user to confirm.
    - `set` records the answers (`filters.D1.lines=Ha/6,OIII/6`); `save` refuses an incomplete profile; `list` and `show`.
    - `match` picks the profile that fits a set of lights: camera, focal length or reducer, filter names.
    - `plan` writes `agentic/work/channels.json`: the path (narrowband, broadband or mixed), the master view of each filter, each channel with the PixelMath that extracts it, the palettes possible, and notes such as lines a colour sensor cannot separate.
  - The processing path follows the sensor and the lines, not the filter names:
    - the dual-band extraction works for any dual, tri or quad-band filter on a colour camera;
    - mono line masters are used as they are;
    - one channel from several filters is combined by noise;
    - mono R, G, B are combined into RGB, L is fused after the stretch, Ha goes into RGB.
  - Calibration follows the profile: dark temperature tolerance, none for an uncooled camera, dark and bias validity (`local --profile`). `scan --profile` fills `rig.json` and describes the filters from their lines. `inputs.json` records the profile and a digest of its file.
- Deterministic sessions (#18):
  - Two modes, chosen at the start of each processing session and switched whenever the user asks:
    - step by step, as before;
    - autonomous: the agent takes its recommendation and the user's preferences, and stops only at the user's checkpoints (palette, stretch, finish, crop, publication), on a failed gate, or when no option is clearly better.
  - Four phases instead of thirteen stages in a row: Prepare (0–4b), Stack (5), Linear (6–8), Look and deliver (9–12). Each ends on files.
  - New `astro_project.py` commands:
    - `inputs` locks the frames in `output/inputs.json` at the end of phase 1: path, size and header digest of every light and calibration file, the rejects, a fingerprint. `--check` compares the files on disk with it.
    - `recipe` (`init`, `add`, `phase`, `mode`, `set`, `rerun-from`) writes `output/recipe.json`: every decision as it is taken, with its measures, parameters, gates, and the rule behind an adaptive value. `report.json` is derived from it on every write.
    - `status` prints where a session stands and the files to reopen to resume, even after PixInsight was closed.
    - `log` writes `PROCESSING.md` from `inputs.json`, `recipe.json` and the connector's call logs.
    - `prefs` manages `$ASTROAGENT_ROOT/preferences.json`, the user's taste for every project.
  - JSON Schemas for the three files; `validate` checks any of them.
  - "Go back to the stretch": `recipe rerun-from` marks the later stages stale and names the files of the phase before, so they run again without stacking again.
  - The project archive carries `inputs.json` and `recipe.json`. The prose session file and the hand-kept call log are gone.
- Mosaics (#17):
  - New `astro_project.py panels WS [--link]` finds the panels:
    - from the names (ASIAIR `<target>_<row>-<col>` as Nebulis #92 reads them, NINA `<target> Panel <n>`), or from the pointings;
    - writes `agentic/work/panels.json` with frames and hours per panel and filter, the overlaps estimated from the headers, and warnings (no overlap, a filter missing, unequal integration);
    - with `--link`, builds a WBPP input with one `PANEL_<id>` folder per panel (links only).
  - `local` takes a mosaic's panels as one object.
  - `scan` adds `mosaic` to `rig.json`, and the project description, AstroBin fields and Reddit post say it.
  - New helpers in `astro-helpers.js`:
    - `mosaicCanvas` grows the central panel into a blank canvas that holds every panel, its solution following the crop;
    - `panelOverlaps` measures the overlaps;
    - `overlapFit` fits one panel's level onto others with a Deming regression on the overlap;
    - `applyLevel` applies a fit;
    - `matchPanels` levels every panel, in overlap order, with gate G11.
  - New `reference/mosaic.md` covers the whole workflow:
    - WBPP with `PANEL` as a `post` keyword and one registration reference per panel;
    - crop, BXT correction, plate solving and gradient correction per panel;
    - the join: canvas, `reproject_to_reference`, level match, GradientMergeMosaic, then the level and the solution brought back.
  - New gates: G10 overlap, G11 levels, G12 astrometry of the joined image. The whole chain was checked in PixInsight on synthetic panels with a known level difference (× 0.8 + 0.02). The fit found the correction within 0.2 %, and within 0.5 % with stars of different seeing in each panel, which are left out of the fit. The join follows the panels within 0.2 σ, with no step at the seams.
- CI parses `nebulis-io.js` and checks it holds no preprocessor directive (`run_pjsr` includes files as they are).

## 0.6.0 (2026-11-22)

A post for r/astrophotography, built to the subreddit's rules, next to the AstroBin export.

- `astro-project`: `astro_project.py reddit WS` writes `output/reddit.json`, a post for r/astrophotography built to its rules: a title with the object name only (rule 4), the final JPEG to upload in the post (rule 1; the web JPEG when the first is over 20 MB), and a body with the acquisition details (telescope, mount, camera, filters, subs × exposure per filter, calibration frames) and the processing details (software and versions, each stage done with its processes or applied values, palette) (rule 5). Facts only: the first line is left for the user's own words. Exit 2 when the mount or the report.json stages are missing; printed checks for what cannot be checked (rule 3 on pre-calibrated or remote data, the one-week wait for a reprocessing). `bundle` puts `reddit.json` in the archive.
- Site: the "Documented for you" card mentions the Reddit post for r/astrophotography, in four languages.

## 0.5.3 (2026-11-22)

`nebulis.py push` of a project archive over 2 GB failed on macOS with `0 NETWORK: cannot reach …: [Errno 22] Invalid argument` and stored nothing (M52, 3.4 GB with a 2.8 GB `.pxiproject`). The whole multipart body was built in memory and sent in one `send()`, which macOS refuses over 2 GiB; the error was reported as a connection failure although the server had been reached.

- `nebulis`:
  - Uploads (`push`, `image`) never read the whole file. One multipart POST is streamed in 8 MiB writes with an exact `Content-Length`.
  - Chunked upload through `POST /uploads`, `PUT /uploads/:id/chunks/:index`, `POST /uploads/:id/complete` when the server has it: above 1 GiB, or with `--chunked`. The sha256 is computed first, each chunk is read and sent alone, a failed chunk is retried 3 times with backoff. Progress on stderr at most every 5 % (`uploading M52_…zip 1.2 / 3.4 GB`), for files of 64 MB and more.
  - A chunked upload that fails or is interrupted (Ctrl-C) stays on the server, with a resume file in the temp folder: `push|image OBJECT --resume UPLOAD_ID` sends only the missing chunks. New exit code 4 for this case.
  - A server without the chunked API (404/405 on `POST /uploads`) gets the streamed POST; a file over what one POST can carry there (2 GB for an image, 20 GB for an archive) is refused before any byte is sent. The server's `maxSize` is shown (init answer or 413).
  - Errors: `cannot reach` only when no connection was made; a failure while sending is `upload failed after X of Y: [Errno N] …`. Errors without an HTTP status no longer start with `0`.
  - `push --bundle`: images, XISF, FITS and everything under `*.pxiproject/` are stored in the zip without compression, text is deflated (ZIP64 on); the free space of the temp folder is checked before zipping; `--tmp DIR` puts the zip elsewhere; the "already stored" check runs before zipping. A zip whose chunked upload stopped is kept for `--resume`.
- `astro-project`: `bundle` prints the archive size, and a note above 2 GB.
- `astro-processing`: Stage 12 says large archives are fine, and to resume a stopped push, never zip again.
- Tests: a local stub of both upload APIs; chunked upload of 300 MB checked byte for byte, resume after a dropped chunk and after Ctrl-C, fallback, refusal, `OSError` during the send, zip members, no `read_bytes`, flat memory; an opt-in test over 2.1 GiB (`ASTROAGENT_TEST_LARGE=1`).

## 0.5.2 (2026-11-21)

Shorter, more educational replies during processing, each with its options and a reasoned recommendation.

- `astro-processing`: every decision message has the same frame: *Measured*, *Options* (each with its pros and cons), *Recommendation* (the choice and why, tied to a number, a gate or the user's aim), *Preview*, then one question. The tone teaches briefly (one sentence the first time a process or a measure appears) and messages stay short (about 15 lines outside tables, no recap, full parameters in the session file and `PROCESSING.md`).
- Site: the stage 9 example shows the new frame (Options with pros and cons, Recommendation with its reason), in four languages; the label column is wider so the longer labels fit.

## 0.5.1 (2026-11-20)

Every image the agent puts before the user is shown twice, as in the M20 run (SHO, Telescope.live CHI-1), where it made each choice easy.

- `astro-processing`: under ground rule 1, each candidate, before/after, 1:1 crop and the final image stays open as a PixInsight view (with an STF while linear), and its `save_preview` JPEG is opened on screen at once (`open` on macOS, `xdg-open` on Linux, `start ""` on Windows; several at once to compare). `save_preview` and `save_and_show_preview` only write the file. The message names each JPEG and its view; a candidate's view is closed once the user has chosen.

## 0.5.0 (2026-11-18)

Pre-calibrated lights are now handled by the Nebulis server as well as by the client: the M16 run (Telescope.live CHI-1, calibrated by the provider) showed that the export could carry calibration frames of another camera.

- `nebulis`: `plan` and `fetch --precalibrated` send `"precalibrated": true` in the request body, so the server attaches no calibration frame and raises no calibration issue (nebulis-app/nebulis#46). Lights whose header says they are calibrated (`PROC = 'True'`) are detected by the server without the flag. The plan shows the plan-level `precalibrated` flag, each group's camera and telescope, and an `already calibrated` line for a calibrated group, when the server returns them. Older servers ignore the field, and the client still sets their calibration issues aside.

## 0.4.0 (2026-11-16)

One name per processing run, and one layout for every project archive pushed to Nebulis. The first two archives (NGC891, SH2-112) differed: a PixInsight project in one only, named `ngc891.pxiproject`; session records in `processing/` or `work/`; the JPEG for Nebulis named `_final.jpg` or `_q95.jpg`.

- `astro-project`:
  - A run is named `<OBJECT>_<PALETTE>_<YYYY-MM-DD>` (Nebulis object id, palette, processing day). New `names` command: prints it and every name derived from it (PixInsight project, final files, icons, archive); the date comes from `output/final/` when the files exist.
  - New `bundle` command: rebuilds `output/push/` with a fixed layout (`PROCESSING.md`, the JSON files, `<NAME>.xpsm`, `doc/`, `final/`, `pixinsight/<NAME>.pxiproject/`, `session/`), notes files that do not follow the name, exits 2 on what is missing, and prints the `nebulis.py push` command with the archive name, title and software.
  - `xpsm` writes `output/<NAME>.xpsm` instead of `Process Icons - <name> - <palette> workflow.xpsm`; it needs the palette from `report.json`.
- `astro-processing`: Stage 11 exports `final/<NAME>.xisf`, `.tif`, `_web.jpg`, and `<NAME>.jpg` is the quality-95 JPEG for Nebulis and AstroBin (no more PixInsight JPEG beside it). Stage 12 asks the user to save the PixInsight project as `output/pixinsight/<NAME>.pxiproject`, then builds the archive with `bundle`.
- `nebulis`: the skill names the archive `<NAME>_processing.zip`, built by `bundle`.
- README: the dual-band path has now run end to end (SH2-112, HOO, 11.8 h).
- The archives of the first two runs (NGC891, SH2-112) were rebuilt with `bundle` and pushed again under the new names.

## 0.3.1 (2026-11-15)

From importing a Telescope.live library (calibrated lights from CHI-1, SPA-1, SPA-2 and AUS-2) into Nebulis.

- `nebulis`:
  - `objects --search` uses the server's search, which knows designations and aliases. The client matched the raw text, so `--search "NGC 2264"` found nothing for `NGC2264`.
  - Every command takes the object as an id, a designation in any spacing or case, or an alias (`sessions "M 83"`, `object "Crescent Nebula"`), and calls the API with the object's id.
  - `plan` and `fetch --precalibrated`, for lights that are already calibrated: `no_dark`, `no_flat` and the other calibration issues are shown as ignored and do not block the export. Without the flag, a plan whose only errors are calibration issues suggests it.
- `astro-processing`: Stage 3 and `reference/calibration-rules.md` describe pre-calibrated lights. Confirm them with the user, then fetch lights only and run WBPP without calibration frames.

## 0.3.0 (2026-11-15)

Fixes from the first end-to-end run on real data (NGC 891, broadband OSC, 276 × 150 s).

- `nebulis`:
  - New `image` command: adds a finished image (JPG, PNG, TIFF, XISF, FITS) to the object through `POST /library/objects/:id/processed-images`, so it shows in the object's Processed images and in the gallery. `images` lists them. `push` is for the one project archive of a run; a zipped JPEG pushed there showed as a second project.
  - `fetch`: fetch one night per call for large exports (a 7 GB multi-night export stopped the server mid-build); dedupe the calibration frames each night repeats.
  - `api.md` documents the processed-image endpoints.
- `astro-processing`:
  - New Stage 4b, subframe selection (`reference/subframe-selection.md`): SubframeSelector measurements, robust outlier flags crossed with the Nebulis `clouds` flags, and a WBPP input of symbolic links so the raw data is never touched.
  - Stage 5: `run_wbpp` with `extra_params {autoIntegrationMode: false, rejection_4: 8}`. WBPP switched a 303-frame group to FastIntegration (no local normalization, weights or rejection), and the connector's `rejection: "Auto"` is read by WBPP 3.2 as Averaged Sigma Clipping. Read the WBPP log to confirm; clean intermediates between runs.
  - Gate G4 no longer relies on a four-corner comparison, which missed a centre-bright, blue-edged flat residual: new PJSR helpers `radialProfile`, `bgBlocks`, `colProfile` and `correctBands` in `astro-helpers.js`; MGC scale and MARS files; background clean-up on the linear starless (GradientCorrection + ABE, column bands from the flats).
  - Stretch: MultiscaleAdaptiveStretch candidates for a bright compact subject; Gate G7 also checks the subject's high percentiles.
  - Finishing: background-only noise and colour-mottle treatment under an inverted mask; stars stretched with `mtf` and screen-blended (`star_protected_blend` gave hollow cores, `stretch_stars` 0.2 × 2 was too faint).
  - Export: sRGB with the right intent; a quality-95 JPEG with an EXIF date for Nebulis and AstroBin.
  - Ground rules: one PixInsight call at a time; numeric enumerations in PJSR; a modal PixInsight dialog blocks the connector.
- `astro-project`:
  - `icons` reads pixinsight-connector 2.5.2 calls, which wrap their code in a function: BXT, NXT, SXT, MGC, ABE, Curves, LHE and Crop were missed before. `--from-seq` and `--exclude-view` leave out an abandoned attempt and rejected candidates. `icons.js` writes its result file itself (run it with `run_pjsr_file`); `xpsm` reads it by default.
  - How to `scan` merged or filtered exports; session-report previews kept inside `doc/`.

## 0.2.0 (2026-11-06)

- New `astro-project` skill and `scripts/astro_project.py` (standard library only):
  - `scan` builds `output/rig.json` from the Nebulis export's `manifest.json`, the FITS headers of the lights (read without the pixels) and the Nebulis object, telescope profile and observing site; records where each value came from; asks only for what is missing; validated against `reference/rig.schema.json`.
  - `project` writes the PixInsight project description (`project.json`), `doc` a documentation page, `report` a session report of every stage (measured, proposed, decided, parameters, gates), `astrobin` the AstroBin form fields (optional).
  - `icons` and `xpsm` turn the processes the session actually ran, read from the pixinsight-connector call log, into a process icon set serialized by PixInsight.
  - Pages in the astroagent colours (Night, OIII, H-alpha) with a light/dark switch, self-contained.
- `nebulis.py`: `object`, `telescopes` (connection details stripped) and `site` commands.
- `astro-processing`: bootstraps the project after Fetch, researches the object while WBPP runs, writes the documentation at Stage 12; rig facts come from `rig.json` when present.
- Releases: a version bump in `plugin.json` on `main` creates the `vX.Y.Z` tag and the GitHub release from this file, and moves the `latest` tag; the install commands follow `latest`.
- Site redesigned: the example session replayed like a terminal recording at the top, gains, the approval loop, install with shell tabs; optional Nebulis Connector setup in PixInsight.

## 0.1.0 (2026-11-06)

First version, not yet run end to end on real data.

- `astro-processing` skill: 12-stage workflow with an approval at every stage; rig, calibration rules, quality gates, dual-band D1/D2 extraction and palettes, broadband path, stretch and finishing references; PJSR border helper.
- `nebulis` skill: `nebulis.py` client for objects, sessions, Frame Analysis and review, stacking plan, WBPP export download, project archive upload; tests against a mock API.
- Claude Code plugin manifest, `install.sh` for Claude Code and OpenCode, CI.
- Workflow skill renamed `astro-processing`; the setup is described generically.
- Usage section on the site and in the README: an example Claude Code session and tips.
- Nebulis settings read from `ASTROAGENT_NEBULIS_URL` and `ASTROAGENT_NEBULIS_API_KEY`, or from `~/.config/astroagent/env`.
- Logo (“Stretch to light”), brand kit in `brand/`, website in English, French, Spanish and Italian on GitHub Pages.
