// BL3D: a three-dimensional falling-block puzzle for SolarOS.
#define SIDE 5
#define DEPTH 9
#define LAYER 25
#define CELLS 225
#define PIECES 7
#define TURN_STEPS 6
#define UNIT 256
#define HALF_UNIT 128

#define READY 0
#define PLAYING 1
#define PAUSED 2
#define GAME_OVER 3
#define CLEARING 4
#define CLEAR_INK 9

// LiveScript readKey() codes.
#define KEY_UP 128
#define KEY_DOWN 129
#define KEY_LEFT 130
#define KEY_RIGHT 131
#define KEY_ENTER 10
#define KEY_ESCAPE 27

// Every piece starts in one layer. Each pair is an X/Y offset
// from the first cube, which is the pivot for all three rotations.
uint8_t cubeCount[PIECES] = {2, 3, 3, 4, 4, 4, 4};
int shapes[PIECES, 8] = {
    0,0, 1,0, 0,0, 0,0,
    0,0, 1,0, 2,0, 0,0,
    0,0, 1,0, 0,1, 0,0,
    0,0, 1,0, 0,1, 1,1,
    0,0, 1,0, 2,0, 0,1,
    0,0, 1,0, 2,0, 1,1,
    0,0, 1,0, 1,1, 2,1
};

uint8_t board[CELLS];
int piece[12];
int turned[12];
int beforeTurn[12];
int turnOriginX;
int turnOriginY;
int turnOriginZ;
int turnAxis;
int turnDirection;
int turning;
int queuedAxis;
int queuedDirection;
uint32_t turnAt;
int bag[PIECES];
int bagLeft;
uint32_t shuffleState;
int count;
int pieceX;
int pieceY;
int pieceZ;
int score;
int layers;
int level;
int state;
uint32_t fallAt;
uint32_t clearAt;
int completedMask;

int minInt(int a, int b) {
    if (a < b) return a;
    return b;
}

int maxInt(int a, int b) {
    if (a > b) return a;
    return b;
}

int absInt(int n) {
    if (n < 0) return 0 - n;
    return n;
}

int fits(int *shape, int x, int y, int z) {
    for (int p = 0; p < count * 3; p += 3) {
        int cx = x + shape[p];
        int cy = y + shape[p + 1];
        int cz = z + shape[p + 2];
        if (cx < 0 || cx >= SIDE || cy < 0 || cy >= SIDE || cz < 0 || cz >= DEPTH) return 0;
        if (board[cz * LAYER + cy * SIDE + cx] != 0) return 0;
    }
    return 1;
}

int movePiece(int dx, int dy, int dz) {
    if (fits(piece, pieceX + dx, pieceY + dy, pieceZ + dz) == 0) return 0;
    pieceX += dx;
    pieceY += dy;
    pieceZ += dz;
    if (turning) {
        turnOriginX += dx;
        turnOriginY += dy;
        turnOriginZ += dz;
    }
    return 1;
}

int acceptTurn(int x, int y, int z, int axis, int direction) {
    if (fits(turned, x, y, z) == 0) return 0;
    for (int p = 0; p < count * 3; p++) {
        beforeTurn[p] = piece[p];
        piece[p] = turned[p];
    }
    turnOriginX = pieceX;
    turnOriginY = pieceY;
    turnOriginZ = pieceZ;
    turnAxis = axis;
    turnDirection = direction;
    turnAt = millis();
    turning = 1;
    pieceX = x;
    pieceY = y;
    pieceZ = z;
    return 1;
}

