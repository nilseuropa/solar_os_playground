// touchpaint.sc: paint with a finger on the touch screen (LiveScript).
// Touch a colour in the palette, the dark grey box to clear the picture,
// or the box marked with an X to quit. Ctrl+C also stops it.
// touched() is 1 while a finger is on the screen; touchX() and touchY() are
// where it is, in touch coordinates (touchWidth() x touchHeight()), scaled
// here to the screen.

#define BOXES 11
#define CLEAR_BOX 9
#define QUIT_BOX 10

uint16_t palette[BOXES];
int band;
int brush;

void box(int x0, int y0, int x1, int y1, uint16_t c)
{
   if (x0 < 0)
      x0 = 0;
   if (y0 < 0)
      y0 = 0;
   if (x1 > width)
      x1 = width;
   if (y1 > height)
      y1 = height;
   for (int y = y0; y < y1; y++)
   {
      for (int x = x0; x < x1; x++)
      {
         display[y * stride + x] = c;
      }
   }
}

// a dot of the brush at (x, y), off the palette
void dot(int x, int y, uint16_t c)
{
   int top = y - brush;
   if (top < band)
      top = band;
   box(x - brush, top, x + brush, y + brush, c);
}

// the palette, a white frame around the colour in use
void drawPalette(int chosen)
{
   for (int i = 0; i < BOXES; i++)
   {
      int left = (i * width + BOXES - 1) / BOXES;
      int right = ((i + 1) * width + BOXES - 1) / BOXES;
      uint16_t frame = color565(40, 40, 40);
      if (i == chosen)
         frame = color565(255, 255, 255);
      box(left, 0, right, band, frame);
      box(left + 2, 2, right - 2, band - 2, palette[i]);
      if (i == QUIT_BOX)
      {
         int x = (left + right) / 2;
         int y = band / 2;
         uint16_t mark = color565(255, 255, 255);
         for (int d = -3; d <= 3; d++)
         {
            box(x + d, y + d, x + d + 1, y + d + 1, mark);
            box(x - d, y + d, x - d + 1, y + d + 1, mark);
         }
      }
   }
}

void clearCanvas()
{
   box(0, band, width, height, color565(0, 0, 0));
}

int main()
{
   enableGraphicMode();
   band = height / 8;
   if (band < 12)
      band = 12;
   brush = width / 400 + 1;   // 2 on a 480-pixel screen: a dot 4 pixels across
   palette[0] = color565(255, 255, 255);
   palette[1] = color565(255, 0, 0);
   palette[2] = color565(255, 128, 0);
   palette[3] = color565(255, 255, 0);
   palette[4] = color565(0, 255, 0);
   palette[5] = color565(0, 255, 255);
   palette[6] = color565(0, 0, 255);
   palette[7] = color565(255, 0, 255);
   palette[8] = color565(0, 0, 0);
   palette[CLEAR_BOX] = color565(64, 64, 64);
   palette[QUIT_BOX] = color565(128, 0, 0);
   int chosen = 0;
   clearCanvas();
   drawPalette(chosen);
   updateDisplay();
   int wasTouched = 0;
   int lastX = 0;
   int lastY = 0;
   while (true)
   {
      int changed = 0;
      int now = touched();
      if (now == 1)
      {
         // touch coordinates to screen pixels
         int x = touchX() * width / touchWidth();
         int y = touchY() * height / touchHeight();
         if (y < band)
         {
            // Only a new touch activates a box.
            if (wasTouched == 0)
            {
               int i = x * BOXES / width;
               if (i >= BOXES)
                  i = BOXES - 1;
               if (i == QUIT_BOX)
                  return 0;
               if (i == CLEAR_BOX)
                  clearCanvas();
               else
               {
                  chosen = i;
                  drawPalette(chosen);
               }
               changed = 1;
            }
         }
         else
         {
            // a line of dots from the last point, so that a quick stroke
            // stays one stroke
            int steps = 1;
            if (wasTouched == 1 && lastY >= band)
            {
               int dx = x - lastX;
               int dy = y - lastY;
               if (dx < 0)
                  dx = -dx;
               if (dy < 0)
                  dy = -dy;
               steps = dx;
               if (dy > steps)
                  steps = dy;
               steps = steps / brush + 1;
            }
            else
            {
               lastX = x;
               lastY = y;
            }
            for (int k = 1; k <= steps; k++)
               dot(lastX + (x - lastX) * k / steps, lastY + (y - lastY) * k / steps, palette[chosen]);
            changed = 1;
         }
         lastX = x;
         lastY = y;
      }
      wasTouched = now;
      if (changed == 1)
         updateDisplay();
      else
         delay(10);
   }
   return 0;
}
