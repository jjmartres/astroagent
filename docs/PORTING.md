# Porting the PixInsight tools into the module

Inventory of 2026-12-22. Goal: the module offers, over its own MCP server, the tools the astroagent skills
use today from [pixinsight-connector](https://github.com/mxcoppell/pixinsight-connector) 2.5.6, so the module
needs only PixInsight and an agent.

## Licence

pixinsight-connector is MIT: Copyright (c) 2026 Min Xie, portions Copyright (c) 2026 Alain Escaffre (original
pixinsight-mcp). Ported code keeps that notice (a `THIRD_PARTY.md` and a header in each ported file).

## How the connector's tools are built

About 13,000 lines of Node (ESM). Each tool is a JavaScript function that:

1. checks its arguments and builds a PJSR script (a string), often through `defineProcessTool`, which turns a
   declarative parameter list into `new <Process>`, a check that each parameter exists (`__need`), the
   assignments and `executeOn`;
2. sends it to PixInsight through a file bridge (a watcher script running in PixInsight) and reads the result
   from the console output (JSON);
3. sometimes does a little work in Node: reading PixInsight's filter and white-reference XML for SPCC,
   making folders, listing files, writing previews.

No tool computes on pixels in Node: measurements run in PJSR (`image-metrics.mjs`, 1,287 lines of PJSR
builders).

## Tools the skills use (references in skills/, all three skills)

| Group | Tools (references) | Connector file |
|---|---|---|
| Scripts | run_pjsr 22, run_pjsr_file 6, run_process 2, run_pixelmath 1, pixelmath_new_image 3 | execute.mjs |
| Images | get_image_stats 8, clone_image 8, restore_from_clone 7, rename_view 5, open_image 3, export_image 3, crop_image 2, get_image_dimensions 2, list_open_images 1 | images.mjs |
| Stretch | robust_median_stretch 9, stretch_stars 2, auto_stretch 1 | tone.mjs |
| Previews | save_preview 6 | preview.mjs |
| Processes | run_sxt 5, run_spfc 5, run_mgc 5, run_gradient_correction 5, run_bxt 5, find_filters 5, run_curves 4, run_scnr 3, run_nxt 3, run_abe 3, linear_fit 3, run_spcc 2, run_lhe 2, run_hdrmt 2, run_background_neutralization 1 | processes.mjs |
| Astrometry | run_plate_solve 5, copy_astrometric_solution 4, verify_astrometry 5 | astrometry*.mjs |
| Stacking | run_wbpp 5, wbpp_status 3, job_status 5 | wbpp.mjs, jobs.mjs |
| Channels | align_to_reference 4, combine_channels 2, reproject_to_reference 2, lrgb_combine 1, run_per_channel_abe 1, resample_image 1 | channels.mjs, reproject.mjs, resample.mjs |
| Narrowband | dynamic_narrowband_blend 2, ha_inject_red 1, continuum_subtract_ha 1 | narrowband.mjs |
| Stars, detail, masks | star_protected_blend 1, multi_scale_enhance 1, create_luminance_mask 1, apply_mask 1, remove_mask 1 | stars.mjs, detail.mjs, masks.mjs |
| Measures | measure_uniformity 2, measure_saturation 2, measure_clipped_blocks 2, measure_stars 1, measure_ringing 1 | measure.mjs, image-metrics.mjs |
| Environment | inspect_environment 4, describe_process 4, pixinsight_info 2, list_processes 1, scan_workspace 1, set_workspace 2 | environment.mjs, introspect.mjs, session.mjs, workspace-scan.mjs |

About 65 tools, which is nearly every connector file.

## Recommended approach: a PJSR tool library inside the module

The logic is already JavaScript and already ends in PJSR, so port it to JavaScript that runs inside PixInsight
rather than to C++:

- one bundled script (`tools.js`, embedded in the module) defines each tool as a JS function
  `(args) -> result`; the parts done in Node move to PJSR (`File.exists`, `File.createDirectory`,
  `File.readTextFile`, `FileFind`);
- the module's MCP server lists the tools (names and JSON Schemas, from the same file) and runs a call as
  `tools.<name>(<args JSON>)` through the existing pjsr path;
- the same on macOS, Windows and Linux, with no Node and no bridge; a port stays close to the MIT source.

C++ stays for what PJSR cannot do well: the MCP/ACP plumbing, long jobs, images returned to the agent.

## Points to design before porting

1. **Long runs block PixInsight's GUI.** A script runs on the GUI thread: fine for seconds, not for WBPP
   (an hour or more) or a long BXT. Done (jobs, as in the connector): a tool call with `async: true` returns
   a job id at once and runs at the next `ProcessPending()`; `job_status` (with `wait_seconds`, up to 60) and
   `cancel_job` are answered on the MCP server's thread, so they work while the job keeps the GUI thread busy.
   Every other call is refused while a job is queued or running. The job's code gets `mcpProgress(text)`
   (reports progress, keeps PixInsight responsive through `processEvents()`, ends a cancelled job with
   `MCP_CANCELLED`) and `mcpCancelRequested()`, through a progress file and a cancel file. The panel shows the
   running job in its status line, and its Stop button cancels it. `run_pjsr` and the long processes take
   `async`. Tested by `make jobs-test` (no PixInsight). Still to see in PixInsight: whether the panel's timer
   fires while a native process runs (the status line then updates during the job), and WBPP as a job.
2. **Previews for the agent.** The connector writes a JPEG and the agent opens the path. An MCP tool can
   return the image itself (`content: [{type: "image", data: <base64>, mimeType: "image/jpeg"}]`), for any
   agent, even one without file tools. Check that Claude and fw show it to the model.
3. **Workspace.** The connector has a workspace (scratch, output, previews). The module needs one per
   project: the project folder of the active image, or a folder the user picks in the panel.
4. **Nebulis.** The nebulis skill goes through run_pjsr only: nothing to port beyond run_pjsr.
5. **Agent control** (done). The agents come from `~/.astroagent/agents.json` (written with the defaults on
   first use; *Edit agents.json…* in Settings opens it). With `astroagentToolsOnly` (the default) an agent
   gets Astroagent's MCP tools and none of its own: Claude through `_meta.claudeCode.options`
   (`tools: []`, `strictMcpConfig: true`), Pi and fw through a wrapper that adds `--tools mcp__astroagent__*` (an allowlist: `--no-builtin-tools` kept their extension and MCP tools)
   (pi-acp runs the command named by `PI_ACP_PI_COMMAND`). The MCP token reaches the agent through its
   environment, never its command line. An agent that does not declare HTTP MCP gets no `mcpServers`.
6. **Settings** (done). The footer's *Settings* link opens a dialog: the agent (a list), its program (passed
   through the agent's `commandEnv`: `CLAUDE_CODE_EXECUTABLE` for Claude, `PI_ACP_PI_COMMAND` for Pi and fw),
   *Astroagent's tools only* (defaults to `astroagentToolsOnly`), *Web access* (on by default: with tools only,
   the agent keeps the built-in tools of its `webTools` in agents.json, for Claude `WebSearch` and `WebFetch`, added
   to `claudeCode.options.tools`; no shell, no files; an agent without `webTools` asks the user instead), the npx that runs the adapter (its folder goes
   first on the PATH), the workspace (where the tools write, and the agent's working directory; default
   `~/Astroagent`) and *Edit agents.json…*. Kept in PixInsight's module settings. A change that affects the
   running agent stops it; it restarts with the new settings at the next message.
