# Sudoku

Sudoku built for e-paper, played by touch or keyboard, in portrait or landscape. The board and number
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

Keyboard: arrow keys move the selected cell, 1 to 9 put that digit in it (press
the same digit again to clear it), 0 or Backspace or Delete clear it, H is a
hint, U undoes, N goes back to the menu and Q quits. On the menu, 1, 2 and 3
start easy, medium or hard, R resumes and Q quits. Touch and keys can be mixed.

Display and input: the layout is designed at 400x240 (landscape) or 240x400
(portrait) and is scaled to fit the canvas the device reports on both axes, then
centred. Taps use the same scale and offset as the drawing. It needs a touch
screen or a keyboard: at startup it checks for a ready touch or keyboard source,
and if there is neither it says so on screen and exits.

Tested on a Seeed reTerminal Sticky (3.97 inch e-paper, touch) running SolarOS
4.19.1, by touch. The key codes (letters, Backspace, arrows) are the ones I
verified on the Sticky in another app, but Sudoku's own keyboard play, other
canvas sizes and the no-input message were only checked against a mock, not on
other hardware.
