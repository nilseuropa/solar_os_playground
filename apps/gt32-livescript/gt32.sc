// ============================================================
// CITY SANDBOX  -  milestones (b) to (d): driving and walking, traffic and people, police
// Style C "clear day downtown". 400x240 RGB565, upscaled 2x by present().
//
// Language subset used on purpose (so it survives a small compiler):
//   int / uint8_t / uint16_t globals and arrays, define with one numeric token,
//   if / else / for / while, functions defined before use, at most 6 parameters.
//   No struct, switch, ternary, macro, 64-bit, float, or local arrays.
//   Signed values are divided ( / ), never shifted, so the result does not
//   depend on whether >> is arithmetic.  && is never relied on to short-circuit.
//
// Fixed point: world and camera space are 24.8 (256 = 1 unit, about 0.5 m),
// sin/cos are 2.12 (4096 = 1.0), angles are 0..1023 for a full turn.
// ============================================================

// ===== BINDINGS: livescript =====
// Generated from the compiler's examples/matouch/CitySandbox/tools/city.sc by
// tools/make_gt32.py: the same game, with livescript's display,
// updateDisplay(), setPixelSize(), keyHeld() and loadFile() (gt32.wad, next
// to the script) in place of CitySandbox.ino's functions.
//
//   livescript run gt32.sc          (from a display shell, with a keyboard)
//
// Q or Left, D or Right, Z or Up, S or Down to drive and walk, Enter or E,
// Space to brake, V the view, W wanted, T the time of day, Escape back.
// On a touch screen, one finger (the zones scale with the screen; here in
// 800 x 480):
//   +-------+---------------------------+-------+
//   | Esc   |            up             | view  |   corners 120 x 100
//   +-------+                           +-------+
//   | left  |---------------------------| right |   the upper half of a
//   | + up  |   brake     |    enter    | + up  |   side band also goes
//   |-------|---------------------------|-------|   (steer while driving)
//   | left  |           down            | right |
//   +-------+                           +-------+
//   | time  |                           |wanted |
//   +-------+---------------------------+-------+
//    0..199           200..599           600..799
// Ctrl+C ends it. The game centers its 400x240 canvas and scales down to
// fit a smaller display. Full-screen mode doubles pixels where supported.

// ===== 1. CONSTANTS =====
// --- screen and camera ---
#define SCR_W 400
#define SCR_H 240
#define HALF_W 200
#define HORIZON 96
#define FOCAL 250
#define FOCAL16 16384000
#define NEAR_Z 768
// --- city layout (24.8) ---
#define CITY_N 16
#define PITCH 13824
#define HALF_PITCH 6912
#define ROAD_HALF 1792
#define PAD 10240
#define CITY_MIN 2048
#define CITY_MAX 219136
// --- draw distance, fog, level of detail ---
#define VIEW_R 5
#define DRAW_DIST 62208
#define DRAW_U 243
#define GROW_U 32
#define FOG_START 24000
#define FOG_SPAN 34000
#define BLOCK_RAD 9728
#define CULL_MARGIN 63232
#define D2_WIN_NEAR 4900
#define D2_WIN_BAND 28900
#define D2_PROPS_FULL 14112
#define D2_PROPS_SIMPLE 33700
#define D2_ZEBRA 5715
#define D2_LOT 35721
// --- polygon budget per frame (quads; one quad = two triangles) ---
#define BAND_BUDGET 330
#define WIN_BUDGET 540
#define PROP_BUDGET 580
// shop fronts are drawn nearer than 63 units, whole and with their terraces nearer than 40
#define D2_SHOP 4000
#define D2_SHOP_NEAR 1600
#define MAX_POLY 600
// --- controls and timing ---
#define KEY_LEFT 1
#define KEY_RIGHT 2
#define KEY_UP 3
#define KEY_DOWN 4
#define KEY_QUIT 5
#define KEY_ENTER 6
#define KEY_VIEW 7
#define KEY_BRAKE 8
#define KEY_WANTED 9
#define KEY_TIME 10
#define TURN_STEP 10
#define MOVE_STEP 307
#define TICK_MS 33
#define WAD_MAX 12288

// ===== 2. MATHS TABLES AND ASSETS (filled from the WAD) =====
uint8_t wad[12288];
int sinT[1024];
uint16_t pal[1960];
uint16_t skyC[8];
uint8_t patT[64];
uint16_t rowCol[240];
uint8_t font[448];      // 5x7 characters 32..95, from the WAD
uint8_t colRGB[147];    // the 49 colours, r g b: relit by the time of day

int camX = 111462;
int camZ = 82944;
int camA = 0;
int camH = 1792;   // camera height, 24.8: set by the view
int sinA = 0;
int cosA = 4096;
int tX = 0;
int tZ = 0;
int polyCount = 0;
int seed = 20261127;

// Pseudo random 0..n-1 from the fixed seed.
int rnd(int n) {
  int r;
  seed = seed * 1103515245 + 12345;
  r = (seed >> 16) & 32767;
  return r % n;
}

// Stateless hash 0..32767 of two small integers.
int hash2(int a, int b) {
  int v;
  v = a * 7919 + b * 104729 + 12345;
  v = v * 1103515245 + 12345;
  return (v >> 16) & 32767;
}

// Unsigned 16-bit little-endian read from the WAD buffer.
int rd16(int o) {
  int v;
  v = wad[o];
  v = v + wad[o + 1] * 256;
  return v;
}

// 32-bit little-endian read from the WAD buffer.
int rd32(int o) {
  return rd16(o) + rd16(o + 2) * 65536;
}

// Offset of the lump whose name starts with the four given characters, 0 if absent.
int findLump(int a, int b, int c, int d) {
  int n;
  int o;
  n = rd16(4);
  for (int i = 0; i < n; i++) {
    o = 8 + i * 16;
    if (wad[o] == a) {
      if (wad[o + 1] == b) {
        if (wad[o + 2] == c) {
          if (wad[o + 3] == d) {
            return rd32(o + 8);
          }
        }
      }
    }
  }
  return 0;
}

// --- meshes: boxes of 7 values (x0 x1 z0 z1 y0 y1 colour), up to 40 ---
int carBox[280];
int carN = 0;
int pedBox[280];
int pedN = 0;
// the same seen from afar
int carLod[56];
int carLodN = 0;
int pedLod[56];
int pedLodN = 0;
int copBox[280];
int copN = 0;
int copLod[56];
int copLodN = 0;
int womBox[280];
int womN = 0;
int womLod[56];
int womLodN = 0;
int sedBox[280];
int sedN = 0;
int sedLod[56];
int sedLodN = 0;
int vanBox[280];
int vanN = 0;
int vanLod[56];
int vanLodN = 0;

// Signed 16-bit read from the WAD buffer.
int rds16(int o) {
  int v;
  v = rd16(o);
  if (v >= 32768) v = v - 65536;
  return v;
}

// Reads a mesh lump into dst; returns its box count.
int loadMesh(int o, int *dst) {
  int n;
  n = rds16(o);
  if (n > 40) n = 40;
  for (int i = 0; i < n * 7; i++) dst[i] = rds16(o + 2 + i * 2);
  return n;
}

// ===== livescript versions of CitySandbox.ino's functions =====
uint16_t *scene;
uint32_t smallCanvas = 0;
int sceneStride;
int viewWidth;
int viewHeight;
int frameOrigin = 0;
int fullPixelSize = 1;

int frameOffset() {
  if (smallCanvas != 0) return 0;
  return frameOrigin;
}

void present() {
  if (smallCanvas != 0) {
    for (int y = 0; y < viewHeight; y++) {
      int src = (y * SCR_H / viewHeight) * SCR_W;
      int dst = frameOrigin + y * stride;
      for (int x = 0; x < viewWidth; x++)
        display[dst + x] = scene[src + x * SCR_W / viewWidth];
    }
  }
  updateDisplay();
  if (smallCanvas == 0) scene = display;
}

// Use 2x pixels in full-screen mode when the native panel can fit them.
void setWindow(int on) {
  if (on == 1) {
    setPixelSize(1);
  } else {
    setPixelSize(fullPixelSize);
  }
  scene = display;
  sceneStride = stride;
  viewWidth = SCR_W;
  viewHeight = SCR_H;
  if (smallCanvas != 0) {
    scene = smallCanvas;
    sceneStride = SCR_W;
    viewWidth = width;
    viewHeight = width * SCR_H / SCR_W;
    if (viewHeight > height) {
      viewHeight = height;
      viewWidth = height * SCR_W / SCR_H;
    }
    if (viewWidth < 1) viewWidth = 1;
    if (viewHeight < 1) viewHeight = 1;
  }
  frameOrigin = ((height - viewHeight) / 2) * stride + (width - viewWidth) / 2;
  swapColorBytes(1);
  clear();
}

// KEY_LEFT 1, KEY_RIGHT 2, KEY_UP 3, KEY_DOWN 4, KEY_QUIT 5, KEY_ENTER 6,
// KEY_VIEW 7, KEY_BRAKE 8, KEY_WANTED 9, KEY_TIME 10: the letters of the
// MaTouch sketch, and the arrows (livescript's 128..131)
// the touch screen as those keys (the drawing above), one finger
int touchKey(int key) {
  if (touched() == 0) return 0;
  // in an 800 x 480 frame, whatever the screen's size
  int x = touchX() * 800 / touchWidth();
  int y = touchY() * 480 / touchHeight();
  int corner = 0;
  if (y < 100) {
    if (x < 120) corner = 5;
    if (x >= 680) corner = 7;
  }
  if (y >= 380) {
    if (x < 120) corner = 10;
    if (x >= 680) corner = 9;
  }
  if (corner != 0) {
    if (corner == key) return 1;
    return 0;
  }
  if (x < 200) {
    if (key == 1) return 1;
    if (key == 3) {
      if (y < 240) return 1;
    }
    return 0;
  }
  if (x >= 600) {
    if (key == 2) return 1;
    if (key == 3) {
      if (y < 240) return 1;
    }
    return 0;
  }
  if (y < 160) {
    if (key == 3) return 1;
    return 0;
  }
  if (y >= 320) {
    if (key == 4) return 1;
    return 0;
  }
  if (x < 400) {
    if (key == 8) return 1;
    return 0;
  }
  if (key == 6) return 1;
  return 0;
}

int keyDown(int key) {
  if (touchKey(key) == 1) return 1;
  if (key == 1) return keyHeld(113) | keyHeld(81) | keyHeld(130);
  if (key == 2) return keyHeld(100) | keyHeld(68) | keyHeld(131);
  if (key == 3) return keyHeld(122) | keyHeld(90) | keyHeld(128);
  if (key == 4) return keyHeld(115) | keyHeld(83) | keyHeld(129);
  if (key == 5) return keyHeld(27);
  if (key == 6) return keyHeld(10) | keyHeld(13) | keyHeld(101) | keyHeld(69);
  if (key == 7) return keyHeld(118) | keyHeld(86);
  if (key == 8) return keyHeld(32);
  if (key == 9) return keyHeld(119) | keyHeld(87);
  if (key == 10) return keyHeld(116) | keyHeld(84);
  return 0;
}

// gt32.wad, next to the script, into dst
int wadLoad(uint8_t *dst, int maxlen) {
  return loadFile("gt32.wad", dst, maxlen);
}

// Loads palette, sky colours, sine table, window patterns and meshes. Returns 1 on success.
int loadAssets() {
  int n;
  int o;
  int v;
  n = wadLoad(wad, WAD_MAX);
  if (n < 24) return 0;
  if (wad[0] != 67) return 0;
  if (wad[1] != 87) return 0;
  o = findLump(80, 65, 76, 69);
  if (o == 0) return 0;
  for (int i = 0; i < 1960; i++) pal[i] = wad[o + i * 2] * 256 + wad[o + i * 2 + 1];
  o = findLump(83, 75, 89, 67);
  if (o == 0) return 0;
  for (int i = 0; i < 8; i++) skyC[i] = wad[o + i * 2] * 256 + wad[o + i * 2 + 1];
  o = findLump(83, 73, 78, 84);
  if (o == 0) return 0;
  for (int i = 0; i < 1024; i++) {
    v = rd16(o + i * 2);
    if (v >= 32768) v = v - 65536;
    sinT[i] = v;
  }
  o = findLump(80, 65, 84, 84);
  if (o == 0) return 0;
  for (int i = 0; i < 64; i++) patT[i] = wad[o + i];
  o = findLump(67, 65, 82, 77);
  if (o == 0) return 0;
  carN = loadMesh(o, carBox);
  o = findLump(80, 69, 68, 77);
  if (o == 0) return 0;
  pedN = loadMesh(o, pedBox);
  o = findLump(67, 65, 82, 76);
  if (o == 0) return 0;
  carLodN = loadMesh(o, carLod);
  o = findLump(80, 69, 68, 76);
  if (o == 0) return 0;
  pedLodN = loadMesh(o, pedLod);
  o = findLump(67, 79, 80, 77);
  if (o == 0) return 0;
  copN = loadMesh(o, copBox);
  o = findLump(67, 79, 80, 76);
  if (o == 0) return 0;
  copLodN = loadMesh(o, copLod);
  o = findLump(70, 79, 78, 84);
  if (o == 0) return 0;
  for (int i = 0; i < 448; i++) font[i] = wad[o + i];
  o = findLump(87, 79, 77, 77);
  if (o == 0) return 0;
  womN = loadMesh(o, womBox);
  o = findLump(87, 79, 77, 76);
  if (o == 0) return 0;
  womLodN = loadMesh(o, womLod);
  o = findLump(67, 79, 76, 82);
  if (o == 0) return 0;
  for (int i = 0; i < 147; i++) colRGB[i] = wad[o + i];
  o = findLump(83, 69, 68, 77);
  if (o == 0) return 0;
  sedN = loadMesh(o, sedBox);
  o = findLump(83, 69, 68, 76);
  if (o == 0) return 0;
  sedLodN = loadMesh(o, sedLod);
  o = findLump(86, 65, 78, 77);
  if (o == 0) return 0;
  vanN = loadMesh(o, vanBox);
  o = findLump(86, 65, 78, 76);
  if (o == 0) return 0;
  vanLodN = loadMesh(o, vanLod);
  return 1;
}

// ===== 3. MESH DATA =====
// Milestone (a) only needs boxes; car and character meshes arrive in (b) as a WAD lump.

// ===== 4. WORLD GENERATION =====
uint8_t blkType[256];   // 0 buildings, 1 park, 2 water
uint8_t lotX0[1024];    // building footprint inside its block, in units
uint8_t lotX1[1024];
uint8_t lotZ0[1024];
uint8_t lotZ1[1024];
uint8_t lotH[1024];     // height in units, 0 = empty lot
uint8_t lotC[1024];     // palette colour
uint8_t lotP[1024];     // window pattern style

// Builds the 16x16 city from the fixed seed: west column is the waterfront,
// about one block in nine is a park, towers get taller toward the centre.
void genCity() {
  int b;
  int i;
  int t;
  int lx;
  int lz;
  int dx;
  int dz;
  int cf;
  int r;
  int h;
  for (int iz = 0; iz < CITY_N; iz++) {
    for (int ix = 0; ix < CITY_N; ix++) {
      b = iz * 16 + ix;
      t = 0;
      if (ix == 0) {
        t = 2;
      } else {
        if (rnd(100) < 11) t = 1;
      }
      blkType[b] = t;
      dx = ix - 8;
      if (dx < 0) dx = 0 - dx;
      dz = iz - 8;
      if (dz < 0) dz = 0 - dz;
      cf = dx;
      if (dz > cf) cf = dz;
      cf = 8 - cf;
      for (int l = 0; l < 4; l++) {
        i = b * 4 + l;
        lx = l & 1;
        lz = l / 2;
        r = 4 + lx * 16 + rnd(3);
        lotX0[i] = r;
        lotX1[i] = r + 10 + rnd(4);
        r = 4 + lz * 16 + rnd(3);
        lotZ0[i] = r;
        lotZ1[i] = r + 10 + rnd(4);
        r = rnd(100);
        h = 9 + (r * r * (14 + cf * 7)) / 10000;
        if (rnd(100) < 8) h = 0;
        lotH[i] = h;
        lotC[i] = 12 + rnd(6);
        lotP[i] = rnd(8);
      }
    }
  }
}

// --- shops and cafés on the ground floors ---
// Some buildings have a shop (window, door, sign, awning) or a café (a
// striped awning and a terrace of tables) on one of their two street sides.
uint8_t lotShop[1024];  // 0 none, 1 shop, 2 café
uint8_t lotSide[1024];  // 0 the side facing x, 1 the side facing z
uint8_t lotAwn[1024];   // awning colour

void initShops() {
  int h;
  for (int i = 0; i < 1024; i++) {
    lotShop[i] = 0;
    if (blkType[i / 4] == 0) {
      if (lotH[i] > 0) {
        h = hash2(i, 71) % 100;
        if (h < 45) lotShop[i] = 1;
        if (h >= 45) {
          if (h < 70) lotShop[i] = 2;
        }
      }
    }
    lotSide[i] = hash2(i, 72) & 1;
    lotAwn[i] = 24 + hash2(i, 73) % 4;
  }
}

// ===== 5. RENDERER =====
int spanL[240];
int spanR[240];
int px[8];
int py[8];
int ax[4];
int az[4];
int ox[8];
int oz[8];

// World point to camera space: tX is right, tZ is forward.
void toCam(int wx, int wz) {
  int dx;
  int dz;
  dx = wx - camX;
  dz = wz - camZ;
  tX = (dx * cosA - dz * sinA) / 4096;
  tZ = (dx * sinA + dz * cosA) / 4096;
}

