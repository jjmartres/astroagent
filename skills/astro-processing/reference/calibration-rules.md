# Calibration rules

Nebulis builds the calibration plan (`NebulisAPI.plan`, the `nebulis` skill): for each night × filter × exposure group of lights it picks a dark, a flat, a flat-dark and a bias, flats **attached** to the object first, the rest **matched** from the Calibration Library. Your job in Stage 3 is to check that plan against the rules below and to explain every issue.

## Rules of the setup

These are the reference rig's rules. With another equipment profile, its `calibration` and `camera` fields adjust them (`astro_project.py local --profile` applies them to a local plan):
- R1: `calibration.flats` says when flats are shot: `campaign` (as below), `session` (a flat from another night is a warning to explain), `angle` (one set per camera angle).
- R3: applies when `optics.rotator` is true, or when the headers carry a camera angle.
- R4: the temperature tolerance is `calibration.dark_temp_tolerance_c`. An uncooled camera (`camera.cooled: false`, a DSLR) has none: darks match by camera, gain, binning and exposure, and the agent says so.
- R6: `calibration.flat_calibration` says flat-darks or bias.
- R8: the validity is `calibration.dark_validity_days`.
- R2 and R7 hold for every rig; R7's opaque filter is the profile's `dark` filter.

| # | Rule | Why |
|---|---|---|
| R1 | A flat set is valid for a whole campaign while the optical train stays assembled (scope, filter wheel, camera) and the CAA rotation angle is unchanged. Refocusing does not invalidate it. | Flats are shot once, at the end of the campaign. |
| R2 | One flat set per filter. A D1 flat never calibrates D2 or unfiltered lights, and the reverse. | Dual-band filters vignette and pass light differently. |
| R3 | A CAA angle change during a campaign invalidates the flats and breaks alignment: such nights need their own flats, and the user must be told. | Dust shadows rotate with the camera. |
| R4 | Darks are reusable across sessions and campaigns when gain, exposure, binning and TEC setpoint match. Temperature within 2 °C. | The dark library covers 60-600 s at gains 100 and 200, at −8 °C. |
| R5 | With a matching dark, calibrate lights with dark + flat only: no bias, no dark optimisation. | The dark already holds the bias. |
| R6 | Flats are calibrated with a matching flat-dark when one exists, otherwise with the master bias. Never with the lights' dark. | At −8 °C the dark current of sub-second flats is negligible. |
| R7 | Darks shot through the opaque filter are darks whatever the `FILTER` header says. | Slot 3 of the wheel. |
| R8 | Expired darks or bias (older than the Nebulis validity setting, 180 days by default) are a warning, not an error: report the age. | Sensor drift is slow. |

## Reading the plan

For each group (night · filter · exposure · gain · binning · temperature · lights):

