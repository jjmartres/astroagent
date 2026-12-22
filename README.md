<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="brand/astroagent-horizontal-reversed.svg">
    <img src="brand/astroagent-horizontal.svg" alt="astroagent" width="420">
  </picture>
</p>

<p align="center"><a href="https://jjmartres.github.io/astroagent/">Website</a> · <a href="https://jjmartres.github.io/astroagent/fr/">Français</a> · <a href="https://jjmartres.github.io/astroagent/es/">Español</a> · <a href="https://jjmartres.github.io/astroagent/it/">Italiano</a></p>

# astroagent

Agent skills to process astrophotography campaigns, shot with your rig, described once in an equipment profile (built and tested on mine: Askar 91F, ZWO ASI585MC Air, Askar D1/D2 dual-band filters), from the **Nebulis** library, or from plain folders of lights and calibration frames, to a finished image in **PixInsight**, with an AI agent (Claude Code or OpenCode) that proposes every stage and waits for your approval, or, in autonomous mode, runs on its own up to the decisions of taste.

> **AI-assisted, not AI-processed.** The language model never touches your image: it measures, proposes and waits for your go, at every stage or, in autonomous mode, at the checkpoints you choose (palette, stretch, finish, crop, publication). Every operation runs in PixInsight, as a PixInsight process or a plug-in installed in it (BlurXTerminator, NoiseXTerminator, StarXTerminator), and is saved as process icons you can reload and run again yourself.

