# Sudoku

Touch Sudoku built for e-paper, in portrait or landscape. The board and number
pad re-lay out when the display rotates, including mid-game.

How to play:

- Tap a number on the pad to pick it. It lights up on the board and every cell
  holding it turns dark. Tap an empty cell to place it. Tap a cell holding that
  number to clear it. Tap the same pad number again to put it down.
- With no number picked, tapping a cell selects it. UNDO, ERASE and HINT work on
  the selected cell.
- HINT never shows the digit. It points you at a cell and what is wrong or
  missing.
- Swipe in from the left edge, or tap QUIT, to leave. Progress is autosaved, so
  RESUME picks the game up again.

There are 60 base puzzles. Each game scrambles one (relabelled digits, shuffled
rows and columns inside their bands, shuffled bands, optional transpose), so the
supply is effectively endless and every puzzle stays uniquely solvable.

Saves go to `/sudoku` (`save.txt` and `progress.txt`). Nothing is read from or
written to anywhere else, and it never uses the network.

Tested on a Seeed reTerminal Sticky (3.97 inch e-paper, touch) running SolarOS
4.19.1. Requires a graphic display and touch input.
