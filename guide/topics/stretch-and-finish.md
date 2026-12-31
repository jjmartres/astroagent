# Stars, stretch and finishing

## 1. Stars out (linear)

- Narrowband: `run_sxt` with `is_linear: true` on each mono channel (`Ha`, `OIII`, `SII`); close the mono star views it produces. Then `run_sxt` on the **D1 RGB master** (after BXT): keep its stars view as `Stars`.
- Broadband: `run_sxt` with `is_linear: true` on `RGB`; keep the stars view as `Stars`.
- Keep `overlap` at the tool's default (0.5).

## 2. Stretch the starless images: three candidates

Clone the starless image(s) three times (`_s1`, `_s2`, `_s3`) and stretch each candidate with one setting:

| Candidate | Narrowband, mono channels (same value on every channel) | Broadband colour: `stretchColourPreserving` |
|---|---|---|
| s1, gentle | `robust_median_stretch` `target_median` 0.08 | `target` 0.10 |
| s2, middle | 0.10 | 0.12 |
| s3, strong | 0.12 | 0.15 |

Narrowband: `black_point_sigma` 2.8. The narrowband targets were 0.12–0.25: on SH2-112 (colour camera, dual-band, 2026-12-30) the gentlest, 0.12, already lifted the faint nebulosity that fills the field into the noise an AstroBin jury saw ("faint areas noisy", faint snr 13 in `measure_colour`). Lower still (0.06) when the faint signal is thin: OIII or SII from a colour camera under about 10 hours, or a field filled with faint nebulosity. Broadband colour (an RGB, the RGB of an LRGB): `stretchColourPreserving(id, { target, knee: 0.55, mh: 0.8 })` from `astro-helpers.js`, and the L of an LRGB with `robust_median_stretch` at the same target, `black_point_sigma` 2.8, `highlight_knee` 0.55, `highlight_midtones` 0.8. A per-channel stretch (`robust_median_stretch` `linked: true` on RGB) pulls bright parts toward grey: on M78 its blue core (R:G:B 0.68:0.84:1 linear) came out 0.89:0.93:1, a milky white; the colour-preserving stretch kept 0.56:0.73:0.95. It stretches each pixel's brightest channel, so no channel clips, and keeps the linear colour ratios above V 0.30, blended in over 0.25; darker parts take the per-channel stretch, so the background's colour noise is not amplified. The targets are lower than the old 0.15–0.25: a background stretched that high is the grey veil that makes an image look flat; the look (§ 3) sets the final background. Narrowband: stretching each channel to the same median balances Ha and OIII before the palette. For broadband, show s1-s3 directly; for narrowband, build the chosen palette (HOO by default) from each candidate set so the user compares colour images.

**Bright compact subject (galaxy core, planetary nebula), broadband:** `robust_median_stretch` alone lifts the background to its target median and pushes the core close to 1 (it passes the clip test and still looks flat and milky). Use `MultiscaleAdaptiveStretch` instead, through `run_pjsr` (`describe_process MultiscaleAdaptiveStretch` for the names): `targetBackground` 0.10, `dynamicRangeCompression` 0.40 / 0.25 as two candidates, `contrastRecovery` true, `contrastRecoveryIntensity` 1.0, `saturationEnabled` true, `saturationAmount` 0.75, `saturationBoost` 0.5, `saturationLightnessMask` true; and as a third candidate `robust_median_stretch` with `target_median` 0.10 and `highlight_knee` 0.40–0.60 / `highlight_midtones` 0.75–0.85. Compare the subject percentiles (Gate G7) and 1:1 crops.

GHS instead: when `GeneralizedHyperbolicStretch` is installed and the user prefers it, call `describe_process` `GeneralizedHyperbolicStretch` first, then `run_process` with three settings of its stretch factor; never guess parameter names.

For each candidate report per channel: median, MAD, `clampFractions` (from `get_image_stats`). Gate G7. Show the three previews at the same size. Apply the chosen one; close the others.

## 3. Finishing (non-linear), one change at a time

Before each change: `clone_image` checkpoint. After: before/after preview, Gate G8, approval. Masks: `create_luminance_mask` from the image (`clip_low` 0.10, `blur` 5), `apply_mask`, then `remove_mask` after the change.

The order below is the default; the look (row 3) is where the image gets its colour and its depth, so it is never skipped: with no preference, `warm`.

