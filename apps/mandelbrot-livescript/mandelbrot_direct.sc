// Run with livescript run mandelbrot_direct.sc. SolarOS presents the RGB565 frame for the display.
// Display timings here measure buffer submission. Presented frames are reported on exit.
// SolarOS adaptation of Yves Bazin's ShaderMandelbrot example.
// hpwit/new-parser at 4ffe4755d3e1c3fe66afaba294a065e024be79aa
// One 500-frame zoom, followed by a six-second hold.

// MIT License
//
// Copyright (c) 2025-2026 Yves BAZIN
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#define FRAMES 500

int left;                   // the real part at x = 0, 4096 is 1
int top;                    // the imaginary part at y = 0
int step;                   // from a pixel to the next, 4096 * 256 is 1
int t;                      // the frame, for the colours

// where frame f looks: from 3.2 wide around (-0.6, 0) at frame 0 to
// 0.16 wide around (0.2925, 0.0154) at the last
void place(int f, int renderWidth, int renderHeight)
{
   float k = f / (FRAMES - 1.0);
   float zoom = 1.0;
   for (int i = 0; i < f; i++)
   {
      zoom = zoom * 0.99402;               // 0.99402 ^ 499: 1/20
   }
   float span = 3.2 * zoom;
   float cx = -0.6 + (0.2925 + 0.6) * (1.0 - zoom) / 0.95;
   float cy = 0.0154 * (1.0 - zoom) / 0.95;
   float s = span / renderWidth;
   step = s * 4096.0 * 256.0;
   left = (cx - s * (renderWidth / 2)) * 4096.0;
   top = (cy - s * (renderHeight / 2)) * 4096.0;
   t = f;
}

shader uint16_t mandel(vint16 x, int y)
{
   int ci0 = top + ((y * step) >> 8);       // once per row
   vint16 ci = ci0;
   vint16 cr = left + (x * step >> 8);
   vint16 zr = cr;                          // the first step: z = c
   vint16 zi = ci;
   vint16 zr2 = 0;
   vint16 zi2 = 0;
   vint16 live = 0 - 1;                     // all ones: not escaped yet
   vint16 count = 0;
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);
   zr2 = zr * zr >> 12;
   zi2 = zi * zi >> 12;
   live = live & ((zr2 + zi2) < 16000);
   count = count - live;
   zi = clamp((zr * zi >> 11) + ci, -8191, 8191);
   zr = clamp(zr2 - zi2 + cr, -8191, 8191);

   // the colour from the number of steps before escaping; black inside
   vint16 h = count * 36 + t * 4;
   vrgb c = rgb(128 + vsin(h), 128 + vsin(h + 341), 128 + vsin(h + 683));
   c = c * vmin(count * 24 + 64, 256) >> 8; // darker for the points that escape at once
   return rgb565swap(sel(live == 0, c, rgb(0, 0, 0)));
}


int main()
{
   enableDirectGraphicMode();
   // The shader renders eight pixels at a time.
   int frameWidth = width;
   int renderWidth = frameWidth & ~7;
   int renderHeight = height;
   if (renderWidth < 8 || renderHeight < 1)
   {
      printfln("Mandelbrot needs a display at least eight pixels wide");
      return 1;
   }
   uint32_t spent = 0;
   uint32_t displaySpent = 0;
   uint32_t started = micros();
   for (int f = 0; f < FRAMES; f++)
   {
      place(f, renderWidth, renderHeight);
      uint32_t t0 = micros();
      for (int y = 0; y < renderHeight; y++)
      {
         uint16_t *row = &display[y * stride];
         shadeRows(row, renderWidth, y, y + 1, mandel);
         for (int x = renderWidth; x < frameWidth; x++)
            row[x] = 0;
      }
      spent = spent + (micros() - t0);
      uint32_t displayStart = micros();
      updateDisplay();
      displaySpent = displaySpent + (micros() - displayStart);
      if ((f + 1) % 100 == 0)
      {
         printfln("Mandelbrot %d/%d: shader %d us/frame, exchange %d us/frame", f + 1, FRAMES, spent / 100, displaySpent / 100);
         spent = 0;
         displaySpent = 0;
      }
   }
   printfln("Mandelbrot zoom complete: %d frames in %d ms", FRAMES, (micros() - started) / 1000);
   delay(6000);
   return 0;
}