int turnPiece(int axis, int direction) {
    if (turning) {
        queuedAxis = axis;
        queuedDirection = direction;
        return 0;
    }
    // All coordinates are integers. The axes stay fixed to the well.
    for (int p = 0; p < count * 3; p += 3) {
        int x = piece[p];
        int y = piece[p + 1];
        int z = piece[p + 2];
        if (axis == 0) {
            y = (0 - direction) * piece[p + 2];
            z = direction * piece[p + 1];
        }
        if (axis == 1) {
            x = direction * piece[p + 2];
            z = (0 - direction) * piece[p];
        }
        if (axis == 2) {
            x = (0 - direction) * piece[p + 1];
            y = direction * piece[p];
        }
        turned[p] = x;
        turned[p + 1] = y;
        turned[p + 2] = z;
    }

    // Shift just enough to keep the rotated piece inside the well.
    int x = pieceX;
    int y = pieceY;
    int z = pieceZ;
    for (int p = 0; p < count * 3; p += 3) {
        x = maxInt(0 - turned[p], minInt(SIDE - 1 - turned[p], x));
        y = maxInt(0 - turned[p + 1], minInt(SIDE - 1 - turned[p + 1], y));
        z = maxInt(0 - turned[p + 2], minInt(DEPTH - 1 - turned[p + 2], z));
    }
    if (acceptTurn(x, y, z, axis, direction)) return 1;

    // Give a piece resting against the stack one cell of room to turn.
    if (acceptTurn(x, y, z - 1, axis, direction)) return 1;
    if (acceptTurn(x - 1, y, z, axis, direction)) return 1;
    if (acceptTurn(x + 1, y, z, axis, direction)) return 1;
    if (acceptTurn(x, y - 1, z, axis, direction)) return 1;
    return acceptTurn(x, y + 1, z, axis, direction);
}

int landingDepth() {
    int z = pieceZ;
    while (fits(piece, pieceX, pieceY, z + 1)) {
        z++;
    }
    return z;
}

void spawnPiece() {
    turning = 0;
    queuedDirection = 0;
    if (bagLeft == 0) {
        for (int i = 0; i < PIECES; i++) {
            bag[i] = i;
        }
        bagLeft = PIECES;
    }
    // Use the high bits of the generator when choosing from the bag.
    shuffleState = shuffleState * 1664525 + 1013904223;
    int pick = ((shuffleState >> 16) & 65535) % bagLeft;
    int kind = bag[pick];
    bagLeft--;
    bag[pick] = bag[bagLeft];
    count = cubeCount[kind];

    int maxX = 0;
    int maxY = 0;
    for (int cube = 0; cube < count; cube++) {
        int p = cube * 3;
        piece[p] = shapes[kind, cube * 2];
        piece[p + 1] = shapes[kind, cube * 2 + 1];
        piece[p + 2] = 0;
        maxX = maxInt(maxX, piece[p]);
        maxY = maxInt(maxY, piece[p + 1]);
    }
    pieceX = (SIDE - 1 - maxX) / 2;
    pieceY = (SIDE - 1 - maxY) / 2;
    pieceZ = 0;
    if (fits(piece, pieceX, pieceY, pieceZ) == 0) state = GAME_OVER;
}

int findCompleteLayers() {
    completedMask = 0;
    int cleared = 0;
    for (int z = 0; z < DEPTH; z++) {
        int filled = 0;
        for (int i = 0; i < LAYER; i++) {
            if (board[z * LAYER + i] != 0) filled++;
        }
        if (filled == LAYER) {
            completedMask |= 1 << z;
            cleared++;
        }
    }
    return cleared;
}

void removeCompleteLayers() {
    // Compact the stack toward the floor after the clear pause.
    int destZ = DEPTH - 1;
    for (int z = DEPTH - 1; z >= 0; z--) {
        if ((completedMask & (1 << z)) == 0) {
            if (destZ != z) {
                int source = z * LAYER;
                int dest = destZ * LAYER;
                for (int i = 0; i < LAYER; i++) {
                    board[dest + i] = board[source + i];
                }
            }
            destZ--;
        }
    }
    for (int i = 0; i < (destZ + 1) * LAYER; i++) {
        board[i] = 0;
    }
    completedMask = 0;
}

void lockPiece() {
    for (int p = 0; p < count * 3; p += 3) {
        int x = pieceX + piece[p];
        int y = pieceY + piece[p + 1];
        int z = pieceZ + piece[p + 2];
        board[z * LAYER + y * SIDE + x] = 1;
    }
    int cleared = findCompleteLayers();
    score += 10 + 100 * cleared * cleared * (1 + layers / 4);
    layers += cleared;
    level = 1 + score / 1000;
    if (cleared > 0) {
        turning = 0;
        queuedDirection = 0;
        state = CLEARING;
        clearAt = millis();
    } else {
        spawnPiece();
    }
}

void startGame() {
    for (int i = 0; i < CELLS; i++) {
        board[i] = 0;
    }
    bagLeft = 0;
    // The host rand() starts from a fixed seed. Seed each round from the
    // device clock when the player starts it.
    shuffleState = micros();
    completedMask = 0;
    score = 0;
    layers = 0;
    level = 1;
    state = PLAYING;
    spawnPiece();
    fallAt = millis();
}