| Order | Change | Tool and starting values |
|---|---|---|
| 0 | Second noise reduction: always for a narrowband palette from a colour camera, and whenever `measure_colour` flags `noisy_faint` | **On each stretched starless channel, before the palette** (narrowband): NoiseXTerminator through `run_pjsr`, Ha 0.75 (fine) / 0.40 (coarse), OIII and SII 0.85–0.95 / 0.85, `detail` 0.15; then on the colour image intensity 0.60 / 0.25, colour 0.95 / 0.90. On SH2-112 these took the faint snr from 13 to 21. Check a 1:1 crop of a faint area: no plastic, waxy texture (lower the coarse value first). Then, for what is left, under the luminance mask **inverted** (the subject protected): NoiseXTerminator through `run_pjsr` with `enable_frequency_separation` true, `frequency_scale` 5, low-frequency 0.70, high-frequency 0.20, `enable_color_separation` true, colour low-frequency 0.90, 1 iteration; then, for colour blotches of 50–300 px, blur only the chrominance (RGB − luminance, Gaussian σ ≈ 25 px) and recombine with the luminance, blended outside the mask. A plain second NXT at 0.35 on the stretched starless smears the faint halo into a blotchy texture |
| 1 | Green cast (SHO, HOO) | `run_scnr` `amount` 0.6 (SHO up to 1.0), `protection: "AverageNeutral"`; state the amount used |
| 2 | Local contrast and contrast | luminance mask (`clip_low` 0.10, `blur` 5; when the faint snr is under 25, `clip_low` at the mid band's level from `measure_colour`, so the faint areas get no local contrast: LHE raises their noise as much as their structure); `run_lhe` three times: `radius` 16, `amount` 0.35, `slope_limit` 2.0; 48, 0.5, 2.0; 128, 0.5, 1.6; then `run_curves` `channel: "L"` gentle S-curve `[[0,0],[0.25,0.22],[0.75,0.80],[1,1]]`. Or `run_hdrmt` `layers` 6, `inverted: true` for a bright core |
| 3 | **Look** | `applyLook(id, look)` from `astro-helpers.js` on the starless image, with `look` from `preferences.look`: an intent (`"natural"`, `"warm"`, `"vivid"`) or, for `reference`, `measureLook` of the reference image opened in PixInsight (close it after). Narrowband palette: no warmth, the palette sets the colours (`apply_look` leaves it out by itself for a view named after a palette, `HOO`, `SHO_v2`...; a warm look turned the HOO of SH2-112 brown). It sets the background and the lit parts (p5, p95 of the luminance, p99 at most 0.88 on the brightest channel), warms the mid-tones (R up, B down by half as much, fading out above luminance 0.9) and raises the saturation with the background protected. Report `measureLook` before and after, and with a reference, the reference's numbers next to them. **Gate G13**. Too much or too little: run it again on the checkpoint with `strength` 0.5–0.8, or the next intent |
| 4 | Saturation (optional; needed when `measure_colour` flags `pale`) | luminance mask, `run_curves` `channel: "S"`, `points: [[0,0],[0.5,0.58],[1,1]]`, when the user wants more than the look gave or the mid band's saturation is under 0.30 |
| 5 | Colour tweaks (optional) | `run_curves` on `R`, `G` or `B`, only on request |
| 6 | **Gate G14** | `measure_colour` on the finished starless image (`narrowband: true` for a palette): give the flags and what each fix would be before showing the image |

What made images flat and cold, measured on M78 (Telescope.live, LRGB, 2026-12-21): the old defaults (per-channel stretch to 0.20, saturation 0.5 → 0.58, gentle S-curve) gave a background at 0.14 (p5), grey dust (R/G 0.98 in the mid-tones), a milky white core and a mid-tone saturation of 0.15. The session reached a warm image only after six rounds of feedback ("dull", "more pop", "a bit red", a reference image). The colour-preserving stretch and `warm`, in one pass: background 0.07, dust R/G 1.20, a blue core, saturation 0.30; matched to the ESO image of M78 the user had picked: background 0.08 against 0.075, median 0.16 against 0.155, dust R/G 1.30 against 1.21. The finished image of that session still had more structure inside the core: local contrast stays a proposal to make.

## 4. Stars back

1. Stretch the linear `Stars` view with PixelMath `mtf(m, $T)` (`run_pjsr`, `createNewImage` false, `truncate` true), two candidates such as m = 0.0015 and 0.0005: read the star percentiles first (p99 of a linear star image is around 1e-3). `stretch_stars` with `midtone` 0.2 and 2 iterations leaves most stars invisible on a rich field.
2. Screen blend into the finished starless image: PixelMath `~((~$T)*(~Stars))` on the starless view, in place (`createNewImage` false): a new image starts with an empty history, and `publish` sends that history as the image's notes. `star_protected_blend` gave hollow, ring-shaped cores on saturated stars (its colour-preserving branch takes the colour of the dark background under the core): use it only if the user wants it, and check the brightest star at 1:1.
3. Star reduction (optional): a third, gentler stretch of the stars (larger m), or a star reduction script; show both crops.

Narrowband: the D1 stars are reddish (Ha) with teal (OIII) halos; if the user wants neutral stars, `run_scnr` or a saturation curve on `Stars` before blending, on request only.

## 5. Values are starting points

Every number on this page is a starting value. When the user changes one, keep the new value for the rest of the session and log it.