8. **run_pjsr approval** (done). PJSR can read and write any file, run programs (`ExternalProcess`) and reach the
   network, so with *Astroagent's tools only* each `run_pjsr` call waits for the user: `McpServer`'s approval
   policy holds the call on the server's thread, before it is queued or started as a job (the GUI stays free); the
   panel shows the code with *Run once*, *Allow for this conversation* and *Decline*. The stop button and a new
   conversation decline what waits; an unanswered call times out after 10 minutes. The panel's instructions tell the
   agent to prefer the dedicated tools. Tested in `make jobs-test`.
9. **Codex and the tools-only guard** (done). Codex runs through Zed's `@zed-industries/codex-acp`; it reads
   Astroagent's MCP server from `~/.codex/config.toml` (`bearer_token_env_var = "ASTROAGENT_MCP_TOKEN"`). An agent
   with neither `toolsOnlySessionMeta` nor `toolsOnlyArgs` cannot be kept to Astroagent's tools
   (`AgentDef::CanRestrict`): Settings shows it in red under the box and the conversation says so at start, so the
   panel never claims a restriction it cannot apply; run_pjsr approval still holds. Codex is appended once to an
   agents.json written before it (module setting `CodexOffered`), and not again if the user removes it.
10. **Processing knowledge** (first step done). `get_guide(topic)` serves the processing guide to any agent:
    `guide/workflow.md` (the panel's version of the astro-processing workflow: stages 0–12, ground rules, which
    panel tool does what and what is not in the panel yet) and, read from `../skills/` at build time
    (`build/Guide.h`), the skills' references and the Nebulis guide; `{workspace}`, `{output}` and `{state}` are
    replaced with the panel's folders. The server instructions tell the agent to read `workflow` first when asked to
    process a session. `run_pjsr` takes `include: ["astro-helpers", "nebulis"]` (named libraries only, never a
    path: `astro-helpers.js` and `nebulis-io.js` embedded as `build/LibsJS.h`; Nebulis' `NebulisCore.js` read from
    `PXI_SRCDIR`); the approval box names them. Not in the panel yet: the session files and `astro_project.py` (the
    conversation is the log).
