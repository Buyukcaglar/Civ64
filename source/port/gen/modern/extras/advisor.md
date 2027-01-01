## Courts and attendants in the Modern style

Each picture number is one court style of the diplomacy screen, chosen by the civilization's government and era:
`pic400` a steppe khan's court, `pic401` an Egyptian court at sunset among the pyramids, `pic402` a classical
Greek and Roman court above a sea, `pic403` a Soviet-style hall, `pic404` a tropical dictator's terrace, `pic405`
an Elizabethan wood-panelled hall, `pic406` an American federal room. The batch is one court. Everything is seen
straight from the front at eye level (this overrides the sprite template's top-down wording).

- `court`: the room or landscape behind the leader, an opaque picture with the same composition as the source:
  the same horizon or wall layout, windows, columns and the same decorated base panel along the bottom. The
  leader's portrait stands in the centre and the attendants at both sides, so keep the source's empty centre and
  floor. No people in it.
- `attendant/0..3`: the four courtiers who stand in the court (advisers, guards, consorts), full-length figures
  with the source's costume, pose, props and colours, the same light and finish as the court, everything outside
  the figure transparent. They stand on the court's floor at the source's height.
- `attendant_pose/K_F`: the head of attendant `K` in mood `F` (0 calm, 1 displeased, 2 pleased), drawn by the game
  over the attendant's figure as an opaque rectangle while the leader speaks. Make each one from the finished
  attendant `K`: copy the figure, change only the face (brow, eyes, mouth) to the source pose's expression, and cut
  the rectangle given in the notes. Its outermost 3 pixels on every side are identical to the attendant's pixels at
  that place, and pixels of the rectangle outside the figure are transparent as the attendant is there. Mood 0 is
  the attendant's own face, unchanged. Wherever the source pose is pure magenta (255,0,255) the game draws
  nothing there: make exactly those pixels fully transparent.
- The accepted leader portraits (anchor) are the leaders who stand in these courts: same finish and light.
- No text, letters or numbers (the court decorations are ornaments, not writing). Write no tint masks.
