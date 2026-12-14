# report.json

Derived from `output/recipe.json` by `astro_project.py recipe` on every write (the steps that are not `stale`, in stage order, plus `target`, `date`, `palette`, `path`, `summary`, `integration`, `outputs`, `environment`, `notes` and `mode`), then rendered by `astro_project.py report` into `output/doc/session-report.html`. A step piped to `recipe <WS> add` takes the fields below (`n` as a string or a number), plus `rule`, `inputs` and `outputs` (`recipe.schema.json`). It records what happened; it is not a plan. A stage that was not run is `"skipped"` with the reason in `decision`.

```json
{
  "target": "Sh2-105",
  "date": "2026-11-06",
  "palette": "Foraxx",
  "path": "narrowband",
  "summary": "One sentence: nights, subs kept, the result.",
  "stages": [
    {
      "n": 9,
      "name": "Stars out, stretch",
      "status": "done",
      "auto": false,
      "summary": "Short line shown under the stage name",
      "measured": "s1 median 0.12, s2 0.18, s3 0.25 (clips 0.14 %)",
      "proposal": "Three robust_median_stretch candidates at target medians 0.12, 0.18, 0.25",
      "why": "Same median per channel balances Ha and OIII before the palette",
      "decision": "s2",
      "outcome": "accepted",
      "params": { "run_stretch": { "target_median": 0.18 } },
      "gates": [
        { "id": "G7", "measure": "pixels clipped to white", "value": "0.14 %", "threshold": "≤ 0.1 %", "pass": false,
          "note": "s3 rejected, s1 and s2 kept" }
      ],
      "preview": "previews/s9_candidates.jpg"
    }
  ],
  "integration": [
    { "filter": "D1", "subs_kept": 768, "subs_total": 800, "exposure_s": 180 }
  ],
  "outputs": ["output/final/Sh2-105_Foraxx_2026-11-06.xisf"],
  "environment": { "PixInsight": "1.9.5", "pixinsight-connector": "2.5.2", "BlurXTerminator": "2.0", "Nebulis": "2.2.0" },
  "notes": "Anything the user asked to remember about this session."
}
```

- `status`: `done`, `skipped` or `todo` (a session stopped early).
- `auto`: true when the user let the stage run without waiting.
- `decision`: free text, what was decided (a sentence is fine).
- `outcome`: optional, for a `done` stage, one of three words (anything else is refused): `accepted` (the proposal as it was, the default), `adjusted` (the user changed it) or `rejected` (the user turned it down and kept the image as it was). `bundle` passes it to Nebulis' processing report, with `decision` as the note.
- `params`: an object (tool → parameters, or name → value) or a string; the values that were applied, not the ones proposed and then changed.
- `gates`: every gate measured in the stage, with the measured value; `note` explains a failed gate that only rejected a candidate.
- `preview`: optional, a path relative to `output/doc/`, inside it (`previews/<file>.jpg`): a preview outside `output/doc/` is not in the archive, and Nebulis cannot show it. `recipe add` takes any path (the JPEG `save_preview` wrote under `agentic/scratch/`) and copies the file to `output/doc/previews/s<stage>_<file>`.
- `notes` also goes into `project.json`.
