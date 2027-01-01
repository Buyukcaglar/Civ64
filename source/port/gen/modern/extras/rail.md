## Railroads in the Modern style

Each asset is one railroad segment of a map square. The game draws the segments for every neighbouring square that also
has a railroad, all over the same square, so **the geometry is fixed** and must be exact:

- direction 1 is north, then clockwise: 2 north-east, 3 east, 4 south-east, 5 south, 6 south-west, 7 west, 8
  north-west. Each segment runs in a straight line from the exact centre of the frame to the exact middle of the
  frame's edge in that direction (north, east, south, west) or to the exact corner (the diagonals), reaching the very
  edge pixel so that it joins the neighbouring square's segment.
- The Modern railroad is straight.
- A single track of two dark steel rails on wooden sleepers over a grey ballast bed, about 16 output pixels wide, the same
  width, colour and texture in all eight segments, ending at the centre in a round ballast hub, so that any
  combination of segments looks like one junction.
- Everything else is transparent. No shadows outside the road. No tint mask.
- Match the anchors' light, finish and scale.
