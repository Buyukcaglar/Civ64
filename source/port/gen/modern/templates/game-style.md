# Modern art batch {batch}: {count} {category} pictures in the accepted game style

You are painting part of the **Modern** high-resolution art pack for a faithful port of Civilization (1991,
Windows 3.1 edition). The user has accepted ONE picture as the game's style: `inputs/style/style-reference.png` (the
in-game screen with the gold-iconed menu bar, the stone sidebar, the Status panel, the laurel, the smoky fog and the
Roman settler). Their words: "conforms to provided sample with precision and consistency across the game". Every
picture you make must look as if it was cut out of that sample: the same painter, the same stone, the same gold, the
same light.

## Your writable area

You may create and change files **only inside this folder** (the current directory). Write each result to the
`out/` path given below, and any scratch work to `work/`. Never modify `inputs/`. Never write anywhere else. Do
not commit anything. The one exception is your image generation tool's own cache (for example
`$CODEX_HOME/generated_images`): the tool may save there as it always does; copy every generated image you use
into `work/`. This is allowed; do not stop to ask about it.

## The style (locked)

- Read `inputs/style/style-lock.txt`. Look at `inputs/style/style-reference.png` and at every anchor before
  generating anything. The anchors are crops of the sample (`anchor-*-menu-icons`, `-sidebar`, `-status`,
  `-minimap-frame`, `-water-bar`, `-unit-panel`, `-laurel`, `-fog`, `-island`, `-unit-figure`) and art already
  accepted for this pack. Give the style reference and the most relevant crops to your image generation tool with
  every request.
- Match the sample's palette, materials, line weights, ornament density, lighting (soft, from the upper left) and
  level of detail exactly. When the sample shows the very element you are making (an icon, the minimap frame, the
  water bar, the laurel, the fog), reproduce the sample's look of it as closely as you can, cleaned up and at the
  requested size; do not reinterpret it.
- No text, letters, numbers, logos, signatures or watermarks anywhere.

Anchors:
{anchors}

## The pictures

| Asset | Source | Output size | Kind | Mask | Notes |
|---|---|---|---|---|---|
{table}

Output paths: `out/<asset id with "/" replaced by "__">.png`.

A source is either the **original picture** the art replaces (keep its subject, composition and placement; the game
draws other things over it at fixed places) or a **composition guide** in flat shapes for new art (follow its layout,
proportions and empty areas only; never copy its flat colours or hard shapes). The notes say which.

## Rules for every picture

1. **Exact size.** The output is exactly the size in the table. Generate larger, then crop or extend only plain
   background and downscale with a high-quality filter. Never distort the subject.
2. **Transparency.** RGBA assets are fully transparent (alpha 0) outside the subject, with clean antialiased edges
   (1-2 pixels) and no haze, glow, matte fringe or background colour; remove the generator's background by a careful
   cut-out, never by a colour key that leaves fringes. Opaque assets have no transparent pixel.
3. **Textures** (the notes say "seamless") tile without a seam in the directions given: check 3 x 3 (or 3 x 1)
   copies in `work/`; no repeated landmark, no edge shading, even light.
4. **Readable at game size.** Icons must read at 24 x 24 pixels: bold simple silhouettes, the sample's engraving.
5. **One family.** Put all results of this batch beside the sample crops on one sheet in `work/sheet.png` and
   compare palette, gold, stone, light and detail. Redo anything that does not belong.
6. **New art only.** Do not upscale or trace source pixels.
7. Do not change, rename or re-save any file you did not create in this batch.

{extra}

## When you are done

Write `work/REPORT.md`. For each picture, list its output path and pixel size, the generation requests you made
(with the input images) and anything you could not complete and why. Then stop.
