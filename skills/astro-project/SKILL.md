---
name: astro-project
description: >-
  Describe and document one astrophotography campaign processed with astroagent: build a schema-validated
  rig.json (target, site, optics, camera, filters, per-night sequences) from the manifest of the Nebulis
  download (or of local folders, without Nebulis), the FITS headers and Nebulis profiles; write the PixInsight project description (project.json), a
  documentation page (doc/index.html), a session report of what was measured, proposed and decided
  (doc/session-report.html), process icons with the parameters actually applied (.xpsm) and, on request,
  AstroBin form fields (astrobin.json) and an r/astrophotography post (reddit.json), and the project archive with a
  report Nebulis shows (bundle). Also keeps the user's equipment profiles (one per rig, built by an interview from
  the FITS headers): "set up my rig", "new profile", "my travel rig", "change my filters". Called by astro-processing after the download and at the end; also on its own for "document Sh2-105", "bootstrap the project", "make the project
  description", "process icons", "xpsm", "astrobin post", "reddit post", "r/astrophotography", "session report".
license: MIT
metadata:
  author: jjmartres
  version: "0.10.0"
---

# Astro project

Everything here is about one processing workspace, `$ASTROAGENT_ROOT/<OBJECT>` (default `~/Astro/Processing/<OBJECT>`), laid out by the `astro-processing` skill:

| Path | What |
|---|---|
| `data/<OBJECT>/` | Without Nebulis, the same layout made of links to the user's folders (`astro_project.py local`, `"source": "local"` in `manifest.json`). With Nebulis, what the connector downloaded (`NebulisAPI.download`): `manifest.json`, `lights/<night>/<filter>/`, `calibrations/<darks\|flats\|flat-darks\|bias>/<set>/`, or one `RIG_<rig>/` folder of each with several rigs. A Nebulis WBPP export (`Lights/NIGHT_*/FILTER_*`, `Darks/`…) reads the same. **Read-only.** |
| `agentic/work/` | Scratch: Nebulis JSON (`nebulis/`), `icons.json`, `icons.js` |
| `output/rig.json` | The campaign description, validated against `reference/rig.schema.json` |
| `output/research.json` | Object research you write (`reference/research.md`) |
| `output/report.json` | Session report you write at the end (`reference/report.md`) |
| `output/project.json` | PixInsight project description, one line |
| `output/doc/index.html`, `output/doc/session-report.html` | The two pages |
| `output/<NAME>.xpsm` | Process icons |
| `output/pixinsight/<NAME>.pxiproject` | The PixInsight project, saved by the user |
| `output/push/` | The project archive's content, built by `bundle` |
| `output/<NAME>_processing.zip` | The project archive for Nebulis, built by `bundle` |
| `output/astrobin.json` | Only when the user wants it |
| `output/reddit.json` | Only when the user wants it: the r/astrophotography post |

The pixinsight-connector writes only under `agentic/` and `output/`; keep every file of this skill there too. Never write under `data/`.

**Names.** One run has one name, `<NAME>` = `<OBJECT>_<PALETTE>_<YYYY-MM-DD>`: the Nebulis object id (`rig.json` `target.name`, e.g. `SH2-112`, `NGC891`), the palette (`report.json`, e.g. `HOO`, `RGB`) and the processing day. `astro_project.py names <WS>` prints it with every name derived from it; use those names, never your own: the PixInsight project, the final files, the icons and the Nebulis archive all follow it.

**Mosaics.** `astro_project.py panels <WS>` finds a mosaic's panels (ASIAIR `<target>_<row>-<col>`, NINA `<target> Panel <n>`, or the pointings with `--by-pointing`) and writes `agentic/work/panels.json`; `--link` builds the WBPP input with one `PANEL_<id>` folder per panel (astro-processing `reference/mosaic.md`). A later `scan` puts the mosaic in `rig.json` (`mosaic`: panels, layout, frames and hours per panel), and `project`, `astrobin` and `reddit` say it.