// Fog level 0..7 for a camera-space depth.
int fogOf(int z) {
  int f;
  if (z <= FOG_START) return 0;
  f = ((z - FOG_START) * 8) / FOG_SPAN;
  if (f > 7) f = 7;
  return f;
}

// --- front to back: a coverage mask ---
// The frame is drawn nearest first: each pixel is written once, by the first
// polygon that reaches it (the frame buffer is in PSRAM, where every write
// costs). One bit a pixel, 32 to a word; whole words are skipped or filled
// at once. Every drawing sequence runs in the reverse of the painter's
// order, so the picture is the painter's.
int cov[3000];
int fbo = 0;            // fb index of pixel (0, 0) for this frame

void clearCov() {
  for (int i = 0; i < 3000; i++) cov[i] = 0;
}

// Pixels b to e - 1 (offsets into fb) in colour c, where not covered yet:
// a word of the mask at a time, its free pixels as (span bits) - (span bits
// & covered bits); none free: skipped, all free: one run.
void spanCov(int b, int e, int c) {
  int w;
  int lo;
  int n;
  int range;
  int m;
  int free;
  int d;
  // a span stays on one row: from mask offsets to the panel's
  d = fbo + (b / SCR_W) * (sceneStride - SCR_W);
  while (b < e) {
    w = b >> 5;
    lo = b & 31;
    n = 32 - lo;
    if (e - b < n) n = e - b;
    range = 0 - 1;
    if (n < 32) range = ((1 << n) - 1) << lo;
    m = cov[w];
    free = range - (range & m);
    if (free != 0) {
      if (free == range) {
        for (int p = b + d; p < b + d + n; p++) scene[p] = c;
      } else {
        for (int i = 0; i < n; i++) {
          if (((free >> (lo + i)) & 1) == 1) scene[b + d + i] = c;
        }
      }
      cov[w] = m | range;
    }
    b = b + n;
  }
}

// Fills the convex polygon in px/py (n vertices, any order around the outline).
// Edges are always walked top to bottom, so two polygons sharing an edge meet
// without gaps. This is the hot loop: a native span fill would speed it up most.
void fillPoly(int n, int c) {
  int ymin;
  int ymax;
  int xmin;
  int xmax;
  int j;
  int x0;
  int y0;
  int x1;
  int y1;
  int slope;
  int ys;
  int ye;
  int xf;
  int x;
  int o;
  ymin = py[0];
  ymax = py[0];
  xmin = px[0];
  xmax = px[0];
  for (int i = 1; i < n; i++) {
    if (py[i] < ymin) ymin = py[i];
    if (py[i] > ymax) ymax = py[i];
    if (px[i] < xmin) xmin = px[i];
    if (px[i] > xmax) xmax = px[i];
  }
  if (ymax <= 0) return;
  if (ymin >= SCR_H) return;
  if (xmax <= 0) return;
  if (xmin >= SCR_W) return;
  if (ymin < 0) ymin = 0;
  if (ymax > SCR_H) ymax = SCR_H;
  polyCount++;
  for (int y = ymin; y < ymax; y++) {
    spanL[y] = 100000;
    spanR[y] = 0 - 100000;
  }
  for (int i = 0; i < n; i++) {
    j = i + 1;
    if (j == n) j = 0;
    x0 = px[i];
    y0 = py[i];
    x1 = px[j];
    y1 = py[j];
    if (y0 != y1) {
      if (y0 > y1) {
        x0 = px[j];
        y0 = py[j];
        x1 = px[i];
        y1 = py[i];
      }
      slope = ((x1 - x0) * 256) / (y1 - y0);
      ys = y0;
      if (ys < ymin) ys = ymin;
      ye = y1;
      if (ye > ymax) ye = ymax;
      xf = x0 * 256 + slope * (ys - y0) + 16777216;
      for (int y = ys; y < ye; y++) {
        x = (xf >> 8) - 65536;
        if (x < spanL[y]) spanL[y] = x;
        if (x > spanR[y]) spanR[y] = x;
        xf = xf + slope;
      }
    }
  }
  for (int y = ymin; y < ymax; y++) {
    x0 = spanL[y];
    x1 = spanR[y];
    if (x0 < 0) x0 = 0;
    if (x1 > SCR_W) x1 = SCR_W;
    o = y * SCR_W;
    if (x1 > x0) spanCov(o + x0, o + x1, c);
  }
}

// the time of day (section 5b) and the night's stars
int light[13];          // the current values, as in a keyframe
int clockMin = 960;     // 16:00
int clockSub = 0;
int night = 0;          // 1 when windows, lamps and headlights are on
int starA[60];
int starY[60];

// Sky bands above the horizon, fogged road colour below it.
void drawBackground() {
  int c;
  int o;
  if (light[0] < 120) {
    for (int i = 0; i < 60; i++) {
      c = (starA[i] - camA + 1536) % 1024 - 512;
      if (c > 0 - 120) {
        if (c < 120) {
          o = starY[i] * SCR_W + HALF_W + (c * 1534) / 1000;
          spanCov(o, o + 1, 65535);
        }
      }
    }
  }
  for (int y = 0; y < SCR_H; y++) {
    if (y < HORIZON) {
      c = skyC[(y * 6) / HORIZON];
    } else {
      c = rowCol[y];
    }
    o = y * SCR_W;
    spanCov(o, o + SCR_W, c);
  }
}

// A walker's looks, from a random sequence of their own (the city's stays as
// it was): man or woman, skin, hair, trousers or skirt (the top is walkShirt).
int lookSeed = 4242;

int lookRnd(int n) {
  lookSeed = lookSeed * 1103515245 + 12345;
  return ((lookSeed / 65536) & 32767) % n;
}

// Precomputes the ground colour of every screen row (depth only depends on the row).
void initRows() {
  int z;
  for (int y = 0; y < SCR_H; y++) {
    if (y <= HORIZON) {
      rowCol[y] = skyC[6];
    } else {
      z = (camH * FOCAL) / (y - HORIZON);
      rowCol[y] = pal[fogOf(z)];
    }
  }
}

// ===== 5b. DAY AND NIGHT =====
// A day lasts 12 minutes: the clock moves 2 minutes a second. The light, its
// tint, the fog and the sky follow keyframes; the palette is recomputed from
// the WAD's base colours whenever the clock moves. Lamps, lights, lit windows
// and markers glow: the light does not dim them.
// keyframes: time in minutes, then light, tint r g b, fog r g b, sky top r g b, sky horizon r g b
int keyT[8] = {0, 300, 390, 480, 1050, 1140, 1230, 1440};
int keyV[104] = {60, 190, 205, 256, 16, 20, 40, 2, 4, 14, 16, 20, 40,
                 60, 190, 205, 256, 16, 20, 40, 2, 4, 14, 16, 20, 40,
                 170, 256, 200, 170, 220, 170, 150, 60, 80, 150, 240, 170, 140,
                 256, 256, 256, 256, 206, 226, 246, 60, 130, 220, 206, 226, 246,
                 256, 256, 256, 256, 206, 226, 246, 60, 130, 220, 206, 226, 246,
                 170, 256, 190, 150, 230, 150, 110, 70, 60, 130, 250, 140, 90,
                 60, 190, 205, 256, 16, 20, 40, 2, 4, 14, 16, 20, 40,
                 60, 190, 205, 256, 16, 20, 40, 2, 4, 14, 16, 20, 40};
int shade256[5] = {256, 230, 200, 169, 138};

int rgbC(int r, int g, int b) {
  int v;
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (b > 255) b = 255;
  v = (r / 8) * 2048 + (g / 4) * 32 + b / 8;
  return (v & 255) * 256 + v / 256;
}

int glows(int c) {
  if (c == 9) return 1;
  if (c == 21) return 1;
  if (c >= 40) return 1;
  return 0;
}

// The light at clockMin, then the palette, the sky and the ground rows.
void relight() {
  int k;
  int u;
  int span;
  int a;
  int b;
  int lr;
  int lg;
  int lb;
  int r;
  int g;
  int bl;
  int t;
  int o;
  k = 0;
  while (keyT[k + 1] <= clockMin) k++;
  if (k > 6) k = 6;
  span = keyT[k + 1] - keyT[k];
  u = ((clockMin - keyT[k]) * 256) / span;
  for (int i = 0; i < 13; i++) {
    a = keyV[k * 13 + i];
    b = keyV[k * 13 + 13 + i];
    light[i] = a + ((b - a) * u) / 256;
  }
  night = 0;
  if (light[0] < 200) night = 1;
  lr = (light[0] * light[1]) / 256;
  lg = (light[0] * light[2]) / 256;
  lb = (light[0] * light[3]) / 256;
  for (int c = 0; c < 49; c++) {
    for (int sh = 0; sh < 5; sh++) {
      r = (colRGB[c * 3] * shade256[sh]) / 256;
      g = (colRGB[c * 3 + 1] * shade256[sh]) / 256;
      bl = (colRGB[c * 3 + 2] * shade256[sh]) / 256;
      if (glows(c) == 0) {
        r = (r * lr) / 256;
        g = (g * lg) / 256;
        bl = (bl * lb) / 256;
      }
      o = (c * 5 + sh) * 8;
      for (int f = 0; f < 8; f++) {
        t = (f * 256) / 7;
        pal[o + f] = rgbC(r + ((light[4] - r) * t) / 256, g + ((light[5] - g) * t) / 256, bl + ((light[6] - bl) * t) / 256);
      }
    }
  }
  for (int i = 0; i < 6; i++) {
    t = (i * 256) / 5;
    skyC[i] = rgbC(light[7] + ((light[10] - light[7]) * t) / 256, light[8] + ((light[11] - light[8]) * t) / 256, light[9] + ((light[12] - light[9]) * t) / 256);
  }
  skyC[6] = rgbC(light[4], light[5], light[6]);
  initRows();
}

// The clock: two minutes a second (a step is 1/30 s).
void clockStep() {
  clockSub++;
  if (clockSub >= 15) {
    clockSub = 0;
    clockMin++;
    if (clockMin >= 1440) clockMin = 0;
    relight();
  }
}

// --- stars, for the night sky ---

void initStars() {
  for (int i = 0; i < 60; i++) {
    starA[i] = lookRnd(1024);
    starY[i] = 2 + lookRnd(HORIZON - 30);
  }
}

// Draws the horizontal quad held in ax/az (camera space) at height y,
// clipped against the near plane.
void flatCam(int y, int ci, int sh) {
  int m;
  int j;
  int ina;
  int inb;
  int t;
  int s;
  int zs;
  m = 0;
  zs = 0;
  for (int i = 0; i < 4; i++) {
    j = i + 1;
    if (j == 4) j = 0;
    ina = 0;
    if (az[i] >= NEAR_Z) ina = 1;
    inb = 0;
    if (az[j] >= NEAR_Z) inb = 1;
    if (ina == 1) {
      ox[m] = ax[i];
      oz[m] = az[i];
      m++;
    }
    if (ina != inb) {
      t = ((NEAR_Z - az[i]) * 1024) / (az[j] - az[i]);
      ox[m] = ax[i] + ((ax[j] - ax[i]) * t) / 1024;
      oz[m] = NEAR_Z;
      m++;
    }
  }
  if (m < 3) return;
  for (int k = 0; k < m; k++) {
    s = FOCAL16 / oz[k];
    px[k] = HALF_W + (ox[k] * FOCAL) / oz[k];
    py[k] = HORIZON - ((y - camH) * s) / 65536;
    zs = zs + oz[k];
  }
  fillPoly(m, pal[(ci * 5 + sh) * 8 + fogOf(zs / m)]);
}

// Loads the axis-aligned world rectangle into ax/az as camera-space corners.
void setQuad(int x0, int z0, int x1, int z1) {
  toCam(x0, z0);
  ax[0] = tX;
  az[0] = tZ;
  toCam(x1, z0);
  ax[1] = tX;
  az[1] = tZ;
  toCam(x1, z1);
  ax[2] = tX;
  az[2] = tZ;
  toCam(x0, z1);
  ax[3] = tX;
  az[3] = tZ;
}

// --- vertical walls; the current box is described by these globals ---
int curY0 = 0;      // bottom, 24.8
int curY1 = 0;      // top, 24.8
int curCi = 0;      // palette colour
int curStyle = 0;   // window pattern, -1 for none
int curId = 0;      // used to vary glass tint
int curLod = 2;     // 0 single windows, 1 bands per floor, 2 none
int wxa = 0;
int wza = 0;
int wxb = 0;
int wzb = 0;

// Clips a wall (two camera-space columns) to the near plane into wxa..wzb. 0 if hidden.
int clipWall(int xa, int za, int xb, int zb) {
  int t;
  wxa = xa;
  wza = za;
  wxb = xb;
  wzb = zb;
  if (za < NEAR_Z) {
    if (zb < NEAR_Z) return 0;
    t = ((NEAR_Z - za) * 1024) / (zb - za);
    wxa = xa + ((xb - xa) * t) / 1024;
    wza = NEAR_Z;
  } else {
    if (zb < NEAR_Z) {
      t = ((NEAR_Z - zb) * 1024) / (za - zb);
      wxb = xb + ((xa - xb) * t) / 1024;
      wzb = NEAR_Z;
    }
  }
  return 1;
}

// Draws one wall of the current box between two camera-space columns.
void drawWall(int xa, int za, int xb, int zb, int sh) {
  int sa;
  int sb;
  if (clipWall(xa, za, xb, zb) == 0) return;
  sa = FOCAL16 / wza;
  sb = FOCAL16 / wzb;
  px[0] = HALF_W + (wxa * FOCAL) / wza;
  px[1] = HALF_W + (wxb * FOCAL) / wzb;
  px[2] = px[1];
  px[3] = px[0];
  py[0] = HORIZON - ((curY0 - camH) * sa) / 65536;
  py[1] = HORIZON - ((curY0 - camH) * sb) / 65536;
  py[2] = HORIZON - ((curY1 - camH) * sb) / 65536;
  py[3] = HORIZON - ((curY1 - camH) * sa) / 65536;
  fillPoly(4, pal[(curCi * 5 + sh) * 8 + fogOf((wza + wzb) / 2)]);
}

// Windows on the wall just drawn. len10 is the wall length in tenths of a unit.
// Near buildings get single windows chosen by the pattern bits, mid-distance
// ones get one band per floor, far ones get nothing. Bands stop first when the
// frame is busy, so the budget is kept for the windows closest to the camera.
void drawWindows(int xa, int za, int xb, int zb, int len10, int sh) {
  int floors;
  int f;
  int row;
  int ya;
  int yb;
  int sa;
  int sb;
  int x0;
  int x1;
  int u0;
  int u1;
  int cx0;
  int cz0;
  int cx1;
  int cz1;
  int g;
  int k;
  if (polyCount > WIN_BUDGET) return;
  floors = (curY1 - curY0 - 512) / 1280;
  if (floors < 1) return;
  f = fogOf((za + zb) / 2);
  if (curLod == 1) {
    if (polyCount > BAND_BUDGET) return;
    if (clipWall(xa, za, xb, zb) == 0) return;
    sa = FOCAL16 / wza;
    sb = FOCAL16 / wzb;
    x0 = HALF_W + (wxa * FOCAL) / wza;
    x1 = HALF_W + (wxb * FOCAL) / wzb;
    for (int fl = 0; fl < floors; fl++) {
      row = patT[curStyle * 8 + (fl & 7)];
      if (row != 0) {
        ya = curY0 + 640 + fl * 1280 - camH;
        yb = ya + 666;
        px[0] = x0;
        px[1] = x1;
        px[2] = x1;
        px[3] = x0;
        py[0] = HORIZON - (ya * sa) / 65536;
        py[1] = HORIZON - (ya * sb) / 65536;
        py[2] = HORIZON - (yb * sb) / 65536;
        py[3] = HORIZON - (yb * sa) / 65536;
        g = 10;
        if (night == 1) {
          if ((curId + fl * 3) % 4 != 0) g = 41;
        }
        fillPoly(4, pal[(g * 5 + sh) * 8 + f]);
      }
    }
    return;
  }
  k = 0;
  u0 = 12;
  u1 = 36;
  while (u1 <= len10 - 10) {
    cx0 = xa + ((xb - xa) * u0) / len10;
    cz0 = za + ((zb - za) * u0) / len10;
    cx1 = xa + ((xb - xa) * u1) / len10;
    cz1 = za + ((zb - za) * u1) / len10;
    if (cz0 >= NEAR_Z) {
      if (cz1 >= NEAR_Z) {
        sa = FOCAL16 / cz0;
        sb = FOCAL16 / cz1;
        x0 = HALF_W + (cx0 * FOCAL) / cz0;
        x1 = HALF_W + (cx1 * FOCAL) / cz1;
        for (int fl = 0; fl < floors; fl++) {
          row = patT[curStyle * 8 + (fl & 7)];
          if (((row >> (k & 7)) & 1) == 1) {
            if (polyCount <= WIN_BUDGET) {
              ya = curY0 + 640 + fl * 1280 - camH;
              yb = ya + 666;
              g = 10;
              if (((curId + fl * 7 + k * 13) & 3) == 0) g = 11;
              if (night == 1) {
                g = 10;
                if ((curId * 3 + fl * 7 + k * 13) % 5 < 2) g = 41;
              }
              px[0] = x0;
              px[1] = x1;
              px[2] = x1;
              px[3] = x0;
              py[0] = HORIZON - (ya * sa) / 65536;
              py[1] = HORIZON - (ya * sb) / 65536;
              py[2] = HORIZON - (yb * sb) / 65536;
              py[3] = HORIZON - (yb * sa) / 65536;
              fillPoly(4, pal[(g * 5 + sh) * 8 + f]);
            }
          }
        }
      }
    }
    k++;
    u0 = u0 + 40;
    u1 = u1 + 40;
  }
}

