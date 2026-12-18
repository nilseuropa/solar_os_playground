// A chrome ball bouncing over a checkerboard, ray traced by a shader: the
// compiler turns the function `scene` into the ESP32-S3's PIE vector
// instructions, 8 pixels at a time (asmparser2's docs/shaders.md).
// The 400x240 scene is centered and scaled to fit smaller displays.
// Run with livescript run ballshader.sc. Ctrl+C stops it.
#define W 400
#define H 240
#define HORIZON 100          // the row of the horizon
#define FLOOR 196            // the row where the ball touches the floor

#define ZENITH 0x0A1440      // the sky straight up
#define GLOW 0xFFB070        // the sky at the horizon, and the haze over the floor
#define TILE_A 0xF0EBDC
#define TILE_B 0xB01E32

s_int rootTab[4096];         // 16384 * sqrt(i / 4096)
s_int divTab[1024];          // 512 * 1024 / i, at most 32767
uint16_t pixels[W];          // one shader row before scaling
uint16_t sourceX[W];

int bx;                      // the ball's centre on the screen
int by;
int lift;                    // how high the ball is above the floor, in pixels
int scroll;                  // how far the floor has gone by: 256 is one tile

// the colour between c0 and c1: k from 0 (c0) to 256 (c1)
int mix(int c0, int c1, int k)
{
   int r = (c0 >> 16) + ((((c1 >> 16) - (c0 >> 16)) * k) >> 8);
   int g = ((c0 >> 8) & 255) + (((((c1 >> 8) & 255) - ((c0 >> 8) & 255)) * k) >> 8);
   int b = (c0 & 255) + ((((c1 & 255) - (c0 & 255)) * k) >> 8);
   return (r << 16) | (g << 8) | b;
}

shader uint16_t scene(vint16 x, int y)
{
   // ---- once per row: the sky above the horizon, the floor below
   int tileA;                // the two colours of this row
   int tileB;
   int across = 0;           // floor: tiles per pixel, 16384 is one
   int odd = 0;              // floor: 256 on every other row of tiles
   int dim = 0;              // floor: how dark the ball's shadow is
   if (y < HORIZON)
   {
      tileA = mix(GLOW, ZENITH, (HORIZON - y) * 256 / HORIZON);
      tileB = tileA;
   }
   else
   {
      int down = y - HORIZON + 1;
      int haze = down * 6;                    // far away, the tiles fade into the glow
      if (haze > 256)
      {
         haze = 256;
      }
      tileA = mix(GLOW, TILE_A, haze);
      tileB = mix(GLOW, TILE_B, haze);
      across = 24576 / down;
      odd = (98304 / down + scroll) & 256;
      dim = 150 - lift;
   }
   int sy = y - FLOOR;
   int shadowRow = 256 - sy * sy * 256 / 576; // the shadow: an ellipse, 64 by 24 pixels

   // the ball's row: a sphere 64 pixels in radius, seen straight on
   int dy = by - y;
   int room = 4096 - dy * dy;                 // what this row leaves for dx * dx
   if (room < -4096)
   {
      room = -4096;
   }
   if (dy > 64)
   {
      dy = 64;
   }
   if (dy < -64)
   {
      dy = -64;
   }
   int ny = dy * 256;                         // the normal's y: 16384 is 1
   int shine = ny * 6652 >> 14;               // its part of the highlight

   // ---- 8 pixels at a time: the tiles, and the shadow on them
   vint16 fx = (x - 200) * across >> 6;       // across the floor: 256 is one tile
   vrgb back = sel((fx & 256) == odd, rgb(tileA), rgb(tileB));
   vint16 dx = clamp(x - bx, -127, 127);      // from the ball's centre
   vint16 dx2 = dx * dx;
   vint16 shadow = shadowRow - (dx2 >> 4);    // above 0 inside the shadow
   back = back * (256 - (clamp(shadow + shadow, 0, 256) * dim >> 8)) >> 8;
   if (room <= 0)
   {
      return rgb565swap(back);                // this row misses the ball: a much shorter loop
   }

   // the ball's normal (nx, ny, nz) and the ray from the eye, reflected
   vint16 inside = room - dx2;                // above 0 inside the ball
   vint16 nz = lut(rootTab, clamp(inside, 0, 4095));   // a square root: from the table
   vint16 nx = dx * 256;
   vint16 rx = nz * nx >> 13;
   vint16 ry = nz * ny >> 13;
   vint16 rz = (nz * nz >> 13) - 16384;

   // going down, the ray reaches the floor: which tile, how far
   vint16 far = lut(divTab, clamp((0 - ry) >> 4, 0, 1023));   // a division: from the table
   vint16 tx = (bx - 200) * 4 + ((rx * far >> 15) * (64 + lift) >> 6);
   vint16 tz = 1024 + scroll - ((rz * far >> 15) * (64 + lift) >> 6);
   vrgb seen = sel((tx & 256) == (tz & 256), rgb(TILE_A), rgb(TILE_B));
   seen = lerp(rgb(GLOW), seen, clamp(288 - (far >> 4), 0, 256));   // the haze
   // going up, the sky
   vrgb sky = lerp(rgb(GLOW), rgb(ZENITH), ry >> 6);
   vrgb ball = sel(ry < 0, seen, sky);

   // darker toward the edge, and the light's reflection: (n.h) to the power 64
   ball = ball * (112 + (nz * 144 >> 14)) >> 8;
   vint16 s = vmax((nx * (-4752) >> 14) + shine + (nz * 14205 >> 14), 0);
   s = s * s >> 14;
   s = s * s >> 14;
   s = s * s >> 14;
   s = s * s >> 14;
   s = s * s >> 14;
   s = s * s >> 14;
   ball = ball + (s >> 6);

   // the ball over the background, its edge one pixel wide
   return rgb565swap(lerp(back, ball, clamp(inside + inside, 0, 256)));
}

