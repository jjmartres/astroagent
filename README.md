<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="brand/astroagent-horizontal-reversed.svg">
    <img src="brand/astroagent-horizontal.svg" alt="astroagent" width="420">
  </picture>
</p>

<p align="center"><a href="https://jjmartres.github.io/astroagent/">Website</a> · <a href="https://jjmartres.github.io/astroagent/fr/">Français</a> · <a href="https://jjmartres.github.io/astroagent/es/">Español</a> · <a href="https://jjmartres.github.io/astroagent/it/">Italiano</a></p>

# astroagent

A **PixInsight module**: a panel inside PixInsight where you talk with an AI agent you chose and installed yourself (Claude, Codex, Pi...). Say *"start processing M20"*: the agent takes the session from the data to a finished image with PixInsight's own processes, WBPP, ImageSolver, SPCC, MGC, BlurXTerminator, and the others you have installed, measuring and proposing each stage and waiting for your choice. PixInsight stays usable the whole time.

> **AI-assisted, not AI-processed.** Every pixel is processed by PixInsight. The agent measures, explains, proposes and records; you choose, step by step, or at the checkpoints you keep in autonomous mode.

> **Built and signed by you.** PixInsight installs only signed modules. astroagent is not certified by Pleiades Astrophoto and no binary is published: you build it and sign it with your own local signing identity (see [Install](#install)).

The earlier Claude Code plugin is archived as [astroagent-classic](https://github.com/jjmartres/astroagent-classic).

## What the panel does

- **Any agent that speaks the Agent Client Protocol**: Claude (through `claude-agent-acp`), Codex (`codex-acp`), Pi and fw (`pi-acp`), or one you add in `agents.json`. The agent runs on your computer with your own account; by default it is kept to Astroagent's tools, with no shell and no access to your files.
- **A tool for every stage**: environment check, Nebulis reading and download, local folders, WBPP in the same PixInsight, plate solving with ImageSolver, PixelMath, channels, the colour-preserving stretch and the looks (natural, warm, vivid, or matched to a reference image), masks, the quality gates (one of them, `measure_colour`, judges the colour and the noise as a jury does), mosaics (panels found, stacked per panel, reprojected, levelled and joined with GradientMergeMosaic), ICC conversion, export. Linear views are shown with PixInsight's auto-STF, as you would set it yourself. 69 tools, all running PixInsight processes or Astroagent's own measurements.
- **You stay in control**: choices come as cards in the panel (the recommended option first); what changes your Nebulis library waits for your *Approve*; when no tool fits, the agent writes a script, and with Astroagent's tools only the first one waits for you.
- **Images in PixInsight**: the view being worked on comes to the front, candidates are shown side by side in one comparison image, previews appear in the conversation.
- **Sessions that resume**: each object keeps its state (stages done, decisions, the capture); the PixInsight project is saved with its history, a description and a documentation page; *File → Load Project* or the panel's *Sessions* page takes you back where you were.
- **Delivery**: the finals (XISF, TIFF, a full-size and a web JPEG), copied with `astrobin.json` and `reddit_post.md` to your own export folder if you set one, and a project archive (the PixInsight project, the finals, the documentation page, the conversation) ready to store in Nebulis. Each picture published to Nebulis carries its own processing notes, one step a line (stacking, gradient, deconvolution, stretch, palette, finishing...), built from what was applied and shown before you approve; Nebulis's AstroBin and Reddit texts take their *Processing* part from them. The notes, `astrobin.json` and `reddit_post.md` name each filter as sold and the lines it passes (*Askar ColourMagic D1, 6 nm (Ha + OIII)*), not the filter wheel's `H` or `SII`. What Nebulis shows is in English, or in the conversation's language if you choose it (asked once per object), and names PixInsight, not Astroagent.

## How a session runs

```mermaid
flowchart TD
    start(["You, in the panel: start processing M20"]) --> s0["0 · Environment, data source, mode and look"]
    s0 --> s1["1 · Object, nights, SNR per filter"] --> s2["2 · Sub review"] --> s3["3 · Calibration plan"] --> s4["4 · Download (Nebulis) or local folders"]
    s4 --> s5["5 · WBPP"] --> s6["6 · Common crop, BXT correct, plate solve"] --> s7["7 · Gradient"] --> s8["8 · Linear: colour, BXT, NXT"]
    s8 --> s9["9 · Stars out, stretch candidates"] --> s10["10 · Palette, look, finishing, stars back"] --> s11["11 · Export"] --> s12["12 · Summary, archive, Nebulis"]
    gate{{"Step by step: numbers, options, recommendation, preview, your choice<br/>Autonomous: stops at your checkpoints and on a failed gate"}}
```

Fourteen quality gates check the data along the way (registration borders, astrometry, background flatness, ringing, clipping, star shapes, the look, and before an image is shown as finished its colour and noise: a lifted background, a pale brown palette with one hue, noisy faint areas...). Every stage is recorded in the object's state, so another conversation, or another agent, resumes where the processing stands.

## Results

Four campaigns processed with astroagent before it became a module (with the Claude Code plugin, now [astroagent-classic](https://github.com/jjmartres/astroagent-classic)): two from my own backyard in the French Alps, one broadband and one dual-band, and two from [Telescope.live](https://telescope.live/) remote data. Every stage was measured, proposed, approved and run in PixInsight; the figures come from the processing logs. Tokens count everything the agent read and wrote over the session, about 99 % of it re-read from the prompt cache.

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

## Requirements

- **macOS on Apple silicon** (the module is built and used there). Windows and Linux builds are not done yet.
- **PixInsight 1.9.6** (build 1720 or later for the maximize button), with your licence activated on the machine. BlurXTerminator, NoiseXTerminator and StarXTerminator are used when installed. A local Gaia database (DR3 or DR4) for plate solving and SPCC; MARS for MGC.
- **To build**: the Xcode Command Line Tools.
- **An agent and its ACP adapter**, installed by you: for Claude, Node.js, a Claude account and `claude-agent-acp`; for Codex, a ChatGPT subscription or an OpenAI key and `codex-acp`; for Pi or fw, `pi-acp`. With Node.js, the panel fetches the adapter with `npx -y` if it is not installed.
- Optional: a [Nebulis](https://github.com/nebulis-app/nebulis) server and its PixInsight connector (script API version 2 or later). Without it, the panel works on your folders of lights and calibration frames.

## Install

1. **Build PCL once.** PixInsight ships the PCL sources but no libraries: copy them into `sdk/` and build them, as [`docs/BUILD.md`](docs/BUILD.md) explains.
2. **Build the module**: `make` writes `build/Astroagent-pxm.dylib`.
3. **Sign it with your local signing identity** (in PixInsight):
   1. *Script → Development → SigningKeys*, with *Local signing identity* checked: writes a password-protected `.xssk` file. Keep it out of the repository and choose a strong password.
   2. *Edit → Local Signing Identity*: that `.xssk`, its password, *persistent*.
   3. *Script → Development → CodeSign*: the keys file, then `build/Astroagent-pxm.dylib`; it writes `Astroagent-pxm.xsgn` beside it.
   Every rebuild needs step 3 again.
4. **Install it**: *Process → Modules → Install Modules*, the dylib. The panel is *Process → Astroagent → Astroagent*.
5. **Your agent's adapter**: with Node.js installed, the panel fetches it with `npx -y` at the first start. To install it yourself instead (a faster start, a version you choose), once, in a terminal:
   ```sh
   npm install --prefix ~/.astroagent/adapters @agentclientprotocol/claude-agent-acp
   ```
   (`pi-acp` for Pi or fw, `@zed-industries/codex-acp` for Codex; `npm install -g` works too; an installed adapter is always used first.) Sign in to the agent itself once (`claude` for Claude).
6. **First conversation**: pick the agent in Settings (and an export folder if you want the finals in your own library), then write what you want.

Keep a copy of the PixInsight version the module works with: a future PixInsight may refuse to run the scripts the panel's tools rely on.

## Use

Open the panel, pick the agent in *Settings*, and write what you want: *"start processing NGC 6188"*, *"resume M20"*, or a question about the active image. The agent reads its processing guide and asks, in a card, the mode (step by step or autonomous) and the look. *Help* in the panel's footer explains every setting.

| Setting | What it does |
|---|---|
| Agent, Program | Which agent answers, and its program when not the default |
| Astroagent's tools only | The agent acts only through the panel's tools: no shell, no file access (recommended) |
| Web access | With tools only, Claude keeps its web search and page reading |
| Programs folder | Where the agent's adapter and Node.js are, if not in the usual folders |
| Workspace | Where the tools write: `agentic/` (working files) and `output/` (results) |
| Export folder | Optional: at stage 11 the finals (XISF, TIFF, full-size and web JPEG), `astrobin.json` and `reddit_post.md` are copied to `<folder>/<object>/`; `{year}` in the path becomes the year |
| Author | Your name, on the saved PixInsight projects |
| Tidy the workspace | The view being worked on in front after each tool, the console hidden |
| Sound | A chime when the agent waits for you |

What the panel sends, connects to, runs and writes is listed in [`docs/CONNECTIONS.md`](docs/CONNECTIONS.md).

## Development

- `src/`: the module (C++, PCL); `tools/tools.js`: the PixInsight tools (PJSR); `lib/`: the PJSR libraries they use; `guide/`: the processing guide the agent reads (`get_guide`).
- `make jobs-test` runs the MCP server, jobs, project state and archive tests without PixInsight; CI runs them with the checks of the libraries, the tool list and the site.
- `docs/PORTING.md` is the development log of the module, point by point.
- The website is generated from `site/` by `python3 site/build.py` into `_site/` and published to GitHub Pages. The logo and icons are in `brand/`.
- `.claude-plugin/marketplace.json` only sends existing installs of the old Claude Code plugin to astroagent-classic.
- To cut a release, bump `ASTROAGENT_PANEL_VERSION` in `src/Version.h` and add its section to `CHANGELOG.md`: the push to `main` creates the tag and the GitHub release (source only).

## Status

Version 1.0.9. Built and used on macOS (Apple silicon) with PixInsight 1.9.6. M20 (HOG) and NGC 6188 were processed end to end in the panel with Claude. The tools added last (environment, Nebulis, local folders, gates, PixelMath, masks, stretch, registration, subframes, `fetch_url`) have not all run in a full session yet; the self-test (`astroagent_selftest`) runs most of them on a synthetic image.

## Credits

- [pixinsight-connector](https://github.com/mxcoppell/pixinsight-connector) and [pixinsight-connector-skills](https://github.com/mxcoppell/pixinsight-connector-skills) by Min Xie (MIT): many of the panel's tools started from its tool set; `scanBorders` and the astrometry gate thresholds are adapted from the companion skills.
- [PCL](https://pixinsight.com/developer/pcl/) by Pleiades Astrophoto, under the PCL License; [cpp-httplib](https://github.com/yhirose/cpp-httplib) (MIT). See `THIRD_PARTY.md`.
- [Nebulis](https://github.com/nebulis-app/nebulis): the library, Frame Analysis, calibration matching and the PixInsight connector the workflow relies on.
- Foraxx palette idea by Paulo Tavares.

MIT License, see `LICENSE`.