int bcx[4];
int bcz[4];

// One side of the current box, from corner i to corner j, plus its windows.
void boxFace(int i, int j, int sh, int lenFP) {
  if (curStyle >= 0) {
    if (curLod < 2) {
      drawWindows(bcx[i], bcz[i], bcx[j], bcz[j], (lenFP * 10) / 256, sh);
    }
  }
  drawWall(bcx[i], bcz[i], bcx[j], bcz[j], sh);
}

// Draws the axis-aligned world box described by the cur* globals. A box is
// convex, so drawing only the faces turned toward the camera needs no sorting.
void drawBox(int x0, int z0, int x1, int z1) {
  int vis;
  toCam(x0, z0);
  bcx[0] = tX;
  bcz[0] = tZ;
  toCam(x1, z0);
  bcx[1] = tX;
  bcz[1] = tZ;
  toCam(x1, z1);
  bcx[2] = tX;
  bcz[2] = tZ;
  toCam(x0, z1);
  bcx[3] = tX;
  bcz[3] = tZ;
  vis = 0;
  for (int i = 0; i < 4; i++) {
    if (bcz[i] >= NEAR_Z) vis = 1;
  }
  if (vis == 0) return;
  // the top, then the sides (front to back: the reverse of the painter's order)
  if (camH > curY1) {
    for (int i = 0; i < 4; i++) {
      ax[i] = bcx[i];
      az[i] = bcz[i];
    }
    flatCam(curY1, curCi, 0);
  }
  if (camZ < z0) boxFace(0, 1, 3, x1 - x0);
  if (camX > x1) boxFace(1, 2, 1, z1 - z0);
  if (camX < x0) boxFace(3, 0, 4, z1 - z0);
  if (camZ > z1) boxFace(2, 3, 2, x1 - x0);
}

// ===== 6. ENTITIES (static props in this milestone) =====
// Street tree: trunk, canopy and a small crown. lod 1 keeps only the canopy.
void drawTree(int x, int z, int lod) {
  curStyle = 0 - 1;
  if (lod == 0) {
    curY0 = 2048;
    curY1 = 2560;
    curCi = 18;
    drawBox(x - 333, z - 333, x + 333, z + 333);
  }
  curY0 = 870;
  curY1 = 2048;
  curCi = 7;
  drawBox(x - 538, z - 538, x + 538, z + 538);
  if (lod == 0) {
    curY0 = 0;
    curY1 = 922;
    curCi = 6;
    drawBox(x - 102, z - 102, x + 102, z + 102);
  }
}

// Street lamp: pole and a head reaching over the road. dir 0 faces -z, 1 faces +z.
void drawLamp(int x, int z, int dir) {
  curStyle = 0 - 1;
  curY0 = 2202;
  curY1 = 2355;
  curCi = 9;
  if (dir == 0) {
    drawBox(x - 77, z - 512, x + 77, z);
  } else {
    drawBox(x - 77, z, x + 77, z + 512);
  }
  curY0 = 0;
  curY1 = 2304;
  curCi = 8;
  drawBox(x - 46, z - 46, x + 46, z + 46);
}

// Squared distance in whole units from the camera to a world point.
int dist2(int wx, int wz) {
  int dx;
  int dz;
  dx = (wx - camX) / 256;
  dz = (wz - camZ) / 256;
  return dx * dx + dz * dz;
}

int nearX = 0;
int nearZ = 0;

// Point of lot i's footprint closest to the camera, into nearX/nearZ.
void nearestOnLot(int i, int wx, int wz) {
  int a;
  int b;
  a = wx + lotX0[i] * 256;
  b = wx + lotX1[i] * 256;
  nearX = camX;
  if (nearX < a) nearX = a;
  if (nearX > b) nearX = b;
  a = wz + lotZ0[i] * 256;
  b = wz + lotZ1[i] * 256;
  nearZ = camZ;
  if (nearZ < a) nearZ = a;
  if (nearZ > b) nearZ = b;
}

// Building on lot i. Height eases in over the last GROW_U units of draw
// distance, so towers rise out of the fog and do not pop in.
void drawBuilding(int i, int wx, int wz) {
  int dx;
  int dz;
  int du;
  int d2;
  int g;
  int h;
  nearestOnLot(i, wx, wz);
  dx = (nearX - camX) / 256;
  if (dx < 0) dx = 0 - dx;
  dz = (nearZ - camZ) / 256;
  if (dz < 0) dz = 0 - dz;
  d2 = dx * dx + dz * dz;
  du = dx + dz / 2;
  if (dz > dx) du = dz + dx / 2;
  g = DRAW_U - du;
  if (g <= 0) return;
  h = lotH[i] * 256;
  if (g < GROW_U) h = (h * g) / GROW_U;
  curY0 = 0;
  curY1 = h;
  curCi = lotC[i];
  curStyle = lotP[i];
  curId = i;
  curLod = 2;
  if (d2 < D2_WIN_BAND) curLod = 1;
  if (d2 < D2_WIN_NEAR) curLod = 0;
  drawBox(wx + lotX0[i] * 256, wz + lotZ0[i] * 256, wx + lotX1[i] * 256, wz + lotZ1[i] * 256);
}

// --- visible block list, far to near ---
int visI[128];
int visD[128];
int visN = 0;

// Collects the blocks inside the view frustum and draw distance, sorted far to near.
void collectBlocks() {
  int cbx;
  int cbz;
  int d;
  int k;
  int go;
  int ok;
  cbx = camX / PITCH;
  cbz = camZ / PITCH;
  visN = 0;
  for (int iz = cbz - VIEW_R; iz <= cbz + VIEW_R; iz++) {
    for (int ix = cbx - VIEW_R; ix <= cbx + VIEW_R; ix++) {
      ok = 1;
      if (ix < 0) ok = 0;
      if (ix >= CITY_N) ok = 0;
      if (iz < 0) ok = 0;
      if (iz >= CITY_N) ok = 0;
      if (ok == 1) {
        toCam(ix * PITCH + HALF_PITCH, iz * PITCH + HALF_PITCH);
        if (tZ < 0 - BLOCK_RAD) ok = 0;
        if (tZ > DRAW_DIST + BLOCK_RAD) ok = 0;
        if (tX * 5 - tZ * 4 > CULL_MARGIN) ok = 0;
        if (0 - tX * 5 - tZ * 4 > CULL_MARGIN) ok = 0;
      }
      if (ok == 1) {
        d = dist2(ix * PITCH + HALF_PITCH, iz * PITCH + HALF_PITCH);
        k = visN;
        go = 1;
        while (go == 1) {
          go = 0;
          if (k > 0) {
            if (visD[k - 1] < d) {
              visD[k] = visD[k - 1];
              visI[k] = visI[k - 1];
              k--;
              go = 1;
            }
          }
        }
        visD[k] = d;
        visI[k] = iz * 16 + ix;
        visN++;
      }
    }
  }
}

// Ground of one block: sidewalk pad, inner lot or grass, then the lane dashes
// and zebra crossings of the two roads on its west and south sides.
void drawGround(int b, int d) {
  int ix;
  int iz;
  int wx;
  int wz;
  int t;
  int o;
  ix = b % 16;
  iz = b / 16;
  wx = ix * PITCH;
  wz = iz * PITCH;
  t = blkType[b];
  if (t == 2) {
    setQuad(wx - 55296, wz, wx + PAD + ROAD_HALF, wz + PITCH);
    flatCam(0, 5, 0);
    return;
  }
  // nearest first: what lies on top comes before what it lies on
  if (d < D2_ZEBRA) {
    for (int j = 0; j < 5; j++) {
      o = j * 666 - 1536;
      if (ix > 1) {
        setQuad(wx + o, wz + ROAD_HALF + 128, wx + o + 384, wz + ROAD_HALF + 768);
        flatCam(0, 4, 0);
      }
      if (iz > 0) {
        setQuad(wx + ROAD_HALF + 128, wz + o, wx + ROAD_HALF + 768, wz + o + 384);
        flatCam(0, 4, 0);
      }
    }
  }
  // at night, the light of the two street lamps on the pavement and the road
  if (night == 1) {
    if (d < D2_PROPS_FULL) {
      if (t == 0) {
        setQuad(wx + ROAD_HALF + 5120 - 460, wz + ROAD_HALF + 307 - 1000, wx + ROAD_HALF + 5120 + 460, wz + ROAD_HALF + 307 + 200);
        flatCam(0, 42, 0);
        setQuad(wx + ROAD_HALF + 5120 - 460, wz + ROAD_HALF + PAD - 307 - 200, wx + ROAD_HALF + 5120 + 460, wz + ROAD_HALF + PAD - 307 + 1000);
        flatCam(0, 42, 0);
      }
    }
  }
  if (d < D2_PROPS_FULL) {
    for (int j = 0; j < 4; j++) {
      o = ROAD_HALF + 1536 + j * 2304;
      if (ix > 1) {
        setQuad(wx - 77, wz + o, wx + 77, wz + o + 1280);
        flatCam(0, 4, 0);
      }
      if (iz > 0) {
        setQuad(wx + o, wz - 77, wx + o + 1280, wz + 77);
        flatCam(0, 4, 0);
      }
    }
  }
  if (d < D2_LOT) {
    setQuad(wx + ROAD_HALF + 768, wz + ROAD_HALF + 768, wx + ROAD_HALF + PAD - 768, wz + ROAD_HALF + PAD - 768);
    if (t == 1) {
      flatCam(0, 3, 0);
    } else {
      flatCam(0, 2, 0);
    }
  }
  setQuad(wx + ROAD_HALF, wz + ROAD_HALF, wx + ROAD_HALF + PAD, wz + ROAD_HALF + PAD);
  flatCam(0, 1, 0);
}

// ===== 7. PLAYER, CAR AND COLLISIONS =====
// The player walks, or drives the car. Positions are 24.8, headings 0..1023
// (forward is (sin, cos), right is (cos, -sin)), speeds 24.8 per 30 Hz step.
// the car's collision radius
#define CAR_R 640
// the person's
#define PED_R 160
#define CAR_ACC 11
#define CAR_BRAKE 48
#define CAR_DRAG 6
// top speed: 2.2 units a step
#define CAR_MAX 560
#define CAR_REV 200
// heading change per step at full speed
#define CAR_TURN 18
#define WALK_STEP 96
#define WALK_TURN 14
// squared units: how close to the car to get in
#define ENTER_D2 64

int driving = 1;
int carX = 111462;
int carZ = 82944;
int carA = 0;
int carSpd = 0;
int carVA = 0;          // where the car is going, which lags where it points when it slides
int braking = 0;        // brake lights on
int bodyPitch = 0;      // the body's squat, dive and lean (smoothed, x8)
int bodyRoll = 0;
int pedX = 0;
int pedZ = 0;
int pedA = 0;
int view = 0;              // 0 chase, 1 far chase, 2 hood
int lastEnter = 0;
int lastView = 0;
int lastWanted = 0;
int lastTime = 0;
int bustedNow = 0;      // set by a bust, read by the missions
int cash = 0;
int killT = 0;          // how long the "+$" popup still shows
int popAmt = 50;        // its amount
int popRed = 0;         // 1: it was a red light
int lastCross = 0;      // 1 while the car is inside a crossing

// --- traffic: cars on the street grid, driving on the right ---
// A street runs along x = k * PITCH and z = k * PITCH, k 1..15. A car goes
// from crossing (nodeX, nodeZ) in direction 0 +x, 1 +z, 2 -x, 3 -z, npcT
// along the way, in the lane to the right of the middle.
#define NCARS 20
#define NPC_SPD 150
#define LANE 896
// how far ahead a car keeps clear, and how wide its lane is
#define NPC_GAP 2800
#define NPC_LAT 900
// steps waited before driving on anyway (two cars meeting at a crossing)
#define NPC_PATIENCE 60
int npcNX[20];
int npcNZ[20];
int npcDir[20];
int npcT[20];
int npcX[20];
int npcZ[20];
int npcA[20];
int npcWait[20];
int npcPaint[20];
int npcType[20];        // 0 a coupé, 1 a saloon, 2 a van

// --- people on the pavements: each walks round one block ---
#define NPEDS 60
#define PED_INSET 180
#define PED_STEP 26
int walkB[60];
int walkS[60];
int walkDir[60];
int walkX[60];
int walkZ[60];
int walkA[60];
int walkPhase[60];
int walkShirt[60];
int walkWoman[60];
int walkSkin[60];
int walkHair[60];
int walkLow[60];
int pedPhase = 0;

// --- the police: up to 4 cars, one per wanted star ---
#define NCOPS 4
#define COP_GAP 1200
#define BUST_D 1800
int copOn[4];
int copNX[4];
int copNZ[4];
int copDir[4];
int copT[4];
int copX[4];
int copZ[4];
int copA[4];
int copWait[4];
int wanted = 0;
int calmT = 0;        // steps without a police car near: a star goes at 300
int crimeT = 0;       // steps before another crash counts
int bustT = 0;        // steps a police car has been at you
int bannerT = 0;      // steps of the BUSTED banner left
// --- shop fronts and café terraces ---
// A lot's street side as a frame: shFace is the wall's x (axis 0) or z (axis 1),
// shOut the outward sign, shA0 and shLen the wall's extent along it, shGap the
// distance from the wall to the outer edge of the pavement, all 24.8.
int shAxis = 0;
int shFace = 0;
int shOut = 0;
int shA0 = 0;
int shLen = 0;
int shGap = 0;

void setShop(int i, int wx, int wz) {
  int l;
  l = i % 4;
  shAxis = lotSide[i];
  if (shAxis == 0) {
    shOut = 0 - 1;
    shFace = wx + lotX0[i] * 256;
    shGap = lotX0[i] * 256;
    if ((l & 1) == 1) {
      shOut = 1;
      shFace = wx + lotX1[i] * 256;
      shGap = PAD - lotX1[i] * 256;
    }
    shA0 = wz + lotZ0[i] * 256;
    shLen = (lotZ1[i] - lotZ0[i]) * 256;
  } else {
    shOut = 0 - 1;
    shFace = wz + lotZ0[i] * 256;
    shGap = lotZ0[i] * 256;
    if (l >= 2) {
      shOut = 1;
      shFace = wz + lotZ1[i] * 256;
      shGap = PAD - lotZ1[i] * 256;
    }
    shA0 = wx + lotX0[i] * 256;
    shLen = (lotX1[i] - lotX0[i]) * 256;
  }
}

// Table k of the café on lot i: two chairs either side along the wall, the
// table, and a parasol when it stands clear of the awning.
int tabA = 0;
int tabD = 0;

void tableAt(int i, int k) {
  tabA = (shLen * (k + 1)) / 4;
  tabD = shGap - 614;
}

// 1 when a circle at (x, z) touches the terrace of the café on lot i.
int onTerrace(int i, int wx, int wz, int x, int z, int r) {
  int a0;
  int a1;
  int d0;
  int d1;
  int u;
  int v;
  setShop(i, wx, wz);
  a0 = shLen / 4 - 400 - r;
  a1 = (shLen * 3) / 4 + 400 + r;
  tableAt(i, 0);
  d0 = tabD - 300 - r;
  d1 = tabD + 300 + r;
  if (shAxis == 0) {
    u = z - shA0;
    v = (x - shFace) * shOut;
  } else {
    u = x - shA0;
    v = (z - shFace) * shOut;
  }
  if (u < a0) return 0;
  if (u > a1) return 0;
  if (v < d0) return 0;
  if (v > d1) return 0;
  return 1;
}

int hitWhat = 0;      // what blocked() met: 1 a car of the traffic, 2 the police
int flash = 0;        // the light bars, every few frames

// The block under (x, z).
int blockAt(int x, int z) {
  return (z / PITCH) * 16 + x / PITCH;
}

// 1 when a circle of radius r at (x, z) is in the water, outside the city,
// inside a building or on one of the cars of the traffic.
int blocked(int x, int z, int r) {
  int bx;
  int bz;
  int b;
  int i;
  int wx;
  int wz;
  if (x - r < CITY_MIN) return 1;
  if (x + r > CITY_MAX) return 1;
  if (z - r < CITY_MIN) return 1;
  if (z + r > CITY_MAX) return 1;
  if (x - r < PITCH - ROAD_HALF) return 1;   // the waterfront column
  hitWhat = 0;
  for (int k = 0; k < NCARS; k++) {
    bx = (x - npcX[k]) / 64;
    bz = (z - npcZ[k]) / 64;
    b = (r + CAR_R) / 64;
    if (bx * bx + bz * bz < b * b) {
      hitWhat = 1;
      return 1;
    }
  }
  for (int k = 0; k < NCOPS; k++) {
    if (copOn[k] == 1) {
      bx = (x - copX[k]) / 64;
      bz = (z - copZ[k]) / 64;
      b = (r + CAR_R) / 64;
      if (bx * bx + bz * bz < b * b) {
        hitWhat = 2;
        return 1;
      }
    }
  }
  for (int k = 0; k < 4; k++) {
    bx = x - r;
    if ((k & 1) == 1) bx = x + r;
    bz = z - r;
    if (k > 1) bz = z + r;
    bx = bx / PITCH;
    bz = bz / PITCH;
    if (bx >= 0) {
      if (bx < CITY_N) {
        if (bz >= 0) {
          if (bz < CITY_N) {
            b = bz * 16 + bx;
            if (blkType[b] == 0) {
              wx = bx * PITCH + ROAD_HALF;
              wz = bz * PITCH + ROAD_HALF;
              for (int l = 0; l < 4; l++) {
                i = b * 4 + l;
                if (lotShop[i] == 2) {
                  if (onTerrace(i, wx, wz, x, z, r) == 1) return 1;
                }
                if (lotH[i] > 0) {
                  if (x + r > wx + lotX0[i] * 256) {
                    if (x - r < wx + lotX1[i] * 256) {
                      if (z + r > wz + lotZ0[i] * 256) {
                        if (z - r < wz + lotZ1[i] * 256) return 1;
                      }
                    }
                  }
                }
              }
            }
          }
        }
      }
    }
  }
  return 0;
}