`scan` takes the newest `data/*/manifest.json`. With several rigs, pass the rig processed: `--export data/<OBJECT>/RIG_<rig>`. When what was stacked differs from the download (frames excluded at Stage 4b), give `scan` a folder that matches it: a folder in `agentic/work/` with a `manifest.json` (the groups, `kept` set to the frames actually stacked, nights with nothing kept left out) and `lights/<night>/<filter>/` holding symbolic links to those lights (hard links on Windows without Developer Mode); then `scan <WS> --export <that folder>`. When the connector's lights folder has another name (its Settings), add `--lights <lightsFolder>`. Correct the telescope model and site name with `--set` when Nebulis gives a profile name (`ASIAIR`, `Backyard`).

The script is `scripts/astro_project.py` next to this file (standard library only). Run it with `python3`; every command prints what it did and what is missing.

## Equipment profiles

A profile describes one rig, once, for every project: optics (focal length and reducers, rotator), camera (colour or mono, cooled or not, pixel size, sensor), the filters as the `FILTER` header names them with the lines each passes, capture software, sites, calibration habits. The user can keep several (`$ASTROAGENT_ROOT/profiles/<name>.json`, schema `reference/profile.schema.json`). The reference rig ships as an example: `reference/profiles/askar91f-asi585mc.json`.