int fallInterval() {
    if (monochrome) return maxInt(1100, 3300 - (level - 1) * 140);
    return maxInt(240, 2000 - (level - 1) * 120);
}

int clearInterval() {
    if (monochrome) return 1200;
    return 650;
}

int advanceGame(uint32_t now) {
    if (state == CLEARING) {
        if (now - clearAt < clearInterval()) return 0;
        removeCompleteLayers();
        state = PLAYING;
        spawnPiece();
        fallAt = now;
        return 1;
    }
    if (state != PLAYING || now - fallAt < fallInterval()) return 0;
    if (movePiece(0, 0, 1) == 0) lockPiece();
    fallAt = now;
    return 1;
}

int cellOrder[LAYER];
int screenX[10, 6];
int screenY[10, 6];
uint8_t landingMask[LAYER];

int frameW;
int frameH;
int frameStride;
int fieldLeft;
int fieldW;
int centerX;
int centerY;
int wellSize;
int hudX;
int hudY;
int hudW;
int wideLayout;
int detailedHud;
int textScale;

uint16_t background;
uint16_t floorInk;
uint16_t gridInk;
uint16_t edgeInk;
uint16_t blockInk;
uint16_t landingInk;
uint16_t overlayInk;
uint16_t frontInk[10];
uint16_t xSideInk[10];
uint16_t ySideInk[10];

// Layer hues from the rim to the green floor.
int layerHue[DEPTH] = {0, 24, 52, 80, 214, 133, 156, 182, 96};

void makePalette() {
    background = color565(0, 0, 0);
    floorInk = color565(10, 19, 28);
    gridInk = color565(83, 104, 120);
    edgeInk = color565(220, 232, 241);
    blockInk = color565(14, 21, 28);
    landingInk = color565(126, 219, 251);
    overlayInk = color565(18, 25, 32);
    frontInk[CLEAR_INK] = color565(255, 242, 178);
    xSideInk[CLEAR_INK] = color565(205, 150, 68);
    ySideInk[CLEAR_INK] = color565(234, 190, 100);
    if (monochrome) {
        background = color565(255, 255, 255);
        frontInk[CLEAR_INK] = color565(0, 0, 0);
        xSideInk[CLEAR_INK] = color565(89, 89, 89);
        ySideInk[CLEAR_INK] = color565(48, 48, 48);
        floorInk = background;
        overlayInk = background;
        blockInk = background;
        gridInk = color565(141, 141, 141);
        edgeInk = color565(0, 0, 0);
        landingInk = color565(76, 76, 76);
    }
    for (int z = 0; z < DEPTH; z++) {
        if (monochrome) {
            int shade = 10 + 15 * z;
            frontInk[z] = color565(shade, shade, shade);
            xSideInk[z] = color565(shade + 38, shade + 38, shade + 38);
            ySideInk[z] = color565(shade + 20, shade + 20, shade + 20);
        } else {
            int light = 245 - 5 * z;
            frontInk[z] = hsv2(layerHue[z], 156, light);
            xSideInk[z] = hsv2(layerHue[z], 182, light - 38);
            ySideInk[z] = hsv2(layerHue[z], 168, light - 20);
        }
    }
}