// Heading wrapped to 0..1023.
int wrapA(int a) {
  return a & 1023;
}

// One 30 Hz step of the car from the held keys.
void driveStep() {
  int s;
  int c;
  int nx;
  int nz;
  int turn;
  int grip;
  int diff;
  int last;
  int steer;
  last = carSpd;
  braking = 0;
  if (keyDown(KEY_BRAKE) != 0) braking = 1;
  if (keyDown(KEY_DOWN) != 0) {
    if (carSpd > 0) braking = 1;
  }
  if (keyDown(KEY_UP) != 0) {
    carSpd = carSpd + CAR_ACC;
  } else {
    if (keyDown(KEY_DOWN) != 0) {
      if (carSpd > 0) {
        carSpd = carSpd - CAR_BRAKE;
        if (carSpd < 0) carSpd = 0;
      } else {
        carSpd = carSpd - CAR_ACC;
      }
    } else {
      if (carSpd > 0) {
        carSpd = carSpd - CAR_DRAG;
        if (carSpd < 0) carSpd = 0;
      }
      if (carSpd < 0) {
        carSpd = carSpd + CAR_DRAG;
        if (carSpd > 0) carSpd = 0;
      }
    }
  }
  if (keyDown(KEY_BRAKE) != 0) {
    if (carSpd > 0) {
      carSpd = carSpd - CAR_BRAKE * 2;
      if (carSpd < 0) carSpd = 0;
    }
    if (carSpd < 0) {
      carSpd = carSpd + CAR_BRAKE * 2;
      if (carSpd > 0) carSpd = 0;
    }
  }
  if (carSpd > CAR_MAX) carSpd = CAR_MAX;
  if (carSpd < 0 - CAR_REV) carSpd = 0 - CAR_REV;
  // steering turns faster with speed, and the other way when reversing
  turn = (CAR_TURN * carSpd) / CAR_MAX;
  if (carSpd > 0) {
    if (turn < 3) turn = 3;
  }
  if (carSpd == 0) turn = 0;
  // the handbrake at speed swings the tail round
  if (keyDown(KEY_BRAKE) != 0) {
    if (carSpd > 250) turn = (turn * 5) / 3;
  }
  steer = 0;
  if (keyDown(KEY_LEFT) != 0) steer = 0 - 1;
  if (keyDown(KEY_RIGHT) != 0) steer = steer + 1;
  carA = wrapA(carA + steer * turn);
  // grip: the direction of travel follows the heading, slower at speed,
  // much slower on the handbrake; a slide scrubs speed off
  grip = 230 - (carSpd * 100) / CAR_MAX;
  if (keyDown(KEY_BRAKE) != 0) {
    if (carSpd > 250) grip = 40;
  }
  if (carSpd <= 0) grip = 256;
  diff = ((carA - carVA + 1536) & 1023) - 512;
  carVA = wrapA(carVA + (diff * grip) / 256);
  if (diff > 0) {
    if (diff > 4) carSpd = carSpd - diff / 10;
  } else {
    if (diff < 0 - 4) carSpd = carSpd + diff / 10;
  }
  if (diff > 160) carVA = carA;
  if (diff < 0 - 160) carVA = carA;
  // the body: squats when accelerating, dives when braking, leans out of a turn
  diff = (carSpd - last) * 6;
  if (diff > 80) diff = 80;
  if (diff < 0 - 80) diff = 0 - 80;
  bodyPitch = bodyPitch + (diff - bodyPitch) / 4;
  bodyRoll = bodyRoll + (steer * ((carSpd * 24) / CAR_MAX) * 8 - bodyRoll) / 4;
  s = sinT[carVA];
  c = sinT[(carVA + 256) & 1023];
  nx = carX + (s * carSpd) / 4096;
  nz = carZ + (c * carSpd) / 4096;
  if (blocked(nx, nz, CAR_R) == 0) {
    carX = nx;
    carZ = nz;
  } else {
    // into a car at speed: a crime (one every two seconds at most)
    if (hitWhat != 0) {
      if (crimeT == 0) {
        if (carSpd > 200) crimeT = 60;
        if (carSpd < 0 - 200) crimeT = 60;
        if (crimeT == 60) {
          if (wanted < 5) wanted++;
        }
      }
    }
    // slide along the wall when one axis is free, else bounce back
    if (blocked(nx, carZ, CAR_R) == 0) {
      carX = nx;
      carSpd = (carSpd * 3) / 4;
    } else {
      if (blocked(carX, nz, CAR_R) == 0) {
        carZ = nz;
        carSpd = (carSpd * 3) / 4;
      } else {
        carSpd = 0 - carSpd / 4;
      }
    }
    carVA = carA;
  }
}

// One 30 Hz step on foot.
void walkStep() {
  int s;
  int c;
  int nx;
  int nz;
  int step;
  if (keyDown(KEY_LEFT) != 0) pedA = wrapA(pedA - WALK_TURN);
  if (keyDown(KEY_RIGHT) != 0) pedA = wrapA(pedA + WALK_TURN);
  step = 0;
  if (keyDown(KEY_UP) != 0) step = WALK_STEP;
  if (keyDown(KEY_DOWN) != 0) step = 0 - WALK_STEP / 2;
  if (step != 0) {
    pedPhase++;
    s = sinT[pedA];
    c = sinT[(pedA + 256) & 1023];
    nx = pedX + (s * step) / 4096;
    nz = pedZ + (c * step) / 4096;
    if (blocked(nx, pedZ, PED_R) == 0) pedX = nx;
    if (blocked(pedX, nz, PED_R) == 0) pedZ = nz;
  }
}

// Getting out puts the person beside the driver's door; getting in needs
// the car within a few steps and stopped.
void enterOrExit() {
  int s;
  int c;
  int dx;
  int dz;
  if (driving == 1) {
    if (carSpd > 40) return;
    if (carSpd < 0 - 40) return;
    s = sinT[carA];
    c = sinT[(carA + 256) & 1023];
    // the left side: minus the right vector (cos, -sin)
    pedX = carX - (c * 896) / 4096;
    pedZ = carZ + (s * 896) / 4096;
    pedA = carA;
    if (blocked(pedX, pedZ, PED_R) == 1) {
      pedX = carX + (c * 896) / 4096;
      pedZ = carZ - (s * 896) / 4096;
    }
    carSpd = 0;
    driving = 0;
  } else {
    dx = (pedX - carX) / 256;
    dz = (pedZ - carZ) / 256;
    if (dx * dx + dz * dz <= ENTER_D2) driving = 1;
  }
}

// The camera from the view: behind the car (near or far, higher) or at its
// bonnet; behind the person on foot. The heading follows with a little lag.
void placeCamera() {
  int tx;
  int tz;
  int ta;
  int d;
  int diff;
  int s;
  int c;
  if (driving == 1) {
    tx = carX;
    tz = carZ;
    ta = carA;
  } else {
    tx = pedX;
    tz = pedZ;
    ta = pedA;
  }
  diff = ((ta - camA + 1536) & 1023) - 512;
  camA = wrapA(camA + diff / 3);
  if (diff > 0) {
    if (diff < 3) camA = ta;
  }
  if (diff < 0) {
    if (diff > 0 - 3) camA = ta;
  }
  d = 3584;
  camH = 1792;
  if (view == 1) {
    d = 6400;
    camH = 3072;
  }
  if (view == 2) {
    d = 0 - 1280;
    camH = 800;
  }
  if (driving == 0) {
    // on foot: over the shoulder, farther back, or at eye height
    d = 1792;
    camH = 1280;
    if (view == 1) {
      d = 3584;
      camH = 2304;
    }
    if (view == 2) {
      d = 0 - 128;
      camH = 860;
    }
  } else {
    // the chase cameras drop back as the car speeds up
    if (view < 2) {
      if (carSpd > 0) d = d + carSpd * 2;
    }
  }
  s = sinT[camA];
  c = sinT[(camA + 256) & 1023];
  camX = tx - (s * d) / 4096;
  camZ = tz - (c * d) / 4096;
}

// Heading of a street direction.
int dirA(int d) {
  if (d == 0) return 256;
  if (d == 1) return 0;
  if (d == 2) return 768;
  return 512;
}

int dirX(int d) {
  if (d == 0) return 1;
  if (d == 2) return 0 - 1;
  return 0;
}

int dirZ(int d) {
  if (d == 1) return 1;
  if (d == 3) return 0 - 1;
  return 0;
}

// 1 when there is a street crossing at (kx, kz).
int nodeOk(int kx, int kz) {
  if (kx < 1) return 0;
  if (kx > 15) return 0;
  if (kz < 1) return 0;
  if (kz > 15) return 0;
  return 1;
}

// Car k on its way: the lane to the right of the street's middle.
// --- traffic lights ---
// Every crossing runs a 20-second cycle, staggered from crossing to crossing:
// green 8 s, amber 2 s, then red 10 s while the other street has its turn.
// axis 0: travelling along x, 1: along z. Returns 0 green, 1 amber, 2 red.
#define LIGHT_CYCLE 600
#define STOP_LINE 2300
int lightT = 0;

int lightOf(int nx, int nz, int axis) {
  int p;
  p = (lightT + ((nx * 7 + nz * 13) % 20) * 30) % LIGHT_CYCLE;
  if (axis == 1) p = (p + 300) % LIGHT_CYCLE;
  if (p < 240) return 0;
  if (p < 300) return 1;
  return 2;
}

void placeNpc(int k) {
  int fx;
  int fz;
  fx = dirX(npcDir[k]);
  fz = dirZ(npcDir[k]);
  npcX[k] = npcNX[k] * PITCH + fx * npcT[k] + fz * LANE;
  npcZ[k] = npcNZ[k] * PITCH + fz * npcT[k] - fx * LANE;
}

// At a crossing: straight on half the time, else left or right; never
// back the way it came unless it is the only street.
void chooseDir(int k) {
  int d;
  int r;
  int t;
  int c;
  d = npcDir[k];
  r = rnd(4);
  for (int i = 0; i < 4; i++) {
    t = d;
    c = (r + i) & 3;
    if (c == 2) t = (d + 1) & 3;
    if (c == 3) t = (d + 3) & 3;
    if (nodeOk(npcNX[k] + dirX(t), npcNZ[k] + dirZ(t)) == 1) {
      npcDir[k] = t;
      return;
    }
  }
  npcDir[k] = (d + 2) & 3;
}

// 1 when (ox, oz) is in car k's lane, closer ahead than NPC_GAP.
int inFront(int k, int ox, int oz) {
  int vx;
  int vz;
  int fx;
  int fz;
  int ahead;
  int side;
  fx = dirX(npcDir[k]);
  fz = dirZ(npcDir[k]);
  vx = ox - npcX[k];
  vz = oz - npcZ[k];
  ahead = vx * fx + vz * fz;
  side = vx * fz - vz * fx;
  if (side < 0) side = 0 - side;
  if (ahead <= 0) return 0;
  if (ahead >= NPC_GAP) return 0;
  if (side >= NPC_LAT) return 0;
  return 1;
}

// One step of the traffic: a car waits while something is in front of it
// (another car, the player's car, the player on foot), turning toward its
// street's heading as it goes.
void trafficStep() {
  int stop;
  int diff;
  int ax;
  int red;
  lightT++;
  for (int k = 0; k < NCARS; k++) {
    // at the stop line on amber or red: wait (without losing patience)
    red = 0;
    if (npcT[k] <= PITCH - STOP_LINE) {
      if (npcT[k] + NPC_SPD > PITCH - STOP_LINE) {
        ax = 1;
        if (dirX(npcDir[k]) != 0) ax = 0;
        if (lightOf(npcNX[k] + dirX(npcDir[k]), npcNZ[k] + dirZ(npcDir[k]), ax) != 0) red = 1;
      }
    }
    stop = inFront(k, carX, carZ);
    if (driving == 0) {
      if (inFront(k, pedX, pedZ) == 1) stop = 1;
    }
    for (int j = 0; j < NCARS; j++) {
      if (j != k) {
        if (inFront(k, npcX[j], npcZ[j]) == 1) stop = 1;
      }
    }
    if (stop == 1) {
      npcWait[k] = npcWait[k] + 1;
      if (npcWait[k] > NPC_PATIENCE) stop = 0;
    }
    if (red == 1) {
      stop = 1;
      if (npcWait[k] == 0) npcWait[k] = 1;
    }
    if (stop == 0) {
      npcWait[k] = 0;
      npcT[k] = npcT[k] + NPC_SPD;
      if (npcT[k] >= PITCH) {
        npcT[k] = npcT[k] - PITCH;
        npcNX[k] = npcNX[k] + dirX(npcDir[k]);
        npcNZ[k] = npcNZ[k] + dirZ(npcDir[k]);
        chooseDir(k);
      }
      placeNpc(k);
    }
    diff = ((dirA(npcDir[k]) - npcA[k] + 1536) & 1023) - 512;
    if (diff > 48) diff = 48;
    if (diff < 0 - 48) diff = 0 - 48;
    npcA[k] = wrapA(npcA[k] + diff);
  }
}

// Into a crossing on red, at speed: $25 (once a crossing).
void redLightStep() {
  int nx;
  int nz;
  int in;
  int ax;
  int s;
  int c;
  nx = (carX + PITCH / 2) / PITCH;
  nz = (carZ + PITCH / 2) / PITCH;
  in = 0;
  if (carX > nx * PITCH - ROAD_HALF) {
    if (carX < nx * PITCH + ROAD_HALF) {
      if (carZ > nz * PITCH - ROAD_HALF) {
        if (carZ < nz * PITCH + ROAD_HALF) in = 1;
      }
    }
  }
  if (in == 1) {
    if (lastCross == 0) {
      s = sinT[carVA];
      if (s < 0) s = 0 - s;
      c = sinT[(carVA + 256) & 1023];
      if (c < 0) c = 0 - c;
      ax = 1;
      if (s > c) ax = 0;
      if (carSpd > 100) {
        if (lightOf(nx, nz, ax) == 2) {
          cash = cash + 25;
          killT = 45;
          popAmt = 25;
          popRed = 1;
        }
      }
    }
  }
  lastCross = in;
}

// Person k: its place on the loop round its block's pavement.
void placeWalker(int k) {
  int x0;
  int z0;
  int w;
  int s;
  int a;
  w = PAD - 2 * PED_INSET;
  x0 = (walkB[k] % 16) * PITCH + ROAD_HALF + PED_INSET;
  z0 = (walkB[k] / 16) * PITCH + ROAD_HALF + PED_INSET;
  s = walkS[k];
  if (s < w) {
    walkX[k] = x0 + s;
    walkZ[k] = z0;
    a = 256;
  } else {
    if (s < 2 * w) {
      walkX[k] = x0 + w;
      walkZ[k] = z0 + s - w;
      a = 0;
    } else {
      if (s < 3 * w) {
        walkX[k] = x0 + w - (s - 2 * w);
        walkZ[k] = z0 + w;
        a = 768;
      } else {
        walkX[k] = x0;
        walkZ[k] = z0 + w - (s - 3 * w);
        a = 512;
      }
    }
  }
  if (walkDir[k] < 0) a = a + 512;
  walkA[k] = wrapA(a);
}

// One step of the people: on round their loop, now and then turning back.
void walkersStep() {
  int w4;
  w4 = 4 * (PAD - 2 * PED_INSET);
  for (int k = 0; k < NPEDS; k++) {
    walkS[k] = walkS[k] + walkDir[k] * PED_STEP;
    if (walkS[k] < 0) walkS[k] = walkS[k] + w4;
    if (walkS[k] >= w4) walkS[k] = walkS[k] - w4;
    if (rnd(500) == 0) walkDir[k] = 0 - walkDir[k];
    walkPhase[k] = walkPhase[k] + 1;
    placeWalker(k);
  }
}

int carPaints[8];
int shirtPaints[12];

void dressWalker(int k) {
  int h;
  walkWoman[k] = lookRnd(2);
  h = lookRnd(5);
  walkSkin[k] = 23;
  if (h > 0) walkSkin[k] = 31 + h;
  h = lookRnd(6);
  walkHair[k] = 29;
  if (h > 0) walkHair[k] = 35 + h;
  if (h == 5) {
    if (walkWoman[k] == 0) walkHair[k] = walkSkin[k];
  }
  h = lookRnd(6);
  if (walkWoman[k] == 0) {
    walkLow[k] = 28;
    if (h == 1) walkLow[k] = 19;
    if (h == 2) walkLow[k] = 8;
    if (h == 3) walkLow[k] = 15;
    if (h == 4) walkLow[k] = 31;
  } else {
    walkLow[k] = 24 + h % 4;
    if (h == 4) walkLow[k] = 19;
    if (h == 5) walkLow[k] = 28;
  }
}

