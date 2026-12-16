static void box(Tracker *t, int x, int y, int w, int h, bool ink)
{
    int left = limit(x, 0, width(t)) * t->scale;
    int right = limit(x+w, 0, width(t)) * t->scale;
    int top = limit(y, 0, height(t)) * t->scale;
    int bottom = limit(y+h, 0, height(t)) * t->scale;
    for (int py = top; py < bottom; ++py) {
        uint8_t *row = t->frame + py * t->stride;
        for (int px = left; px < right; ++px) {
            uint8_t mask = 1U << (px & 7);
            if (ink) row[px >> 3] |= mask;
            else row[px >> 3] &= ~mask;
        }
    }
}

static void text(Tracker *t, int x, int y, int clip, const char *string, bool ink)
{
    unsigned scale = t->scale;
    for (const unsigned char *p = (const unsigned char *)string; *p && x+5 <= clip; ++p, x += 6) {
        if (x < 0 || y < 0 || y+8 > height(t)) continue;
        unsigned c = (*p >= 32 && *p <= 126) ? *p : '?';
        for (unsigned gy = 0; gy < 8; ++gy) {
            unsigned bits = font[c - 32][gy];
            for (unsigned gx = 0; gx < 5; ++gx) {
                if (!(bits & (16U >> gx))) continue;
                unsigned px = (x + gx) * scale, py = (y + gy) * scale;
                for (unsigned sy = 0; sy < scale; ++sy) {
                    uint8_t *row = t->frame + (py + sy) * t->stride;
                    for (unsigned sx = 0; sx < scale; ++sx) {
                        unsigned column = px + sx;
                        uint8_t mask = 1U << (column & 7);
                        if (ink) row[column >> 3] |= mask;
                        else row[column >> 3] &= ~mask;
                    }
                }
            }
        }
    }
}

static void field(Tracker *t, int x, int y, int w, const char *s, bool selected)
{
    if (selected) box(t, x, y, w, ROW_HEIGHT, true);
    text(t, x + 2, y + 2, x + w - 1, s, !selected);
}
