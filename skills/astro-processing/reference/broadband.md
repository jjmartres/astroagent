# Broadband path: colour camera, mono LRGB

For galaxies, reflection and dark nebulae shot without a filter, through a broadband or light-pollution filter, or through L, R, G and B filters on a mono camera. Colour comes from SPCC, not from a palette.

- **Colour camera**: the master `RGB` is a debayered colour image. §§ 1–3.
- **Mono camera**: the masters `R`, `G`, `B` become `RGB` first (§ 5), then §§ 1–3; `L`, when there is one, is processed on its own and fused after the stretch (§ 3b).

Pick the path from `channels.json` (`profile plan`) and say which one you took. Targets whose interest is reflection nebulosity or dark lanes (IC 5146, for example) are broadband even when they hold some emission.

## 1. Curves for SPFC, MGC and SPCC

Run the `pixinsight-target-intake` skill when it is installed: it resolves the QE curve and filter curves from the headers, checks MARS coverage at the target, and writes `agentic/work/target-info.md`. Otherwise:

1. `find_filters` with the profile's `camera.sensor` (`IMX585` on the reference rig) and `channel: "Q"` for the sensor QE curve. If nothing matches, ask the user; `Ideal QE curve` only if they accept it.
2. The R, G, B curves: colour camera, the sensor's own filter curves (search the camera's brand, sensor and model: `ZWO`, `IMX585`, `ASI585`); mono camera, the curves of the R, G and B filters (search the filters' brand and model from the profile, `filters[].model`). If none, ask; never pick a curve from another sensor or filter set silently.
3. `inspect_environment` with `sections: ["mars"]` and the target's position: MARS coverage decides between MGC and GradientCorrection.

## 2. Linear steps on `RGB`

After Stage 6 (crop, BXT correction, plate solve):

1. Gradient (Stage 7): `run_spfc` with `red_filter_name`, `green_filter_name`, `blue_filter_name`, `qe_name`, then MGC when MARS covers the field; otherwise `run_gradient_correction`. For MGC, use `runMgc(id, { scale, marsFiles, showModel })` (a mono view also needs `filter`, its MARS band) from `astro-helpers.js` when `mgcFeatures().autoScale` is true: it turns on `autoScaleFactors`, which `run_mgc` leaves off, and returns each channel's scale factor and correlation. `run_mgc` (colour: no `filter`) is for older builds. The factors should be near 1 with measured curves; far from 1, the flux scale did not match and a model without them is wrong; a correlation under about 0.9 is a reason to reject. Pass the MARS files that cover the field with `marsFiles` or `mars_files` (`inspect_environment` with the target's position lists them; DR1 update files can hold no R data). Keep the default gradient scale (1024) for a target smaller than about a third of the frame; a smaller scale starts modelling the subject's halo. Gate G4 with the radial profile. With only Gaia DR4/SP installed, `run_spfc` warns that DR3/SP is missing and uses DR4/SP: that is fine. On M42 (mono RGB, 32' field, `Ideal QE curve`) the automatic factors were 5.1, 3.7 and 4.0 with correlations of 0.97 to 0.98. They changed the model a lot, but the nebula fills that field and G4 still has to decide.
2. `run_spcc` with the same filter and QE names; `white_reference` only if the user names one (galaxies: `Average Spiral Galaxy` is a common choice, ask). SPCC includes background neutralisation: do not add another. When the nebula fills the field (M78, the Orion complex, IFN), there is no free background: the neutralisation takes the dust for sky and makes it grey (on M78 the dust's R/G fell to 0.98, where professional images show 1.2–1.5). Give SPCC a background reference on the darkest patch of real sky if there is one; otherwise the look of Stage 10 (`warm` or a reference image) gives the dust its colour back.
3. `run_bxt` with default sharpening. Gate G5.
4. `run_nxt` with `denoise` 0.5. Gate G6.

Then stars and stretch from `stretch-and-finish.md`.

## 3. Starless background, before the stretch

After `run_sxt` on the linear `RGB`, measure the starless background with `bgBlocks` (64 and 256 px: a spread that stays the same at 256 px is structure, not noise) and `colProfile` (columns and rows). Work on a copy, keep what improves the numbers and leaves the subject's halo level unchanged:

1. `run_gradient_correction` on the starless copy, then `run_abe` with `poly_degree` 4: without stars both model the residual background far better than on the master.
2. Bands along columns or rows (±0.3 σ or more in `colProfile`, already in the stacked master): `correctBands(id, newId, exclude)` from `astro-helpers.js` subtracts the smoothed per-column level, subject excluded. Tell the user the master flat is the likely source (flat panel uniformity).

On NGC 891 (broadband OSC, 11.5 h) this took the block spread from 1.5 σ to 0.8 σ and the column bands from ±0.3 σ to ±0.03 σ; without it the stretch showed a milky halo and cloud-like patches.

## 3b. Luminance

A luminance master: `L` of a mono camera (its own BXT and NXT on the linear view, stretched like the colour image, `stretch-and-finish.md`), or one the user brings from another dataset. Fuse it on the **stretched** image with ChannelCombination in HSV mode, the luminance as V: `run_process` `name: "ChannelCombination"`, call `describe_process` first for the exact parameter names. LRGBCombination and CIE Lab fusion have destroyed chrominance on this user's data before. Check: median saturation (`measure_saturation`) not lower after the fusion.

## 4. Optional H-alpha

Galaxies with HII regions can take an `Ha` channel (`channels.json` with a `mixed` path: a mono Ha master, or Ha extracted from a dual-band colour master as in `narrowband-dualband.md`). Register it to `RGB` (`align_to_reference`), and blend with `ha_inject_red` (read its parameters from the tool) or `dynamic_narrowband_blend`. Propose it only when Ha data of the same target exists.

## 5. Mono R, G and B into RGB

Before § 2, on the linear masters after Stage 6 (same crop, same size: `align_to_reference` onto the deepest if not):

1. Do not `linear_fit` `R` and `B` to `G`: it would erase the colour. Leave the masters as stacked; SPCC sets the white balance.
2. `combine_channels` with `R`, `G`, `B` into `RGB` (colour, `copy_astrometric_solution` from `G`). Check that stars show no coloured fringes at 1:1 (a registration fault): if they do, `align_to_reference` each onto `G` and combine again.
3. Then §§ 1–3 on `RGB`, with the R, G, B filter curves in SPFC and SPCC. Close `R`, `G` and `B` once `RGB` is approved.
