# Engine agent
Owns: `src/core/` except `content.cpp`. Also `Makefile`.
Never change a balance number without a sim measurement in results.tsv.
Round 1:
- Web persistence: records must survive reload (IDBFS or localStorage). The
  Makefile web flags are yours; tell the Interface agent what the shell needs.
- A new login must not inherit another login's record (`loadSave` resets).
- Expose what the UI needs so the evaluation text is visible after a pass and
  "personal best beaten" can appear (compare against the pre-run record).
- Fresh sessions must deal different runs; `--seed` stays deterministic.