void layout() {
    frameW = width;
    frameH = height;
    frameStride = stride;

    // Keep the landscape composition within 4:3. On narrower, taller
    // screens the well gets the full width and the HUD goes below it.
    int viewW = minInt(frameW, frameH * 4 / 3);
    int viewLeft = (frameW - viewW) / 2;
    int margin = maxInt(3, minInt(viewW, frameH) / 45);
    int fieldH = frameH - 2 * margin;
    fieldLeft = viewLeft + margin;
    fieldW = viewW - 2 * margin;
    textScale = 1;
    int wideLayoutRatio = frameH * 7 / 6;
    wideLayout = viewW >= wideLayoutRatio;
    if (wideLayout) {
        hudW = maxInt(29, viewW / 5 + margin);
        fieldW = fieldW - hudW - margin;
        hudX = fieldLeft + fieldW + margin;
        hudY = margin;
        detailedHud = hudW >= 64 && frameH >= 165;
        if (detailedHud) {
            textScale = maxInt(1, minInt(frameH / 135, (hudW - 4) / 64));
        }
    } else {
        hudW = fieldW;
        hudX = fieldLeft;
        int footer = 24;
        detailedHud = hudW >= 132 && frameH >= 180;
        if (detailedHud) {
            textScale = maxInt(1, minInt(minInt(frameW, frameH) / 140, hudW / 132));
            footer = 46 * textScale;
        }
        fieldH = fieldH - footer - margin;
        hudY = margin + fieldH + margin;
    }
    wellSize = minInt(fieldW, fieldH) - 4;
    centerX = fieldLeft + fieldW / 2;
    centerY = margin + fieldH / 2;

    for (int z = 0; z <= DEPTH; z++) {
        // Perspective centered on the axis of the well.
        int span = wellSize * 16 / (16 + 2 * z);
        for (int i = 0; i <= SIDE; i++) {
            int offset = (2 * i - SIDE) * span / (2 * SIDE);
            screenX[z, i] = centerX + offset;
            screenY[z, i] = centerY + offset;
        }
    }
    int index = 0;
    for (int distance = 4; distance >= 0; distance--) {
        for (int y = 0; y < SIDE; y++) {
            for (int x = 0; x < SIDE; x++) {
                if (absInt(x - 2) + absInt(y - 2) == distance) {
                    cellOrder[index] = y * SIDE + x;
                    index++;
                }
            }
        }
    }
}

void fillRect(int x, int y, int w, int h, uint16_t color) {
    int right = x + w;
    for (int row = y; row < y + h; row++) {
        int offset = row * frameStride;
        for (int col = x; col < right; col++) {
            display[offset + col] = color;
        }
    }
}

void drawLine(int x, int y, int x1, int y1, uint16_t color, int clipToWell) {
    int dx = absInt(x1 - x);
    int dy = absInt(y1 - y);
    int stepX = 1;
    int stepY = 1;
    if (x > x1) stepX = 0 - 1;
    if (y > y1) stepY = 0 - 1;
    int error = dx - dy;
    int left = screenX[0, 0];
    int right = screenX[0, SIDE];
    int top = screenY[0, 0];
    int bottom = screenY[0, SIDE];
    while (true) {
        // Moving corners can swing past the rim while the piece turns.
        if (clipToWell == 0 || (x >= left && x <= right && y >= top && y <= bottom)) {
            display[y * frameStride + x] = color;
        }
        if (x == x1 && y == y1) return;
        int twice = 2 * error;
        if (twice > 0 - dy) {
            error -= dy;
            x += stepX;
        }
        if (twice < dx) {
            error += dx;
            y += stepY;
        }
    }
}

void wireRect(int x, int y, int right, int bottom, uint16_t color) {
    drawLine(x, y, right, y, color, 0);
    drawLine(right, y, right, bottom, color, 0);
    drawLine(right, bottom, x, bottom, color, 0);
    drawLine(x, bottom, x, y, color, 0);
}

void wellOutline(int z, uint16_t color) {
    wireRect(screenX[z, 0], screenY[z, 0], screenX[z, SIDE], screenY[z, SIDE], color);
}

void drawWell() {
    int left = screenX[DEPTH, 0];
    int top = screenY[DEPTH, 0];
    int right = screenX[DEPTH, SIDE];
    int bottom = screenY[DEPTH, SIDE];
    fillRect(left, top, right - left + 1, bottom - top + 1, floorInk);
    for (int i = 0; i <= SIDE; i++) {
        int x = screenX[DEPTH, i];
        int y = screenY[DEPTH, i];
        drawLine(x, top, x, bottom, gridInk, 0);
        drawLine(left, y, right, y, gridInk, 0);
        drawLine(screenX[0, i], screenY[0, 0], x, top, gridInk, 0);
        drawLine(screenX[0, i], screenY[0, SIDE], x, bottom, gridInk, 0);
        if (i > 0 && i < SIDE) {
            drawLine(screenX[0, 0], screenY[0, i], left, y, gridInk, 0);
            drawLine(screenX[0, SIDE], screenY[0, i], right, y, gridInk, 0);
        }
    }
    for (int z = 2; z < DEPTH; z += 2) {
        wellOutline(z, gridInk);
    }
    wellOutline(0, edgeInk);
}