// The cars and people at the start, from the city's seed.
void initActors() {
  int b;
  carPaints[0] = 20;
  carPaints[1] = 5;
  carPaints[2] = 19;
  carPaints[3] = 12;
  carPaints[4] = 7;
  carPaints[5] = 16;
  carPaints[6] = 15;
  carPaints[7] = 14;
  shirtPaints[0] = 22;
  shirtPaints[1] = 20;
  shirtPaints[2] = 7;
  shirtPaints[3] = 15;
  shirtPaints[4] = 12;
  shirtPaints[5] = 19;
  shirtPaints[6] = 13;
  shirtPaints[7] = 14;
  shirtPaints[8] = 24;
  shirtPaints[9] = 25;
  shirtPaints[10] = 27;
  shirtPaints[11] = 30;
  // half of them within three blocks of the start, the others anywhere
  for (int k = 0; k < NCARS; k++) {
    npcNX[k] = 1 + rnd(15);
    npcNZ[k] = 1 + rnd(15);
    if (k < NCARS / 2) {
      npcNX[k] = carX / PITCH - 3 + rnd(7);
      npcNZ[k] = carZ / PITCH - 3 + rnd(7);
      if (npcNX[k] < 1) npcNX[k] = 1;
      if (npcNZ[k] < 1) npcNZ[k] = 1;
      if (npcNX[k] > 15) npcNX[k] = 15;
      if (npcNZ[k] > 15) npcNZ[k] = 15;
    }
    npcDir[k] = rnd(4);
    if (nodeOk(npcNX[k] + dirX(npcDir[k]), npcNZ[k] + dirZ(npcDir[k])) == 0) npcDir[k] = (npcDir[k] + 2) & 3;
    npcT[k] = rnd(PITCH);
    npcWait[k] = 0;
    npcPaint[k] = carPaints[rnd(8)];
    npcType[k] = k % 3;
    placeNpc(k);
    npcA[k] = dirA(npcDir[k]);
  }
  for (int k = 0; k < NPEDS; k++) {
    b = 17 + rnd(222);
    if (k < NPEDS / 2) {
      b = blockAt(carX, carZ) + (rnd(7) - 3) * 16 + rnd(7) - 3;
      if (b < 17) b = 17;
      if (b > 238) b = 238;
    }
    if (blkType[b] == 2) b = b + 1;
    walkB[k] = b;
    walkS[k] = rnd(4 * (PAD - 2 * PED_INSET));
    walkDir[k] = 1;
    if (rnd(2) == 0) walkDir[k] = 0 - 1;
    walkPhase[k] = rnd(20);
    walkShirt[k] = shirtPaints[rnd(12)];
    dressWalker(k);
    placeWalker(k);
  }
}

// --- the police ---
// Where the player is: in the car or on foot.
int plX() {
  if (driving == 1) return carX;
  return pedX;
}

int plZ() {
  if (driving == 1) return carZ;
  return pedZ;
}

void placeCop(int i) {
  int fx;
  int fz;
  fx = dirX(copDir[i]);
  fz = dirZ(copDir[i]);
  copX[i] = copNX[i] * PITCH + fx * copT[i] + fz * LANE;
  copZ[i] = copNZ[i] * PITCH + fz * copT[i] - fx * LANE;
}

// At a crossing a police car takes the street that brings it nearest the
// player, back included.
void copChooseDir(int i) {
  int best;
  int bestD;
  int nx;
  int nz;
  int dx;
  int dz;
  int d;
  best = copDir[i];
  bestD = 2000000000;
  for (int t = 0; t < 4; t++) {
    nx = copNX[i] + dirX(t);
    nz = copNZ[i] + dirZ(t);
    if (nodeOk(nx, nz) == 1) {
      dx = (nx * PITCH - plX()) / 256;
      dz = (nz * PITCH - plZ()) / 256;
      d = dx * dx + dz * dz;
      // going back counts a little farther, so it is not done for nothing
      if (t == ((copDir[i] + 2) & 3)) d = d + 400;
      if (d < bestD) {
        bestD = d;
        best = t;
      }
    }
  }
  copDir[i] = best;
}

// A police car appears at a crossing four or five blocks from the player.
void spawnCop(int i) {
  int px;
  int pz;
  int r;
  px = plX() / PITCH;
  pz = plZ() / PITCH;
  r = rnd(4);
  copNX[i] = px + 4 + rnd(2);
  copNZ[i] = pz - 2 + rnd(5);
  if (r == 1) {
    copNX[i] = px - 4 - rnd(2);
  }
  if (r == 2) {
    copNX[i] = px - 2 + rnd(5);
    copNZ[i] = pz + 4 + rnd(2);
  }
  if (r == 3) {
    copNX[i] = px - 2 + rnd(5);
    copNZ[i] = pz - 4 - rnd(2);
  }
  if (copNX[i] < 1) copNX[i] = 1;
  if (copNX[i] > 15) copNX[i] = 15;
  if (copNZ[i] < 1) copNZ[i] = 1;
  if (copNZ[i] > 15) copNZ[i] = 15;
  copDir[i] = 0;
  copT[i] = 0;
  copWait[i] = 0;
  copChooseDir(i);
  placeCop(i);
  copA[i] = dirA(copDir[i]);
  copOn[i] = 1;
}

// 1 when (ox, oz) is in police car i's lane, close ahead.
int copInFront(int i, int ox, int oz) {
  int vx;
  int vz;
  int fx;
  int fz;
  int ahead;
  int side;
  fx = dirX(copDir[i]);
  fz = dirZ(copDir[i]);
  vx = ox - copX[i];
  vz = oz - copZ[i];
  ahead = vx * fx + vz * fz;
  side = vx * fz - vz * fx;
  if (side < 0) side = 0 - side;
  if (ahead <= 0) return 0;
  if (ahead >= COP_GAP) return 0;
  if (side >= NPC_LAT) return 0;
  return 1;
}

// The police: as many cars as stars (4 at most), faster with each star;
// they keep behind the traffic for a moment, stop at the player, and bust
// a player who stays slow next to one for two seconds. A star goes after
// ten seconds with no police car near.
void policeStep() {
  int want;
  int spd;
  int stop;
  int near;
  int diff;
  int dx;
  int dz;
  int pspd;
  want = wanted;
  if (want > NCOPS) want = NCOPS;
  for (int i = 0; i < NCOPS; i++) {
    if (i < want) {
      if (copOn[i] == 0) spawnCop(i);
    } else {
      copOn[i] = 0;
    }
  }
  spd = 220 + wanted * 40;
  near = 0;
  pspd = 0;
  if (driving == 1) {
    pspd = carSpd;
    if (pspd < 0) pspd = 0 - pspd;
  }
  for (int i = 0; i < NCOPS; i++) {
    if (copOn[i] == 1) {
      dx = (copX[i] - plX()) / 256;
      dz = (copZ[i] - plZ()) / 256;
      if (dx * dx + dz * dz < 900) near = 1;
      if (dx * dx + dz * dz < (BUST_D / 256) * (BUST_D / 256)) {
        if (pspd < 60) near = 2;
      }
      stop = copInFront(i, plX(), plZ());
      for (int k = 0; k < NCARS; k++) {
        if (copInFront(i, npcX[k], npcZ[k]) == 1) stop = 1;
      }
      if (stop == 1) {
        copWait[i] = copWait[i] + 1;
        if (copWait[i] > 30) stop = 0;
      }
      if (copInFront(i, plX(), plZ()) == 1) stop = 1;
      if (stop == 0) {
        copWait[i] = 0;
        copT[i] = copT[i] + spd;
        if (copT[i] >= PITCH) {
          copT[i] = copT[i] - PITCH;
          copNX[i] = copNX[i] + dirX(copDir[i]);
          copNZ[i] = copNZ[i] + dirZ(copDir[i]);
          copChooseDir(i);
        }
        placeCop(i);
      }
      diff = ((dirA(copDir[i]) - copA[i] + 1536) & 1023) - 512;
      if (diff > 64) diff = 64;
      if (diff < 0 - 64) diff = 0 - 64;
      copA[i] = wrapA(copA[i] + diff);
    }
  }
  if (wanted > 0) {
    if (near == 0) {
      calmT++;
      if (calmT >= 300) {
        wanted--;
        calmT = 0;
      }
    } else {
      calmT = 0;
    }
  }
  if (near == 2) {
    bustT++;
  } else {
    bustT = 0;
  }
  if (bustT > 60) {
    // busted: back to the start, no stars, no police
    bannerT = 90;
    bustT = 0;
    bustedNow = 1;
    wanted = 0;
    calmT = 0;
    for (int i = 0; i < NCOPS; i++) copOn[i] = 0;
    driving = 1;
    carX = 111462;
    carZ = 82944;
    carA = 0;
    carVA = 0;
    carSpd = 0;
  }
}

// A person the car runs into at speed is knocked down: a star, and the
// person walks on later round another block, far away.
void runOverStep() {
  int dx;
  int dz;
  int r;
  int s;
  if (driving == 0) return;
  s = carSpd;
  if (s < 0) s = 0 - s;
  if (s < 60) return;
  r = (CAR_R + PED_R) / 64;
  for (int k = 0; k < NPEDS; k++) {
    dx = (walkX[k] - carX) / 64;
    dz = (walkZ[k] - carZ) / 64;
    if (dx * dx + dz * dz < r * r) {
      if (wanted < 5) wanted++;
      cash = cash + 50;
      killT = 45;
      popAmt = 50;
      popRed = 0;
      walkB[k] = 17 + rnd(222);
      if (blkType[walkB[k]] == 2) walkB[k] = walkB[k] + 1;
      placeWalker(k);
    }
  }
}

// One 30 Hz step: the keys pressed once (get in or out, the view), then
// the car or the person, then the camera.

// ===== 7b. MISSIONS =====
// A green marker on a street starts a mission: drive or walk into it. Three
// kinds take turns: a taxi ride (pick a passenger up, stop at their
// destination in time), four checkpoints against the clock, and a getaway
// (three stars, lose them). Missions pay; a bust fails the mission and costs.
int mState = 0;        // 0 waiting at the start marker, 1 running
int mKind = 0;         // 0 taxi, 1 checkpoints, 2 getaway
int mNext = 0;
int mStep = 0;         // taxi: 0 pick up, 1 drive; checkpoints: done so far
int mTime = 0;         // steps left, 0 = no limit
int mPay = 0;
int mX = 0;            // the start marker, then the current target
int mZ = 0;
int mBX = 0;           // the block of the current target
int mBZ = 0;
int pasWoman = 0;      // the passenger's looks
int pasSkin = 23;
int pasHair = 29;
int pasShirt = 22;
int pasLow = 28;
int msgT = 0;          // a big message: 0 passed, 1 failed
int msgKind = 0;
int msgCash = 0;
int mSeed = 777;

int mRnd(int n) {
  mSeed = mSeed * 1103515245 + 12345;
  return ((mSeed / 65536) & 32767) % n;
}

// A point on the street along the north side of block (bx, bz): in the
// middle of the road, or on the block's pavement (side 1).
void mPoint(int bx, int bz, int side) {
  mBX = bx;
  mBZ = bz;
  mX = bx * PITCH + PITCH / 2;
  mZ = bz * PITCH;
  if (side == 1) mZ = mZ + ROAD_HALF + 420;
}

// A new target 2 to 4 blocks (in each direction at most) from the last one.
void mHop(int side) {
  int bx;
  int bz;
  bx = mBX + mRnd(5) - 2;
  bz = mBZ + mRnd(5) - 2;
  if (mRnd(2) == 0) {
    if (bx >= mBX) bx = bx + 2;
    if (bx < mBX) bx = bx - 2;
  } else {
    if (bz >= mBZ) bz = bz + 2;
    if (bz < mBZ) bz = bz - 2;
  }
  if (bx < 2) bx = 2 + mRnd(3);
  if (bx > 14) bx = 14 - mRnd(3);
  if (bz < 2) bz = 2 + mRnd(3);
  if (bz > 14) bz = 14 - mRnd(3);
  mPoint(bx, bz, side);
}

int isqrtM(int n) {
  int r;
  r = 0;
  while ((r + 1) * (r + 1) <= n) r++;
  return r;
}

// Distance in whole units from the player to the target.
int mDist() {
  int dx;
  int dz;
  dx = (plX() - mX) / 256;
  dz = (plZ() - mZ) / 256;
  return isqrtM(dx * dx + dz * dz);
}

void mEnd(int ok) {
  msgT = 120;
  msgKind = 1 - ok;
  msgCash = 0;
  if (ok == 1) {
    cash = cash + mPay;
    msgCash = mPay;
  }
  mState = 0;
  mNext = (mNext + 1) % 3;
  mPoint(blockAt(plX(), plZ()) % 16, blockAt(plX(), plZ()) / 16, 0);
  mHop(0);
}

void mBegin() {
  int b;
  mState = 1;
  mKind = mNext;
  mStep = 0;
  mTime = 0;
  if (mKind == 0) {
    pasWoman = mRnd(2);
    pasSkin = 23;
    b = mRnd(5);
    if (b > 0) pasSkin = 31 + b;
    pasHair = 36 + mRnd(4);
    pasShirt = 20 + mRnd(3) * 2;
    pasLow = 24 + mRnd(4);
    mHop(1);
    mTime = 30 * 40;
  }
  if (mKind == 1) {
    mHop(0);
    mTime = 30 * 30;
    mPay = 300;
  }
  if (mKind == 2) {
    if (wanted < 3) wanted = 3;
    mPay = 500;
  }
}

void missionStep() {
  int d;
  int s;
  if (msgT > 0) msgT--;
  if (killT > 0) killT--;
  if (bustedNow == 1) {
    bustedNow = 0;
    cash = cash - 100;
    if (cash < 0) cash = 0;
    if (mState == 1) mEnd(0);
    return;
  }
  d = mDist();
  if (mState == 0) {
    if (d < 6) mBegin();
    return;
  }
  if (mTime > 0) {
    mTime--;
    if (mTime == 0) {
      mEnd(0);
      return;
    }
  }
  s = carSpd;
  if (s < 0) s = 0 - s;
  if (mKind == 0) {
    // stopped next to the passenger, then at their destination
    if (driving == 1) {
      if (s < 60) {
        if (d < 12) {
          if (mStep == 0) {
            mStep = 1;
            mHop(1);
            mHop(1);
            d = mDist();
            mPay = 100 + d * 2;
            mTime = 30 * (15 + d / 6);
          } else {
            mEnd(1);
          }
        }
      }
    }
  }
  if (mKind == 1) {
    if (d < 9) {
      mStep++;
      if (mStep == 4) {
        mEnd(1);
      } else {
        mHop(0);
        mTime = mTime + 30 * 12;
      }
    }
  }
  if (mKind == 2) {
    if (wanted == 0) mEnd(1);
  }
}

void update() {
  int k;
  // while BUSTED shows, nothing moves and no key counts
  if (bannerT > 0) {
    bannerT--;
    placeCamera();
    return;
  }
  k = keyDown(KEY_ENTER);
  if (k != 0) {
    if (lastEnter == 0) enterOrExit();
  }
  lastEnter = k;
  k = keyDown(KEY_VIEW);
  if (k != 0) {
    if (lastView == 0) {
      view = view + 1;
      if (view == 3) view = 0;
      initRows();
    }
  }
  lastView = k;
  // W: one more star, to try the police
  k = keyDown(KEY_WANTED);
  if (k != 0) {
    if (lastWanted == 0) {
      if (wanted < 5) wanted++;
    }
  }
  lastWanted = k;
  // T: three hours later
  k = keyDown(KEY_TIME);
  if (k != 0) {
    if (lastTime == 0) {
      clockMin = (clockMin + 180) % 1440;
      relight();
    }
  }
  lastTime = k;
  if (crimeT > 0) crimeT--;
  if (driving == 1) {
    driveStep();
    redLightStep();
  } else {
    walkStep();
  }
  trafficStep();
  walkersStep();
  runOverStep();
  policeStep();
  missionStep();
  clockStep();
  placeCamera();
}

// ===== 8. DRAWING THE CAR AND THE PERSON =====
int owx[4];
int owz[4];

// One box of a mesh at (cx, cz) turned by heading a: the faces turned to
// the camera, then the top when the camera is above it.
void drawOBox(int cx, int cz, int a, int x0, int x1, int z0, int z1) {
  int s;
  int c;
  int lx;
  int lz;
  s = sinT[a];
  c = sinT[(a + 256) & 1023];
  for (int i = 0; i < 4; i++) {
    lx = x0;
    if (i == 1) lx = x1;
    if (i == 2) lx = x1;
    lz = z0;
    if (i >= 2) lz = z1;
    owx[i] = cx + (lx * c + lz * s) / 4096;
    owz[i] = cz + (lz * c - lx * s) / 4096;
    toCam(owx[i], owz[i]);
    bcx[i] = tX;
    bcz[i] = tZ;
  }
  // the top, then left (-right), front (+forward), right (+right), back (normal -forward)
  if (camH > curY1) {
    for (int i = 0; i < 4; i++) {
      ax[i] = bcx[i];
      az[i] = bcz[i];
    }
    flatCam(curY1, curCi, 0);
  }
  if ((camX - owx[3]) * (0 - c) + (camZ - owz[3]) * s > 0) drawWall(bcx[3], bcz[3], bcx[0], bcz[0], 4);
  if ((camX - owx[2]) * s + (camZ - owz[2]) * c > 0) drawWall(bcx[2], bcz[2], bcx[3], bcz[3], 2);
  if ((camX - owx[1]) * c + (camZ - owz[1]) * (0 - s) > 0) drawWall(bcx[1], bcz[1], bcx[2], bcz[2], 1);
  if ((camX - owx[0]) * (0 - s) + (camZ - owz[0]) * (0 - c) > 0) drawWall(bcx[0], bcz[0], bcx[1], bcz[1], 3);
}

int boxOrd[40];
int boxD[40];

int boxZ0[40];
int boxZ1[40];
int lightSwap = 0;
uint8_t recol[49];
int bodyP = 0;          // the body's pitch and roll for the next mesh (24.8 per unit): wheels stay down
int bodyR = 0;      // colour substitutions for the next meshes, identity by default

