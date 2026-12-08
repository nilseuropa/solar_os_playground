// Tetris, for livescript: livescript run tetris.sc (from a display shell,
// with a keyboard). From solarOSmatouch's examples/asm/tetris.sc.
//
// Q or Left: left, D or Right: right, Z or Up: turn, S or Down: one row down,
// Space: drop, Escape: give up, Z: a new game. Ctrl+C ends it.
//
// The game centers its 400x240 canvas and scales down to fit a smaller
// display. It doubles pixels where the display supports it.
#define SCR_W 400
#define SCR_H 240
// a block is 10x10 pixels, 1 pixel apart
#define CELL 11
// the well's top-left corner, and its size in blocks
#define BX 145
#define BY 10
#define BW 10
#define BH 20
// the right panel's left edge
#define PANEL 278

uint8_t board[BH, BW];
// I O T S Z J L, as 4x4 grids (the number is the colour)
uint8_t shapes[7, 4, 4] = {
   0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
   0, 0, 0, 0, 0, 2, 2, 0, 0, 2, 2, 0, 0, 0, 0, 0,
   0, 0, 0, 0, 0, 3, 0, 0, 3, 3, 3, 0, 0, 0, 0, 0,
   0, 0, 0, 0, 0, 4, 4, 0, 4, 4, 0, 0, 0, 0, 0, 0,
   0, 0, 0, 0, 5, 5, 0, 0, 0, 5, 5, 0, 0, 0, 0, 0,
   0, 0, 0, 0, 6, 0, 0, 0, 6, 6, 6, 0, 0, 0, 0, 0,
   0, 0, 0, 0, 0, 0, 7, 0, 7, 7, 7, 0, 0, 0, 0, 0};
// the hue of each piece (FastLED's rainbow): cyan, yellow, purple, green, red, blue, orange
uint8_t hues[7] = {136, 64, 196, 96, 0, 160, 30};
// an 8x8 font, bold and rounded: 0-9, A-Z, then . : / and +; 8 rows a
// character, the leftmost pixel in the highest bit (ChromaQuest/tools/font8.py)
uint8_t font8[320] = {126, 199, 207, 219, 243, 227, 126, 0, 24, 56, 120, 24, 24, 24, 126, 0, 126, 195, 6, 28, 112, 192, 255, 0, 126, 195, 3, 62, 3, 195, 126, 0, 14, 30, 54, 102, 255, 6, 6, 0, 255, 192, 254, 3, 3, 195, 126, 0, 62, 96, 192, 254, 195, 195, 126, 0, 255, 195, 6, 12, 24, 24, 24, 0, 126, 195, 195, 126, 195, 195, 126, 0, 126, 195, 195, 127, 3, 6, 124, 0, 60, 102, 195, 195, 255, 195, 195, 0, 254, 195, 195, 254, 195, 195, 254, 0, 126, 195, 192, 192, 192, 195, 126, 0, 252, 198, 195, 195, 195, 198, 252, 0, 255, 192, 192, 252, 192, 192, 255, 0, 255, 192, 192, 252, 192, 192, 192, 0, 126, 195, 192, 207, 195, 195, 126, 0, 195, 195, 195, 255, 195, 195, 195, 0, 126, 24, 24, 24, 24, 24, 126, 0, 63, 6, 6, 6, 198, 198, 124, 0, 198, 204, 216, 240, 216, 204, 198, 0, 192, 192, 192, 192, 192, 192, 255, 0, 195, 231, 255, 219, 195, 195, 195, 0, 195, 227, 243, 219, 207, 199, 195, 0, 126, 195, 195, 195, 195, 195, 126, 0, 254, 195, 195, 254, 192, 192, 192, 0, 126, 195, 195, 195, 203, 198, 123, 0, 254, 195, 195, 254, 204, 198, 195, 0, 126, 195, 192, 126, 3, 195, 126, 0, 255, 24, 24, 24, 24, 24, 24, 0, 195, 195, 195, 195, 195, 195, 126, 0, 195, 195, 195, 195, 102, 60, 24, 0, 195, 195, 195, 219, 255, 231, 195, 0, 195, 102, 60, 24, 60, 102, 195, 0, 195, 195, 102, 60, 24, 24, 24, 0, 255, 6, 12, 24, 48, 96, 255, 0, 0, 0, 0, 0, 0, 192, 192, 0, 0, 192, 192, 0, 0, 192, 192, 0, 3, 6, 12, 24, 48, 96, 192, 0, 0, 24, 24, 126, 24, 24, 0, 0};
// how each row shades the text's colour, in sixteenths: scaled by rowMul,
// then lifted toward white by rowLift; a dark band, then a bright edge
int rowMul[8] = {16, 16, 16, 7, 16, 15, 12, 9};
int rowLift[8] = {10, 6, 2, 0, 5, 0, 0, 0};