// Draw the visible faces. The camera lies over the center cell, so sides
// facing away from the center are hidden by the cube itself.
void drawCube(int x, int y, int z, int material) {
    int left = screenX[z, x];
    int right = screenX[z, x + 1];
    int top = screenY[z, y];
    int bottom = screenY[z, y + 1];
    if (y != 2) {
        int side = y;
        if (y < 2) side = y + 1;
        int front = screenY[z, side];
        int back = screenY[z + 1, side];
        int backLeft = screenX[z + 1, x];
        int backRight = screenX[z + 1, x + 1];
        int rows = absInt(back - front);
        int start = minInt(front, back);
        int end = maxInt(front, back);
        if (rows > 0) {
            for (int row = start; row <= end; row++) {
                int step = absInt(row - front);
                int x0 = left + (backLeft - left) * step / rows;
                int x1 = right + (backRight - right) * step / rows;
                fillRect(x0, row, x1 - x0 + 1, 1, ySideInk[material]);
            }
            drawLine(left, front, backLeft, back, blockInk, 0);
            drawLine(right, front, backRight, back, blockInk, 0);
            drawLine(backLeft, back, backRight, back, blockInk, 0);
        }
    }
    if (x != 2) {
        int side = x;
        if (x < 2) side = x + 1;
        int front = screenX[z, side];
        int back = screenX[z + 1, side];
        int backTop = screenY[z + 1, y];
        int backBottom = screenY[z + 1, y + 1];
        int cols = absInt(back - front);
        int start = minInt(front, back);
        int end = maxInt(front, back);
        if (cols > 0) {
            for (int col = start; col <= end; col++) {
                int step = absInt(col - front);
                int y0 = top + (backTop - top) * step / cols;
                int y1 = bottom + (backBottom - bottom) * step / cols;
                fillRect(col, y0, 1, y1 - y0 + 1, xSideInk[material]);
            }
            drawLine(front, top, back, backTop, blockInk, 0);
            drawLine(front, bottom, back, backBottom, blockInk, 0);
            drawLine(back, backTop, back, backBottom, blockInk, 0);
        }
    }
    fillRect(left, top, right - left + 1, bottom - top + 1, frontInk[material]);
    wireRect(left, top, right, bottom, blockInk);
}

void drawStack() {
    // Draw far to near. Within each layer, outer cubes draw before cubes
    // closer to the axis, whose front faces can cover the inner side faces.
    for (int z = DEPTH - 1; z >= 0; z--) {
        int material = z;
        if (completedMask & (1 << z)) material = CLEAR_INK;
        for (int i = 0; i < LAYER; i++) {
            int cell = cellOrder[i];
            if (board[z * LAYER + cell] != 0) {
                drawCube(cell % SIDE, cell / SIDE, z, material);
            }
        }
    }
}

// Sines at 15-degree intervals, in 1/256 units.
int turnSine[7] = {0, 66, 128, 181, 222, 247, 256};
int wireX[8];
int wireY[8];

int turnDuration() {
    if (monochrome) return 270;
    return 180;
}

void projectWireVertex(int vertex, int x, int y, int z) {
    int span = wellSize * 16 * UNIT / (16 * UNIT + 2 * z);
    wireX[vertex] = centerX + (2 * x - SIDE * UNIT) * span / (2 * SIDE * UNIT);
    wireY[vertex] = centerY + (2 * y - SIDE * UNIT) * span / (2 * SIDE * UNIT);
}

void wireEdge(int a, int b) {
    drawLine(wireX[a], wireY[a], wireX[b], wireY[b], edgeInk, 1);
}

