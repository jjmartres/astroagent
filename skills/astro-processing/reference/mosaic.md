# Mosaics

A mosaic (panorama) is two or more panels of one target, each its own field. Every panel is calibrated, stacked and corrected on its own, the panels are joined by their astrometric solutions into one image per filter, and from there the image goes through Stages 8–12 like any other.

## 1. Find the panels (Stage 1)

`astro_project.py panels <workspace>`, once the data is in `data/<OBJECT>/` (a Nebulis download or `local`). It writes `agentic/work/panels.json` and prints the panels, the overlaps and the warnings.

- **From the names.**
  - ASIAIR writes `<target>_<row>-<col>` in OBJECT and the file names (`Light_M 31_1-2_120.0s_…`). Nebulis files such frames under `<target>_mosaic` (nebulis-app/nebulis#92).
  - NINA writes `<target> Panel <n>`.
  - Designations with a dash of their own (`Sh2-129`, `M 2-9`) are not panels: the `_` before the panel number is required.
- **From the pointings.** When the names say nothing, the lights are clustered by their `RA`/`DEC` headers (a quarter of the field's short side). `--by-pointing` forces it.
- **Overlaps** are estimated from the pointings, with the field's long side along RA and the camera angle unknown. They are a first look; the join measures them again from the plate solutions (G10).
- **Warnings**: a panel with no overlap (it cannot be joined), less than 10 % overlap, a filter missing on a panel, or integration differing more than twice between panels. Unequal integration shows as a noise step across the image: offer to shoot more on the short panel, or accept it.

Show the user the layout and the hours per panel and filter, and ask before going on. A panel can be left out (`--reject` its lights).

With `local`, `--object "M 31"` takes the panels `M 31_1-1`, `M 31_1-2`… as one object.

## 2. Stack per panel (Stages 4b and 5)

`astro_project.py panels <workspace> --link [--reject agentic/work/rejected.txt]` builds `agentic/work/wbpp_input/`. Every light sits in `lights/<night>/<filter>/PANEL_<id>/` (links only), and the calibration sits alongside. With a mosaic this replaces the WBPP input that Stage 4b builds by hand: put the Stage 4b exclusions in the reject file.

`run_wbpp` with that folder and:

- `keywords`: `[{name: "PANEL", mode: "post"}]` (plus `NIGHT` `pre` when Stage 5 needs it). WBPP reads `PANEL` from the folder name. Calibration groups ignore it: one set of darks and flats serves every panel. Integration groups follow it: one master per filter **and panel**, whose name carries `PANEL-<id>`.
- `reference: "auto_by_keyword"`, `reference_keyword: "PANEL"`: each panel registers to a frame of its own. Panels are different fields; one reference for all would fail.
- Everything else as Stage 5. G2 applies per panel.

## 3. Each panel, linear (Stages 6 and 7)

Open every master, `rename_view` to `<filter>_<panel>` (for example `D1_1-2`), and per panel:

1. Crop the borders (`commonBorders` over that panel's masters).
2. `run_bxt` with `correct_only: true`.
3. `run_plate_solve` (`solveGaia` when Gaia DR3/SP is not installed, `SKILL.md` Stage 6), then `verify_astrometry` (G3 for each panel). The panel's centre is in `panels.json`; the user confirms it.
4. Gradient correction (Stage 7, G4) **on each panel before the join**. A gradient does not continue from one panel to the next, and once panels are joined it cannot be modelled.

Do not deconvolve, denoise or stretch before the join: those come once, on the joined image (Stage 8).

## 4. Join (Stage 7b)

Per filter, with the helpers of `scripts/pjsr/astro-helpers.js` (`run_pjsr` with `include`):

1. **Canvas.**
   - Pick the central panel: the one that overlaps the most others in `panels.json`, or the user's choice.
   - `clone_image` its master of the deepest filter to `mosaic_canvas`.
   - Run `mosaicCanvas("mosaic_canvas", [<every panel of this filter>], 16)`. It grows the clone so that every panel fits, sets it to 0, and its astrometric solution follows the crop.
   - Build the canvas once and use it for every filter, so the joined masters share one grid.
   - Above about 20 000 px on a side, ask before going on: memory and time grow fast.
2. **Reproject.** `reproject_to_reference` of each panel onto `mosaic_canvas`, with output `<filter>_<panel>_r`. Each result is zero outside the panel's footprint. A result reported empty did not overlap the canvas: check that panel's solution.
3. **Levels.** `matchPanels([<the _r views>], "<central>_r")`.
   - It fits each panel onto those already done, in the order of their overlaps. Each fit is a Deming regression on the overlap: it measures the noise of both sides, and leaves out the stars (their size differs with each panel's seeing) and the subject's brightest core.
   - It applies the fit inside the panel's footprint, then checks the result.
   - Run `matchPanels([…], "<central>_r", true)` (dry run) first to show the fits: a slope far from 1 (beyond 0.8–1.25) or a large offset means a panel shot through clouds, or a gradient left over. Fix the panel, do not force the match.
   - **G10** is `overlaps.pairs`: each panel needs at least 10 % overlap with one already joined. **G11** is the `gate` field.
4. **Join.**
   - Save each levelled `_r` view to `agentic/work/mosaic/<filter>_<panel>_r.xisf`.
   - Run `GradientMergeMosaic` (`run_pjsr`) with `targetFrames` set to those files, `type` 1 (Average) or 0 (Overlay), `nShrinkCount` 1, `nFeatherRadius` 10 to 30 and `blackPoint` 0. Its result is a new view, `MergeMosaic`.
   - It joins in the gradient domain, so the result's absolute level is arbitrary. Bring it back with `overlapFit(["<central>_r"], "MergeMosaic")`, then `applyLevel`.
   - It also drops the astrometric solution: `copy_astrometric_solution` from `mosaic_canvas`.
   - `rename_view` to `<filter>` (`D1`, `D2`, `RGB`). From here the stages read the views by those names, as for a single field.
5. **Check.**
   - Show 1:1 crops (`save_preview`) of every seam and of the central overlap. A seam that shows comes from a gradient left in a panel (back to step 3 of § 3) or from unequal integration (noise, not level).
   - `verify_astrometry` on the joined view (G12).
   - Crop the empty corners: `scanBorders` gives the zero bands, or ask the user for the frame. Approval.

Close the `_r` views and the canvas once the user has approved the join. Keep the files in `agentic/work/mosaic/` until the end of the session.

## 5. Then

Stages 8–12 run on the joined masters. Deconvolution and noise reduction see one image: where integration differs between panels, NXT's strength is set for the noisiest panel, and the user judges the rest. `astro_project.py scan` puts the mosaic in `rig.json`: panels, layout and hours per panel. The project description, the AstroBin fields and the Reddit post then say it is a mosaic.

## Pitfalls

- **Rotation between panels or nights.** Reprojection handles it, through each panel's solution. Flats still need the same camera angle (R3).
- **Very wide mosaics** (several degrees) distort under the central panel's gnomonic projection. Above about 10° across, MosaicByCoordinates (Script → Mosaic) offers other projections, but it is a dialog: ask the user to run it, then go on from step 3 with the views it makes.
- **Panels from different nights with different gradients.** Correct the gradient per panel (§ 3). Never correct the gradient of the joined image instead: its model would follow the seams.
- **Too little overlap** (G10 under 10 %). The level fit has too few samples. Join anyway only if the user accepts seams, or shoot a bridging panel.