uint8_t cur[16];          // the falling piece
uint8_t saved[16];
uint8_t turned[16];
int curX;
int curY;
int curP;
int nextP;
int score;
int lines;
int level;
bool gameOver;
uint32_t lastDrop;

uint16_t pal[64];         // per piece: light edge, face, dark edge, shine, soft ring
uint16_t sky[SCR_H];      // the background, row by row
uint16_t wellColor;
uint16_t frameLight;
uint16_t frameDark;
uint16_t white;
uint16_t grey;

uint16_t *scene;
uint32_t smallCanvas = 0;
int sceneStride;
int sceneOrigin = 0;
int viewWidth;
int viewHeight;
int viewOrigin;

int openCanvas()
{
   enableGraphicMode();
   if (width >= 2 * SCR_W && height >= 2 * SCR_H)
      setPixelSize(2);
   viewWidth = SCR_W;
   viewHeight = SCR_H;
   scene = display;
   sceneStride = stride;
   if (width < SCR_W || height < SCR_H)
   {
      smallCanvas = alloc(SCR_W * SCR_H * 2);
      if (smallCanvas == 0)
         return 0;
      scene = smallCanvas;
      sceneStride = SCR_W;
      viewWidth = width;
      viewHeight = width * SCR_H / SCR_W;
      if (viewHeight > height)
      {
         viewHeight = height;
         viewWidth = height * SCR_W / SCR_H;
      }
      if (viewWidth < 1) viewWidth = 1;
      if (viewHeight < 1) viewHeight = 1;
   }
   viewOrigin = ((height - viewHeight) / 2) * stride + (width - viewWidth) / 2;
   if (smallCanvas == 0) sceneOrigin = viewOrigin;
   return 1;
}

void present()
{
   if (smallCanvas != 0)
   {
      for (int y = 0; y < viewHeight; y++)
      {
         int src = (y * SCR_H / viewHeight) * SCR_W;
         int dst = viewOrigin + y * stride;
         for (int x = 0; x < viewWidth; x++)
            display[dst + x] = scene[src + x * SCR_W / viewWidth];
      }
   }
   updateDisplay();
   if (smallCanvas == 0) scene = display;
}

void makeColors()
{
   if (monochrome)
   {
      uint16_t black = color565(0, 0, 0);
      uint16_t paper = color565(255, 255, 255);
      uint16_t shade = color565(96, 96, 96);
      for (int p = 1; p <= 7; p++)
      {
         int c = p * 8;
         pal[c] = black;
         pal[c + 1] = shade;
         pal[c + 2] = black;
         pal[c + 3] = paper;
         pal[c + 4] = shade;
      }
      for (int y = 0; y < SCR_H; y++)
         sky[y] = paper;
      wellColor = paper;
      frameLight = black;
      frameDark = paper;
      white = black;
      grey = black;
      return;
   }
   for (int p = 0; p < 7; p++)
   {
      int h = hues[p];
      int c = (p + 1) * 8;
      pal[c] = hsv2(h, 120, 255);
      pal[c + 1] = hsv2(h, 255, 235);
      pal[c + 2] = hsv2(h, 255, 120);
      pal[c + 3] = hsv2(h, 20, 255);
      pal[c + 4] = hsv2(h, 200, 255);
   }
   for (int y = 0; y < SCR_H; y++)
      sky[y] = hsv2(165, 200, 20 + y / 6);
   wellColor = hsv2(165, 160, 12);
   frameLight = hsv2(165, 60, 200);
   frameDark = hsv2(165, 120, 80);
   white = hsv2(0, 0, 255);
   grey = hsv2(165, 40, 150);
}