void drawActivePiece(uint32_t now) {
    int ox = pieceX * UNIT + HALF_UNIT;
    int oy = pieceY * UNIT + HALF_UNIT;
    int oz = pieceZ * UNIT + HALF_UNIT;
    int sine = 0;
    int cosine = UNIT;
    if (turning) {
        int step = minInt(TURN_STEPS, (now - turnAt) * TURN_STEPS / turnDuration());
        sine = turnDirection * turnSine[step];
        cosine = turnSine[TURN_STEPS - step];
        int remaining = TURN_STEPS - step;
        // A wall kick also moves the pivot, so ease it to the valid cell.
        ox += (turnOriginX - pieceX) * UNIT * remaining / TURN_STEPS;
        oy += (turnOriginY - pieceY) * UNIT * remaining / TURN_STEPS;
        oz += (turnOriginZ - pieceZ) * UNIT * remaining / TURN_STEPS;
    }

    for (int p = 0; p < count * 3; p += 3) {
        int cx = piece[p] * UNIT - HALF_UNIT;
        int cy = piece[p + 1] * UNIT - HALF_UNIT;
        int cz = piece[p + 2] * UNIT - HALF_UNIT;
        if (turning) {
            cx = beforeTurn[p] * UNIT - HALF_UNIT;
            cy = beforeTurn[p + 1] * UNIT - HALF_UNIT;
            cz = beforeTurn[p + 2] * UNIT - HALF_UNIT;
        }
        for (int v = 0; v < 8; v++) {
            int x = cx + (v & 1) * UNIT;
            int y = cy + ((v >> 1) & 1) * UNIT;
            int z = cz + ((v >> 2) & 1) * UNIT;
            int rx = x;
            int ry = y;
            int rz = z;
            if (turning) {
                if (turnAxis == 0) {
                    ry = (y * cosine - z * sine) / UNIT;
                    rz = (y * sine + z * cosine) / UNIT;
                }
                if (turnAxis == 1) {
                    rx = (x * cosine + z * sine) / UNIT;
                    rz = (z * cosine - x * sine) / UNIT;
                }
                if (turnAxis == 2) {
                    rx = (x * cosine - y * sine) / UNIT;
                    ry = (x * sine + y * cosine) / UNIT;
                }
            }
            projectWireVertex(v, ox + rx, oy + ry, oz + rz);
        }
        for (int v = 0; v < 8; v++) {
            if ((v & 1) == 0) wireEdge(v, v + 1);
            if ((v & 2) == 0) wireEdge(v, v + 2);
            if ((v & 4) == 0) wireEdge(v, v + 4);
        }
    }
}

// Three-by-five glyphs, row first. The same font scales with the layout
// and draws directly into RGB and monochrome frames.
uint16_t glyphs[37] = {
    0x2b6a, 0x74b2, 0x788f, 0x72cf, 0x13ed, 0x73a7, 0x7ba7, 0x244f, 0x7bef, 0x72ef,
    0x5bea, 0x6bae, 0x3923, 0x6b6e, 0x79a7, 0x49a7, 0x3b63, 0x5bed, 0x7497, 0x6a49,
    0x5bad, 0x7924, 0x5bfd, 0x5ffd, 0x2b6a, 0x49ae, 0x1f6a, 0x5bae, 0x62a3, 0x2497,
    0x7b6d, 0x2b6d, 0x5fed, 0x5aad, 0x24ad, 0x788f, 0x4889
};

void drawGlyph(int x, int y, int index, int scale) {
    int bits = glyphs[index];
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            if (bits & (4 >> col)) {
                fillRect(x + col * scale, y + row * scale, scale, scale, edgeInk);
            }
        }
        bits = bits >> 3;
    }
}

void label(int x, int y, char *message, int scale) {
    for (int i = 0; message[i] != 0; i++) {
        int c = message[i];
        if (c >= 'A' && c <= 'Z') drawGlyph(x, y, c - 'A' + 10, scale);
        if (c >= '0' && c <= '9') drawGlyph(x, y, c - '0', scale);
        if (c == '/') drawGlyph(x, y, 36, scale);
        x += 4 * scale;
    }
}

void centerLabel(int y, char *message, int scale) {
    int length = 0;
    while (message[length] != 0) length++;
    label(centerX - (4 * length - 1) * scale / 2, y, message, scale);
}

void number(int x, int y, int value, int scale) {
    int divisor = 1;
    while (divisor <= value / 10) divisor *= 10;
    while (divisor > 0) {
        drawGlyph(x, y, value / divisor % 10, scale);
        x += 4 * scale;
        divisor = divisor / 10;
    }
}

