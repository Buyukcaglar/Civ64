# Modern art batch {batch}: {count} {category} pictures

You are painting part of the **Modern** high-resolution art pack for a faithful port of Civilization (1991,
Windows 3.1 edition). Each picture replaces one original full-screen or panel picture. The game still draws the
original layout, and the new picture is shown over it at a higher resolution, so composition must match.
Consistency with the art already accepted matters more than anything else.

## Your writable area

You may create and change files **only inside this folder** (the current directory). Write each result to the
`out/` path given below, and any scratch work to `work/`. Never modify `inputs/`. Never write anywhere else. Do
not commit anything. The one exception is your image generation tool's own cache (for example
`$CODEX_HOME/generated_images`): the tool may save there as it always does; copy every generated image you use
into `work/`. This is allowed; do not stop to ask about it.

## Style (locked; identical for every batch)

- Read `inputs/style/style-lock.txt` and look at `inputs/style/style-reference.png` before generating anything.
- Use your image generation tool. Give it `inputs/style/style-reference.png`, the anchors below (pictures already
  accepted for this pack; match their finish, palette, lighting and level of detail), and the picture's own
  source image.
- A detailed painterly finish with natural light, the same family as the anchors. No text, letters, numbers,
  logos or signatures unless the source picture itself has them.

Anchors:
{anchors}

## The pictures

| Asset | Source (original) | Output size | Kind | Mask | Notes |
|---|---|---|---|---|---|
{table}

Output paths: `out/<asset id with "/" replaced by "__">.png`.

## Rules for every picture

1. **Same composition.** Every figure, object, building and horizon must be where the source has it: the game
   places other elements (text, sprites, animation frames) on top of it at fixed positions. Keep the same
   proportions and the same empty areas.
2. **Exact size.** The output is exactly the size in the table. Generate at the closest supported aspect, then
   crop or extend only plain background and downscale with a high-quality filter. Never distort the subject.
3. **Frames of one set.** When several assets in this batch are frames of one animation (the notes say so), make
   the first frame, then derive every other frame from it by editing only the parts that move. Everything else
   must stay pixel-identical across the frames.
4. **New art only.** Do not upscale or trace the source pixels into the result. The source guides the content and
   layout only.
5. Do not change, rename or re-save any file you did not create in this batch.

{extra}

## When you are done

Write `work/REPORT.md`. For each picture, list its output path and pixel size, the generation requests you made
(with the input images) and anything you could not complete and why. Then stop.