void fillRect(int x, int y, int w, int h, uint16_t c)
{
   for (int j = 0; j < h; j++)
   {
      int row = sceneOrigin + (y + j) * sceneStride + x;
      for (int i = 0; i < w; i++)
         scene[row + i] = c;
   }
}

// a bevelled block: light top and left, dark bottom and right, a soft
// ring inside the light edges, a shine
void drawBlock(int px, int py, int p)
{
   uint16_t light = pal[p * 8];
   uint16_t face = pal[p * 8 + 1];
   uint16_t dark = pal[p * 8 + 2];
   uint16_t soft = pal[p * 8 + 4];
   for (int j = 0; j < 10; j++)
   {
      int row = sceneOrigin + (py + j) * sceneStride + px;
      for (int i = 0; i < 10; i++)
      {
         uint16_t c = face;
         if ((i == 1 || j == 1) && i < 9 && j < 9)
            c = soft;
         if (i == 0 || j == 0)
            c = light;
         if (i == 9 || j == 9)
            c = dark;
         scene[row + i] = c;
      }
   }
   uint16_t shine = pal[p * 8 + 3];
   int row = sceneOrigin + (py + 2) * sceneStride + px;
   scene[row + 2] = shine;
   scene[row + 3] = shine;
   scene[row + sceneStride + 2] = shine;
}

// where the piece will land: an outline in its colour
void drawGhost(int px, int py, int p)
{
   uint16_t c = pal[p * 8 + 1];
   int origin = sceneOrigin + py * sceneStride + px;
   for (int i = 0; i < 10; i++)
   {
      scene[origin + i] = c;
      scene[origin + 9 * sceneStride + i] = c;
      scene[origin + i * sceneStride] = c;
      scene[origin + i * sceneStride + 9] = c;
   }
}

// a character at (x, y), sc pixels a dot: a dark shadow down and to the
// right, then each row in its shade of c; a run of dots is one rectangle
void drawGlyph(int x, int y, int g, int sc, uint16_t c)
{
   int cr = (c >> 11) & 31;
   int cg = (c >> 5) & 63;
   int cb = c & 31;
   for (int pass = 0; pass < 2; pass++)
   {
      int off = sc;
      if (pass == 1)
         off = 0;
      for (int r = 0; r < 8; r++)
      {
         int bits = font8[g * 8 + r];
         uint16_t rc = 0x0842;     // the shadow: a dark blue
         if (monochrome)
         {
            rc = color565(200, 200, 200);
            if (pass == 1) rc = c;
         }
         else if (pass == 1)
         {
            int rr = (cr * rowMul[r]) >> 4;
            int rg = (cg * rowMul[r]) >> 4;
            int rb = (cb * rowMul[r]) >> 4;
            rr = rr + (((31 - rr) * rowLift[r]) >> 4);
            rg = rg + (((63 - rg) * rowLift[r]) >> 4);
            rb = rb + (((31 - rb) * rowLift[r]) >> 4);
            rc = (rr << 11) | (rg << 5) | rb;
         }
         int b = 0;
         while (b < 8)
         {
            if (((bits >> (7 - b)) & 1) == 1)
            {
               int e = b + 1;
               while (e < 8 && ((bits >> (7 - e)) & 1) == 1)
                  e++;
               fillRect(x + b * sc + off, y + r * sc + off, (e - b) * sc, sc, rc);
               b = e;
            }
            else
               b++;
         }
      }
   }
}

// capitals, digits and spaces
void drawLabel(int x, int y, char *s, int sc, uint16_t c)
{
   int i = 0;
   while (s[i] != 0)
   {
      int ch = s[i];
      if (ch >= 48 && ch <= 57)
         drawGlyph(x, y, ch - 48, sc, c);
      if (ch >= 65 && ch <= 90)
         drawGlyph(x, y, ch - 55, sc, c);
      x = x + 9 * sc;
      i++;
   }
}

