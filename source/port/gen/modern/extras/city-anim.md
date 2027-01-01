## City-view animations in the Modern style

Each picture number here is one looping animation that walks across the city view in front of the buildings:
`pic3340` a celebration procession (garlands, banners), `pic3341` a festive parade with flags and a drum,
`pic3342` and `pic3343` protesters and rioters (placards, pitchforks), `pic3344` modern infantry, `pic3345`
musketeers in blue coats, `pic3346` ancient spearmen, `pic3347` a covered wagon drawn by horses. The frames
`frame/0..9` (or `0..3`) are one walk cycle, played in order and looping back to the first, while the game moves
the sprite across the screen.

- Paint the group of figures **once**, on frame 0, following the source's figures, costumes, colours, props and
  placement exactly. Then make every other frame from that painting by changing only what moves in the source
  (legs, arms, swinging props, the wagon's wheels and the horses' legs): faces, costumes, colours, light, scale and
  the figures' positions in the frame stay identical from frame to frame, so the cycle plays without flicker.
- Each frame follows its own source frame's pose, so that the cycle has the source's rhythm.
- Seen from the side at the city view's eye level, walking left to right as in the source, lit from the upper left,
  in the same finish as the city view's people (`pic3339` citizens, when an anchor shows them).
- Everything around the figures is fully transparent; no ground and no cast shadow beyond the source's. No text on
  placards or banners (paint them with simple shapes or emblems). Write no tint masks.
