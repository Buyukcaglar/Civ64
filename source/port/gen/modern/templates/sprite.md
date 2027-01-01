# Modern art batch {batch}: {count} {category} sprites

You are painting part of the **Modern** high-resolution art pack for a faithful port of Civilization (1991,
Windows 3.1 edition). Each asset replaces one original sprite pixel for pixel in position: the game still draws
the original geometry and the new art is sampled over it at a higher resolution. Consistency with the art already
accepted matters more than anything else.

## Your writable area

You may create and change files **only inside this folder** (the current directory). Write each result to the
`out/` path given below, and any scratch work to `work/`. Never modify `inputs/`. Never write anywhere else. Do
not commit anything. The one exception is your image generation tool's own cache (for example
`$CODEX_HOME/generated_images`): the tool may save there as it always does; copy every generated image you use
into `work/`. This is allowed; do not stop to ask about it.

## Style (locked; identical for every batch)

- Read `inputs/style/style-lock.txt` and look at `inputs/style/style-reference.png` before generating anything.
- Use your image generation tool. Give it `inputs/style/style-reference.png`, the anchors below (art already
  accepted for this pack; match their finish, palette, lighting, outline and level of detail exactly), and the
  asset's own source image.
- Detailed painterly miniature finish, natural colours, soft upper-left light with shadows falling to the lower
  right, objects seen from about 35 degrees above on a top-down grid. No text, letters, numbers, borders, frames,
  watermarks or signatures (unless the source sprite itself has one).

Anchors:
{anchors}

## The assets

| Asset | Source (original sprite, scaled down) | Output size | Kind | Civ-colour areas | Notes |
|---|---|---|---|---|---|
{table}

Output paths: `out/<asset id with "/" replaced by "__">.png`, for example the asset `a/b` goes to `out/a__b.png`.

## Rules for every asset

1. **Same subject, same placement.** Paint what the source shows (the same unit, building, icon or feature), at
   the same position, size and pose inside the frame. The subject must stay inside the source's silhouette,
   allowing only a few pixels of soft edge: the game composites it over neighbouring art.
2. **Exact size.** The output is exactly the size in the table. Generate larger if needed, then downscale with a
   high-quality filter. Never stretch non-uniformly.
3. **Transparency.** For RGBA assets, everything outside the subject is fully transparent (alpha 0). Edges are
   cleanly antialiased (1-2 output pixels). There is no haze, glow, matte fringe or background colour. Remove the
   generator's background by its real alpha or by a careful cut-out, never by a colour key that leaves fringes.
4. **Civ-colour areas.** Where a key mask is given, its white pixels mark the parts the game recolours for each
   civilization (shield, flag, clothing band). Keep those parts in the same places, and paint them as a light,
   evenly lit neutral grey material (no hue), so that they can be tinted later.
5. **Readable at game size.** Each sprite must still read clearly when shown at the source size (for example
   32x32). Prefer bold, simple shapes, and good contrast against grass and water.
6. **New art only.** Do not upscale or trace the source pixels into the result. The source is a guide for subject
   and placement only.
7. Do not change, rename or re-save any file you did not create in this batch.

{extra}

## When you are done

Write `work/REPORT.md`. For each asset, list its output path and pixel size, the generation requests you made
(with the input images) and any asset you could not complete and why. Then stop.