int digits[8];
void drawValue(int x, int y, int v, int sc, uint16_t c)
{
   int n = 0;
   digits[0] = 0;
   while (v > 0 || n == 0)
   {
      digits[n] = v % 10;
      v = v / 10;
      n++;
   }
   for (int k = n - 1; k >= 0; k--)
   {
      drawGlyph(x, y, digits[k], sc, c);
      x = x + 9 * sc;
   }
}

bool collide(int dx, int dy)
{
   for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
         if (cur[y * 4 + x] != 0)
         {
            int nx = curX + x + dx;
            int ny = curY + y + dy;
            if (nx < 0 || nx >= BW || ny >= BH)
               return true;
            if (ny >= 0 && board[ny, nx] != 0)
               return true;
         }
   return false;
}

void spawn()
{
   curP = nextP;
   nextP = rand(7);
   for (int i = 0; i < 16; i++)
      cur[i] = shapes[curP * 16 + i];
   curX = 3;
   curY = -1;
   if (collide(0, 0))
      gameOver = true;
}

void newGame()
{
   for (int i = 0; i < BW * BH; i++)
      board[i] = 0;
   score = 0;
   lines = 0;
   level = 1;
   gameOver = false;
   nextP = rand(7);
   spawn();
   lastDrop = millis();
}

// a quarter turn, then a step aside if it doesn't fit (a wall kick)
void rotate()
{
   for (int i = 0; i < 16; i++)
      saved[i] = cur[i];
   for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
         turned[y * 4 + x] = cur[(3 - x) * 4 + y];
   for (int i = 0; i < 16; i++)
      cur[i] = turned[i];
   if (!collide(0, 0))
      return;
   if (!collide(-1, 0))
   {
      curX--;
      return;
   }
   if (!collide(1, 0))
   {
      curX++;
      return;
   }
   if (!collide(2, 0))
   {
      curX = curX + 2;
      return;
   }
   for (int i = 0; i < 16; i++)
      cur[i] = saved[i];
}

void clearLines()
{
   int n = 0;
   for (int y = BH - 1; y >= 0; y--)
   {
      bool full = true;
      for (int x = 0; x < BW; x++)
         if (board[y, x] == 0)
            full = false;
      if (full)
      {
         for (int ty = y; ty > 0; ty--)
            for (int x = 0; x < BW; x++)
               board[ty, x] = board[ty - 1, x];
         for (int x = 0; x < BW; x++)
            board[0, x] = 0;
         n++;
         y++;              // the row that came down is looked at again
      }
   }
   if (n == 1)
      score = score + 100 * level;
   if (n == 2)
      score = score + 300 * level;
   if (n == 3)
      score = score + 500 * level;
   if (n == 4)
      score = score + 800 * level;
   lines = lines + n;
   level = lines / 10 + 1;
}

void lock()
{
   for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
         if (cur[y * 4 + x] != 0 && curY + y >= 0)
            board[curY + y, curX + x] = cur[y * 4 + x];
   clearLines();
   spawn();
}

int dropInterval()
{
   int t = 800 - (level - 1) * 70;
   if (t < 80)
      t = 80;
   return t;
}

void handleKey(int k)
{
   if (k == 27)                             // Escape: the game is given up
   {
      gameOver = true;
      return;
   }
   if (gameOver)
   {
      if (k == 122 || k == 90)              // Z: a new game
         newGame();
      return;
   }
   if (k == 113 || k == 81 || k == 130)     // Q or Left: left
   {
      if (!collide(-1, 0))
         curX--;
   }
   if (k == 100 || k == 68 || k == 131)     // D or Right: right
   {
      if (!collide(1, 0))
         curX++;
   }
   if (k == 122 || k == 90 || k == 128)     // Z or Up: rotate
      rotate();
   if (k == 115 || k == 83 || k == 129)     // S or Down: one row down
   {
      if (!collide(0, 1))
      {
         curY++;
         score = score + 1;
      }
   }
   if (k == 32)                             // Space: drop
   {
      while (!collide(0, 1))
      {
         curY++;
         score = score + 2;
      }
      lock();
      lastDrop = millis();
   }
}

