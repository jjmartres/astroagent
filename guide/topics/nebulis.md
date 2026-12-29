> **In this panel** the Nebulis connector is reached through Astroagent's tools: `check_environment` (version, features, status), `nebulis_object` (object, nights, signal-to-noise, images and archives), `nebulis_analysis`, `nebulis_plan`, `nebulis_download` (a job), `processing_notes` (the notes a picture carries, built from the object's state), and, each call approved by the user, `nebulis_review`, `nebulis_publish`, `nebulis_set_notes`, `nebulis_upload_project`. Read the API below for what each returns; never call `NebulisAPI` through `run_pjsr` when a tool does it.

# Nebulis

Nebulis is the user's self-hosted library of imaging sessions and calibration frames. It is optional: astroagent uses it only when the connector is installed and set up, and otherwise works on local folders (astro-processing Stage 0, data source `local`). Talk to it **only through the Nebulis connector**, the PixInsight script Nebulis ships, through its script API `NebulisAPI`. Call it with `run_pjsr` of the `pixinsight` MCP server (tool names are bare here; the host may prefix them, `mcp__pixinsight__run_pjsr`). The server address and the API key live in the connector's Settings in PixInsight: you never see, ask for or handle the key.

## Loading the API

Every call includes two files, in this order: the connector's core, then `scripts/nebulis-io.js` next to this file (helpers to save JSON, to wire progress and stop, to sum up Frame Analysis).

1. The core is `<PXI_SRCDIR>/scripts/Nebulis/NebulisCore.js`. On macOS it is `/Applications/PixInsight/src/scripts/Nebulis/NebulisCore.js`. Elsewhere, or if that file is missing, ask PixInsight once: `run_pjsr` with code `getEnvironmentVariable("PXI_SRCDIR")`.
2. First call of a session:
   ```json
   { "include": ["<core>", "<this skill>/scripts/nebulis-io.js"],
     "code": "JSON.stringify({ version: NebulisAPI.version, features: nebulisFeatures(), status: NebulisAPI.status() })" }
   ```
   `version` must be **2 or more** (frame analysis and review came with 2). `status.user.role` is `admin` or `viewer`; `status.server.version` is the Nebulis version (2.3.3 is the first release that ships the script API). `features` says which later additions the installed connector has (`estimate`, `newNights`, `fetchNewNights`, `publishObjectCheck`, `publishHistory`, `publishNotes`, `setNotes`): they came without a version change, so check `features`, never the version, and skip what is missing.
3. When it fails:
   - no `NebulisCore.js`: the connector is not installed, or is older than the script API. To use Nebulis, the user installs or updates it from the Nebulis repository in PixInsight (*Resources → Updates → Manage Repositories*, the URL is in Nebulis *Settings → Features → PixInsight integration*) and restarts PixInsight.
   - `UNAUTHORIZED`, `NETWORK_ERROR` or an empty server: the connector is not set up. To use Nebulis, the user opens *Script → Nebulis → Nebulis Connector → Settings* in PixInsight, uses **Find** or types the server address, pastes an API key (Nebulis *Settings → API keys → New key*) and tests the connection.
   - a version under 2: the connector is older than this skill; the user updates it.

   In each case say it in one line. A request that only Nebulis can answer ("which subs were bad last night") stops there; a processing session goes on with local folders (astro-processing Stage 0).

`run_pjsr` returns the value of the last expression: end the code with `JSON.stringify(...)`, and keep the returned JSON small (sum it up in the code, save the full result to a file with `nebulisWriteJSON(path, value)`). An error the code does not catch comes back as its message only: wrap calls in `try { … } catch (e) { JSON.stringify(nebulisError(e)) }` to get `{ code, status, message }`.

**Long calls** (`download`, `fetchNewNights`, `analysis` of many nights, `uploadProject`, `publish`) run as a job: `run_pjsr` with `"async": true`, and pass `nebulisHooks({...options})` as the options so the progress shows in `job_status` (`mcpProgress`) and `cancel_job` stops the call (`mcpCancelRequested`). Poll `job_status` every minute or so; it does not use PixInsight. While a job runs, PixInsight takes no other call. A stopped download or upload resumes when the same call is run again.

