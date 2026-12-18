// music3d.sc: a 3D model, a shaded torus, turning over a starfield while
// the synthesizer plays a tune in the background.
//
// The model: 128 flat faces. Each frame they are turned, the ones facing
// away dropped, shaded by their angle to a light, sorted from far to near
// and filled (the near ones cover the far ones), one row at a time with
// vfill16(). The main script draws and presents a half-resolution frame.
// The music player runs on core 0. Three parts separated
// by ';' play together: a melody, a bass and an arpeggio, over A minor, F, C
// and G, looped. Any key or Ctrl+C stops it.

#define STARS 100
#define RING 16          // faces around the ring
#define TUBE 8           // faces around the tube
#define FACES 128        // RING * TUBE
#define VERTICES 128
#define HALFMAX 96000    // a buffer: half of an 800 x 480 screen at most
#define FRAME_MS 40     // at most 25 frames per second

// the tune: melody; bass; arpeggio (one string: the language does not join
// literals as C does). The arpeggio gives its notes by number (n57: A3).
char *tune = "t112 l8 o5 v96 e a e c e d c <b> c <a> c f e d c d e g e c d e g e d <b> d g f e d4;t112 l4 o2 v110 a a a a f f f f c c c c g g g g;t112 l16 v64 n57 n60 n64 n60 n57 n60 n64 n60 n57 n60 n64 n60 n57 n60 n64 n60 n53 n57 n60 n57 n53 n57 n60 n57 n53 n57 n60 n57 n53 n57 n60 n57 n60 n64 n67 n64 n60 n64 n67 n64 n60 n64 n67 n64 n60 n64 n67 n64 n55 n59 n62 n59 n55 n59 n62 n59 n55 n59 n62 n59 n55 n59 n62 n59";

// the model's corners and face normals, still, then turned
float vx[VERTICES];
float vy[VERTICES];
float vz[VERTICES];
float nx[FACES];
float ny[FACES];
float nz[FACES];
// the corners on the screen
int sx[VERTICES];
int sy[VERTICES];
// the faces to draw this frame: which, how far, how lit
int order[FACES];
float depth[FACES];
int light[FACES];
int shown;

float starX[STARS];
float starY[STARS];
float starZ[STARS];

// the frame being drawn, CW x CH
uint16_t buf[HALFMAX];
int CW;
int CH;

int cx;
int cy;
int focal;
uint16_t fillColor;

float cosOf(float a)
{
   return sin(a + 1.5707963);
}

// one row of a triangle, clipped to the frame
void span(int y, int xa, int xb)
{
   if (y < 0 || y >= CH)
      return;
   if (xa > xb)
   {
      int t = xa;
      xa = xb;
      xb = t;
   }
   if (xa < 0)
      xa = 0;
   if (xb > CW - 1)
      xb = CW - 1;
   if (xa <= xb)
      vfill16(&buf[y * CW + xa], fillColor, xb - xa + 1);
}

// a triangle filled with fillColor, row by row from its top corner
void fillTri(int x0, int y0, int x1, int y1, int x2, int y2)
{
   // the corners from top to bottom
   int t;
   if (y1 < y0)
   {
      t = x0;
      x0 = x1;
      x1 = t;
      t = y0;
      y0 = y1;
      y1 = t;
   }
   if (y2 < y0)
   {
      t = x0;
      x0 = x2;
      x2 = t;
      t = y0;
      y0 = y2;
      y2 = t;
   }
   if (y2 < y1)
   {
      t = x1;
      x1 = x2;
      x2 = t;
      t = y1;
      y1 = y2;
      y2 = t;
   }
   if (y2 == y0)
      return;
   for (int y = y0; y <= y2; y++)
   {
      // the long edge, top to bottom, and the short one of this half
      int xa = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
      int xb = x1;
      if (y < y1)
         xb = x0 + (x1 - x0) * (y - y0) / (y1 - y0);
      else if (y2 > y1)
         xb = x1 + (x2 - x1) * (y - y1) / (y2 - y1);
      span(y, xa, xb);
   }
}

void newStar(int i)
{
   starX[i] = (rand(2000) - 1000) / 250.0;
   starY[i] = (rand(2000) - 1000) / 250.0;
   starZ[i] = 1.0 + rand(1000) / 250.0;
}

void drawStars(float speed)
{
   for (int i = 0; i < STARS; i++)
   {
      starZ[i] = starZ[i] - speed;
      if (starZ[i] < 0.2)
         newStar(i);
      int x = cx + starX[i] / starZ[i] * cy;
      int y = cy + starY[i] / starZ[i] * cy;
      int b = 255 - starZ[i] * 50;
      if (b < 40)
         b = 40;
      if (x >= 0 && y >= 0 && x < CW && y < CH)
         buf[y * CW + x] = color565(b, b, b);
   }
}

// a torus: radius 1 around, 0.42 across; the normal of each face at its middle
void makeModel()
{
   float step = 6.2831853 / RING;
   float tubeStep = 6.2831853 / TUBE;
   for (int i = 0; i < RING; i++)
   {
      for (int j = 0; j < TUBE; j++)
      {
         float u = i * step;
         float v = j * tubeStep;
         float k = 1.0 + 0.42 * cosOf(v);
         int n = i * TUBE + j;
         vx[n] = k * cosOf(u);
         vy[n] = 0.42 * sin(v);
         vz[n] = k * sin(u);
         float um = u + step * 0.5;
         float vm = v + tubeStep * 0.5;
         nx[n] = cosOf(vm) * cosOf(um);
         ny[n] = sin(vm);
         nz[n] = cosOf(vm) * sin(um);
      }
   }
}