// Swing of the legs and arms, 24.8, from a walking phase (a triangle wave).
int swingOf(int phase) {
  int p;
  p = phase % 20;
  if (p >= 10) p = 20 - p;
  return (p - 5) * 15;
}

// A mesh (n boxes of 7 values) at (cx, cz) with heading a, its boxes drawn
// far to near: by the distance from the camera to their centres, height
// included, in quarter units (the parts of a mesh touch and stack).
// paint >= 0 replaces colours 20 (car paint) and 22 (shirt); swing moves
// the person's legs (boxes 0 to 3) and arms (6 to 9) forward and back.
void drawMesh(int *m, int n, int cx, int cz, int a, int paint, int swing) {
  int s;
  int c;
  int mx;
  int mz;
  int k;
  int go;
  int d;
  int dx;
  int dy;
  int dz;
  s = sinT[a];
  c = sinT[(a + 256) & 1023];
  for (int i = 0; i < n; i++) {
    boxZ0[i] = m[i * 7 + 2];
    boxZ1[i] = m[i * 7 + 3];
    if (swing != 0) {
      k = 0;
      if (i < 4) k = 1;
      if (i >= 6) {
        if (i < 10) k = 0 - 1;
      }
      if (m[i * 7] < 0) k = 0 - k;
      boxZ0[i] = boxZ0[i] + k * swing;
      boxZ1[i] = boxZ1[i] + k * swing;
    }
    mx = (m[i * 7] + m[i * 7 + 1]) / 2;
    mz = (boxZ0[i] + boxZ1[i]) / 2;
    dx = (cx + (mx * c + mz * s) / 4096 - camX) / 64;
    dz = (cz + (mz * c - mx * s) / 4096 - camZ) / 64;
    dy = ((m[i * 7 + 4] + m[i * 7 + 5]) / 2 - camH) / 64;
    d = dx * dx + dy * dy + dz * dz;
    k = i;
    go = 1;
    while (go == 1) {
      go = 0;
      if (k > 0) {
        if (boxD[k - 1] < d) {
          boxD[k] = boxD[k - 1];
          boxOrd[k] = boxOrd[k - 1];
          k--;
          go = 1;
        }
      }
    }
    boxD[k] = d;
    boxOrd[k] = i;
  }
  curStyle = 0 - 1;
  for (int k2 = n - 1; k2 >= 0; k2--) {
    k = boxOrd[k2] * 7;
    curY0 = m[k + 4];
    curY1 = m[k + 5];
    curCi = m[k + 6];
    if (curY0 > 0) {
      if (m[k] > 0 - 566) {
        if (m[k + 1] < 566) {
          d = ((m[k + 2] + m[k + 3]) * bodyP + (m[k] + m[k + 1]) * bodyR) / 512;
          curY0 = curY0 + d;
          curY1 = curY1 + d;
        }
      }
    }
    if (paint >= 0) {
      if (curCi == 20) curCi = paint;
      if (curCi == 22) curCi = paint;
    }
    curCi = recol[curCi];
    // a police car's light bar: red and blue change places
    if (lightSwap == 1) {
      if (curCi == 46) {
        curCi = 40;
      } else {
        if (curCi == 40) curCi = 46;
      }
    }
    drawOBox(cx, cz, a, m[k], m[k + 1], boxZ0[boxOrd[k2]], boxZ1[boxOrd[k2]]);
  }
}

// 1 when the camera is on the street side of the shop's wall.
int shopSeen() {
  if (shAxis == 0) {
    if ((camX - shFace) * shOut > 0) return 1;
  } else {
    if ((camZ - shFace) * shOut > 0) return 1;
  }
  return 0;
}

// A box in the shop's frame: a0..a1 along the wall, d0..d1 out from it,
// curY0, curY1 and curCi already set.
void fbox(int a0, int a1, int d0, int d1) {
  int p0;
  int p1;
  int q;
  p0 = shFace + shOut * d0;
  p1 = shFace + shOut * d1;
  if (p1 < p0) {
    q = p0;
    p0 = p1;
    p1 = q;
  }
  if (shAxis == 0) {
    drawBox(p0, shA0 + a0, p1, shA0 + a1);
  } else {
    drawBox(shA0 + a0, p0, shA0 + a1, p1);
  }
}

void fboxC(int a0, int a1, int d0, int d1, int y0, int y1) {
  curY0 = y0;
  curY1 = y1;
  fbox(a0, a1, d0, d1);
}

// The shop front of lot i: plinth, window, door, sign and awning; a café's
// awning is striped. lod 1 keeps the sign and the awning.
void drawShop(int i, int wx, int wz, int lod) {
  int L;
  int m;
  int w;
  int a;
  setShop(i, wx, wz);
  curStyle = 0 - 1;
  L = shLen;
  m = L / 2;
  if (lotShop[i] == 1) {
    curCi = lotAwn[i];
    fboxC(154, L - 154, 448, 486, 614, 806);
    fboxC(154, L - 154, 0, 486, 768, 806);
  } else {
    // five stripes, the awning's colour and cream
    w = (L - 308) / 5;
    for (int k = 4; k >= 0; k--) {
      curCi = lotAwn[i];
      if ((k & 1) == 1) curCi = 30;
      a = 154 + k * w;
      fboxC(a, a + w, 448, 486, 614, 806);
      fboxC(a, a + w, 0, 486, 768, 806);
    }
  }
  curCi = lotAwn[i];
  if (lotShop[i] == 2) curCi = 31;
  fboxC(77, L - 77, 0, 64, 845, 1126);
  if (lod == 0) {
    curCi = 10;
    fboxC(m - 205, m + 205, 0, 36, 26, 768);
    curCi = 11;
    fboxC(154, L - 154, 0, 26, 90, 845);
    curCi = 19;
    fboxC(0, L, 0, 30, 0, 90);
  }
}

void drawChair(int a, int dir) {
  curCi = 31;
  fboxC(a + dir * 64 - 10, a + dir * 64 + 10, tabD - 64, tabD + 64, 236, 448);
  fboxC(a - 64, a + 64, tabD - 64, tabD + 64, 205, 236);
}

void drawTable(int i, int k, int wx, int wz) {
  int ca;
  setShop(i, wx, wz);
  tableAt(i, k);
  curStyle = 0 - 1;
  // the camera's place along the wall decides which chair is farther
  ca = camZ - shA0;
  if (shAxis == 1) ca = camX - shA0;
  if (tabD > 717) {
    curCi = lotAwn[i];
    fboxC(tabA - 230, tabA + 230, tabD - 230, tabD + 230, 755, 794);
    curCi = 30;
    fboxC(tabA - 13, tabA + 13, tabD - 13, tabD + 13, 384, 768);
  }
  if (ca < tabA) {
    drawChair(tabA - 218, 0 - 1);
  } else {
    drawChair(tabA + 218, 1);
  }
  curCi = 30;
  fboxC(tabA - 115, tabA + 115, tabD - 115, tabD + 115, 346, 384);
  curCi = 31;
  fboxC(tabA - 20, tabA + 20, tabD - 20, tabD + 20, 0, 346);
  if (ca < tabA) {
    drawChair(tabA + 218, 1);
  } else {
    drawChair(tabA - 218, 0 - 1);
  }
}

// A car's shadow on the road: a dark rectangle under it, half sizes hw x hl.
void carShadow(int x, int z, int a, int hw, int hl) {
  int s;
  int c;
  int lx;
  int lz;
  s = sinT[a];
  c = sinT[(a + 256) & 1023];
  for (int i = 0; i < 4; i++) {
    lx = 0 - hw;
    if (i == 1) lx = hw;
    if (i == 2) lx = hw;
    lz = 0 - hl;
    if (i >= 2) lz = hl;
    toCam(x + (lx * c + lz * s) / 4096, z + (lz * c - lx * s) / 4096);
    ax[i] = tX;
    az[i] = tZ;
  }
  flatCam(0, 19, 0);
}

// A traffic light at (x, z), on a corner of a crossing: a pole, a dark head,
// and the lit lamp on the two faces turned to the crossing, red at the top,
// amber in the middle, green at the bottom (at the height of the colour).
void drawLight(int x, int z) {
  int nx;
  int nz;
  int sx;
  int sz;
  int l;
  int f;
  nx = (x + PITCH / 2) / PITCH;
  nz = (z + PITCH / 2) / PITCH;
  sx = 1;
  if (x > nx * PITCH) sx = 0 - 1;
  sz = 1;
  if (z > nz * PITCH) sz = 0 - 1;
  curStyle = 0 - 1;
  // the face toward x travel (axis 0), then toward z travel (axis 1)
  for (int a = 0; a < 2; a++) {
    l = lightOf(nx, nz, a);
    curCi = 47;
    curY0 = 1310;
    if (l == 1) {
      curCi = 48;
      curY0 = 1460;
    }
    if (l == 2) {
      curCi = 46;
      curY0 = 1610;
    }
    curY1 = curY0 + 120;
    if (a == 0) {
      f = x + sx * 110;
      if (sx > 0) drawBox(f, z - 70, f + 28, z + 70);
      if (sx < 0) drawBox(f - 28, z - 70, f, z + 70);
    } else {
      f = z + sz * 110;
      if (sz > 0) drawBox(x - 70, f, x + 70, f + 28);
      if (sz < 0) drawBox(x - 70, f - 28, x + 70, f);
    }
  }
  curCi = 19;
  curY0 = 1280;
  curY1 = 1760;
  drawBox(x - 110, z - 110, x + 110, z + 110);
  curCi = 8;
  curY0 = 0;
  curY1 = 1280;
  drawBox(x - 40, z - 40, x + 40, z + 40);
}

// A mission marker: a glowing column with a cap that blinks white.
void drawMarker(int c) {
  curStyle = 0 - 1;
  curCi = c;
  if (((flash / 6) & 1) == 1) curCi = 4;
  curY0 = 2304;
  curY1 = 2560;
  drawBox(mX - 384, mZ - 384, mX + 384, mZ + 384);
  curCi = c;
  curY0 = 0;
  curY1 = 2304;
  drawBox(mX - 160, mZ - 160, mX + 160, mZ + 160);
}

// --- per-block object list, far to near ---
// 0 building, 1 tree, 2 lamp facing -z, 3 lamp facing +z, 4 a car of the
// traffic, 5 a person walking, 6 the player's car, 7 the player on foot,
// 8 a police car, 9 a shop front, 10 a café table, 11 a mission marker,
// 12 the passenger waiting, 13 a traffic light
int itT[64];
int itA[64];
int itB[64];
int itD[64];
int itN = 0;

// Inserts an object into the block list, keeping it sorted far to near.
void addItem(int t, int a, int b, int d) {
  int k;
  int go;
  if (itN >= 64) return;
  k = itN;
  go = 1;
  while (go == 1) {
    go = 0;
    if (k > 0) {
      if (itD[k - 1] < d) {
        itD[k] = itD[k - 1];
        itT[k] = itT[k - 1];
        itA[k] = itA[k - 1];
        itB[k] = itB[k - 1];
        k--;
        go = 1;
      }
    }
  }
  itD[k] = d;
  itT[k] = t;
  itA[k] = a;
  itB[k] = b;
  itN++;
}

// The cars and the people in block b, into its list: the full mesh near the
// camera, a few boxes farther, nothing past the props' distance.
void addActors(int b) {
  int d;
  for (int k = 0; k < NCARS; k++) {
    if (blockAt(npcX[k], npcZ[k]) == b) {
      d = dist2(npcX[k], npcZ[k]);
      if (d < D2_PROPS_SIMPLE) addItem(4, k, 0, d);
    }
  }
  for (int k = 0; k < NPEDS; k++) {
    if (walkB[k] == b) {
      d = dist2(walkX[k], walkZ[k]);
      if (d < D2_PROPS_FULL) addItem(5, k, 0, d);
    }
  }
  if (blockAt(carX, carZ) == b) {
    // from the bonnet, the player's own car is not drawn
    d = 1;
    if (view == 2) {
      if (driving == 1) d = 0;
    }
    if (d == 1) addItem(6, 0, 0, dist2(carX, carZ));
  }
  if (driving == 0) {
    if (blockAt(pedX, pedZ) == b) addItem(7, 0, 0, dist2(pedX, pedZ));
  }
  if (blockAt(mX, mZ) == b) {
    d = dist2(mX, mZ);
    if (mState == 0) addItem(11, 44, 0, d);
    if (mState == 1) {
      if (mKind == 0) {
        if (mStep == 0) addItem(12, 0, 0, d);
        if (mStep == 1) addItem(11, 45, 0, d);
      }
      if (mKind == 1) addItem(11, 45, 0, d);
    }
  }
  for (int k = 0; k < NCOPS; k++) {
    if (copOn[k] == 1) {
      if (blockAt(copX[k], copZ[k]) == b) {
        d = dist2(copX[k], copZ[k]);
        if (d < D2_PROPS_SIMPLE) addItem(8, k, 0, d);
      }
    }
  }
}

// The block's two traffic lights, on its north-west and south-east corners,
// when they are near enough.
void addLights(int b, int wx, int wz) {
  int d;
  if (b % 16 == 0) return;
  d = dist2(wx + 160, wz + 160);
  if (d < D2_SHOP_NEAR) addItem(13, wx + 160, wz + 160, d);
  d = dist2(wx + PAD - 160, wz + PAD - 160);
  if (d < D2_SHOP_NEAR) addItem(13, wx + PAD - 160, wz + PAD - 160, d);
}

// Buildings, trees, lamps, cars and people of one block, sorted by distance
// and drawn far to near.
void drawBlockObjects(int b, int d) {
  int ix;
  int iz;
  int wx;
  int wz;
  int t;
  int i;
  int x;
  int z;
  int lod;
  int j;
  int db;
  t = blkType[b];
  ix = b % 16;
  iz = b / 16;
  wx = ix * PITCH + ROAD_HALF;
  wz = iz * PITCH + ROAD_HALF;
  itN = 0;
  addActors(b);
  lod = 2;
  if (d < D2_PROPS_SIMPLE) lod = 1;
  if (d < D2_PROPS_FULL) lod = 0;
  if (t == 2) {
    lod = 3;
  }
  if (t == 1) {
    if (lod < 2) {
      for (int j = 0; j < 6; j++) {
        x = wx + 1280 + (hash2(b, j) % 7680);
        z = wz + 1280 + (hash2(b, j + 8) % 7680);
        addItem(1, x, z, dist2(x, z));
      }
    }
  }
  if (t == 0) {
    for (int l = 0; l < 4; l++) {
      i = b * 4 + l;
      if (lotH[i] > 0) {
        nearestOnLot(i, wx, wz);
        db = dist2(nearX, nearZ);
        addItem(0, i, 0, db);
        // a shop front just after its building when its street side is seen,
        // just before (hidden) when not; its tables likewise
        if (lotShop[i] > 0) {
          if (db < D2_SHOP) {
            setShop(i, wx, wz);
            j = shopSeen();
            if (j == 1) {
              addItem(9, i, 0, db - 1);
            } else {
              addItem(9, i, 0, db + 1);
            }
            if (lotShop[i] == 2) {
              if (db < D2_SHOP_NEAR) {
                for (int k = 0; k < 3; k++) {
                  tableAt(i, k);
                  if (shAxis == 0) {
                    x = shFace + shOut * tabD;
                    z = shA0 + tabA;
                  } else {
                    x = shA0 + tabA;
                    z = shFace + shOut * tabD;
                  }
                  t = dist2(x, z);
                  if (j == 1) {
                    if (t > db - 2) t = db - 2;
                  } else {
                    if (t < db + 2) t = db + 2;
                  }
                  addItem(10, i, k, t);
                }
                t = 0;
              }
            }
          }
        }
      }
    }
    if (lod < 2) {
      for (int j = 0; j < 4; j++) {
        x = wx + 384;
        if (j > 1) x = wx + PAD - 384;
        z = wz + 3072;
        if ((j & 1) == 1) z = wz + 7168;
        addItem(1, x, z, dist2(x, z));
      }
    }
    if (lod == 0) {
      addLights(b, wx, wz);
      addItem(2, wx + 5120, wz + 307, dist2(wx + 5120, wz + 307));
      addItem(3, wx + 5120, wz + PAD - 307, dist2(wx + 5120, wz + PAD - 307));
    }
  }
  for (int k = itN - 1; k >= 0; k--) {
    t = itT[k];
    if (t == 0) {
      if (polyCount < MAX_POLY) drawBuilding(itA[k], wx, wz);
    }
    if (t >= 1) {
      if (t <= 3) {
        if (polyCount < PROP_BUDGET) {
          if (t == 1) drawTree(itA[k], itB[k], lod);
          if (t == 2) drawLamp(itA[k], itB[k], 0);
          if (t == 3) drawLamp(itA[k], itB[k], 1);
        }
      }
    }
    if (t == 4) {
      j = itA[k];
      if (itD[k] < 900) {
        if (npcWait[j] > 0) recol[21] = 46;
        if (npcType[j] == 0) drawMesh(carBox, carN, npcX[j], npcZ[j], npcA[j], npcPaint[j], 0);
        if (npcType[j] == 1) drawMesh(sedBox, sedN, npcX[j], npcZ[j], npcA[j], npcPaint[j], 0);
        if (npcType[j] == 2) drawMesh(vanBox, vanN, npcX[j], npcZ[j], npcA[j], npcPaint[j], 0);
        recol[21] = 21;
        carShadow(npcX[j], npcZ[j], npcA[j], 520 + npcType[j] * 20, 1200 + npcType[j] * 60);
      } else {
        if (npcType[j] == 0) drawMesh(carLod, carLodN, npcX[j], npcZ[j], npcA[j], npcPaint[j], 0);
        if (npcType[j] == 1) drawMesh(sedLod, sedLodN, npcX[j], npcZ[j], npcA[j], npcPaint[j], 0);
        if (npcType[j] == 2) drawMesh(vanLod, vanLodN, npcX[j], npcZ[j], npcA[j], npcPaint[j], 0);
      }
    }
    if (t == 5) {
      j = itA[k];
      recol[23] = walkSkin[j];
      recol[28] = walkLow[j];
      recol[29] = walkHair[j];
      if (walkWoman[j] == 1) {
        if (itD[k] < 225) {
          drawMesh(womBox, womN, walkX[j], walkZ[j], walkA[j], walkShirt[j], swingOf(walkPhase[j]));
        } else {
          drawMesh(womLod, womLodN, walkX[j], walkZ[j], walkA[j], walkShirt[j], 0);
        }
      } else {
        if (itD[k] < 225) {
          drawMesh(pedBox, pedN, walkX[j], walkZ[j], walkA[j], walkShirt[j], swingOf(walkPhase[j]));
        } else {
          drawMesh(pedLod, pedLodN, walkX[j], walkZ[j], walkA[j], walkShirt[j], 0);
        }
      }
      recol[23] = 23;
      recol[28] = 28;
      recol[29] = 29;
    }
    if (t == 9) {
      if (polyCount < PROP_BUDGET) {
        j = 1;
        if (itD[k] < D2_SHOP_NEAR) j = 0;
        drawShop(itA[k], wx, wz, j);
      }
    }
    if (t == 10) {
      if (polyCount < PROP_BUDGET) drawTable(itA[k], itB[k], wx, wz);
    }
    if (t == 11) drawMarker(itA[k]);
    // traffic lights: few and near, so past the props' budget
    if (t == 13) drawLight(itA[k], itB[k]);
    if (t == 12) {
      curStyle = 0 - 1;
      curCi = 45;
      curY0 = 4200 / 4;
      curY1 = curY0 + 128;
      if (((flash / 6) & 1) == 0) drawBox(mX - 96, mZ - 96, mX + 96, mZ + 96);
      recol[23] = pasSkin;
      recol[28] = pasLow;
      recol[29] = pasHair;
      if (pasWoman == 1) {
        drawMesh(womBox, womN, mX, mZ, 512, pasShirt, 0);
      } else {
        drawMesh(pedBox, pedN, mX, mZ, 512, pasShirt, 0);
      }
      recol[23] = 23;
      recol[28] = 28;
      recol[29] = 29;
    }
    if (t == 6) {
      if (braking == 1) recol[21] = 46;
      bodyP = bodyPitch / 8;
      bodyR = bodyRoll / 8;
      drawMesh(carBox, carN, carX, carZ, carA, 0 - 1, 0);
      bodyP = 0;
      bodyR = 0;
      recol[21] = 21;
      carShadow(carX, carZ, carA, 540, 1220);
    }
    if (t == 8) {
      j = itA[k];
      lightSwap = (flash / 4) & 1;
      if (itD[k] < 900) {
        drawMesh(copBox, copN, copX[j], copZ[j], copA[j], 4, 0);
        carShadow(copX[j], copZ[j], copA[j], 540, 1220);
      } else {
        drawMesh(copLod, copLodN, copX[j], copZ[j], copA[j], 4, 0);
      }
      lightSwap = 0;
    }
    if (t == 7) drawMesh(pedBox, pedN, pedX, pedZ, pedA, 0 - 1, swingOf(pedPhase));
  }
}