void tables()
{
   int r = 0;
   for (int i = 0; i < 4096; i++)
   {
      while ((r + 1) * (r + 1) <= i * 65536)
      {
         r++;
      }
      rootTab[i] = r;
   }
   divTab[0] = 32767;
   for (int i = 1; i < 1024; i++)
   {
      int v = 524288 / i;
      if (v > 32767)
      {
         v = 32767;
      }
      divTab[i] = v;
   }
}

// where the ball is at frame t
void place(int t)
{
   int p = t % 32;                            // a bounce every 32 frames
   lift = p * (32 - p) * 56 / 256;
   int q = t % 64;                            // across the screen and back every 64
   if (q > 32)
   {
      q = 64 - q;
   }
   bx = 104 + q * 6;
   by = 132 - lift;
   scroll = (t * 16) & 511;
}

int main()
{
   enableDirectGraphicMode();
   int renderWidth = W;
   int renderHeight = H;
   if (width < renderWidth)
   {
      renderWidth = width;
      renderHeight = renderWidth * H / W;
   }
   if (height < renderHeight)
   {
      renderHeight = height;
      renderWidth = renderHeight * W / H;
   }
   if (renderWidth < 1) renderWidth = 1;
   if (renderHeight < 1) renderHeight = 1;
   int left = (width - renderWidth) / 2;
   int top = (height - renderHeight) / 2;
   for (int x = 0; x < renderWidth; x++)
      sourceX[x] = x * W / renderWidth;
   tables();
   printfln("Ball shader: %d x %d scene on %d x %d display", renderWidth, renderHeight, width, height);
   uint32_t spent = 0;
   int t = 0;
   while (true)
   {
      place(t);
      clear();
      uint32_t t0 = millis();
      for (int y = 0; y < renderHeight; y++)
      {
         uint16_t *row = &display[(top + y) * stride + left];
         int sourceY = y * H / renderHeight;
         if (renderWidth == W)
         {
            shadeRows(row, W, sourceY, sourceY + 1, scene);
         }
         else
         {
            shadeRows(&pixels[0], W, sourceY, sourceY + 1, scene);
            for (int x = 0; x < renderWidth; x++)
               row[x] = pixels[sourceX[x]];
         }
      }
      spent = spent + (millis() - t0);
      updateDisplay();
      t = t + 1;
      if (t % 100 == 0)
      {
         printfln("shader: %d ms a frame", spent / 100);
         spent = 0;
      }
   }
}
