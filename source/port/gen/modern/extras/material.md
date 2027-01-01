## Panel materials in the Modern style

These are textures, not pictures: the game fills its panels with flat palette colours, and the Modern pack shows
each such fill as a texture tiled across the whole area (and tinted so its mean equals the original colour).

- `material/panel_fill` (the source's light gold, RGB 255, 229, 129): the panels' ground, the city screen's boxes,
  dialog bodies. A warm, fine parchment: subtle fibres and faint mottling, no stains, folds, edges or darker
  corners.
- `material/panel_border` (the source's deep red, RGB 119, 12, 12): the panels' borders and the city screen's food
  and production boxes. A deep red lacquer or fine leather grain, low contrast.
- Each must tile seamlessly in both directions (check 3 x 3 copies: no seam, no repeated landmark), with even
  lighting, no vignette and no edge shading. Keep the mean colour of the source and low contrast: text and icons are
  drawn on top. Opaque. No text.