**The interview** ("set up my rig", "new profile", or no profile fits a session's lights):

1. `astro_project.py profile detect <folder of a few recent lights> [more folders] --name <name>` drafts the profile from the FITS headers: camera, pixel size, sensor size, gains, Bayer pattern, cooling setpoint, focal lengths (the most common is the scope, the others reducers), filter names with a suggestion for known filters, capture software, site coordinates. It prints what it found and the questions left.
2. Show what was found in a few lines, then ask every question **in one message**, grouped: optics (telescope, aperture, rotator), camera (colour or mono, cooled, when the headers do not say), each filter (confirm the suggestion, or its kind and lines with bandwidths: `Ha/7,OIII/7`), calibration habits (how long darks and bias stay valid, when flats are shot, flat-darks or bias). A filter suggestion is a guess from its name: names differ between brands (IDAS LPS-D1 is broadband, Askar D1 dual-band), so the user confirms every one.
3. `astro_project.py profile set <name> KEY=VALUE …` with the answers: dotted keys, filters by name (`filters.D1.confirmed=true`, `filters.Ha.kind=line`, `filters.Ha.lines=Ha/3`, `filters.Ha.model="Antlia 3nm Ha"`, `optics.reducers=[{"name": "0.8x", "focal_length_mm": 480}]`). It prints the questions still open.
4. `profile show <name>` to the user, then `profile save <name>`: it refuses an incomplete profile and checks it against the schema.

Edit later the same way ("change the filters of my travel profile": `profile set`, then `profile save`). `profile list` shows the user's profiles and the examples; `profile save <name> --file <example>` starts from an example. Sites stay on this computer: never copy their coordinates into anything shared.

**In a session**: `profile match <workspace or folder of lights>` scores each saved profile on the camera (`INSTRUME`), the focal length (scope or a reducer, within 3 %) and the filter names; `profile plan <workspace>` gives the channels and palettes (astro-processing Stage 1). `inputs` records the profile with a digest of its file, `local --profile` and `scan --profile` use it (calibration habits; rig.json fields still empty and filter descriptions).

`profile plan` also lists, under `mgc_dual_narrowband`, the masters PixInsight 1.9.6 can correct with MGC's dual narrowband mode: colour camera, Ha and OIII only, both bandwidths known.

## 1. Bootstrap: rig.json

Run once the lights are in `data/` (Stage 4 of astro-processing, or on its own on an existing workspace).

1. **Local source** (no Nebulis, see astro-processing Stage 0): skip this step. `data/<OBJECT>/` comes from `astro_project.py local` (astro-processing Stage 3), and `scan` reads it the same way. Pass `--from <a previous project>/output/rig.json` to fill the rig and the site from the last project, so the user is asked only once across projects.
   **Nebulis source**: collect what Nebulis knows into scratch files, with one `run_pjsr` call through the `nebulis` skill (it loads `NebulisCore.js` and `nebulis-io.js`): code `JSON.stringify(nebulisSaveContext("<OBJECT>", "<WS>/agentic/work/nebulis"))`. It writes `object.json`, `telescopes.json` (no connection details), `site.json` and `snr.json`, and returns what it could not read: not fatal, continue without that file.
2. `astro_project.py scan <WS> --object agentic/work/nebulis/object.json --telescope agentic/work/nebulis/telescopes.json --site agentic/work/nebulis/site.json` (local source: `scan <WS>`, with `--from` when there is a previous project). Add `--profile <name>` with the session's equipment profile: it fills the telescope, camera and filter descriptions still empty.
   It reads `manifest.json` (nights, filters, exposures, gains, kept subs, the calibration sets Nebulis matched) and the FITS headers of every light (`TELESCOP`, `INSTRUME`, `FOCALLEN`, `XPIXSZ`, `NAXIS1/2`, `BAYERPAT`, `RA/DEC` or `OBJCTRA/OBJCTDEC`, `SITELAT/SITELONG/SITEELEV`, `SET-TEMP`, `XBINNING`), never the pixels. Headers win for optics and where the data was shot; Nebulis gives the telescope model, the site name and its Bortle class, the object's catalogue position and names. `provenance` in rig.json says where each value came from.
3. Show the user the summary it prints (one line per filter: subs, exposure, gain, nights, hours) and, **in one message**, ask only for what it lists as missing: required fields first, then the recommended ones (aperture, sensor name, elevation, a description per filter: vendor, model, passbands, bandwidth). Do not ask for anything already filled.
4. Write the answers with `scan <WS> --set KEY=VALUE ...` (dotted paths: `telescope.aperture_mm=91`, `camera.sensor="Sony IMX585"`, `filters.D1="Askar Colour Magic D1, Ha + OIII, 6 nm"`, `mount="ZWO AM3N"`). A value set this way is never overwritten by a later scan. Exit 0 means rig.json is valid; exit 2 lists what is still missing.

From now on rig.json is the source for rig facts in this workspace: image scale for plate solving, sensor type, filters. If it disagrees with the astro-processing `reference/rig.md`, rig.json wins (it comes from this data).

## 2. Research: research.json

Start from `agentic/work/nebulis/object.json` when there is one (Nebulis already has type, constellation, magnitude, distance, size, description; local source: from the object's name and the headers' coordinates), then search the web: at least three searches (physical data and distance; nature and structure; discovery and notable observations; imaging advice for the filters in rig.json). Prefer SIMBAD, NASA/ESA, peer-reviewed papers and catalogues; note conflicting values rather than picking silently. Write `output/research.json` following `reference/research.md`, in your own words (no copied paragraphs), each claim traceable to a reference in the file. Show the user the summary line and the key facts before going on.

## 3. Project description: project.json

`astro_project.py project <WS>`. It needs a valid rig.json and uses research.json and report.json when present (run it again at the end so the palette and notes are in). Tell the user:

- **Description** field of the PixInsight project: the `description` value. On macOS, offer to copy it: `python3 -c "import json;print(json.load(open('<WS>/output/project.json'))['description'])" | pbcopy`.
- **Documentation** field: the path to `output/doc/index.html`.

## 4. At the end of processing

Called from Stage 12 of astro-processing, after `PROCESSING.md` is written.

1. **report.json** is derived from `output/recipe.json` each time `recipe <WS> add` or `set` writes it (`reference/report.md`): nothing to write. Check that every stage run is in it. A stage missing from the recipe is added with `recipe <WS> add`, facts only: no stage or value that did not happen. Sessions started before 0.7 have no recipe: write `report.json` by hand from their session file, as before.
2. **Pages.** `astro_project.py report <WS>`, then `astro_project.py doc <WS>` (the doc page links to the session report and shows `output/final/*_web.jpg` when present). Open each in a browser or describe them; check that numbers match PROCESSING.md.
3. **Process icons.** `astro_project.py icons <WS> [--from-seq N] [--exclude-view REGEX] [--exclude-seq N …]` reads the pixinsight-connector call logs (`agentic/**/*.jsonl`), keeps the processing calls that succeeded and the process instances they ran, and writes `agentic/work/icons.js`. Leave out an abandoned attempt (`--from-seq`) and rejected candidates or diagnostic views (`--exclude-view`), single calls by number (`--exclude-seq`); calls undone by `restore_from_clone` are left out on their own. Check the printed list against PROCESSING.md. Run `agentic/work/icons.js` with `run_pjsr_file` (it writes `agentic/work/icons-result.json` itself and returns a summary); then `astro_project.py xpsm <WS>`. PixInsight itself serializes each instance (`toSource("XPSM 1.0")`), so parameter names and values are exactly what ran. Report the icons that could not be converted. Details and limits: `reference/process-icons.md`.
4. **project.json** again (step 3), so it carries the palette.
5. **astrobin.json**, only if the user asked for it or says they post on AstroBin: `astro_project.py astrobin <WS>`. One acquisition row per night and filter, with the calibration frame counts; `image_file` stays empty (the user uploads). Fields: `reference/outputs.md`.
   **reddit.json**, only if the user wants to post on r/astrophotography: `astro_project.py reddit <WS>`. It follows the subreddit's rules: the title names the object only (rule 4: no equipment, palette or integration), the image is the one to upload in the post itself (rule 1: no link elsewhere, except AstroBin), and the body lists the acquisition (telescope, mount, camera, filters, subs × exposure per filter, calibration frames) and the processing (software, then each stage done with its processes or applied values, from report.json) (rule 5). It holds facts only: the first line is a placeholder that the user replaces with their own words. Never write that part for them, never add emojis: posts written by the agent were removed from r/PixInsight. Exit 2 lists what rule 5 needs and is missing (mount: `scan --set mount=…`; report.json stages). Show the user the printed checks, especially rule 3 when the lights came pre-calibrated (remote or professional data may not be allowed). On macOS, offer to copy the body: `python3 -c "import json;print(json.load(open('<WS>/output/reddit.json'))['body'])" | pbcopy`.
6. **PixInsight project.** Ask the user to fill the project's Description (step 3) and Documentation fields, then save it with *File → Save Project As* as `output/pixinsight/<NAME>.pxiproject` (the path `names` prints). Optional: without it the archive has no `pixinsight/` folder.
7. **Archive.** `astro_project.py bundle <WS>` rebuilds `output/push/` in the standard layout below, lists what it placed, notes files that do not follow `<NAME>`, writes `nebulis/report.json` (the run in Nebulis' processing-report format: each stage with its measurements, proposal, decision and preview, the finals and `PROCESSING.md` as the log; Nebulis shows it on the object page), zips it all into `output/<NAME>_processing.zip` and prints the `NebulisAPI.uploadProject` call (the `nebulis` skill sends it; with a local source the zip simply stays in `output/`). `--zip-dir DIR` puts the zip on a disk with more room; `--no-zip` only rebuilds `output/push/`. Exit 2 lists what is missing (PROCESSING.md, rig.json, report.json, project.json, `doc/`, `final/<NAME>.xisf`). `--add FILE` puts another session record in `session/`. The session report's previews must be inside `output/doc/` (copy them to `output/doc/previews/` and use `previews/<file>` in report.json), or the links break in the archive.

```text
<NAME>_processing.zip
├── PROCESSING.md
├── rig.json  research.json  inputs.json  recipe.json  report.json  project.json  [astrobin.json]  [reddit.json]
├── <NAME>.xpsm
├── doc/            index.html, session-report.html, previews/
├── final/          <NAME>.xisf, <NAME>.tif, <NAME>.jpg, <NAME>_web.jpg
├── pixinsight/     <NAME>.pxiproject/   (when saved)
├── session/        ss_flagged.txt, subframeselector*.csv (astro-session.md, call-log.md from older sessions)
└── nebulis/        report.json   (what Nebulis shows; the root report.json is astroagent's own)
```

## Rules

- **Never invent** a fact about the object, the equipment or the session. Unknown stays empty and is listed as missing.
- **Ask once**, grouped, and only for what the script reports missing.
- The pages are generated: change the JSON and re-run the command rather than editing the HTML.
- The Nebulis key never reaches this skill: it stays in the connector's Settings, and `NebulisAPI.telescopes` returns no connection details.