11. **WBPP** (done). `run_wbpp` runs WBPP in the panel's own PixInsight, always as a job (`McpServer::SetJobTools`):
    the console command `run -a="param=value" ... "<WBPP.js>"` (WBPP's automation mode reads `jsArguments`), so its
    execution monitor shows in the same window and its Cancel button stops it. The agent ends its turn after
    starting it; when the job ends the panel sends it the result (masters, registered counts, logs). `wbpp_status`
    reports an output folder. Arguments ported from the connector's wbpp.mjs, with two fixes: `rejection_4` takes
    the ImageIntegration constant (ESD 8, not WBPP's help index 3, which is Sigma Clip) and the automatic
    integration mode (FastIntegration) is off by default. Plain C++ (`src/WbppTool.cpp`), tested in
    `make jobs-test`; no process is spawned, so it is the same on Windows. An output folder that already holds a
    run is refused (WBPP would write beside it with a `_(2)` suffix); the agent asks to reuse it or to use a new one.
12. **Jobs and their results** (done). Every job's result reaches the agent: if it did not collect it with
    `job_status` (it ended its turn after starting the job, as told), the panel sends it as a message once the agent
    is idle (`McpServer::TakeUncollectedResults`).
13. **Resuming** (done). Two layers. The conversation belongs to a project: each object's state records the
    session of the agent that processes it (`sessions: {<agent>: {id, saved}}`). When the panel first opens it
    offers the workspace's project conversations (none if the workspace was deleted); the one chosen is loaded
    again with ACP `session/load`, as is the conversation the page shows when the agent restarts (Quit, then a
    message), or as the user loads a project with File > Load Project: before each save the panel tags every image
    with the view property `Astroagent:Object`, and when tagged images appear (`ImageCreated`) it offers that object's
    conversation, once per run, switching agents' sessions if another conversation was shown.
    The replay is drawn in the page unless the page already shows it, and a choice box it ended on comes back
    (Claude's and Pi's adapters declare `loadSession`; an agent without it starts a new conversation). The
    processing: `get_project_state` / `update_project_state` keep each object's stages and decisions in
    `{state}/work/<OBJECT>/state.json`, so any agent resumes a processing in a new conversation. Plain C++
    (`src/ProjectState.cpp`), tested in `make jobs-test`.
    The views: after a stage done, once the agent is idle, the panel saves the PixInsight project with the core's
    `project save` console command (1.9.6) to `{output}/<OBJECT>/pixinsight/<OBJECT>.pxiproject` (images with
    their histories and previews, process icons; no process interfaces) and records it in the state;
    `load_project` (a job) loads it again with `project load` when a processing resumes after PixInsight closed.
    Each save also passes the author (Settings), a one-line description and a documentation folder
    (`--documentation`), both built from the state by `src/ProjectDoc.cpp`: an HTML page of the object (capture,
    integration per filter, nights, each stage with its decisions and previews copied from the workspace).
14. **A tidy workspace** (done). After each of the agent's tools (Settings: *Tidy the workspace*, on by default),
   the panel hides the Process Console (not after an error), brings the view being worked on to the front (a window
   the tool created, else the view it named) and hides the other views and icons (`Hide()` leaves an icon in place,
   so an icon is deiconized first; the project records hidden windows as `visible="false"`; `workspace -mc` moves
   only selected icons, which a module cannot select, so icons cannot go to another workspace either); measures,
   previews, a loaded project and WBPP keep the layout; icons (a reopened project's) are hidden when the agent is
   ready and after `load_project`, the shown windows staying. The decision is `WorkspaceTidy.h` (pure, tested in
   `make jobs-test`); `arrange_workspace` lets the agent bring views back, one in front of the others. PixInsight's *Tile Windows*
   and *Arrange Icons* are menu actions only (no console command, PJSR or PCL call), so windows are not tiled; PCL has
   no window position setter, and setting the PJSR `ImageWindow.position` from the console crashed PixInsight 1.9.6
   (in the JavaScript garbage collector), so it must not be used. Instead `arrange_workspace` with `compare` builds one
   image, `__aa_compare`, with the views side by side (box-averaged to one height, each view's screen stretch applied,
   labels drawn in a band above); it closes when a tool changes an image, and is closed for each project save and
   built again after it (layout: `PlanCompare` in `WorkspaceTidy.h`) (icons cannot
   be placed either: their position exists only in the saved project). The project is saved at the end of each turn
   in which a tool changed images (`ChangesImages`), not only after a stage.
15. **The project archive** (done). `archive_project` (native) writes one zip in `{output}/<OBJECT>/`: the saved
   PixInsight project (saved first, inside the tool call, if images changed), `final/`, the documentation page and
   `session/` (the conversation as the panel shows it, which the page sends at each turn's end and after a resume, and
   `state.json`). Files are stored (no recompression), ZIP64 past 4 GiB, written to `.part` and renamed
   (`ZipWriter.cpp`, portable, tested in `make jobs-test`; a 4.4 GB file was checked with `unzip -t`). It returns the
   `NebulisAPI.uploadProject` call, which the agent runs as an async job after approval. The archive also holds
   `nebulis/report.json` (format `nebulis-processing-report` 1, as the skills' `astro_project.py bundle` wrote it):
   the description as summary, each stage (decisions as measurements, its note, its first preview in `doc/img/`),
   the final files and the conversation as the log (`NebulisReport`, tested).
18. **Processing time** (done). Each turn's time (the agent and PixInsight working: from the prompt to the turn's end,
   less the time a `run_pjsr` approval waited for the user; `ask_user` ends the turn at once) is added to the object's
   state (`processing.active_s`, `.turns`); turns before the object is known are added when it is. The description
   (PROCESSING, *Time*), the documentation page (a card and a line) and the Nebulis report show it with the days.
   Objects processed before this have no time recorded: their dates only.
16. **The project description** (done). Laid out as the skills' `project.json` was: the object, its type and
   constellation, then EQUIPMENT, ACQUISITION (per filter, hours in a column) and PROCESSING sections, labels in a
   column for PixInsight's monospaced field; never a site's coordinates. `project save -d` takes it in one quoted
   option and the console ends a command at a line break (tested: the lines after the first ran as commands), so the
   lines are separated by U+2028 LINE SEPARATOR, which Qt shows as a line break (verified in PixInsight 1.9.6's
   Project Metadata dialog: lines and columns as laid out). The first save checks that
   `project.xosm` kept it, else saves again with the parts on one line (`ProjectDescriptionLine`). No `>` in it.
17. **Working status and sessions** (done). While the agent works, the header's status shows three moving dots,
   the status words (thinking, PixInsight: a tool, waiting for you) and the time since the turn began, refreshed by
   the module's 0.15 s timer (also during a job); its tooltip holds the end of the agent's reasoning (ACP
   `agent_thought_chunk`, one line, cleared when the agent speaks). A line in the page did this first; the header
   keeps the conversation lighter. The footer's *Sessions* link lists the conversations kept in each object's state, for every agent
   (`ListSessions` with no agent); *Resume* (this agent's only) or *Forget* (`ForgetSession`: removes
   `sessions.<agent>` if it is still that session; the one shown now cannot be forgotten, it would be kept again).
19. **A chime when the agent waits** (done). The page plays two short sine tones (Web Audio, no sound file, the
   same on every system) for a script approval or a permission, and when a turn ends after asking the user
   (`ask_user`) or after 8 s or more, unless the user stopped it. QtWebEngine plays only after a user gesture, so the
   audio context starts at the first key or click in the page. Settings: *Play a sound when the agent waits for you*
   (`SoundWhenWaiting`, on by default), sent to the page with `setSound`.
20. **A crash at quit** (mitigated, 2026-12-25). PixInsight crashed in `QWebEnginePage::~QWebEnginePage` →
   `clearJavaScriptCallbacks` (inside the core) while it destroyed the panel, before the module's `OnUnload`, so the
   handlers detached in `Shutdown()` did not help. The panel now sends no script while it is hidden (calls wait in
   `m_pendingJS` until it is shown again) and polls the outbox only when the previous poll answered, so fewer
   scripts are in flight when PixInsight closes it. A race in the core, not fixed from the module; if it comes back,
   report it to Pleiades with the crash log.
21. **Plate solving** (done, 2026-12-25; not yet run). `solveGaia` (astro-helpers) needs the ImageSolver class,
   which only pixinsight-connector's bridge loaded: in the panel it failed ("ImageSolver is not loaded") and the
   agent asked the user to run the dialog. `solve_image` (native) runs ImageSolver 6.7's engine as a library, as
   BatchPreprocessing does (`#define USE_SOLVER_LIBRARY`, `#include <src>/scripts/ImageSolver/ImageSolver.js`,
   through `RunPJSR`'s new `header`, put in the wrapper script, which goes through the preprocessor): automatic
   catalogue (the best local Gaia XPSD, else online), the user's ImageSolver settings, coordinates and focal length
   as a trusted seed, no maps; then `copyAstrometricSolution` to `copy_to`. PixInsight 1.9.6 or later.
22. **The conversation's scroll place** (done, 2026-12-25). When PixInsight hid the panel or ran a dialog over it,
   the web view could drop to the top of the conversation. The page now keeps the place the user chose (the bottom,
   following new messages, or where they scrolled) and moves it only on the user's own wheel, key or pointer;
   otherwise it puts it back on resize, visibility change and every 0.4 s.
23. **Dedicated tools for every stage** (done, 2026-12-25; not yet run in PixInsight). So that a session needs no
   run_pjsr approval except for changes in Nebulis: `check_environment`; `nebulis_object`, `nebulis_analysis`,
   `nebulis_plan`, `nebulis_download` (always a job, `estimate_only`); `scan_local` (FITS/XISF keywords through
   `FileFormatInstance`, no pixels); `measure_background` (Gate G4), `common_crop`; `pixelmath`, `extract_channels`,
   `combine_channels`, `star_recombine`; `stretch` (colour-preserving, MAS, GHS), `measure_look`, `apply_look`;
   `luminance_mask`, `range_mask`, `apply_mask`, `remove_mask`; `icc_convert`, `resample`; `star_alignment`;
   `subframe_selector` (ImageAnalysis, as WBPP measures); `fetch_url` (native, PCL `NetworkTransfer`, HTML to text,
   5 MB at most). The tools.js tools run after the skills' libraries (astro-helpers, nebulis-io), which the module now
   puts in front of every call; the Nebulis tools load `NebulisCore.js` themselves. `review`, `publish` and
   `uploadProject` stay run_pjsr on purpose: they change Nebulis, and the user approves the code. The self-test runs
   the new image tools on its synthetic image. Parameter names were taken from the scripts PixInsight ships
   (AstroDepth, NBtoRGBStars, Lighthouse, FlatContourPlot, AperturePhotometry, MaskMerge, BPP-SubframeAnalyzer).
24. **Window controls** (done, 2026-12-25). `Features()` asks for `InterfaceFeature::MaximizeButton` (PixInsight
   1.9.6 build 1720 or later). PCL gives interface windows no iconize or shade button: those are image windows' only.
25. **Closer to the CPD Program Rules** (done, 2026-12-25; not yet run in PixInsight). Nothing is downloaded:
   the adapter the user installed runs directly (`AdapterProgram`: an npm package's name without scope and version),
   found in the usual program folders or Settings: Programs folder; no more `npx -y` (rules 5.2, 5.3). The user's
   consent is asked once before the first conversation, with or without previews; Settings: Send image previews
   (6.2, 5.8). run_pjsr is off by default and hidden from the agent (Settings: Let the agent write scripts; 5.4);
   the Nebulis changes are dedicated tools, `nebulis_review`, `nebulis_publish`, `nebulis_upload_project`, each call
   approved in the panel; `read_text` reads the WBPP logs. CONNECTIONS.md and the Help list every connection,
   program and file (6.1). Still to settle with PTeam: the local MCP server (5.9) and sending previews (5.8).
   Since PTeam declined certification (2026-12-26), the adapter fetch is back: an adapter that is not installed
   runs with `npx -y <adapter>`; an installed one is still used first.
26. **astroagent becomes the module, 1.0.0** (done, 2026-12-26). Pleiades refused certification (no AI agent may
   operate PixInsight in a certified product, no exception), so the module is built and signed by each user with a
   local signing identity (docs/BUILD.md), and nothing is published as a binary. The module moved to the repository's
   root; the processing topics are in guide/topics, the PJSR libraries in lib/. The Claude Code plugin is archived
   as astroagent-classic; .claude-plugin/marketplace.json sends its existing installs there.
27. **Back to the 25 December evening panel, 1.0.3** (done, 2026-12-26). The CPD-driven changes of item 25 are
   undone except the Nebulis approvals and read_text: run_pjsr is offered again (approved per call or per
   conversation with tools only), no consent box, previews always sent; the Settings *Let the agent write scripts*
   and *Send image previews* are gone. solve_image takes `distortion` (false for a mosaic's central panel).
28. **Publishing language, 1.0.4** (done, 2026-12-26). What Nebulis shows (the image's title and history, the archive's
    title and notes) follows the object's `publish_language` decision: the agent asks once per object (English, or the
    conversation's language) and records it; the state, and so the description and report, stay in English.
29. **No Astroagent in what is published, 1.0.5** (done, 2026-12-27). Nebulis (archive notes and software, the
    report's tool), the project's description, its documentation page and the archived conversation credit PixInsight
    only; the view display property is Display:Stretch.
30. **Local export, 1.0.6** (done, 2026-12-27). Settings: *Export folder*; export_local copies the finals to
    <folder>/<object>/ with astrobin.json and reddit_post.md built from the state (ProjectDoc); export_image takes quality.
31. **Web view freeze while in view, 1.0.7** (done, 2026-12-27). The one-pixel resize that wakes Qt WebEngine also runs
    after a tool that held the GUI thread over 1.5 s, at a job's end and at each turn's end. reddit_post.md: public decisions only.
32. **Processing notes for Nebulis, 1.0.8** (done, 2026-12-29). Each published picture carries its own notes, one step
    a line, built in ProjectDoc (ProcessingNoteLines) from the stages' decisions: only what was applied, no file,
    view, gate or coordinate. McpServer::SetArgsFilter completes nebulis_publish and nebulis_set_notes before approval
    (PrepareNebulisNotes); processing_notes shows them; tools.js sends them when the connector has publishNotes and
    nebulis_set_notes uses NebulisAPI.setNotes (nebulis-app/nebulis#211). make test runs the C++ and Node tests.
33. **Colour gate and filter names, 1.0.9** (done, 2026-12-31). measureColour (astro-helpers.js) and measure_colour:
    per luminance band colour, hue shares of the subject, faint-area noise from neighbour differences in 32 px blocks,
    flags for Gate G14 (thresholds from the SH2-112 HOO an AstroBin jury judged, and its SHO). FilterLine gains product
    and passes (capture, or the stage-1 decision text), shown by the description, the doc page, astrobin.json,
    reddit_post.md and a Filters line of the processing notes. test/tools_colour_test.js on synthetic images.
7. **Help** (done). The footer's *Help* link shows a help page over the conversation (Close or Escape): the
   current agent, tools-only state, workspace and agents.json path, then how to talk to the agent, the stop
   button, Settings, setting up an agent and troubleshooting.

## Suggested order

1. Library skeleton plus the base tools: get_image_stats, clone_image, restore_from_clone, rename_view,
   open_image, export_image, save_preview (with the image returned), robust_median_stretch.
2. The processes (processes.mjs, through a `defineProcessTool` port) and the measures.
3. Astrometry, channels, narrowband, stars, detail, masks.
4. ~~WBPP~~ (done: a job in the panel's PixInsight, see point 11).
5. A dedicated environment check tool (PixInsight version, BXT/NXT/SXT, Gaia releases, Nebulis status), without
   approval, so a session does not start with a run_pjsr approval box (asked by the user, 2026-12-24).
6. The skills' knowledge given to the agent (MCP instructions and resources), then astro_project.py.