## NebulisAPI (version 2)

An object `ref` is its id, or its name, catalog number, alias or nickname in any spacing (`"NGC 6888"`, `"ngc6888"`, `"Crescent"`). A name that fits several objects is refused with `AMBIGUOUS` and their ids.

| Call | Returns, use |
|---|---|
| `status()` | `{ apiVersion, connectorVersion, server: { url, version }, user: { username, role } }`. Never repeat the server URL to the user beyond what they need. |
| `objects(search?)` | Objects, found as the connector's search finds them. |
| `object(ref)` | One object: id, catalog id, name, type, constellation, RA/Dec, size, magnitude, aliases, nicknames, primary telescope, processing status. |
| `sessions(ref, { dest? })` | `{ object, folder, sessions }`: each night with its filters, exposures and integration; `downloaded` when all its subs are already in the lights folder. |
| `snr(ref)` | `{ goal, filters: [{ filter, snr, goal, hoursLeft, frames, measuredFrames, exposureSec, perHour }] }`: the signal-to-noise each filter's stack reaches (Frame Analysis units, not PixInsight's) and the hours left to the goal set in Nebulis. |
| `analysis(ref, { dates?, dest? })` | Per night `{ date, measured, total, graded, reference, frames }`; per frame `{ path, name, night, filter, timestamp, metrics, verdict: { score, grade, flags, reasons }, review, kept, localPath }`. Read-only: it never measures. Prefer `nebulisAnalysisSummary(ref, options, file)`, which saves the whole result and returns per night the grades, flags, kept count per filter and the frames to look at. |
| `review(ref, decisions, { dest? })` | Admin key. Records `[{ frame, keep: true \| false \| null }]` (`null` gives the frame back to its grade); `frame` is the library `path` or the `localPath` of a downloaded file. Returns `{ updated, unmatched }`. It is the same decision as in the web app: `plan`, `subframes` and `download` then follow it. |
| `plan(ref, { dates?, filters?, includeNotKept?, precalibrated? })` | The stacking plan: per night × filter × exposure (and camera angle) group, the lights kept and the dark, flat, flat-dark and bias Nebulis matched (`attached` or `matched`), each group's `issues` (`code`, `severity` error or warning; for a missing dark or flat, `nearest`: the closest set in the library and what keeps it out), `totals`, and `calibration`: the sets to fetch and what is missing or doubtful. |
| `subframes(ref, { dates?, filters?, keptOnly?, dest? })` | The files a download would bring: `localPath`, `onDisk`, and `missing`. |
| `download(ref, options)` | Async. Lights into `lights/<night>/<filter>/`, matched calibration into `calibrations/<darks\|flats\|flat-darks\|bias>/<set>/`, one `RIG_<rig>/` folder each when the object was shot through several rigs, and `manifest.json` (the stacking plan) in the object folder and in each rig folder. Options: `dest`, `dates`, `filters`, `keptOnly` (default true), `calibrations` (default true), `parallel` (1–4), `precalibrated`. Files already there are skipped, cut files resume. Returns `{ folder, lightsFolder, calibrationsFolder, rigs, lights: { downloaded, skipped, total, failed, notFetched }, calibration, issues, manifests, stopped }`. |
| `estimate(ref, options)` | *Feature `estimate`.* What `download` with the same options would bring, without downloading: `{ lights: { files, bytes, here }, calibration: { sets, files, bytes, here } \| null, files, bytes, disks: [{ volume, folder, bytes, free }], enough }`. `enough` is false when a disk is short (calibration zips and zip mode count twice, as they are unpacked next to themselves), null when the system does not say. |
| `newNights({ keptOnly? })`, `fetchNewNights({ keptOnly?, calibrations? })` | *Features `newNights`, `fetchNewNights`.* The nights shot since the last one on disk, for every object already downloaded here (`{ objects: [{ object, nights, files, bytes }], files, bytes }`), and their download, object after object (async, as `download`). Objects never downloaded, and older nights left out on purpose, are left alone. |
| `images(ref)`, `projects(ref)` | Processed images and project archives already stored with the object: check before sending one twice. |
| `publish(viewId, ref, { title, nights, format, markProcessed, notes })` | Admin key. Async. Sends a PixInsight **view** as a processed image of the object: `format` `"jpeg"` (default) or `"tiff"` (16-bit); one night files it under that night, several under the last with a processing run tying them, none under the object. A linear view is refused (`LINEAR_IMAGE`). *Feature `publishObjectCheck`:* a plate-solved view that does not show the object is refused (`OTHER_OBJECT`, with how far the object is). *Feature `publishNotes`:* `notes` is how this picture was processed, one step a line (`Deconvolution: BlurXTerminator (stellar 0.5, non-stellar 0.5)`); it goes as the picture's notes (ASCII: x for ×, um for µ, deg for °, > for →; up to 8000 characters) instead of the view's history, and comes back as `history`, the text actually sent. Nebulis's AstroBin and Reddit guide writes its *Processing* part from these notes, one item a line. Without `publishNotes` (an older connector), *feature `publishHistory`:* the view's own history goes as the notes, and a view built by PixelMath or a script has almost none (`Processed in PixInsight: Script x2 > ICCProfileTransformation`): the user should update the connector. `markProcessed: true` sets the object's status. Never pass `allowLinear` or `allowOtherObject` on your own: tell the user what the error says and pass one only if they say so. |
| `setNotes(ref, imageId, notes)` | *Feature `setNotes`.* Admin key. Replaces the notes of a picture already published (`imageId`: an `id` from `images(ref)`, or the `image.id` `publish` returned); the object's other pictures are left alone. |
| `uploadProject(path, ref, { title, notes, software })` | Admin key. Async. Stores a `.zip`, `.xpsm` or `.pxiproject` under the object's *Project archives*; from 64 MB up in parts, sha256 checked. Returns the stored record, or `{ stopped: true }` after a stop: running the same call again with the same file sends only the missing parts. |

