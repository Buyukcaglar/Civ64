## The city view in the Modern style

The city view is the game's panorama of one city: a landscape picture (`pic3333/picture`) with the city's houses,
improvements, wonders, road strips and people placed over it at fixed positions. Every piece here is painted for
that one scene, so all of them must look as if they stand in the same landscape under the same sun.

This overrides the sprite template's "top-down grid" wording: the city view is **not** the map. Its pieces are seen
in the original's own isometric (2:1 dimetric) three-quarter view from the front-left, the same angle in every
piece, lit from the upper left with shadows falling to the lower right.

- `pic3333/picture`: the landscape behind the city: open green meadow rising to a far range of hills and mountains
  under a pale sky, darker ground at the bottom edge, with the same horizon height and the same bands as the source.
  It holds no buildings, people or roads (the game places them on top).
- `building/*` (pic3335, pic3336; the city improvements, 80x80 at source): each the same improvement as the source,
  on the source's ground diamond (the green or earth base plate under it) in the same position and footprint, so
  that neighbouring cells tile on the same grid. The building's height, roof line and silhouette follow the source.
  The plain plots (a grass plate, an earth plate, a stretch of rail track) are ground only. The ground plates are
  the same meadow green and earth as `pic3333/picture`.
  The anchor `improvement-icons` shows the same improvements as accepted small front-view pictures: use the same
  materials, colours and architecture for the same improvement (the Granary's straw beehive, the Temple's teal dome,
  the University's brick clock tower, the Aqueduct's ochre arches and waterfall...), only seen from the city view's
  angle. Where the source and the icon disagree, follow the source.
  The pic3336 cells are the same improvements as the same-numbered pic3335 cells in a later era: keep the same
  footprint and ground plate, and modernise only the building as the source does.
- `house/*` (pic3337; the city's dwellings by era and size): row `0_*` huts and tents, `1_*` timber and adobe houses,
  `2_*` half-timbered houses, `3_*` brick houses, `4_*` towers and tenements; each on the same small footprint, same
  angle, transparent around it.
- `road/*` (pic3338): short strips of the street that runs along the bottom of the scene: row `0_*` earth tracks with
  grass, trees, carts and walkers, row `1_*` asphalt with lane marks, cars and buses. The strips are placed end to end
  and must join seamlessly: keep the same road height, edges and colour at both ends of every strip.
- `citizen/*` (pic3339; the people standing in front of the city: specialists, workers, entertainers): full standing
  figures at the source's pose, costume and colours, the same height and lighting across the set, transparent around
  them, no ground.
- `wonder/*` (pic3334; the Wonders of the World as they appear in the city): the same monument as the source in the
  same position and footprint; the Pyramid, the Hanging Gardens, the Colossus's legs, the Great Library, the Great
  Wall, the Lighthouse, the Magellan ship, the Apollo rocket and so on. Match the accepted wonder icons where they
  show the same wonder.
- Everything that is not the subject is fully transparent. No text, letters or numbers (the University's clock face
  and the Courthouse statue are not text). Write no tint masks: the city view has no civilization colour.