- `dark`: same gain, exposure and binning as the group; `deltaTempC` within ±2. Otherwise R4 is broken.
- `flat`: `filter` equal to the group's filter (R2). `source: attached` is what this workflow expects: flats are attached to the object in Nebulis. `matched` is acceptable only if the filter matches and the user confirms the CAA angle did not change (R1, R3).
- `flatDark` or `bias`: at least one (R6). When both exist, the flat-dark is used for the flats.
- `issues`: explain each one with the table below. For a missing dark or flat, `nearest` names the closest set in the library and each setting that keeps it out (`gain 200 instead of 100`, a reducer's focal length): say it, it is usually the fix.

| Issue code | Severity | Meaning | Usual fix |
|---|---|---|---|
| `no_dark` | error | No dark in the library for this gain/exposure/binning | Shoot or import darks at those settings |
| `dark_temp_far` | error | Nearest dark more than the tolerance away in temperature | Shoot darks at this setpoint |
| `dark_expired` | warning | Dark older than the validity setting | Accept (R8) or reshoot |
| `no_flat` | error | No flat for this filter | Attach the campaign's flat set for this filter to the object in Nebulis |
| `flat_other_angle` | warning | Flats at another camera angle than the lights (after a meridian flip Nebulis already pairs both sides of the night without this warning) | R3: the camera was turned between lights and flats; shoot flats at this angle, or accept if the user confirms it was not turned |
| `flat_other_night` | warning | Flat from another night (`days` away) | Expected under R1 when flats were shot at the end of the campaign and the angle did not change; attach them to the object to make it explicit |
| `no_flat_calibration` | error | A flat but neither flat-dark nor bias | Import bias at the flats' gain |
| `bias_expired` | warning | Bias older than the validity setting | Accept (R8) or reshoot |
| `unknown_settings` | warning | The lights' exposure could not be read | Check the FITS headers |

## Local calibration plan

Without Nebulis (data source `local`), `astro_project.py local` builds the plan from the FITS headers of the folders the user points at, with the same rules, and writes it in `data/<OBJECT>/manifest.json` in the same shape: groups, `dark`, `flat`, `flatDark`, `bias`, `issues` with the codes above, and `nearest` for a missing dark or flat.

- Frame type from `IMAGETYP` (`Light`, `Dark`, `Flat`, `Dark Flat`/`FlatDark`, `Bias`/`Offset`), else from the folder or file name. The `FILTER` of a dark is never read (R7).
- Night: the local date at the start of the evening, turning at local noon, from `DATE-OBS` (UTC) and the site's longitude (`SITELONG`, `rig.json`, or `--longitude`). Without any longitude the nights turn at noon UTC, and the command says so.
- Sets: darks by camera, exposure, gain, binning and temperature (to 1 °C); flats by camera, filter, gain, binning, camera angle (`ROTATANG` or `ROTATOR`, when the headers carry one) and night; flat-darks by camera, exposure, gain and binning; bias by camera, gain and binning. Filter names are compared loosely (`Ha` and `Halpha`, `L` and `Lum`).
- Matching:
  - dark: same camera, gain, binning, exposure within 1 % (at least 0.5 s), the closest temperature, within 2 °C (R4), then the newest;
  - flat: same filter (R2), camera and binning; the same camera angle first (R3), then the same night, then the closest night (`flat_other_night` with `days`, R1);
  - flat-dark: the flats' exposure within 10 %; otherwise the bias at the flats' gain (R6);
  - age: a dark or bias older than 180 days before the night is `dark_expired` / `bias_expired` (R8).
- All lights `_cal` or `PROC = T` (or `--precalibrated`): no calibration is matched, as with Nebulis' `precalibrated`.
- Only the matched sets are linked under `calibrations/`; the others are listed as `unusedCalibration` in the manifest.

## What the agent says

List errors first, each with its fix, and stop: errors are fixed in Nebulis (local source: in the folders given to `local`), then the plan is rebuilt. Then list warnings and ask the user to accept each one. Record accepted warnings in the Stage 3 step (`decision`), so they reach `PROCESSING.md`.

## Pre-calibrated lights

Remote observatories such as Telescope.live deliver lights that are already calibrated: names end in `_cal.fits`, and the archive holds at most masters, no raw darks, flats or bias. Nebulis then finds no calibration frame for them, and every group shows `no_dark` and `no_flat` (sometimes `no_flat_calibration`).

- Confirm with the user that the lights are calibrated: the `_cal` suffix, or the provider's notes. Do not assume it from missing darks alone; an uncalibrated night with no darks is still an error.
- Call `NebulisAPI.plan` and `download` with `precalibrated: true`. Nebulis then attaches no calibration frame; lights whose header carries `PROC = 'True'` are detected even without it. Any other issue still has to be fixed or accepted.
- Check that the plan lists no dark, flat or bias for these groups. A calibration frame attached to calibrated lights, from another camera especially, must not be downloaded.
- The download holds lights only (`calibration.needed` is false). In WBPP, add no darks, flats or bias, and leave the lights uncalibrated: WBPP goes straight to measurement, registration, local normalization and integration. Calibrating a second time with the provider's masters would apply the flats twice.
- Masters shipped in the provider's archive (`_BIAS`, `_DARK`, `_FLAT`) are not needed for these lights. Record that in `PROCESSING.md`.
- Gate G4 still applies: a flat residual comes from the provider's calibration and shows the same way.
