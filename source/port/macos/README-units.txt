civ64 - changing unit stats with units.ini
==========================================

civ64 can read an optional text file, units.ini. On the Mac, put it in the same folder
as Civ64.app (for example Applications), or in civ64's own folder,
~/Library/Application Support/civ64 (in the Finder: Go > Go to Folder..., paste that
path). civ64 reads the first one it finds, in that order. It changes the attack,
defense, moves and cost of any unit. There is no need to edit the program: the unit
table is compiled into it, and units.ini keeps working across versions.

Without units.ini, civ64 plays with the original rules.


The file
--------

    ; civ64 unit rules, optional; delete this file to restore the original rules
    ; Format: Unit = attack, defense, moves, cost
    ; Units not listed keep their original values.
    ; Cost is in shields, the same figure as in the Civilopedia.

    [Rules]
    Name = Humungus Balance

    [Units]
    ; Original: 4, 1, 2, 40
    Chariot = 3, 1, 2, 30
    ; Original: 3, 1, 1, 20
    Legion  = 3, 2, 1, 30

- Each unit line is:  Unit = attack, defense, moves, cost
- Only the units you list change. Units missing from the file keep their original
  values, so a two-line mod stays two lines.
- Unit names are the ones the Civilopedia shows. Upper and lower case, spaces and
  dots don't matter: "chariot", "Mech. Inf." and "mech inf" all work.
- Lines starting with ; or # are comments.
- Name is a label for your rule set. It appears in the message civ64 shows when the
  file has problems.
- Edit the file with TextEdit in plain text (Format > Make Plain Text) and save it as
  UTF-8, or with any other text editor (not as UTF-16).


Allowed values
--------------

    attack   0 .. 99
    defense  0 .. 99
    moves    1 .. 20
    cost     10 .. 300 shields

The game counts costs in tens of shields, so costs are multiples of 10. A cost like 35
is used as 40, with a warning.


When the changes apply
----------------------

- civ64 reads units.ini when it starts. After editing the file, restart civ64.
- The changes apply to new games: Start a New Game, Play on EARTH and Customize World.
- Saves record their rules. The game's own save format stores the whole unit table,
  so a saved game always loads with the stats it was played with:
    * a game started with units.ini keeps those stats when loaded later, even after
      units.ini is changed or deleted, and on another computer without the file;
    * an older save (for example LAUNCH.SAV and VICTORY.SAV) loads with the
      original stats, whatever units.ini says.
  So to try new values, start a new game.
- The changed values are the game's own table, so they are used everywhere: combat,
  the AI, production costs and buying, and the Civilopedia.


Mistakes
--------

A mistake never crashes the game. If units.ini has a problem, civ64 shows one message
at start-up listing each problem with its line number, for example

    Line 4: "Warrior" is not a unit of the game; the line is ignored.
    Line 6: Armor: attack 100 is outside 0..99; the line is ignored.

The faulty lines are ignored, the correct ones are used. A file without problems
gives no message.

To go back to the original rules, delete units.ini (or rename it) and restart civ64.


Original values (Windows edition)
---------------------------------

    Unit         Attack  Defense  Moves  Cost
    Settlers        0       1       1     40
    Militia         1       1       1     10
    Phalanx         1       2       1     20
    Legion          3       1       1     20
    Musketeers      2       3       1     30
    Riflemen        3       5       1     30
    Cavalry         2       1       2     20
    Knights         4       2       2     40
    Catapult        6       1       1     40
    Cannon          8       1       1     40
    Chariot         4       1       2     40
    Armor          10       5       3     80
    Mech. Inf.      6       6       3     50
    Artillery      12       2       2     60
    Fighter         4       2      10     60
    Bomber         12       1       8    120
    Trireme         1       0       3     40
    Sail            1       1       3     40
    Frigate         2       2       3     40
    Ironclad        4       4       4     60
    Cruiser         6       6       6     80
    Battleship     18      12       4    160
    Submarine       8       2       3     50
    Carrier         1      12       5    160
    Transport       0       3       4     50
    Nuclear        99       0      16    160
    Diplomat        0       0       2     30
    Caravan         0       1       1     50

A unit's other properties (land, sea or air; what makes it available or obsolete;
how many units a ship carries; how the AI uses it) are not changed by units.ini.
