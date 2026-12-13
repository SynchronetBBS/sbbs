

@X1F@CENTER@Sysop: Making Maps
@X1E@FILL:\xC4@
@X13
As a sysop, you can draw a map in the game.  Start a new game and, before
building anything (or after a term has ended), move the cursor and use these
keys.  Each sets the cell under the cursor and moves the cursor right:

  @X1F,@X13  water        @X1F/@X13  land        @X1F\@X13  rocks        @X1FN S E W@X13  coast facing

  @X1FCtrl-W@X13  insert a water cell at the cursor, shifting the row right
  @X1FCtrl-X@X13  clear the map to water
  @X1FCtrl-D@X13  save the map to map.json in the game's directory
  @X1FCtrl-O@X13  load map.json

Keep the outer rows and columns water (ships enter and leave there) and keep
the top-left corner water (fish must be able to reach it).  Mind the right
edge: the cursor can move past the last column, and an edit there adds one.

To offer a saved map to players, rename map.json and add a [map:] section
for it to settings.ini (see settings.example.ini).
