## Cities in the Modern style

- `pic200/city/city` is the city on the map: the original is a square of the civilization's colour with white
  buildings drawn on it; the game writes the city's size number over its centre. **The Modern city is not a
  square.** Paint a compact, dense cluster of small buildings (roofs, walls, a tower or temple) seen from about 35
  degrees above, standing on the terrain, everything around it transparent, with a soft contact shadow.
- In the centre of the cluster, where the size number goes, paint a small flat rounded plaque, light neutral grey (no
  hue): it is the civilization-colour part. Leave the plaque's middle free of detail, since the game's number is
  drawn there. Roof edges may carry a few small pennants in the same light neutral grey.
- Write a tint mask for each asset to `out/<name>.tint.png`: white exactly on the plaque and pennants, black
  elsewhere, grey on their antialiased edges.
- `pic200/city/city_walls` is drawn over the city when it has walls: paint a ring of stone walls with small towers at
  the four corners, running just inside the square's edges, with the inside fully transparent so the city below
  shows. It has no civilization-colour part (its tint mask is all black).
- The cluster fills about 80% of the frame; keep a margin of about 6 output pixels.
- Match the anchors' light, finish and scale: cities stand beside the units and on the terrain shown there.
