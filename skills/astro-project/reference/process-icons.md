# Process icons from the call log

Goal: a `.xpsm` file whose icons are the processes this session actually ran, with the parameters that were applied, so the user can re-run or tweak any step by hand in PixInsight.

## How

1. **`astro_project.py icons <WS>`** reads every pixinsight-connector call log under `<WS>/agentic/` (`*.jsonl`, one per server session; `--log FILE` to point at others). For each call it keeps:
   - only calls that **succeeded** (no error, no `FAILED`, `REFUSED`, `BLOCKED`, `STOPPED BY USER` in the result);
   - only **processing** tools (measurement, preview, listing and housekeeping tools are skipped);
   - in the PJSR the connector sent, each `var X = new <Process>` of a process a person would re-run (BXT, NXT, SXT, GradientCorrection, MGC, SPCC, PixelMath, Curves, GHS, HT, LHE, HDRMT, USM, SCNR, ChannelCombination, LRGBCombination...), followed by its parameter assignments and then executed (`X.executeOn(...)`, `X.executeGlobal()` or the connector's `__run(X, ...)`).
   Assignments whose value is not a literal (a variable computed in PixInsight at run time) are dropped and listed; the icon keeps the process default for them. A PixelMath whose expression is computed is skipped entirely.
   pixinsight-connector 2.5.2 wraps each call in `(function(){ try { ... } catch (e) { ... } })()`; the wrapper is removed before the statements are read.
   Icons are numbered in run order: `s01_BlurXTerminator_Ha`, `s02_PixelMath_HOO`...

   The log holds **every** successful call, including an abandoned first attempt, rejected candidates and diagnostic clones. Keep only what produced the final image:
   - `--from-seq N` ignores calls before connector call N (the `seq` of the first call of the run that was kept; the call log in PROCESSING.md has it);
   - `--exclude-view REGEX` drops calls on views that were thrown away, e.g. `--exclude-view '^(cand_|diag_|.*_s[0-9]$|.*_h[0-9]$)'`;
   - `--exclude-seq N …` drops single calls by their `seq`;
   - without any option, a call undone by `restore_from_clone` is left out: every call on the restored view between the `clone_image` that saved it and the restore (the printed `left out` line lists them).
   Check the list it prints against PROCESSING.md before going on.
2. **`run_pjsr_file`** with `agentic/work/icons.js`. It rebuilds each instance in PixInsight and asks PixInsight to serialize it (`ProcessInstance.toSource("XPSM 1.0", id)`), so names, enumerations and tables are PixInsight's own. It writes the full result to `agentic/work/icons-result.json` itself (an SPCC instance carries its filter and QE curves, too large to come back through the call) and returns one line per icon: `ok` or the error.
3. **`astro_project.py xpsm <WS>`** (or `--pjsr-result FILE` for another file) wraps the instances into `output/<NAME>.xpsm` (`<OBJECT>_<PALETTE>_<YYYY-MM-DD>`, see `astro_project.py names`), one column at `xpos` 2000, 40 px apart, workspace `Workspace01`.

## Limits

- An instance that fails to serialize is reported by `xpsm` (exit 2) and left out; the others are written. If every instance fails, this PixInsight build does not support `toSource("XPSM 1.0")`: tell the user and skip the file.
- Scripts (ImageSolver, WBPP) are not processes and have no icon; their parameters are in PROCESSING.md.
- The icons hold no image references beyond what the process stores (PixelMath expressions name views: they must exist when the icon is used).

Load the file in PixInsight with **Process → Process Icons → Merge Process Icons** (keeps the icons already on the workspace; Load replaces them).