void drawLandingMap(int x, int y, int scale, int cellSize) {
    for (int i = 0; i < LAYER; i++) {
        landingMask[i] = 0;
    }
    if (state == PLAYING || state == PAUSED) {
        for (int p = 0; p < count * 3; p += 3) {
            int xy = (pieceY + piece[p + 1]) * SIDE + pieceX + piece[p];
            landingMask[xy] = 1;
        }
    }
    label(x, y, "LANDING", scale);
    y += 8 * scale;
    int extent = SIDE * cellSize;
    for (int line = 0; line <= SIDE; line++) {
        int position = line * cellSize;
        drawLine(x, y + position, x + extent, y + position, gridInk, 0);
        drawLine(x + position, y, x + position, y + extent, gridInk, 0);
    }
    int inset = maxInt(1, cellSize / 5);
    int footprintSize = cellSize - 2 * inset;
    int dotSize = maxInt(1, cellSize / 4);
    int dotInset = (cellSize - dotSize + 1) / 2;
    for (int i = 0; i < LAYER; i++) {
        int left = x + i % SIDE * cellSize;
        int top = y + i / SIDE * cellSize;
        if (landingMask[i]) {
            fillRect(left + inset, top + inset, footprintSize, footprintSize, landingInk);
        } else {
            for (int z = 0; z < DEPTH; z++) {
                if (board[z * LAYER + i] != 0) {
                    fillRect(left + dotInset, top + dotInset, dotSize, dotSize, edgeInk);
                    break;
                }
            }
        }
    }
}

void drawHud() {
    int s = textScale;
    if (wideLayout) {
        int x = hudX + 2;
        int y = hudY;
        if (detailedHud) {
            label(x, y, "BL3D", s + 1);
            y += 5 * (s + 1) + 6;
            fillRect(x, y, hudW - 4, 1, edgeInk);
            y += 6;
            label(x, y, "SCORE", s);
            number(x + 28 * s, y, score, s);
            label(x, y + 9 * s, "LAYERS", s);
            number(x + 28 * s, y + 9 * s, layers, s);
            label(x, y + 18 * s, "LEVEL", s);
            number(x + 28 * s, y + 18 * s, level, s);
            int mapTop = y + 29 * s;
            int controlsY = frameH - hudY - 45 * s;
            int mapRoom = controlsY - mapTop - 5 * s;
            int cellSize = minInt(hudW - 4, mapRoom - 8 * s) / SIDE;
            int mapY = mapTop + (mapRoom - (8 * s + SIDE * cellSize)) / 2;
            drawLandingMap(x, mapY, s, cellSize);
            y = controlsY;
            label(x, y, "MOVE ARROWS", s);
            label(x, y + 8 * s, "OR IJKL", s);
            label(x, y + 16 * s, "QWE / ASD", s);
            label(x, y + 24 * s, "SPACE DROP", s);
            label(x, y + 32 * s, "P PAUSE", s);
            label(x, y + 40 * s, "ESC EXIT", s);
        } else {
            label(x, y, "BL3D", 1);
            fillRect(x, y + 9, hudW - 4, 1, edgeInk);
            label(x, y + 14, "PTS", 1);
            number(x, y + 21, score, 1);
            label(x, y + 32, "LAY", 1);
            number(x, y + 39, layers, 1);
        }
    } else {
        fillRect(hudX, hudY, hudW, 1, edgeInk);
        int scoreW = hudW;
        if (detailedHud) scoreW = scoreW - 36 * s;
        int col = scoreW / 3;
        label(hudX, hudY + 4 * s, "PTS", s);
        number(hudX, hudY + 11 * s, score, s);
        label(hudX + col, hudY + 4 * s, "LAY", s);
        number(hudX + col, hudY + 11 * s, layers, s);
        label(hudX + 2 * col, hudY + 4 * s, "LVL", s);
        number(hudX + 2 * col, hudY + 11 * s, level, s);
        if (detailedHud) {
            label(hudX, hudY + 21 * s, "MOVE ARROWS / IJKL", s);
            label(hudX, hudY + 29 * s, "TURN QWE / ASD", s);
            label(hudX, hudY + 37 * s, "SPACE DROP  P PAUSE", s);
            drawLandingMap(hudX + scoreW + 4 * s, hudY + 4 * s, s, 5 * s);
        }
    }
}

