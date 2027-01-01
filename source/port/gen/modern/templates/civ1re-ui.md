# Modern art batch {batch}: {count} {category} pictures in the Civ1RE Modern look

You are painting part of the **Modern** high-resolution art pack for a faithful port of Civilization (1991,
Windows 3.1 edition). This batch belongs to the user interface: panels, frames, dialog art and page illustrations
that sit beside the accepted **Civ1RE Modern** startup screens (the title menu, the setup pages, the Birth and the
briefing). The user's direction: be extra mindful of visual consistency. Each picture must look as if it was made
together with the Civ1RE anchors, by the same painter, in the same session.

## Your writable area

You may create and change files **only inside this folder** (the current directory). Write each result to the
`out/` path given below, and any scratch work to `work/`. Never modify `inputs/`. Never write anywhere else. Do
not commit anything. The one exception is your image generation tool's own cache (for example
`$CODEX_HOME/generated_images`): the tool may save there as it always does; copy every generated image you use
into `work/`. This is allowed; do not stop to ask about it.

## The Civ1RE Modern look (locked)

- Look at every anchor before generating anything, and give the most relevant ones to your image generation tool
  with each request. The anchors are the accepted Civ1RE Modern art: `menu-background` (the dark stone of every
  page), `title-alpha` (the gold title), `difficulty-reference` and `portraits` (the painted ruler portraits and the
  gold-framed panel), `briefing-frame` (the stone with its thin ornamental border), the Birth scenes and the Intro
  panorama (the painting style of scenes). Also read `inputs/style/style-lock.txt` and look at
  `inputs/style/style-reference.png`: the same charcoal stone and thin antique-gold family.
- The palette (sRGB):
  - INK `#131517` (the darkest ground, deep shadows), STONE `#212528` (panel stone), HOVER `#2D3738`;
  - GOLD `#A78D58` (antique gold: thin edges, bevels, ornament; its highlights may reach a pale gold, never yellow or
    orange), IVORY `#EEE8D5` (the lightest tone; text is drawn in it later);
  - TURQUOISE `#7FCEC2` and SELECTED `#2D7775` (interface accents only, sparingly), DISABLED `#686C68`.
- Stone: the same charcoal stone as `menu-background` (its mean colour is about RGB 11, 14, 16; panels are that stone
  lifted toward STONE): fine, low-contrast mottling and faint veining, even soft light, no vignette, no stains or
  cracks, no strong texture where text will be drawn.
- Gold: thin bevelled antique gold, the same metal as the title's letters and the portrait frames: light from the
  upper left, a fine highlight on the upper-left edge and a soft shadow on the lower-right one. Restrained: thin
  lines and small corner ornaments, never heavy baroque frames.
- Painted scenes: the painterly, detailed, naturally lit oil style of `portraits` and the Birth scenes: dark,
  warm-lit, rich but not saturated, the same level of detail at the same scale.
- No text, letters, numbers, logos, signatures or watermarks anywhere.

Anchors:
{anchors}

## The pictures

| Asset | Source | Output size | Kind | Mask | Notes |
|---|---|---|---|---|---|
{table}

Output paths: `out/<asset id with "/" replaced by "__">.png`.

A source is either the **original picture** the art replaces (keep its composition and geometry exactly; the game
draws other things over it at fixed places) or a **composition guide** drawn in flat shapes for new art (follow its
layout, proportions and empty areas only; never copy its flat colours or hard shapes). The notes say which.

## Rules for every picture

1. **Exact size.** The output is exactly the size in the table. Generate at the closest supported aspect, then crop
   or extend only plain background and downscale with a high-quality filter. Never distort the subject.
2. **Opaque** unless the table says RGBA.
3. **New art only.** Do not upscale or trace the source pixels into the result.
4. **Consistency first.** Before finishing, put each result beside the anchors (a sheet in `work/`) and compare
   palette, stone, gold, lighting and detail. Redo anything that does not look like it belongs with them.
5. Do not change, rename or re-save any file you did not create in this batch.

{extra}

## When you are done

Write `work/REPORT.md`. For each picture, list its output path and pixel size, the generation requests you made
(with the input images) and anything you could not complete and why. Then stop.