void drawScene()
{
   for (int y = 0; y < SCR_H; y++)
   {
      int row = sceneOrigin + y * sceneStride;
      uint16_t c = sky[y];
      for (int x = 0; x < SCR_W; x++)
         scene[row + x] = c;
   }
   // the well and its frame
   fillRect(BX - 4, BY - 4, BW * CELL + 7, BH * CELL + 7, frameLight);
   fillRect(BX - 2, BY - 2, BW * CELL + 3, BH * CELL + 3, frameDark);
   fillRect(BX - 1, BY - 1, BW * CELL + 1, BH * CELL + 1, wellColor);
   for (int y = 0; y < BH; y++)
      for (int x = 0; x < BW; x++)
      {
         int p = board[y, x];
         if (p != 0)
            drawBlock(BX + x * CELL, BY + y * CELL, p);
         else
            scene[sceneOrigin + (BY + y * CELL + 5) * sceneStride + BX + x * CELL + 5] = frameDark;
      }
   if (!gameOver)
   {
      int g = 0;
      while (!collide(0, g + 1))
         g++;
      for (int y = 0; y < 4; y++)
         for (int x = 0; x < 4; x++)
            if (cur[y * 4 + x] != 0)
            {
               if (curY + y + g >= 0)
                  drawGhost(BX + (curX + x) * CELL, BY + (curY + y + g) * CELL, curP + 1);
            }
      for (int y = 0; y < 4; y++)
         for (int x = 0; x < 4; x++)
            if (cur[y * 4 + x] != 0 && curY + y >= 0)
               drawBlock(BX + (curX + x) * CELL, BY + (curY + y) * CELL, curP + 1);
   }
   // the title, a colour per letter
   for (int i = 0; i < 6; i++)
   {
      int letter = 29;                       // T E T R I S
      if (i == 1)
         letter = 14;
      if (i == 3)
         letter = 27;
      if (i == 4)
         letter = 18;
      if (i == 5)
         letter = 28;
      drawGlyph(20 + i * 18, 24, letter, 2, pal[(i + 1) * 8 + 1]);
   }
   drawLabel(22, 150, "Q LEFT", 1, grey);
   drawLabel(22, 166, "D RIGHT", 1, grey);
   drawLabel(22, 182, "Z TURN", 1, grey);
   drawLabel(22, 198, "S DOWN", 1, grey);
   drawLabel(22, 214, "SPACE DROP", 1, grey);
   // the panel
   drawLabel(PANEL, 14, "SCORE", 1, grey);
   drawValue(PANEL, 28, score, 2, white);
   drawLabel(PANEL, 62, "LINES", 1, grey);
   drawValue(PANEL, 76, lines, 2, white);
   drawLabel(PANEL, 110, "LEVEL", 1, grey);
   drawValue(PANEL, 124, level, 2, white);
   drawLabel(PANEL, 158, "NEXT", 1, grey);
   for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
         if (shapes[nextP * 16 + y * 4 + x] != 0)
            drawBlock(PANEL + x * CELL, 166 + y * CELL, nextP + 1);
   if (gameOver)
   {
      fillRect(BX + 2, BY + 74, BW * CELL - 4, 86, frameLight);
      fillRect(BX + 4, BY + 76, BW * CELL - 8, 82, frameDark);
      drawLabel(BX + 19, BY + 86, "GAME", 2, white);
      drawLabel(BX + 19, BY + 110, "OVER", 2, white);
      drawLabel(BX + 23, BY + 138, "Z AGAIN", 1, white);
   }
}

int main()
{
   if (openCanvas() == 0)
   {
      printfln("tetris: no memory for the canvas");
      return 1;
   }
   makeColors();
   newGame();
   while (true)
   {
      int k = readKey();
      while (k != 0)
      {
         handleKey(k);
         k = readKey();
      }
      if (!gameOver && millis() - lastDrop >= dropInterval())
      {
         lastDrop = millis();
         if (!collide(0, 1))
            curY++;
         else
            lock();
      }
      drawScene();
      present();
   }
}