// --- the HUD: the wanted stars, the BUSTED banner ---
// B U S T E D, 5 x 7, a row a byte (bit 4 the left column)
uint8_t letters[42];

void initLetters() {
  letters[0] = 30; letters[1] = 17; letters[2] = 17; letters[3] = 30; letters[4] = 17; letters[5] = 17; letters[6] = 30;
  letters[7] = 17; letters[8] = 17; letters[9] = 17; letters[10] = 17; letters[11] = 17; letters[12] = 17; letters[13] = 14;
  letters[14] = 15; letters[15] = 16; letters[16] = 16; letters[17] = 14; letters[18] = 1; letters[19] = 1; letters[20] = 30;
  letters[21] = 31; letters[22] = 4; letters[23] = 4; letters[24] = 4; letters[25] = 4; letters[26] = 4; letters[27] = 4;
  letters[28] = 31; letters[29] = 16; letters[30] = 16; letters[31] = 30; letters[32] = 16; letters[33] = 16; letters[34] = 31;
  letters[35] = 30; letters[36] = 17; letters[37] = 17; letters[38] = 17; letters[39] = 17; letters[40] = 17; letters[41] = 30;
}

// A solid rectangle straight into the frame.
// A filled rectangle, clipped to the screen.
void hudRect(int x0, int y0, int w, int h, int c) {
  int o;
  int x1;
  int y1;
  x1 = x0 + w;
  y1 = y0 + h;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > SCR_W) x1 = SCR_W;
  if (y1 > SCR_H) y1 = SCR_H;
  for (int y = y0; y < y1; y++) {
    o = fbo + y * sceneStride;
    for (int x = x0; x < x1; x++) scene[o + x] = c;
  }
}

// A star as a diamond with a cross, 13 x 13, filled or dark.
void hudStar(int cx, int cy, int on) {
  int c;
  int w;
  int o;
  c = 16648;
  if (on == 1) c = 57599;
  for (int dy = 0 - 6; dy <= 6; dy++) {
    w = 6 - dy;
    if (dy < 0) w = 6 + dy;
    w = w / 2;
    if (dy == 0 - 1) w = 6;
    if (dy == 0) w = 6;
    if (dy == 1) w = 6;
    o = fbo + (cy + dy) * sceneStride + cx;
    for (int dx = 0 - w; dx <= w; dx++) scene[o + dx] = c;
  }
}

void drawHud() {
  int x;
  int bits;
  for (int i = 0; i < 5; i++) {
    x = SCR_W - 12 - (4 - i) * 16;
    hudStar(x, 12, (i < wanted) * 1);
  }
  if (bannerT > 0) {
    hudRect(0, 92, SCR_W, 56, 120);
    for (int l = 0; l < 6; l++) {
      for (int row = 0; row < 7; row++) {
        bits = letters[l * 7 + row];
        for (int col = 0; col < 5; col++) {
          if (((bits >> (4 - col)) & 1) == 1) hudRect(110 + l * 32 + col * 5, 102 + row * 5, 5, 5, 65535);
        }
      }
    }
  }
}


// ===== 10b. MINIMAP =====
// A round map at the top left, turned with the camera: up is where you look.
// One pixel is 1024 (4 units); the player is the arrow in the middle, the
// police are dots, pinned to the rim when they are farther than the map shows.
#define MAP_CX 40
#define MAP_CY 40
#define MAP_R 34
int mapW[80];           // half width of each row of the disc, rim included
uint16_t mapCol[8];     // water, road, pavement, lot, park, building, rim, arrow

int rgb(int r, int g, int b) {
  int v;
  v = (r / 8) * 2048 + (g / 4) * 32 + b / 8;
  return (v & 255) * 256 + v / 256;
}

int isqrt(int n) {
  int r;
  r = 0;
  while ((r + 1) * (r + 1) <= n) r++;
  return r;
}

void initMap() {
  for (int k = 0; k <= 2 * MAP_R + 4; k++) mapW[k] = isqrt((MAP_R + 2) * (MAP_R + 2) - (k - MAP_R - 2) * (k - MAP_R - 2));
  mapCol[0] = rgb(40, 80, 150);
  mapCol[1] = rgb(54, 56, 64);
  mapCol[2] = rgb(150, 150, 146);
  mapCol[3] = rgb(104, 104, 102);
  mapCol[4] = rgb(80, 150, 70);
  mapCol[5] = rgb(214, 204, 184);
  mapCol[6] = rgb(20, 20, 26);
  mapCol[7] = rgb(255, 255, 255);
}

// What the map shows at (x, z): an index into mapCol.
int mapAt(int x, int z) {
  int bx;
  int bz;
  int b;
  int t;
  int u;
  int v;
  int i;
  if (x < 0) return 0;
  if (z < 0) return 0;
  bx = x / PITCH;
  bz = z / PITCH;
  if (bx >= CITY_N) return 0;
  if (bz >= CITY_N) return 0;
  b = bz * 16 + bx;
  t = blkType[b];
  u = x - bx * PITCH - ROAD_HALF;
  v = z - bz * PITCH - ROAD_HALF;
  if (t == 2) {
    if (u < PAD) return 0;
    return 1;
  }
  if (u < 0) return 1;
  if (v < 0) return 1;
  if (u >= PAD) return 1;
  if (v >= PAD) return 1;
  if (u < 768) return 2;
  if (v < 768) return 2;
  if (u >= PAD - 768) return 2;
  if (v >= PAD - 768) return 2;
  if (t == 1) return 4;
  i = b * 4;
  if (u >= 5120) i = i + 1;
  if (v >= 5120) i = i + 2;
  if (lotH[i] == 0) return 3;
  u = u / 256;
  v = v / 256;
  if (u < lotX0[i]) return 3;
  if (u >= lotX1[i]) return 3;
  if (v < lotZ0[i]) return 3;
  if (v >= lotZ1[i]) return 3;
  return 5;
}

// A marker on the map for a point of the world, pinned to the rim when outside.
void mapDot(int wx, int wz, int px, int pz, int c) {
  int rx;
  int rz;
  int dx;
  int dy;
  int d;
  int s;
  int co;
  s = sinT[camA];
  co = sinT[(camA + 256) & 1023];
  rx = (wx - px) / 64;
  rz = (wz - pz) / 64;
  dx = (rx * co - rz * s) / 65536;
  dy = 0 - (rx * s + rz * co) / 65536;
  d = isqrt(dx * dx + dy * dy);
  if (d > MAP_R - 3) {
    dx = dx * (MAP_R - 3) / d;
    dy = dy * (MAP_R - 3) / d;
  }
  hudRect(MAP_CX + dx - 2, MAP_CY + dy - 2, 4, 4, c);
}

void drawMap() {
  int px;
  int pz;
  int s;
  int c;
  int w;
  int o;
  int dy;
  int x4;
  int z4;
  px = plX();
  pz = plZ();
  s = sinT[camA];
  c = sinT[(camA + 256) & 1023];
  // the rim, two pixels wider than the map
  for (int k = 0; k <= 2 * MAP_R + 4; k++) {
    w = mapW[k];
    o = fbo + (MAP_CY - MAP_R - 2 + k) * sceneStride + MAP_CX;
    for (int x = 0 - w; x <= w; x++) scene[o + x] = mapCol[6];
  }
  for (int k = 2; k <= 2 * MAP_R + 2; k++) {
    w = mapW[k] - 2;
    dy = k - MAP_R - 2;
    o = fbo + (MAP_CY + dy) * sceneStride + MAP_CX;
    // world point of the row's first pixel, in quarters of 24.8
    x4 = px * 4 - w * c - dy * s;
    z4 = pz * 4 + w * s - dy * c;
    for (int x = 0 - w; x <= w; x++) {
      if (x4 < 0) {
        scene[o + x] = mapCol[0];
      } else {
        if (z4 < 0) {
          scene[o + x] = mapCol[0];
        } else {
          scene[o + x] = mapCol[mapAt(x4 / 4, z4 / 4)];
        }
      }
      x4 = x4 + c;
      z4 = z4 - s;
    }
  }
  if (driving == 0) mapDot(carX, carZ, px, pz, 65287);
  for (int k = 0; k < NCOPS; k++) {
    if (copOn[k] == 1) {
      c = 248;
      if (((flash / 4) & 1) == 1) c = 7936;
      mapDot(copX[k], copZ[k], px, pz, c);
    }
  }
  // the player, an arrow pointing up
  for (int r = 0; r < 8; r++) {
    w = r / 2;
    o = fbo + (MAP_CY - 4 + r) * sceneStride + MAP_CX;
    for (int x = 0 - w; x <= w; x++) scene[o + x] = mapCol[7];
  }
  scene[fbo + (MAP_CY - 4) * sceneStride + MAP_CX] = 248;
}

// ===== 10c. TITLE SCREEN =====
// GT 32 in chrome letters over a sunset at sea, between palms. Up/down
// choose full screen (pixel size 2) or a 400x240 window, Enter starts.
uint8_t txFull[11] = {70, 85, 76, 76, 32, 83, 67, 82, 69, 69, 78};
uint8_t txWin[6] = {87, 73, 78, 68, 79, 87};
uint8_t txHelp[31] = {85, 80, 47, 68, 79, 87, 78, 58, 32, 83, 67, 82, 69, 69, 78, 32, 32, 32, 32, 69, 78, 84, 69, 82, 58, 32, 83, 84, 65, 82, 84};
uint8_t txTag0[18] = {79, 78, 69, 32, 67, 65, 82, 46, 32, 79, 78, 69, 32, 67, 73, 84, 89, 46};
int strokes[81] = {12, 36, 14, 30, 5, 20, 3, 10, 5, 4, 14, 4, 46, 10, 55, 20, 57, 30, 55, 36, 46, 36, 32, 22, 32, 2, 52, 5, 88, 5, 2, 70, 5, 70, 57, 7, 125, 10, 132, 4, 148, 4, 155, 11, 155, 20, 148, 28, 136, 29, 6, 148, 29, 156, 37, 156, 48, 148, 56, 132, 56, 124, 50, 8, 175, 13, 181, 5, 190, 3, 200, 5, 206, 13, 205, 23, 174, 57, 207, 57, 0};
#define TM_H 112
#define TM_FILL 7
#define TM_OUT 10
uint8_t tmask[44800];   // the title's letters, 400 x 112: 2 inside a stroke, 1 its outline
uint16_t rowF[112];     // the colour of each row of the letters
uint16_t rowO[112];     // and of their outline
int windowed = 0;

// 5x7 text, sc pixels a dot.
void gtText(int x, int y, uint8_t *t, int n, int sc, int col) {
  int g;
  int bits;
  for (int i = 0; i < n; i++) {
    g = (t[i] - 32) * 7;
    for (int r = 0; r < 7; r++) {
      bits = font[g + r];
      for (int cc = 0; cc < 5; cc++) {
        if (((bits >> (4 - cc)) & 1) == 1) hudRect(x + i * 6 * sc + cc * sc, y + r * sc, sc, sc, col);
      }
    }
  }
}

// Centred text with a shadow one dot down and right.
void textMid(int y, uint8_t *t, int n, int sc, int col, int sh) {
  int x;
  x = (SCR_W - n * 6 * sc + sc) / 2;
  gtText(x + sc, y + sc, t, n, sc, sh);
  gtText(x, y, t, n, sc, col);
}

// One thick stroke into the mask.
void maskSeg(int ax, int ay, int bx, int by) {
  int vx;
  int vy;
  int l2;
  int x0;
  int x1;
  int y0;
  int y1;
  int qx;
  int qy;
  int w;
  int d;
  int cr;
  int m;
  vx = bx - ax;
  vy = by - ay;
  l2 = vx * vx + vy * vy;
  x0 = ax;
  x1 = bx;
  if (bx < ax) {
    x0 = bx;
    x1 = ax;
  }
  y0 = ay;
  y1 = by;
  if (by < ay) {
    y0 = by;
    y1 = ay;
  }
  x0 = x0 - TM_OUT;
  x1 = x1 + TM_OUT;
  y0 = y0 - TM_OUT;
  y1 = y1 + TM_OUT;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > SCR_W - 1) x1 = SCR_W - 1;
  if (y1 > TM_H - 1) y1 = TM_H - 1;
  for (int y = y0; y <= y1; y++) {
    for (int x = x0; x <= x1; x++) {
      qx = x - ax;
      qy = y - ay;
      w = qx * vx + qy * vy;
      m = 0;
      if (w <= 0) {
        d = qx * qx + qy * qy;
        if (d <= TM_OUT * TM_OUT) m = 1;
        if (d <= TM_FILL * TM_FILL) m = 2;
      } else {
        if (w >= l2) {
          qx = x - bx;
          qy = y - by;
          d = qx * qx + qy * qy;
          if (d <= TM_OUT * TM_OUT) m = 1;
          if (d <= TM_FILL * TM_FILL) m = 2;
        } else {
          cr = qx * vy - qy * vx;
          if (cr < 0) cr = 0 - cr;
          d = cr * cr;
          if (d <= TM_OUT * TM_OUT * l2) m = 1;
          if (d <= TM_FILL * TM_FILL * l2) m = 2;
        }
      }
      if (m > tmask[y * SCR_W + x]) tmask[y * SCR_W + x] = m;
    }
  }
}

// Letter units to mask pixels: x1.5, slanted a quarter to the right.
int tmx(int x, int y) {
  return 31 + ((x + (60 - y) / 4) * 3) / 2;
}

int tmy(int y) {
  return 14 + (y * 3) / 2;
}

// The letters, into the mask.
void initTitle() {
  int i;
  int n;
  i = 0;
  n = strokes[0];
  while (n > 0) {
    for (int k = 0; k < n - 1; k++) {
      maskSeg(tmx(strokes[i + 1 + k * 2], strokes[i + 2 + k * 2]), tmy(strokes[i + 2 + k * 2]),
              tmx(strokes[i + 3 + k * 2], strokes[i + 4 + k * 2]), tmy(strokes[i + 4 + k * 2]));
    }
    i = i + 1 + n * 2;
    n = strokes[i];
  }
}

