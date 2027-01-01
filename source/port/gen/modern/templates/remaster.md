# Modern art remaster batch {batch}

You work only inside this folder. Do not change any file under `inputs/`. The one exception is your image
generation tool's own cache (for example `$CODEX_HOME/generated_images`), which it may use as it always does;
copy every generated image you use into `work/`. This is allowed; do not stop to ask about it.

## The task

Each asset below was accepted into the Modern art pack at a low resolution. The images it was made from were
generated at full resolution (about 1254 px) and then finished: cropped, cleaned to a true transparent background,
fitted to the frame, and shrunk. **Re-deliver each asset at {mult} times its accepted size by repeating that finishing
on the full-resolution images, not by painting anything new and not by enlarging the accepted image.**

- `inputs/accepted/` holds each accepted image (and its tint mask). It is the target: your output, shrunk back to
  the accepted size, must look the same. The checker does exactly that and rejects visible differences: the same
  framing, position, ring, shadow, colours and alpha.
- `inputs/raw/<batch>/` holds, for each batch that worked on the asset, its full-resolution images (`work-*.png`,
  `out-*.png`), its records (`work-REPORT.md`, generation ledgers, finishing scripts `work-*.py`) and its prompt. Find
  the generation the accepted image came from (the reports and ledgers say which), and reproduce the batch's
  finishing steps at the new size. Where a finishing script exists, rerun its logic with the larger size.
- When an accepted image combines several batches (a replacement followed by a masked edit of one region), combine
  their full-resolution images the same way, with the edit confined to the same region scaled up.
- If no full-resolution image matching the accepted asset can be found, do **not** invent one: deliver nothing for
  that asset and say so in the report.
- Write the outputs to the `out/` paths in the table, at exactly the given size (RGBA when the accepted image has
  alpha), and the tint mask at the same size beside it (`out/<name>.tint.png`), derived from the full-resolution
  material the accepted tint mask came from, so that shrunk it matches the accepted mask.
- Downscale with a high-quality filter (Lanczos or area), and keep edges crisp: the new size is the master the game
  will shrink at runtime.

## Assets ({count})

| Asset | Accepted | Accepted tint | Output size | Accepted from | Raw material |
|---|---|---|---|---|---|
{table}

## Deliverable

`work/REPORT.md`: for each asset, the full-resolution source file used, the steps repeated, and your own check of
the shrunk output against the accepted image (mean absolute difference). Images in `out/` only.