`filters` takes a filter's canonical name (`Ha`, the plan's and the manifest's) or the name its files carry (`Halpha`, the lights folder's). Nebulis limits how often a client calls it; the connector waits and retries on `RATE_LIMITED` by itself.

## The download layout

`download` with `dest: "<workspace>/data/<OBJECT>"` gives:

```
manifest.json                                  the stacking plan of what was downloaded (same JSON as Export for stacking)
lights/<night>/<filter>/*.fits                 lights kept, per night and filter (the files' own filter name)
calibrations/darks/<set>/*.fits                each matched set once
calibrations/flats/<set>/*.fits
calibrations/flat-darks/<set>/*.fits
calibrations/bias/<set>/*.fits
RIG_<rig>/lights/…, RIG_<rig>/calibrations/…, RIG_<rig>/manifest.json   instead, with several rigs
```

WBPP reads IMAGETYP, FILTER and EXPTIME from the headers. In WBPP add the `lights` folder and the `calibrations` folder (one rig's pair at a time), never the object folder. With several nights and several flat sets, add `NIGHT` as a pre-processing grouping keyword. The folder names of `lightsFolder` and `calibrationsFolder` follow the connector's Settings: use the paths `download` returns.

## Rules

- Read-only by default: only `review`, `publish`, `setNotes` and `uploadProject` change anything in Nebulis, and only after the user approved the exact list, view, notes or file.
- Each published picture carries its own notes: two processings of one object (HOO and SHO, a first and a vivid version) keep two texts. In the panel `nebulis_publish` sends the notes `processing_notes` builds from the object's state for the view published (in the object's `publish_language`); a picture published with a short PixInsight history (its notes begin with *Processed in PixInsight:*) or none is fixed with `nebulis_set_notes`.
- The API cannot delete an archive, an image or a frame, on purpose. If something went to the wrong place, tell the user to delete it in the Nebulis web app, then send it again.
- Never ask for, print or write the API key, and never call the Nebulis HTTP API directly (curl, Python): everything goes through the connector.
- One PixInsight call at a time, as for every other `pixinsight` tool.