Nothing here modifies PixInsight or the connector: PixInsight is operated through [pixinsight-connector](https://github.com/mxcoppell/pixinsight-connector), used as published on npm. Nebulis is reached the same way, through the script API of its own PixInsight connector (the Nebulis Connector, shipped by Nebulis): astroagent carries no Nebulis client and never sees your API key. Nebulis is optional: without its connector, the agent works on your own folders, reads the FITS headers, matches the calibration with the same rules and links the files into the workspace without copying them. This repository holds only knowledge (skills), a project documentation script and two PJSR helpers.

| Skill | What it does |
|---|---|
| `skills/astro-processing` | The workflow: sub review, calibration plan, WBPP stacking, narrowband channels from the filters' lines (dual-band extraction on a colour camera, or mono masters) and HOO/SHO palettes, or the broadband path (colour camera or mono LRGB), starless stretch with three candidates (colour-preserving for colour images), a look you choose (natural, warm, vivid, or matched to a reference image), finishing, export, `PROCESSING.md`, publish back to Nebulis. Rig facts, calibration rules and quality gates are in its `reference/` folder. |
| `skills/astro-project` | Describes and documents each processed campaign: `rig.json` (target, site, optics, camera, filters, per-night sequences) read from the Nebulis download and the FITS headers, the PixInsight project description, a documentation page, a session report of every stage, process icons with the parameters actually applied, the project archive with a report Nebulis shows on the object page, and AstroBin form fields or an r/astrophotography post on request. Script: `scripts/astro_project.py`. |
| `skills/nebulis` | How to drive Nebulis through the Nebulis Connector's script API (`NebulisAPI`, called with `run_pjsr` inside PixInsight): objects, nights, signal-to-noise per filter, Frame Analysis and keep/reject review, stacking plan, resumable download of lights and matched calibration, publish of the final image, upload of the project archive. PJSR helpers: `scripts/nebulis-io.js`. Usable on its own. |

## How a session runs

```mermaid
flowchart TD
    start(["You: process Sh2-105"]) --> s1
    subgraph neb["Nebulis (Nebulis Connector, inside PixInsight)"]
        s1["1 · Object, nights, SNR per filter"] --> s2["2 · Sub review<br/>Frame Analysis grades"] --> s3["3 · Calibration plan<br/>attached flats, matched darks/bias"] --> s4["4 · Download lights and calibration"]
    end
    subgraph pi["PixInsight (pixinsight-connector)"]
        s5["5 · WBPP stacking"] --> s6["6 · Crop, BXT correct, plate solve"] --> s7["7 · Gradient"] --> s8["8 · Linear: channels, BXT, NXT"] --> s9["9 · Stars out, 3 stretch candidates"] --> s10["10 · Palette, finishing, stars back"] --> s11["11 · Export"]
    end
    s4 --> s5
    s11 --> s12["12 · PROCESSING.md, publish to Nebulis"]
    gate{{"Step by step: numbers, proposal, preview → your approval<br/>Autonomous: stops at your checkpoints and on a failed gate"}}
```

The stages fall in four phases: **Prepare** (1–4b), **Stack** (5), **Linear** (6–8) and **Look and deliver** (9–12). Each phase ends on files: the locked list of frames, the masters, the finished linear images, the finals.

At the start of a session you choose the mode:
- **Step by step**: every stage measures, proposes with a preview and waits.
- **Autonomous**: the agent takes its recommendation and your preferences, reports each stage in a few lines, and stops only at your checkpoints, on a failed gate, or when no option is clearly better.

You can switch mode at any time ("continue on your own", "stop, I want to see each step").

Three files make a session repeatable:

| File | What it fixes |
|---|---|
| `output/inputs.json` | The exact frames stacked, with a fingerprint, locked at the end of Prepare. |
| `output/recipe.json` | Every decision as it is taken, with its measures, parameters and gates. |
| `$ASTROAGENT_ROOT/preferences.json` | Your taste for every project: default mode, checkpoints, the look (natural, warm by default, vivid, or a reference image), where images are shown (`previews`: PixInsight only by default, or also as JPEGs), palettes, stretch, noise reduction, star size. |

With the same inputs and the same recipe, the session gives the same image. It resumes from these files even after PixInsight was closed, and it can go back to any stage ("the stretch was too strong") without stacking again. `PROCESSING.md` and the session report are built from them.

## Results

Four campaigns processed with astroagent: two from my own backyard in the French Alps, one broadband and one dual-band, and two from [Telescope.live](https://telescope.live/) remote data. Every stage was measured, proposed, approved and run in PixInsight; the figures come from the processing logs. Tokens count everything the agent read and wrote over the session, about 99 % of it re-read from the prompt cache.

| NGC 891 · Silver Sliver Galaxy | Sh2-112 · HOO |
|---|---|
| [![NGC 891, RGB](site/results/NGC891_RGB_2026-11-15.jpg)](site/results/NGC891_RGB_2026-11-15.jpg) | [![Sh2-112, HOO](site/results/SH2-112_HOO_2026-11-16.jpg)](site/results/SH2-112_HOO_2026-11-16.jpg) |
| RGB, broadband · 276 × 150 s · 11 h 30 min · 4 nights | Askar D1 and D2, dual-band · 236 × 180 s · 11 h 48 min · 4 nights |
| **Telescope** Askar 91F · ZWO ASI585MC Air<br>**Site** French Alps, backyard<br>**Data** my own rig<br>**Tokens** 286 M, 355 k generated | **Telescope** Askar 91F · ZWO ASI585MC Air<br>**Site** French Alps, backyard<br>**Data** my own rig<br>**Tokens** 124 M, 179 k generated |
| WBPP had switched the 303-frame stack to FastIntegration on its own: the agent read the log and stacked again with full rejection and weights. A centre-bright flat residual and column bands, found by radial and column checks, were removed on the linear starless image. | 79 subs left out before stacking, a whole hazy night among them (signal-to-noise 3.8 × lower than on clear nights). HOO, SHO and a Foraxx-style palette compared: SII at 14 % of Ha turned SHO blue-grey, so HOO was kept. |

| M16 · Eagle Nebula, SHO (Telescope.live data) | NGC 3521 · Bubble Galaxy (Telescope.live data) |
|---|---|
| [![M16, SHO](site/results/M16_SHO_2026-11-17.jpg)](site/results/M16_SHO_2026-11-17.jpg)<br>[HOO version](site/results/M16_HOO_2026-11-17.jpg) | [![NGC 3521, LRGB](site/results/NGC3521_LRGB_2026-11-18.jpg)](site/results/NGC3521_LRGB_2026-11-18.jpg) |
| SHO and HOO, narrowband mono · 145 × 600 s · 24 h 10 min · 37 nights, 2020–2022 | LRGB, broadband mono · 187 × 300 s · 15 h 35 min · 15 nights, 2024–2025 |
| **Telescope** Planewave CDK24 · FLI PL9000 (Telescope.live CHI-1)<br>**Site** El Sauce Observatory, Chile<br>**Data** Telescope.live, pre-calibrated by the provider<br>**Tokens** 63 M, 196 k generated | **Telescope** Planewave CDK24 · QHY 600M (Telescope.live CHI-1-CMOS)<br>**Site** El Sauce Observatory, Chile<br>**Data** Telescope.live, pre-calibrated by the provider<br>**Tokens** 71 M, 142 k generated |
| Lights already calibrated by Telescope.live. Three years of sky backgrounds made the sky level multi-modal, so rejection was relaxed on that one measure, the others kept at z = 3, and 145 of 164 subs stacked. The default gradient model followed the nebula and took 2–3 % of the Pillars' signal: a plane fit on OIII and SII instead, Ha left untouched. | Lights already calibrated by Telescope.live. The local Gaia catalogue held too few stars with spectra in this field for spectrophotometric colour: the agent measured the gap (8 % of the expected sources) and calibrated colour on the galaxy itself. Supernova SN 2024aecx shines in the frames of December 2024 and January 2025: it was kept in the stack. |

# Requirements

- macOS (tested), Windows 11 (a first session, [#25](https://github.com/jjmartres/astroagent/issues/25)), Linux untested. On Windows the data layouts use symbolic links when Developer Mode is on, hard links otherwise (the raw data and the workspace then on the same drive). PixInsight 1.9.5 or later, with BlurXTerminator, NoiseXTerminator and StarXTerminator; GHS optional. A local Gaia database, DR3 or DR4, with the SP files for SPFC and SPCC. On Windows 11, if PixInsight 1.9.6 is slow to search folders, exclude `xisf`, `xpsm`, `xdrz` and `xnml` files in Windows Security, as its release notes advise.
- Node.js 22 or later (for pixinsight-connector), Python 3.9 or later (for `astro_project.py`, standard library only).
- Your lights and calibration frames (darks, flats, flat-darks or bias) as FITS files with their headers, as ASIAIR, NINA or other capture software write them.
- Optional: a Nebulis server, 2.3.3 or later, whose PixInsight connector has the script API, version 2 or later, installed in PixInsight and set up with an API key from **Settings → API keys → New key**. An **admin** key is needed to record keep/reject decisions and to publish results; a viewer key is read-only.
- Claude Code or OpenCode.

## Install

### One prompt

Paste this into Claude Code, or any coding agent, on the computer that runs PixInsight. It runs the steps below and leaves you only the clicks in PixInsight:

```text
Install astroagent (https://github.com/jjmartres/astroagent) on this computer, the one that runs PixInsight.

1. PixInsight connector: `npm install -g pixinsight-connector@2.5.2`, then `claude mcp add -s user pixinsight -- pixinsight-connector`, and check it with `pixinsight-connector doctor`.
2. Skills: `claude plugin marketplace add https://github.com/jjmartres/astroagent.git#latest`, then `claude plugin install astroagent@astroagent`. If you are not Claude Code, clone the repository at the `latest` tag and run its `install.sh` instead.
3. Nebulis (optional): ask me whether I use Nebulis. If I do, walk me through step 3 of the README's install section (turn on the PixInsight integration in Nebulis, add its repository in PixInsight, set the server and an API key in the connector's Settings); never ask for the key in this chat: I paste it into the connector myself. If I don't, skip it: astroagent then works on my own folders of lights and calibration frames.
4. Remind me to restart the agent. Then check the pixinsight MCP server with `pixinsight_info`, and if I use Nebulis, load `NebulisCore.js` from PixInsight's `src/scripts/Nebulis/` folder and call `NebulisAPI.status()`, as the nebulis skill says; tell me what failed if anything.
```

Your API key never goes through the chat: you paste it into the Nebulis Connector's Settings in PixInsight yourself.

To install by hand instead, follow steps 1 to 3; steps 4 and 5 apply either way.

### 1. The PixInsight connector

```sh
npm install -g pixinsight-connector@2.5.2
pixinsight-connector doctor
```

Register it as the MCP server `pixinsight`:

- Claude Code: `claude mcp add -s user pixinsight -- pixinsight-connector`
- OpenCode (`~/.config/opencode/opencode.json`):

  ```json
  { "mcp": { "pixinsight": { "type": "local", "command": ["pixinsight-connector"] } } }
  ```

Recommended: the connector's companion skills (`pixinsight-preflight`, `pixinsight-target-intake`, `pixinsight-connector-troubleshooting`), which these skills call when they are present:

```sh
npx skills add mxcoppell/pixinsight-connector-skills
```

### 2. These skills

Claude Code, as a plugin:

```sh
claude plugin marketplace add https://github.com/jjmartres/astroagent.git#latest
claude plugin install astroagent@astroagent
```

`#latest` follows the newest [release](https://github.com/jjmartres/astroagent/releases/latest); leave it out to follow `main`. `claude plugin marketplace update astroagent` fetches a newer release. Added earlier without `#latest`? Claude Code refuses to change the source of a known marketplace: run `claude plugin marketplace remove astroagent` first, then the two commands above.

The plugin does not register the `pixinsight` MCP server: use the one from step 1 (or from the
pixinsight-connector-skills plugin), never two, since two connectors compete for PixInsight's script slot.

OpenCode, or Claude Code without the plugin system:

```sh
git clone --branch latest https://github.com/jjmartres/astroagent ~/Repositories/astroagent
~/Repositories/astroagent/install.sh
```

`install.sh` links the three skills into `~/.claude/skills/`, which Claude Code and OpenCode both read. To update to the newest release:

```sh
git -C ~/Repositories/astroagent fetch --tags --force && git -C ~/Repositories/astroagent checkout -q latest
```

Any Agent Skills harness: `npx skills add jjmartres/astroagent` (follows `main`).

### 3. Nebulis, inside PixInsight (optional)

Skip this step if you do not use Nebulis: the agent then asks for the folders of your lights and calibration frames, and does the sub review and the calibration plan itself, from the FITS headers and SubframeSelector.

astroagent reaches Nebulis only through the Nebulis Connector, the PixInsight script that Nebulis ships: the agent calls its script API (`NebulisAPI`) with the pixinsight connector's `run_pjsr`. The server address and the API key stay in the connector's Settings, inside PixInsight.

1. In Nebulis, **Settings → Features**: turn on **PixInsight integration**, save, and copy the repository URL shown under it, `http://<your-server>:<port>/plugins/pixinsight/` (keep the trailing slash).
2. In PixInsight, **Edit → Global Preferences → Security**: tick **Allow unsigned update repositories** and **Allow execution of unsigned scripts**. If the URL starts with `http://`, also tick **Allow insecure update repositories**; PixInsight warns that downloads over HTTP cannot be authenticated, so keep it to a server on your own network.
3. **Resources → Updates → Manage Repositories → Add**, paste the URL, **OK**. Then **Resources → Updates → Check for Updates**, apply the update and restart PixInsight. The connector is versioned with Nebulis: a Nebulis upgrade offers a matching connector the same way.
4. In Nebulis, **Settings → API keys → New key**, and copy the key (shown once). An admin key records keep/reject decisions and publishes results.
5. In PixInsight, **Script → Nebulis → Nebulis Connector → Settings**: **Find** looks for your server on the network (or type `http://<your-server>:<port>`), paste the key, and test the connection.

The connector also works by hand, in its own window: browse your objects, download nights with their matching calibration, publish a finished image. What it downloads is laid out exactly as when the agent downloads it, so the two can be mixed.

### 4. WBPP, once

Open WeightedBatchPreprocessing in PixInsight and check that colour (CFA) images are debayered when your camera is a colour one (off for a mono camera); save. The connector runs WBPP headless with the parameters the skill passes, and WBPP's saved settings for the rest.

### 5. Where files go

Each object is processed in `$ASTROAGENT_ROOT/<OBJECT>/` (default `~/Astro/Processing/<OBJECT>/`):

```
data/<OBJECT>/                 lights and calibration from Nebulis, or links to your folders, with manifest.json (read-only)
agentic/                       connector scratch, previews, call logs; agentic/work/linear/ the linear images of phase 3
output/wbpp/                   WBPP output and masters
output/final/                  XISF, TIFF, JPEG
output/inputs.json             the frames stacked, locked at the end of phase 1 (schema-validated)
output/recipe.json             every decision of the session (schema-validated); report.json is derived from it
output/PROCESSING.md           the processing log, built from the two files above and the call logs
output/rig.json                target, site, optics, camera, filters, sequences (schema-validated)
output/project.json            PixInsight project description (Description field)
output/doc/index.html          documentation page (Documentation field)
output/doc/session-report.html every stage: measured, proposed, decided, gates
output/<NAME>.xpsm             process icons
output/pixinsight/<NAME>.pxiproject  the PixInsight project, saved by you
output/push/                   the archive's content, same layout every run
output/<NAME>_processing.zip   the archive for Nebulis, with a report Nebulis shows on the object page
output/astrobin.json           AstroBin form fields, when you ask for them
output/reddit.json             r/astrophotography post (title, image, details), when you ask for it
```

`<NAME>` is `<OBJECT>_<PALETTE>_<YYYY-MM-DD>` (Nebulis object id, palette, processing day), for example `SH2-112_HOO_2026-11-16`: the final files, the process icons, the PixInsight project and the archive pushed to Nebulis (`<NAME>_processing.zip`) all carry it, and every archive has the same folders (`final/`, `doc/`, `pixinsight/`, `session/`, `nebulis/`).

`rig.json` is built from the download's `manifest.json`, the FITS headers of the lights and, with Nebulis, your telescope profile and observing site (without it, from your previous project's `rig.json`); the agent asks you only for what none of them holds (aperture, a description per filter...). The pages use the astroagent colours with a light/dark switch and work offline, in a browser or in PixInsight. The process icons come from the connector's call log, serialized by PixInsight itself.

## Use

Open Claude Code or OpenCode in a terminal and ask in plain words. The agent loads the skill, then walks you through the stages, calling Nebulis and PixInsight as it goes. An example Claude Code session, shortened, with illustrative numbers:

```text
> Process Sh2-105 with astro-processing.

⏺ Skill(astro-processing)
  ⎿  Successfully loaded skill
✻ Thinking…
  The user wants a full processing run. Stage 0: check Nebulis through its connector, then
  list the nights and pick the path from the filters.
⏺ pixinsight - run_pjsr (MCP)(include: ["…/Nebulis/NebulisCore.js", "…/nebulis-io.js"],
  code: "JSON.stringify({ s: NebulisAPI.sessions('Sh2-105'), snr: NebulisAPI.snr('Sh2-105') })")
  ⎿  2026-09-05  D1 (180s)  120 subs
     2026-09-06  D1 (180s)  120 subs
     … +9 lines (ctrl+o to expand)
⏺ Nebulis connected through its PixInsight connector. Sh2-105 has 9 nights: 7 with D1, 2 with
  D2, 180 s, gain 200. That is the narrowband path. Signal-to-noise: D1 212, clean (goal 100);
  D2 81, about 4 h short. Process all 9 nights now?

> yes

⏺ pixinsight - run_pjsr (MCP)(code: "JSON.stringify(nebulisAnalysisSummary('Sh2-105', …))",
  async: true)
  ⎿  2026-09-08 · measured 120/120 · kept 120 · grades: good 116, fair 4 · flags: soft 4
     typical frame: stars 812 · FWHM 2.6 px · elongation 1.08
     … +8 lines (ctrl+o to expand)
⏺ Sub review: 962 of 1,000 subs kept; the night of 09-12 lost 31 subs to clouds. On 09-08, 4
  subs are graded fair: soft stars, FWHM 3.4 px against 2.6. Keep or reject them?

> reject the 4 soft ones

⏺ pixinsight - run_pjsr (MCP)(code: "JSON.stringify(NebulisAPI.review('Sh2-105', [{ frame:
  '…/Light_Sh2-105_180.0s_D1_0041.fit', keep: false }, …]))")
  ⎿  {"updated": 4, "unmatched": 0}
⏺ pixinsight - run_pjsr (MCP)(code: "… NebulisAPI.plan('Sh2-105') …")
  ⎿  lights 958 kept, 42 not kept · errors 0 · warnings 1
     warning: flat_other_night {"bundle": "Flat_D2_0.42s", "days": 3}
     … +38 lines (ctrl+o to expand)
✻ Thinking…
  One warning: D2 flats 3 days from the D2 nights. Allowed by rule R1 only if the rotator angle
  did not change. Ask, do not assume.
⏺ Done in Nebulis. Calibration plan: 0 errors, 1 warning. The D2 flats are 3 days from the D2
  nights, same filter. Was the rotator angle unchanged during the campaign?

> unchanged, accept

⏺ pixinsight - run_pjsr (MCP)(code: "… NebulisAPI.download('Sh2-105', nebulisHooks({ dest:
  '~/Astro/Processing/Sh2-105/data/Sh2-105' })) …", async: true)
  ⎿  job started
⏺ pixinsight - job_status (MCP)
  ⎿  done · lights 958 downloaded, 0 failed · calibration 4 sets · manifest.json written
⏺ Bash(python3 ~/.claude/skills/astro-project/scripts/astro_project.py scan ~/Astro/Processing/Sh2-105
  --object … --telescope … --site …)
  ⎿  data Sh2-105 · 958 light headers read · 9 night/filter groups · 958 subs kept · 47.9 h
       D1   768 × 180 s  gain 200  bin 1  7 night(s)  38.4 h
       D2   190 × 180 s  gain 200  bin 1  2 night(s)  9.5 h
     rig.json OK
⏺ pixinsight - run_wbpp (MCP)(input_dirs: ["…/data/Sh2-105/lights", "…/data/Sh2-105/calibrations"], output_dir: "wbpp",
  keywords: [{name: "NIGHT", mode: "pre"}], rejection: "Auto", local_normalization: true)
  ⎿  WBPP started headless · run id 20261106-153204
⏺ pixinsight - wbpp_status (MCP)(run_id: "20261106-153204")
  ⎿  finished · exit code 0 · 41m 12s
     master/masterLight_FILTER-D1_EXPTIME-180.xisf
     master/masterLight_FILTER-D2_EXPTIME-180.xisf
⏺ WBPP finished: D1 master 38.4 h, D2 master 9.5 h, both 3-channel. Next, crop, BXT correction
  and plate solve: astrometry 0.08 px, pass. Then the gradient: proposal and preview below.

  · · · gradient · channels · deconvolution · noise reduction · one approval each · · ·

⏺ pixinsight - get_image_stats (MCP)(view_id: "HOO_s3")
  ⎿  median 0.251 · clampFractions at 1: R 0.0014, G 0.0009, B 0.0011
⏺ Three stretch candidates side by side. s3 clips 0.14 % of pixels to white, above the 0.1 %
  gate: rejected. s1 or s2?

> s2, and show me HOO against the Foraxx palette

⏺ pixinsight - export_image (MCP)(view_id: "Sh2_105_Foraxx", file_path:
  "final/Sh2-105_Foraxx_2026-11-06.xisf")
  ⎿  Wrote output/final/Sh2-105_Foraxx_2026-11-06.xisf (32-bit)
⏺ Bash(python3 ~/.claude/skills/astro-project/scripts/astro_project.py report ~/Astro/Processing/Sh2-105
  && python3 ~/.claude/skills/astro-project/scripts/astro_project.py doc ~/Astro/Processing/Sh2-105)
  ⎿  session report: output/doc/session-report.html
     doc: output/doc/index.html
⏺ pixinsight - run_pjsr (MCP)(code: <agentic/work/icons.js>)
  ⎿  14 process instances serialized
⏺ Bash(python3 ~/.claude/skills/astro-project/scripts/astro_project.py xpsm ~/Astro/Processing/Sh2-105
  --pjsr-result agentic/work/icons-result.json)
  ⎿  Sh2-105_Foraxx_2026-11-06.xpsm: 14 icon(s)
⏺ Foraxx kept. Exported final/Sh2-105_Foraxx_2026-11-06 as .xisf, .tif and .jpg, and wrote
  PROCESSING.md, the documentation page, the session report and 14 process icons. Store them
  with Sh2-105 in Nebulis?

> yes

⏺ Bash(python3 ~/.claude/skills/astro-project/scripts/astro_project.py bundle ~/Astro/Processing/Sh2-105)
  ⎿  archive: output/Sh2-105_Foraxx_2026-11-06_processing.zip (41.3 MB)
⏺ pixinsight - run_pjsr (MCP)(code: "… NebulisAPI.uploadProject(…) … NebulisAPI.publish(
  'Sh2_105_Foraxx', 'Sh2-105', { nights: [9 nights], markProcessed: true }) …", async: true)
  ⎿  done · archive stored · image published under 9 nights · object marked Processed
⏺ Stored in Nebulis: the archive under Project archives, with the stage report Nebulis shows on
  the object page, and the final image under its 9 nights. The final image is open in
  PixInsight; every other view of this session is closed.

╭────────────────────────────────────────────────────────────╮
│ >                                                          │
╰────────────────────────────────────────────────────────────╯
```

Good to know:

- **Pick up later.** Say *"continue Sh2-105"*: the agent reads `recipe.json`, reopens the files of the last phase done, and resumes at the next stage, even after PixInsight was closed.
- **Go back.** *"The stretch was too strong"*: the stages from there are run again from the linear images, starting from what you had chosen.
- **Step by step or autonomous.** Chosen at the start of each session, switched whenever you say so. *"Keep a weaker denoise as my default"* updates your preferences for the next projects.
- **Look in PixInsight.** The candidates, before/after pairs and the final image open side by side in PixInsight, zoomed to fit and with the right display stretch; for 1:1 detail, click the preview tab the agent names (`core`, `seam`…). No JPEG to open: answer with a letter. Set `previews=pixinsight+jpeg` in your preferences to also get the JPEGs on screen.
- **Choose the look.** At the start: natural, warm (the default: darker neutral background, warmer dust, more saturation), vivid, or *"like this image"* with the path of an image whose look you like, your own or a professional one. The agent matches its background, contrast, colour per brightness band and saturation, and shows its numbers next to the reference's.
- **Let a stage run alone.** Say *"run stacking without asking"*: that stage no longer waits, for this session only.
- **Document a target.** *"Document Sh2-105"* or *"make the process icons for this session"* uses the `astro-project` skill on an existing workspace.
- **Without Nebulis.** *"Process the lights in ~/Astro/NGC7000 with the darks and flats in ~/Astro/Calibration"*: the agent reads the headers, groups the nights (turning at local noon), matches the calibration with the same rules, and links the files into `data/` without copying or touching them.
- **Describe your rig.** *"Set up my rig"* drafts an equipment profile from the FITS headers of a few lights: camera, pixel size, focal lengths, filter names, cooling, software. The agent then asks, in one message, only what the headers cannot say: aperture, rotator, the lines each filter passes, calibration habits. Keep one profile per rig. Each session picks the one that fits its lights, and the processing path follows the profile's sensor and lines: dual-band or quad-band on a colour camera, single-line or LRGB on a mono one.
- **Mosaics.** Panels shot as an ASIAIR or NINA mosaic, or found from their pointings, are stacked one by one (WBPP's `PANEL` keyword), corrected and plate solved one by one, then joined by astrometry. The levels are matched in the overlaps and the seams are checked, before the usual processing of one image.
- **Nebulis on its own.** *"Which subs were bad last night on NGC 6888?"*, *"how many more hours on SII?"* or *"download Sh2-112 for stacking"* use only the `nebulis` skill.
- **Change a value.** Answer a proposal with another value (*"denoise 0.4"*); the agent keeps it for the rest of the session and logs it.

## Brand and website

The logo, its variants and icons are in `brand/` (usage in `brand/BRAND.md`). The website is generated from `site/` by `python3 site/build.py` into `_site/` and published to GitHub Pages by `.github/workflows/pages.yml`.

## Tests

```sh
python3 -m unittest discover -s tests
```

The tests run `astro_project.py` on a synthetic workspace (a Nebulis download with FITS headers, a connector call log), in the connector's layout and in the older export layout, and check the archive and its Nebulis report. They also run `local` and `panels` on files as a capture program leaves them (a 2×2 ASIAIR mosaic among them): nights after midnight, darks, flats and bias matched or reported missing, links made and rebuilt, the user's files untouched. The PixInsight side cannot run in CI: `astro-helpers.js` and `nebulis-io.js` are checked by hand on real data, and the Nebulis Connector's script API is tested in the Nebulis repository.

## Status

Version 0.10.0 ([releases](https://github.com/jjmartres/astroagent/releases)). Earlier versions ran end to end on real data four times: NGC 891 (broadband one-shot colour, 11.5 h), SH2-112 (dual-band D1/D2 on a one-shot colour camera, HOO, 11.8 h), and two Telescope.live data sets, M16 (narrowband mono, SHO and HOO, 24.2 h) and NGC 3521 (LRGB mono, 15.6 h). The 0.7.0 additions (local folders, mosaics, deterministic sessions, equipment profiles) have had a first session on Windows 11 (0.7.1 fixes what it found), and 0.7.0 ran step by step from end to end on M42 (Telescope.live, mono RGB, 42 min). Mosaics are tested on synthetic panels only, and the autonomous mode has not run on a full real session. The 0.8.0 additions for PixInsight 1.9.6 were checked on copies of the M42 masters; MGC's dual narrowband mode has not corrected a real dual-band image yet. The 0.9.0 look (colour-preserving stretch, look intents, reference matching) was checked on the linear masters of a real M78 session (LRGB); it has not run on narrowband data yet. The 0.10.0 display of images in PixInsight (`showInPixInsight`) was checked on the M78 finals and synthetic views; it has not run through a full session yet. See `CHANGELOG.md`. To cut a release, bump the version in `.claude-plugin/plugin.json` and add its section to `CHANGELOG.md`: on the push to `main`, `.github/workflows/release.yml` creates the `vX.Y.Z` tag and the GitHub release from the CHANGELOG, and moves the `latest` tag. It can also be run by hand from the Actions tab. Every processing value in the skills is a starting point; tune it on your data and commit the values that work.

## Credits

- [pixinsight-connector](https://github.com/mxcoppell/pixinsight-connector) and [pixinsight-connector-skills](https://github.com/mxcoppell/pixinsight-connector-skills) by Min Xie (MIT): the PixInsight tools; `scanBorders` and the astrometry gate thresholds are adapted from the companion skills.
- [Nebulis](https://github.com/nebulis-app/nebulis): the library, Frame Analysis, calibration matching and the PixInsight connector the workflow relies on.
- Foraxx palette idea by Paulo Tavares.

MIT License, see `LICENSE`.
