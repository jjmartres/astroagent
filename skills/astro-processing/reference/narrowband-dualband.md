# Narrowband: channels from the filters' lines

`astro_project.py profile plan <workspace>` writes `agentic/work/channels.json` from the equipment profile: for each channel (`Ha`, `OIII`, `SII`, `Hb`, or a mix such as `Ha+SII` that the sensor cannot split), the masters it comes from and the PixelMath expression that extracts it. Work from that file, never from a filter's name.

- **Colour camera, multi-band filter**: each master is an RGB image. Lines in the red (Ha, SII, NII) are in the red channel; OIII shares green and blue; Hb falls in blue and green with OIII and is left in it. Two red lines through one filter (Ha and SII in a quad-band) cannot be separated: the channel is `Ha+SII`.
- **Mono camera, single-line filter**: the master is the channel, already named after it (`Ha`, `OIII`, `SII`). No extraction.
- **Mono camera, multi-band filter**: one channel holding every line together (`Ha+OIII`). Use it as a monochrome image or a luminance; no palette from it alone.

The reference rig (ASI585MC, colour) is the worked example:

| Master | Red channel | Green and blue |
|---|---|---|
| D1 | H-alpha (656.3 nm) | OIII (500.7 nm) |
| D2 | SII (671.6 nm) | OIII (500.7 nm) |

Do everything below on the linear masters, after Stage 7 (crop, BXT correction, plate solve, gradient).

## 1. Extract the channels (colour camera)

For each channel source in `channels.json` whose expression is not just the master's name, `pixelmath_new_image` (`color: "gray"`, `size_from` the master, `copy_astrometric_solution: true`) with that expression. Name the new view after the channel (a `+` becomes `_`: `Ha_SII`), or `<channel>_<master>` when the channel comes from several masters (combined in § 2). For the reference rig:

| New view | Expression |
|---|---|
| `Ha` | `D1[0]` |
| `OIII_D1` | `(D1[1] + D1[2]) / 2` |
| `SII` (D2 present) | `D2[0]` |
| `OIII_D2` (D2 present) | `(D2[1] + D2[2]) / 2` |

Only the palettes `channels.json` lists are possible: with Ha and OIII only, HOO; say that SHO needs SII data.

Mono masters skip this section: they already are the channels.

## 2. One channel from several filters

When `channels.json` gives a channel from more than one master (OIII from D1 and D2; Ha from two Ha filters; OIII from a dual-band colour master and a mono OIII master registered to it):

1. `linear_fit` each source to the deepest one (most hours; default rejection).
2. `get_image_stats` on each: take each MAD (noise estimate).
3. Weights `wᵢ = 1/MADᵢ²`, `kᵢ = wᵢ / Σw`. Write the arithmetic in the log.
4. `pixelmath_new_image` named after the channel, gray: `k1*S1 + k2*S2 (+ …)` with `symbols: "k1=<value>, k2=<value>"`.
5. **Check**: MAD of the result below the MAD of each source. Otherwise keep the deepest source alone and say why.

One source: `rename_view` it to the channel's name (`OIII_D1` to `OIII`).

## 3. Linear processing per channel

For each line channel (`Ha`, `OIII`, `SII`, `Hb`, `Ha_SII`…), with a checkpoint before each step:

1. `run_bxt` with default sharpening (`sharpen_stellar` 0.5, `sharpen_nonstellar` 0.5; lower `sharpen_nonstellar` to 0.3 on OIII when it is faint and noisy). Gate G5.
2. `run_nxt`: start at `denoise` 0.5 for Ha, 0.6 for OIII, SII and Hb (or the user's `noise_reduction` preference). Gate G6.

Then follow `stretch-and-finish.md` for stars and the stretch. Stars for the final image come from a **colour master** (BXT applied): on the reference rig the D1 RGB master; with a mono camera, an RGB image made from R, G and B (`broadband.md` § 5) when there is one, otherwise the stars of the narrowband palette itself.

## 4. Palettes (on the stretched starless channels)

Build each candidate with `pixelmath_new_image`, `color: "rgb"`, `size_from: "Ha"`. The connector's PixelMath has no `pow()`: `a^b` is written `exp(b*ln(a+1e-6))`; `~x` is `1-x`.

| Palette | Red | Green | Blue |
|---|---|---|---|
| HOO | `Ha` | `OIII` | `OIII` |
| HOO, warm green | `Ha` | `0.4*Ha + 0.6*OIII` | `OIII` |
| SHO (Hubble) | `SII` | `Ha` | `OIII` |
| SHO, Foraxx-style dynamic | `exp((1-OIII)*ln(OIII+1e-6))*SII + (1-exp((1-OIII)*ln(OIII+1e-6)))*Ha` | `exp((1-OIII*Ha)*ln(OIII*Ha+1e-6))*Ha + (1-exp((1-OIII*Ha)*ln(OIII*Ha+1e-6)))*OIII` | `OIII` |
| HOO with Ha+SII as red (quad-band on a colour camera) | `Ha_SII` (the `Ha+SII` channel, named `Ha_SII`) | `OIII` | `OIII` |

The dynamic SHO follows the idea of the Foraxx palette (Paulo Tavares): the green mixes Ha and OIII according to where both are strong, which avoids the green cast of a plain SHO.

Show the candidates side by side with the same preview size; the user picks one (or two to compare after finishing). Expressions used go into `PROCESSING.md`.

## 5. Colour notes

- Plain SHO is green-dominated: the finishing stage removes most of it with SCNR (see `stretch-and-finish.md`).
- HOO OIII often needs to be brought up to Ha: balance it in the stretch (same target median per channel) rather than by multiplying OIII in PixelMath.
- SPCC narrowband mode is not used for dual-band data on a colour camera: the channel balance comes from the stretch. With mono line masters the same holds; SPCC's narrowband mode is an option the user may ask for.
