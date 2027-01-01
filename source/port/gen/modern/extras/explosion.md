## The nuclear explosion in the Modern style

`pic144/nuclear/00..27` are the 28 frames of one animation, played in order over the map where a nuclear unit
strikes, centred on the struck square (the source is 88x88: about three map squares). Paint them as one sequence,
not as 28 separate pictures:

- `00`: the flash: a blinding white-hot disc filling the frame, with a soft bright rim (the edge stays where the
  source's edge is).
- `01`, `02`: the flash collapsing to a small white core, then to a spark.
- `03..06`: the fireball growing from the centre: white-yellow core, orange body, a pale dusty outer collar; each
  frame the size of the source's disc.
- `07..14`: the fireball cooling into a dark, churning cloud of smoke and debris with glowing orange embers inside,
  shrinking and thinning frame by frame exactly as the source does; ragged soft edges.
- `15..27`: the shock waves: thin bright rings (hot yellow-orange, white at the leading edge) expanding outward at
  the source's radii, the inner ring and the outer broken ring growing frame by frame; the cloud's last remnant at the
  centre in 15..17; the outer ring breaking into scattered fragments as in the source.

Make the cloud once and derive its frames from it (scale, thin, fade), and draw the rings from one ring style, so
that the sequence plays smoothly with no jumps of colour, lighting or texture. Everything outside the flash, cloud
and rings is fully transparent; the cloud and the rings may be partly transparent (glow, smoke) since the map shows
through them. The anchor `effect` sheet is the accepted combat smoke: the cloud's smoke is the same material.
Write no tint masks.
