# Mosaics

A mosaic (panorama) is two or more panels of one target, each its own field. Every panel is calibrated, stacked and corrected on its own, the panels are joined by their astrometric solutions into one image per filter, and from there the image goes through Stages 8–12 like any other. Every step has a tool: no `run_pjsr`.

## 1. Find the panels (Stage 1)

`mosaic_panels` with the folders of lights (the Nebulis download's lights, or the user's folders) and `object`. It writes `{state}/work/<OBJECT>/panels.json` and reports the panels, the overlaps and the warnings.

- **From the names.**
  - ASIAIR writes `<target>_<row>-<col>` in OBJECT and the file names (`Light_M 31_1-2_120.0s_…`). Nebulis files such frames under `<target>_mosaic`.
  - NINA writes `<target> Panel <n>`.
  - Designations with a dash of their own (`Sh2-129`, `M 2-9`) are not panels: the `_` before the panel number is required.
- **From the pointings.** When the names say nothing, the lights are clustered by their `RA`/`DEC` headers (a quarter of the field's short side). `by_pointing: true` forces it.
- **Overlaps** are estimated from the pointings, with the field's long side along RA and the camera angle unknown. They are a first look; the join measures them again from the plate solutions (G10).
- **Warnings**: a panel with no overlap (it cannot be joined), less than 10 % overlap, a filter missing on a panel, or integration differing more than twice between panels. Unequal integration shows as a noise step across the image: offer to shoot more on the short panel, or accept it.

Show the user the layout and the hours per panel and filter, and ask before going on. A panel can be left out: pass its lights in `reject`.

## 2. Stack per panel (Stages 4b and 5)

`mosaic_panels` again with `link: true` (and `reject`: the Stage 2 or 4b exclusions) builds `{state}/work/<OBJECT>/wbpp_input/`: every light, as a symbolic link, in `lights/<night>/<filter>/PANEL_<id>/`. The user's files are not moved or copied. `replace: true` builds it again.

`run_wbpp` with `input_dirs`: that folder and the calibration folders, and:

- `keywords`: `[{name: "PANEL", mode: "post"}]` (plus `NIGHT` `pre` when Stage 5 needs it). WBPP reads `PANEL` from the folder name. Calibration groups ignore it: one set of darks and flats serves every panel. Integration groups follow it: one master per filter **and panel**, whose name carries `PANEL-<id>`.
- `reference: "auto_by_keyword"`, `reference_keyword: "PANEL"`: each panel registers to a frame of its own. Panels are different fields; one reference for all would fail.
- Everything else as Stage 5. G2 applies per panel.

## 3. Each panel, linear (Stages 6 and 7)

Open every master, `rename_view` to `<filter>_<panel>` (for example `D1_1_2`: a view id takes letters, digits and `_`), and per panel:

1. `common_crop` over that panel's masters.
2. `run_bxt` with `correct_only: true`.
3. `solve_image` on the panel's deepest master, with `copy_to` its other masters (G3 for each panel). The panel's pointing is in `panels.json`: pass it as `ra` and `dec` when the headers lack it.
4. Gradient correction (Stage 7, G4) **on each panel before the join**. A gradient does not continue from one panel to the next, and once panels are joined it cannot be modelled.

Do not deconvolve, denoise or stretch before the join. When a step has no tool, `run_pjsr` with `include: ["astro-helpers"]` has the mosaic helpers (`mosaicCanvas`, `overlapFit`, `matchPanels`): those come once, on the joined image (Stage 8).

## 4. Join (Stage 7b)

Per filter:

1. **Canvas.** First `solve_image` on the central panel's master again with `distortion: false` (and `copy_to` its other masters): a distortion model cannot be extended beyond the image, so the canvas would lose the solution. Then `mosaic_canvas` with `central_id` (the panel that overlaps the most others in `panels.json`, or the user's choice; its master of the deepest filter) and `panel_ids` (every panel of that filter). It copies the central panel to `mosaic_canvas`, grows it so every panel fits, and sets it to 0; its solution follows. Build it once and use it for every filter, so the joined masters share one grid. Above about 20 000 px on a side, ask before going on: memory and time grow fast.
2. **Reproject.** `reproject_to_reference` of each panel onto `mosaic_canvas` (`async: true` for large panels), output `<filter>_<panel>_r`. Each result is zero outside the panel's footprint. A result reported empty did not overlap the canvas: check that panel's solution.
3. **Levels.** `mosaic_level` with the `_r` views and `reference_id` the central one's `_r`.
   - Run it with `dry_run: true` first and show the fits: a slope far from 1 (beyond 0.8–1.25) or a large offset means a panel shot through clouds, or a gradient left over. Fix the panel, do not force the match.
   - Then without `dry_run`: it fits each panel onto those already done, in the order of their overlaps (a Deming regression on the overlap, stars and the brightest core left out), applies the fit inside the panel's footprint and checks it.
   - **G10** and **G11** are in its result.
4. **Join.** `mosaic_merge` with the levelled `_r` views, `reference_id` (the central `_r`), `object` and `output_id` the filter's name (`D1`, `D2`, `RGB`). It saves the panels to `{state}/work/<OBJECT>/mosaic/`, runs GradientMergeMosaic (`type` `average`, or `overlay` with the best panel last; `feather_radius` 10 to 30), brings the result back to the reference's level (a gradient-domain join has an arbitrary level), and copies the canvas's solution. From here the stages read the views by those names, as for a single field.
5. **Check.**
   - Show 1:1 crops (`save_preview`) of every seam and of the central overlap. A seam that shows comes from a gradient left in a panel (back to step 4 of § 3) or from unequal integration (noise, not level).
   - G12: `solve_image` on the joined view, read as G3.
   - Crop the empty corners (`crop_image`; ask the user for the frame). Approval.

Close the `_r` views and the canvas once the user has approved the join. Keep the files in `{state}/work/<OBJECT>/mosaic/` until the end of the session.

## 5. Then

Stages 8–12 run on the joined masters. Deconvolution and noise reduction see one image: where integration differs between panels, NXT's strength is set for the noisiest panel, and the user judges the rest. Record the mosaic in the object's state (`update_project_state`: panels, layout, hours per panel); the summary, the project description and the publication then say it is a mosaic.

## Pitfalls

- **Rotation between panels or nights.** Reprojection handles it, through each panel's solution. Flats still need the same camera angle.
- **Very wide mosaics** (several degrees) distort under the central panel's gnomonic projection. Above about 10° across, MosaicByCoordinates (Script → Mosaic) offers other projections, but it is a dialog: ask the user to run it, then go on from step 3 with the views it makes.
- **Panels from different nights with different gradients.** Correct the gradient per panel (§ 3). Never correct the gradient of the joined image instead: its model would follow the seams.
- **Too little overlap** (G10 under 10 %). The level fit has too few samples. Join anyway only if the user accepts seams, or shoot a bridging panel.
