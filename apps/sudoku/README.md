# Sudoku

Sudoku built for e-paper, playable by touch or keyboard. The board and number
pad fit the display in portrait and landscape, including when it rotates mid-game.

Launch with `playground run sudoku`. The app needs a graphics display and a
touchscreen or keyboard.

## Touch controls

- Tap a number on the pad to pick it. It lights up on the board and every cell
  holding it turns dark. Tap an empty cell to place it. Tap a cell holding that
  number to clear it. Tap the same pad number again to put it down.
- With no number picked, tap a cell to select it for ERASE. UNDO reverses the
  last move. HINT highlights a box, then a cell, without revealing the digit.
- Swipe in from the left edge, or tap QUIT, to leave.

## Keyboard controls

- On the menu, press 1, 2 or 3 for easy, medium or hard. Press R to resume.
- Use the arrow keys to select a cell. Press 1–9 to enter a digit, or repeat it
  to clear the cell. 0, Backspace and Delete also clear the cell.
- H gives a hint, U undoes the last move, N returns to the menu and Q quits.

## Puzzles and saves

There are 60 base puzzles. Each game scrambles one (relabelled digits, shuffled
rows and columns inside their bands, shuffled bands, optional transpose), so the
supply is effectively endless and every puzzle stays uniquely solvable.

Choose RESUME to pick up where you left off. Sudoku alternates between
`/sudoku/save.txt` and `/sudoku/save-alt.txt` so it can recover the previous
save if a write is interrupted. `/sudoku/progress.txt` records the last puzzle
in each difficulty and how many games you've started. Sudoku works offline.

Touch play was tested on a Seeed reTerminal Sticky running SolarOS 4.19.1.
