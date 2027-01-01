## Units in the Modern style

- The original units are square "counters": a figure on a square of the civilization's colour. **Modern units are not
  counters.** Paint the figure (or vehicle, ship, aircraft) alone, standing on the map, with everything around it
  transparent, like the Roman Settlers in `inputs/style/style-reference.png`: a small, finely painted figure seen from
  about 35 degrees above, with a soft contact shadow on the ground (the shadow is part of the art, semi-transparent
  dark, at most about 45% opacity) and a thin elliptical ring on the ground around its feet.
- The ring and one small banner, sash, pennant or shield on the figure are the **civilization colour** parts: paint
  them as light neutral grey (no hue), evenly lit. Also write a tint mask for each asset to `out/<name>.tint.png`, the
  same size, black everywhere except white exactly where those civilization-colour parts are (grey for their
  antialiased edges). The given key masks show where the original's colour square was; you do not need to follow
  them, since the ring replaces the square.
- Keep every other part in the subject's natural, historically plausible colours, but avoid large areas of saturated
  pure blue, red, yellow, green or purple, so that only the tinted parts read as the civilization's colour.
- The figure fills about 70-80% of the frame height, centred, its feet (or hull, or the aircraft's shadow) a little
  below the centre. Keep a margin of about 6 output pixels inside the frame for the ring and the shadow.
- Each unit is the same subject as the original: the same kind of soldier, weapon, mount, vehicle or vessel, in the
  same era. Make each unit of this batch clearly distinguishable from the others, and from the units already accepted,
  at 30x30 pixels.
- Ships sit on the water surface (no ground; the ring lies on the water). Aircraft are seen flying, with their
  shadow on the ground below them.
- The first anchor, when it is a sheet of accepted units, is the series these units join: match its figure scale,
  ring thickness and ring size, lighting direction, shadow strength, line work and level of detail exactly.
- The other anchors are the accepted terrain: the units will stand on it, so match its light, finish and scale.
- When an anchor is the game's own Civilopedia picture of a unit (`anchor-NN-pic12NN.png`, unit N is picture
  1200 + N), it is authoritative for that unit's construction, equipment and proportions; the map source stays
  authoritative for its silhouette and placement in the square. Copy only the subject, not the picture's sky or frame.