// Linear mix of two colours given as r g b, t out of 256.
int mixC(int r0, int g0, int b0, int r1, int g1, int b1, int t) {
  return rgb(r0 + ((r1 - r0) * t) / 256, g0 + ((g1 - g0) * t) / 256, b0 + ((b1 - b0) * t) / 256);
}

// The mask onto the screen at row sy, moved by (ox, oy), in rowF / rowO.
void titleLayer(int sy, int ox, int oy) {
  int o;
  int m;
  int x0;
  x0 = 0;
  if (ox < 0) x0 = 0 - ox;
  for (int y = 0; y < TM_H; y++) {
    o = fbo + (sy + oy + y) * sceneStride + ox;
    for (int x = x0; x < SCR_W - ox; x++) {
      m = tmask[y * SCR_W + x];
      if (m == 2) {
        scene[o + x] = rowF[y];
      } else {
        if (m == 1) scene[o + x] = rowO[y];
      }
    }
  }
}

void fillRows(int y0, int y1, int c) {
  hudRect(0, y0, SCR_W, y1 - y0, c);
}

void lineAt(int x0, int y0, int x1, int y1, int th, int c) {
  int n;
  int dx;
  int dy;
  dx = x1 - x0;
  dy = y1 - y0;
  n = dx;
  if (n < 0) n = 0 - n;
  if (dy > n) n = dy;
  if (0 - dy > n) n = 0 - dy;
  if (n == 0) n = 1;
  for (int k = 0; k <= n; k++) hudRect(x0 + (dx * k) / n, y0 + (dy * k) / n, th, th, c);
}

// A palm: a leaning trunk from (bx, 240) to (tx, ty), then seven fronds
// that rise from the crown and droop at their tips; dir 1 or -1 mirrors it.
int frondX[14] = {-18, -40, -16, -34, -6, -16, 4, 6, 14, 28, 18, 38, 10, 30};
int frondY[14] = {-6, 10, -12, -4, -16, -22, -16, -26, -14, -8, -8, 8, -4, 14};

// t sways it in the wind: one slow wave, back and forth, the whole palm
// leaning the same way; the trunk bends, the crown moves most, the frond
// tips follow a little behind.
void drawPalm(int bx, int tx, int ty, int dir, int c, int t) {
  int mx;
  int my;
  int ex;
  int ey;
  int w;
  int wl;
  w = sinT[(t * 12) & 1023];
  wl = sinT[(t * 12 - 60) & 1023];
  tx = tx + (w * 5) / 4096;
  lineAt(bx, 240, (bx + tx) / 2 + (w * 1) / 4096, (240 + ty) / 2, 7, c);
  lineAt((bx + tx) / 2 + (w * 1) / 4096, (240 + ty) / 2, tx, ty, 7, c);
  for (int k = 0; k < 7; k++) {
    mx = tx + 2 + frondX[k * 2] * dir + (w * 2) / 4096;
    my = ty + 2 + frondY[k * 2];
    ex = tx + 2 + frondX[k * 2 + 1] * dir + (wl * 6) / 4096;
    ey = ty + 2 + frondY[k * 2 + 1] + (wl * frondX[k * 2 + 1] * dir) / 40960;
    lineAt(tx + 2, ty + 2, mx, my, 4, c);
    lineAt(mx, my, ex, ey, 3, c);
  }
  hudRect(tx, ty + 2, 6, 6, c);
}

// Towers standing on row y, up to hmax high; lit windows in colour w when w != 0.
void drawSkyline(int y, int hmax, int c, int w, int seedK) {
  int x;
  int p;
  int h;
  int bw;
  int bh;
  x = 0;
  p = seedK;
  while (x < SCR_W) {
    p++;
    h = p * 1103515245 + 12345;
    h = (h / 65536) & 32767;
    bw = 14 + h % 22;
    bh = 10 + (h / 32) % hmax;
    hudRect(x, y - bh, bw, bh, c);
    if (w != 0) {
      for (int wy = y - bh + 3; wy < y - 2; wy = wy + 5) {
        for (int wx = x + 2; wx < x + bw - 3; wx = wx + 4) {
          h = (h * 75 + 74) % 65537;
          if (h % 3 == 0) hudRect(wx, wy, 2, 2, w);
        }
      }
    }
    x = x + bw + 1;
  }
}

// The screen menu and the help line, in a style's colours.
void titleMenu(int t, int sel, int dim, int box, int sh, int help) {
  int c;
  for (int k = 0; k < 2; k++) {
    c = dim;
    if (k == windowed) {
      hudRect(120, 160 + k * 22, 160, 20, sel);
      c = 65535;
    } else {
      hudRect(120, 160 + k * 22, 160, 20, box);
    }
    if (k == 0) textMid(163, txFull, 11, 2, c, sh);
    if (k == 1) textMid(185, txWin, 6, 2, c, sh);
  }
  if ((t / 8) % 2 == 0) textMid(222, txHelp, 31, 1, help, sh);
}

// A sunset over the sea between palms, chrome letters, the screen menu.
void titleBeach(int t) {
  int c;
  int w;
  int d;
  int o;
  int g;
  for (int yy = 0; yy < 150; yy++) {
    if (yy < 90) {
      c = mixC(36, 8, 64, 236, 64, 132, (yy * 256) / 90);
    } else {
      c = mixC(236, 64, 132, 255, 164, 84, ((yy - 90) * 256) / 60);
    }
    fillRows(yy, yy + 1, c);
  }
  for (int yy = 96; yy < 150; yy++) {
    w = isqrt(54 * 54 - (yy - 150) * (yy - 150));
    hudRect(200 - w, yy, w * 2, 1, mixC(255, 240, 160, 255, 130, 90, ((yy - 96) * 256) / 54));
  }
  drawSkyline(150, 14, rgb(70, 24, 80), 0, 7);
  for (int yy = 150; yy < 240; yy++) {
    d = yy - 150;
    fillRows(yy, yy + 1, mixC(90, 36, 100, 24, 16, 60, (d * 256) / 90));
    // faint crests drifting across the sea
    w = sinT[(yy * 97 + t * 6) & 1023];
    if (w > 3600) hudRect(((yy * 53 + t * (1 + d / 20)) % 460) - 30, yy, 18 + d / 3, 1, mixC(120, 60, 130, 60, 40, 100, (d * 256) / 90));
    // the sun's path: each row swaying on its own wave, wider and looser nearer
    w = 46 - d / 3 + (sinT[(yy * 61 + t * 17) & 1023] * 4) / 4096;
    o = (sinT[(yy * 37 + t * 11) & 1023] * (2 + d / 10)) / 4096;
    c = mixC(255, 176, 110, 170, 70, 120, (d * 256) / 90);
    if (((yy + t / 3) % 3) != 0) {
      // a gap drifting through the row
      g = (sinT[(yy * 83 + t * 13) & 1023] * w) / 4096;
      hudRect(200 + o - w, yy, w + g - 2, 1, c);
      hudRect(200 + o + g + 2, yy, w - g - 2, 1, c);
    } else {
      hudRect(200 + o - w / 3, yy, (w * 2) / 3, 1, c);
    }
  }
  // sparkles on the path
  for (int k = 0; k < 14; k++) {
    g = (t * 7 + k * 131) * 1103515245 + 12345;
    g = (g / 65536) & 32767;
    d = g % 90;
    hudRect(200 + (g / 90) % (70 - d / 2) - (35 - d / 4), 150 + d, 2, 1, rgb(255, 236, 200));
  }
  drawPalm(34, 50, 120, 1, rgb(34, 10, 44), t);
  drawPalm(376, 356, 128, 0 - 1, rgb(34, 10, 44), t + 30);
  // chrome: sky blue to white, a dark line, sunset orange to gold
  for (int yy = 0; yy < TM_H; yy++) {
    w = ((yy - 14) * 256) / 92;
    if (w < 0) w = 0;
    if (w < 128) {
      c = mixC(120, 190, 255, 255, 255, 255, w * 2);
    } else {
      if (w < 140) {
        c = rgb(50, 30, 110);
      } else {
        c = mixC(255, 110, 40, 255, 236, 130, ((w - 140) * 256) / 116);
      }
    }
    rowF[yy] = c;
    rowO[yy] = rgb(255, 70, 210);
  }
  titleLayer(4, 0, 0);
  textMid(126, txTag0, 18, 2, rgb(80, 240, 255), rgb(40, 0, 60));
  titleMenu(t, rgb(236, 64, 132), rgb(255, 200, 220), rgb(40, 10, 60), rgb(30, 10, 50), 65535);
}

// Shows the title until Enter is released or the Quit corner is tapped.
int titleScreen(int waitForRelease) {
  int t;
  int k;
  int lastK;
  int seenE;
  t = 0;
  lastK = 0;
  seenE = 0;
  setWindow(windowed);
  while (1) {
    fbo = frameOffset();
    titleBeach(t);
    drawText(4, 4, "Quit");
    present();
    t++;
    // Let the player lift the finger that opened the title before quitting.
    if (touched() == 0) waitForRelease = 0;
    if (waitForRelease == 0 && touchKey(KEY_QUIT) != 0) return 0;
    k = keyDown(KEY_UP) + keyDown(KEY_DOWN) * 2;
    if (k != 0) {
      if (lastK == 0) {
        if (k == 1) windowed = 0;
        if (k == 2) windowed = 1;
        setWindow(windowed);
      }
    }
    lastK = k;
    if (keyDown(KEY_ENTER) != 0) {
      seenE = 1;
    } else {
      if (seenE == 1) return 1;
    }
  }
}

// The car's headlights on the road: a trapezoid ahead of it.
int beamX[4] = {-410, 410, 920, -920};
int beamZ[4] = {1180, 1180, 4100, 4100};

void drawBeam() {
  int s;
  int c;
  int wxp;
  int wzp;
  s = sinT[carA];
  c = sinT[(carA + 256) & 1023];
  for (int i = 0; i < 4; i++) {
    wxp = carX + (beamX[i] * c + beamZ[i] * s) / 4096;
    wzp = carZ + (beamZ[i] * c - beamX[i] * s) / 4096;
    toCam(wxp, wzp);
    ax[i] = tX;
    az[i] = tZ;
  }
  flatCam(0, 43, 0);
}

// --- the mission HUD: what to do, the time left, money, speed, the clock ---
uint8_t txGo[33] = {68, 82, 73, 86, 69, 32, 79, 82, 32, 87, 65, 76, 75, 32, 84, 79, 32, 84, 72, 69, 32, 71, 82, 69, 69, 78, 32, 77, 65, 82, 75, 69, 82};
uint8_t txPick[21] = {80, 73, 67, 75, 32, 85, 80, 32, 84, 72, 69, 32, 80, 65, 83, 83, 69, 78, 71, 69, 82};
uint8_t txTake[25] = {83, 84, 79, 80, 32, 65, 84, 32, 84, 72, 69, 32, 89, 69, 76, 76, 79, 87, 32, 77, 65, 82, 75, 69, 82};
uint8_t txCheck[10] = {67, 72, 69, 67, 75, 80, 79, 73, 78, 84};
uint8_t txLose[15] = {76, 79, 83, 69, 32, 84, 72, 69, 32, 80, 79, 76, 73, 67, 69};
uint8_t txPassed[14] = {77, 73, 83, 83, 73, 79, 78, 32, 80, 65, 83, 83, 69, 68};
uint8_t txFailed[14] = {77, 73, 83, 83, 73, 79, 78, 32, 70, 65, 73, 76, 69, 68};
uint8_t txKmh[5] = {32, 75, 77, 47, 72};
uint8_t txRed[10] = {82, 69, 68, 32, 76, 73, 71, 72, 84, 32};
uint8_t tb[40];
int tbN = 0;

void tbText(uint8_t *t, int n) {
  for (int i = 0; i < n; i++) {
    tb[tbN] = t[i];
    tbN++;
  }
}

void tbNum(int v, int w) {
  int d;
  int k;
  d = 1;
  k = 1;
  while (d * 10 <= v) {
    d = d * 10;
    k++;
  }
  while (k < w) {
    tb[tbN] = 48;
    tbN++;
    k++;
  }
  while (d > 0) {
    tb[tbN] = 48 + (v / d) % 10;
    tbN++;
    d = d / 10;
  }
}

// tb drawn with its right edge at x.
void tbRight(int x, int y, int sc, int col) {
  gtText(x - tbN * 6 * sc + sc + sc, y + sc, tb, tbN, sc, 0);
  gtText(x - tbN * 6 * sc + sc, y, tb, tbN, sc, col);
}

void drawMissionHud() {
  int s;
  // the mission's target on the map
  if (mState == 0) mapDot(mX, mZ, plX(), plZ(), rgb(60, 230, 90));
  if (mState == 1) {
    if (mKind != 2) mapDot(mX, mZ, plX(), plZ(), rgb(255, 214, 40));
  }
  tbN = 0;
  if (mState == 0) tbText(txGo, 33);
  if (mState == 1) {
    if (mKind == 0) {
      if (mStep == 0) tbText(txPick, 21);
      if (mStep == 1) tbText(txTake, 25);
    }
    if (mKind == 1) {
      tbText(txCheck, 10);
      tb[tbN] = 32;
      tbN++;
      tbNum(mStep + 1, 1);
      tb[tbN] = 47;
      tbN++;
      tb[tbN] = 52;
      tbN++;
    }
    if (mKind == 2) tbText(txLose, 15);
  }
  textMid(6, tb, tbN, 1, 65535, 0);
  if (mState == 1) {
    if (mTime > 0) {
      s = mTime / 30;
      tbN = 0;
      tbNum(s / 60, 1);
      tb[tbN] = 58;
      tbN++;
      tbNum(s % 60, 2);
      s = 65535;
      if (mTime < 300) s = rgb(255, 70, 60);
      textMid(18, tb, tbN, 2, s, 0);
    }
  }
  // money under the stars, the clock under the map, the speed at the bottom
  tbN = 0;
  tb[0] = 36;
  tbN = 1;
  tbNum(cash, 1);
  tbRight(SCR_W - 4, 24, 2, rgb(120, 230, 110));
  tbN = 0;
  tbNum(clockMin / 60, 2);
  tb[tbN] = 58;
  tbN++;
  tbNum(clockMin % 60, 2);
  gtText(MAP_CX - 14, MAP_CY + MAP_R + 6, tb, tbN, 1, 65535);
  if (driving == 1) {
    s = carSpd;
    if (s < 0) s = 0 - s;
    tbN = 0;
    tbNum((s * 27) / 128, 1);
    tbText(txKmh, 5);
    tbRight(SCR_W - 6, SCR_H - 20, 2, 65535);
  }
  if (killT > 0) {
    tbN = 0;
    if (popRed == 1) tbText(txRed, 10);
    tb[tbN] = 43;
    tb[tbN + 1] = 36;
    tbN = tbN + 2;
    tbNum(popAmt, 1);
    textMid(40, tb, tbN, 2, rgb(120, 230, 110), 0);
  }
  if (msgT > 0) {
    if (bannerT == 0) {
      if (msgKind == 0) {
        textMid(80, txPassed, 14, 3, rgb(255, 214, 40), 0);
        tbN = 0;
        tb[0] = 43;
        tb[1] = 36;
        tbN = 2;
        tbNum(msgCash, 1);
        textMid(110, tb, tbN, 3, rgb(120, 230, 110), 0);
      } else {
        textMid(80, txFailed, 14, 3, rgb(255, 70, 60), 0);
      }
    }
  }
}

// One full frame, nearest first: the objects of every block, cars and
// people, then the ground, then the sky and the road where nothing else is.
void render() {
  fbo = frameOffset();
  polyCount = 0;
  sinA = sinT[camA];
  cosA = sinT[(camA + 256) & 1023];
  clearCov();
  collectBlocks();
  for (int k = visN - 1; k >= 0; k--) drawBlockObjects(visI[k], visD[k]);
  if (night == 1) {
    if (driving == 1) drawBeam();
  }
  for (int k = visN - 1; k >= 0; k--) drawGround(visI[k], visD[k]);
  drawBackground();
  drawMap();
  drawHud();
  drawMissionHud();
  flash++;
}

// ===== 11. MAIN LOOP =====
// Fixed 30 Hz update decoupled from rendering, at most 3 steps per frame.
int main() {
  int last;
  int now;
  int acc;
  int run;
  if (loadAssets() == 0) {
    printfln("gt32: gt32.wad must be next to the script");
    return 1;
  }
  swapColorBytes(1);
  enableGraphicMode();
  if (width < SCR_W || height < SCR_H) {
    smallCanvas = alloc(SCR_W * SCR_H * 2);
    if (smallCanvas == 0) {
      printfln("gt32: no memory for the canvas");
      return 1;
    }
  }
  if (width >= 2 * SCR_W && height >= 2 * SCR_H) fullPixelSize = 2;
  setWindow(0);
  genCity();
  initShops();
  for (int k = 0; k < 49; k++) recol[k] = k;
  initActors();
  initLetters();
  initMap();
  initStars();
  relight();
  // the first mission starts at the crossing ahead of the car
  mPoint(8, 7, 0);
  mX = 8 * PITCH + LANE;
  initTitle();
  if (titleScreen(0) == 0) return 0;
  placeCamera();
  initRows();
  last = millis();
  acc = 0;
  run = 1;
  while (run == 1) {
    now = millis();
    acc = acc + now - last;
    last = now;
    if (acc > 99) acc = 99;
    while (acc >= TICK_MS) {
      update();
      acc = acc - TICK_MS;
    }
    render();
    present();
    // Escape: back to the title screen (to change the screen), then on
    if (keyDown(KEY_QUIT) != 0) {
      if (titleScreen(1) == 0) return 0;
      last = millis();
      acc = 0;
    }
  }
  return 0;
}
