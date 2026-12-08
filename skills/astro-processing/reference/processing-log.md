# Processing log

`astro_project.py log <workspace>` writes `<workspace>/output/PROCESSING.md` at Stage 12, from three files:

- `output/inputs.json`: the **Data** table (night, filter, panel, exposure, gain, temperature, lights), integration per filter, calibration files, lights rejected, and the inputs' fingerprint;
- `output/recipe.json`: one table per **phase** (Prepare, Stack, Linear, Look and deliver), each stage with its decision (`(auto)` when it ran without waiting), the parameters applied, the gates and what was measured, then the files the phase ended on; the mode and any mode change; `outputs` and `environment`;
- the pixinsight-connector call logs (`agentic/**/*.jsonl`): the **call log** appendix, every PixInsight call in order with its parameters and outcome, failed calls and retries included.

Nothing is written by hand: a fact missing from `PROCESSING.md` is missing from the recipe. Add it there (`recipe <WS> add` again for the stage, or `recipe <WS> set notes=…`) and run `log` again. Check before running it that `recipe.json` has `palette`, `outputs` (the final files) and `environment` (PixInsight build, pixinsight-connector, BXT/NXT/SXT versions and AI models, Nebulis version).
