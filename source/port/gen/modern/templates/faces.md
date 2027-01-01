# Modern face animation batch {batch}: {count} expression frames, by image processing only

You work only inside this folder. Do not change any file under `inputs/`. Write the frames to `out/` and scratch
work to `work/`. Do not commit anything.

## Important: no image generation in this batch

Do **not** use the image generation tool at all. The image service refuses edits of the faces of public figures, and
these portraits show historical leaders, so the frames must be made with ordinary image processing in Python (PIL
and numpy are available: warps, mesh deformation, masks, blurs, painted strokes and shading drawn in code, cloning of
the painting's own skin, lid and lip textures). Look at your results and iterate until they look natural.

## The task

`inputs/painting.png` is the accepted Modern painting of {subject} ({pw}x{ph} pixels, RGBA). The game animates the
face by drawing small rectangles over it: each frame below is one rectangle of the painting with a changed
expression. `inputs/sources/` holds the original game's frame for each (a small pixel-art version of the same
rectangle, drawn over the original low-resolution painting) and `inputs/neutral-*.png` the original's neutral
frames, so you can see exactly what changes from the neutral face in each frame: eyes half closed or closed (a
blink), glancing, brows raised or lowered (pleased, angry), the mouth closed, speaking (open in several shapes),
smiling, grimacing.

For each frame:

1. Crop the painting at the frame's rectangle (in the table, painting pixels).
2. Change only what the original frame changes, in the same direction and about the same amount, on the
   painting's own features: lower the upper lids over the eyes for a blink (lid skin and lashes, the iris covered),
   move brows, open the lips and show a dark mouth interior and teeth where the original does, widen or curve the
   mouth for a smile or grimace. The result must look like the same painted face, in the painting's own finish,
   light and texture: no flat fills, no foreign colours, no smearing, no visible seams.
3. The outermost 3 pixels on every side stay exactly the painting's pixels, and the change blends into them.
4. Where the original frame is pure magenta (255,0,255), the game draws nothing: make those pixels fully
   transparent. Everything else is opaque, except where the painting itself is transparent.
5. Save at exactly the table's size as RGBA PNG.

Check each frame by pasting it back onto the painting at its rectangle and viewing the whole face, and by
shrinking that to the original size: the animation must read like the original's (blinks, talking, moods).

## Frames ({count})

| Frame | Output | Rectangle on the painting (x, y, w, h) | Original frame | What changes (from the original) |
|---|---|---|---|---|
{table}

## Deliverable

`work/REPORT.md`: per frame the changes made and your visual check. Keep your scripts in `work/`.