// turned by a around y, then b around x; on the screen, size the zoom
void project(float a, float b, float size)
{
   float ca = cosOf(a);
   float sa = sin(a);
   float cb = cosOf(b);
   float sb = sin(b);
   for (int n = 0; n < VERTICES; n++)
   {
      float x = vx[n] * ca + vz[n] * sa;
      float z = vz[n] * ca - vx[n] * sa;
      float y = vy[n] * cb - z * sb;
      z = vy[n] * sb + z * cb;
      float d = size / (z + 3.5);
      sx[n] = cx + x * d;
      sy[n] = cy + y * d;
   }
   // the faces towards the camera (it looks along +z), lit from the front left
   shown = 0;
   for (int n = 0; n < FACES; n++)
   {
      float x = nx[n] * ca + nz[n] * sa;
      float z = nz[n] * ca - nx[n] * sa;
      float y = ny[n] * cb - z * sb;
      z = ny[n] * sb + z * cb;
      if (z < 0.15)
      {
         // the light: from the viewer, up and to the left
         float l = -0.45 * x - 0.45 * y - 0.77 * z;
         if (l < 0.0)
            l = 0.0;
         // how far: the middle of the face, turned the same way
         int i = n / TUBE;
         int j = n - i * TUBE;
         int n2 = ((i + 1) % RING) * TUBE + (j + 1) % TUBE;
         float mx = (vx[n] + vx[n2]) * 0.5;
         float my = (vy[n] + vy[n2]) * 0.5;
         float mz = (vz[n] + vz[n2]) * 0.5;
         float zz = mz * ca - mx * sa;
         depth[shown] = my * sb + zz * cb;
         light[shown] = 40 + l * 215;
         order[shown] = n;
         shown++;
      }
   }
   // far first (insertion sort: the order barely changes from frame to frame)
   for (int i = 1; i < shown; i++)
   {
      float dk = depth[i];
      int ok = order[i];
      int lk = light[i];
      int k = i - 1;
      while (k >= 0 && depth[k] < dk)
      {
         depth[k + 1] = depth[k];
         order[k + 1] = order[k];
         light[k + 1] = light[k];
         k--;
      }
      depth[k + 1] = dk;
      order[k + 1] = ok;
      light[k + 1] = lk;
   }
}

// each face as two triangles, coloured by where it is around the ring
void drawModel(int hueShift)
{
   for (int f = 0; f < shown; f++)
   {
      int n = order[f];
      int i = n / TUBE;
      int j = n - i * TUBE;
      int i1 = (i + 1) % RING;
      int j1 = (j + 1) % TUBE;
      int a = i * TUBE + j;
      int b = i1 * TUBE + j;
      int c = i1 * TUBE + j1;
      int d = i * TUBE + j1;
      // the hue: around the ring, turning with the time
      int h = (i * 256 / RING + hueShift) % 256;
      int r = 0;
      int g = 0;
      int bl = 0;
      if (h < 85)
      {
         r = 255 - h * 3;
         g = h * 3;
      }
      else if (h < 170)
      {
         g = 255 - (h - 85) * 3;
         bl = (h - 85) * 3;
      }
      else
      {
         bl = 255 - (h - 170) * 3;
         r = (h - 170) * 3;
      }
      int l = light[f];
      fillColor = color565(r * l / 255, g * l / 255, bl * l / 255);
      fillTri(sx[a], sy[a], sx[b], sy[b], sx[c], sy[c]);
      fillTri(sx[a], sy[a], sx[c], sy[c], sx[d], sy[d]);
   }
}

void drawFrame(float t)
{
   // the beat at 112 quarters a minute: a small pulse on each
   float beat = t * 112.0 / 60.0;
   int whole = beat;
   float phase = beat - whole;
   float size = focal * (0.92 + 0.06 * (1.0 - phase) * (1.0 - phase));
   vfill16(buf, 0, CW * CH);
   drawStars(0.03);
   project(t * 0.9, 0.5 + sin(t * 0.4) * 0.5, size);
   drawModel(t * 40);
}

int main()
{
   enableGraphicMode();
   CW = width / 2;
   CH = height / 2;
   if (CW * CH > HALFMAX)
   {
      CW = 400;
      CH = 240;
   }
   cx = CW / 2;
   cy = CH / 2;
   focal = CH;
   for (int i = 0; i < STARS; i++)
      newStar(i);
   makeModel();

   // the sound: a soft saw through a filter, short notes
   synthWave(2);
   synthEnvelope(8, 160, 45, 220);
   synthFilter(2600, 20);
   if (playMusic(tune, 1) != 0)
      printfln("music3d: music could not start");

   uint32_t t0 = millis();
   int frames = 0;
   while (readKey() == 0)
   {
      uint32_t start = millis();
      drawFrame((start - t0) / 1000.0);
      textColor(255, 255, 255);
      drawText(8, 16, "LiveScript: 3D + synth");
      presentCanvas(buf, CW, CH, 1);
      frames++;
      uint32_t elapsed = millis() - start;
      delay(elapsed < FRAME_MS ? FRAME_MS - elapsed : 1);
   }
   stopMusic();
   printfln("%d frames, %d a second", frames, frames * 1000 / (millis() - t0 + 1));
   return 0;
}