void drawMessage() {
    int s = maxInt(1, minInt(textScale + 1, fieldW / 54));
    int boxW = minInt(fieldW, 56 * s);
    int boxH = 19 * s;
    int x = centerX - boxW / 2;
    int y = centerY - boxH / 2;
    fillRect(x, y, boxW, boxH, overlayInk);
    wireRect(x, y, x + boxW - 1, y + boxH - 1, edgeInk);
    if (state == READY) centerLabel(y + 3 * s, "BL3D", s);
    if (state == PAUSED) centerLabel(y + 3 * s, "PAUSED", s);
    if (state == GAME_OVER) centerLabel(y + 3 * s, "WELL FULL", s);
    if (state == PAUSED) centerLabel(y + 11 * s, "P RESUME", s);
    if (state == READY) centerLabel(y + 11 * s, "ENTER PLAY", s);
    if (state == GAME_OVER) {
        if (boxW >= 45 * s) {
            centerLabel(y + 11 * s, "ENTER AGAIN", s);
        } else {
            centerLabel(y + 11 * s, "ENTER", s);
        }
    }
}

void drawFrame(uint32_t now) {
    // updateDisplay() can hand back a different writable buffer.
    fillRect(0, 0, frameW, frameH, background);
    drawWell();
    drawStack();
    if (state == PLAYING || state == PAUSED) drawActivePiece(now);
    drawHud();
    if (state == READY || state == PAUSED || state == GAME_OVER) drawMessage();
    updateDisplay();
}

int handleKey(int key) {
    if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
    if (key == KEY_ENTER && (state == READY || state == GAME_OVER)) {
        startGame();
        return 1;
    }
    if (key == 'p') {
        if (state == PLAYING) {
            turning = 0;
            queuedDirection = 0;
            state = PAUSED;
            return 1;
        }
        if (state == PAUSED) {
            state = PLAYING;
            fallAt = millis();
            return 1;
        }
    }
    if (state != PLAYING) return 0;

    if (key == KEY_LEFT || key == 'j') return movePiece(0 - 1, 0, 0);
    if (key == KEY_RIGHT || key == 'l') return movePiece(1, 0, 0);
    if (key == KEY_UP || key == 'i') return movePiece(0, 0 - 1, 0);
    if (key == KEY_DOWN || key == 'k') return movePiece(0, 1, 0);
    if (key == 'q') return turnPiece(0, 1);
    if (key == 'a') return turnPiece(0, 0 - 1);
    if (key == 'w') return turnPiece(1, 1);
    if (key == 's') return turnPiece(1, 0 - 1);
    if (key == 'e') return turnPiece(2, 1);
    if (key == 'd') return turnPiece(2, 0 - 1);
    if (key == ' ') {
        pieceZ = landingDepth();
        lockPiece();
        fallAt = millis();
        return 1;
    }
    return 0;
}

int main() {
    swapColorBytes(1);
    enableDirectGraphicMode();
    if (width < 96 || height < 64) {
        printfln("BL3D needs a display of at least 96 x 64 pixels.");
        return 1;
    }
    layout();
    makePalette();

    state = READY;
    level = 1;
    int dirty = 1;
    int dropped = 0;
    int toggledPause = 0;
    int frameInterval = 30;
    if (monochrome) frameInterval = 95;
    uint32_t lastFrame = 0;

    while (true) {
        // Bound each batch so repeat input cannot starve the game clock.
        for (int i = 0; i < 16; i++) {
            int key = readKey();
            if (key == 0) break;
            if (key == KEY_ESCAPE) return 0;
            int pauseKey = key == 'p' || key == 'P';
            if ((key == ' ' && dropped) || (pauseKey && toggledPause)) continue;
            if (handleKey(key)) {
                dirty = 1;
                // Movement and rotation can repeat. Drop and pause act once
                // per press when the keyboard provides held-key state.
                if (key == ' ') dropped = 1;
                if (pauseKey) toggledPause = 1;
            }
        }
        if (dropped && keyHeld(' ') == 0) dropped = 0;
        if (toggledPause && keyHeld('p') == 0 && keyHeld('P') == 0) toggledPause = 0;

        uint32_t now = millis();
        if (advanceGame(now)) dirty = 1;
        if (turning && now - turnAt >= turnDuration()) {
            turning = 0;
            if (queuedDirection != 0) {
                int direction = queuedDirection;
                queuedDirection = 0;
                turnPiece(queuedAxis, direction);
                now = millis();
            }
            dirty = 1;
        }
        if ((dirty || turning) && (lastFrame == 0 || now - lastFrame >= frameInterval)) {
            drawFrame(now);
            lastFrame = millis();
            dirty = 0;
        }
        delay(10);
    }
    return 0;
}
