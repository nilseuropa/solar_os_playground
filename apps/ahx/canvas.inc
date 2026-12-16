bool update_layout(Tracker *t)
{
    uint16_t w = 0, h = 0;
    if (!t->gfx_api->dimensions(t->gfx, &w, &h)) return false;
    TrackerLayout *l = &t->layout;
    if (w == l->width && h == l->height) return false;

    // Baselines and heights follow the firmware's regular mono faces.
    static const struct {
        unsigned min_width, min_height;
        solar_os_gfx_font_t font;
        int baseline, row;
    } faces[] = {
        {400, 310, SOLAR_OS_GFX_FONT_MONO_20, 18, 24},
        {350, 260, SOLAR_OS_GFX_FONT_MONO_18, 16, 22},
        {220, 210, SOLAR_OS_GFX_FONT_MONO_16, 15, 20},
        {168, 160, SOLAR_OS_GFX_FONT_MONO_14, 13, 17},
        {0, 0, SOLAR_OS_GFX_FONT_MONO_12, 11, 15},
    };
    unsigned face = 0;
    while (w < faces[face].min_width || h < faces[face].min_height) ++face;
    t->help_top = 0;
    l->width = w;
    l->height = h;
    l->row = faces[face].row;
    l->baseline = faces[face].baseline;
    l->font = faces[face].font;
    t->gfx_api->set_font(t->gfx, l->font);
    l->advance = t->gfx_api->text_advance(t->gfx, "0", 1);
    if (l->advance < 1) l->advance = 1;
    return true;
}

static void ink(Tracker *t, bool black)
{
    t->gfx_api->set_color(t->gfx, black ? SOLAR_OS_GFX_COLOR_BLACK : SOLAR_OS_GFX_COLOR_WHITE);
}

static void box(Tracker *t, int x, int y, int w, int h, bool black)
{
    if (w <= 0 || h <= 0) return;
    ink(t, black);
    t->gfx_api->fill_rect(t->gfx, x, y, w, h);
}

static size_t fit(Tracker *t, int pixels, const char *string)
{
    if (pixels <= 0) return 0;
    return t->gfx_api->text_fit(t->gfx, string, strlen(string), pixels, NULL);
}

static void span(Tracker *t, int x, int y, const char *string, size_t count, bool black)
{
    if (!count) return;
    ink(t, black);
    t->gfx_api->text_span(t->gfx, x, y+t->layout.baseline, string, count);
}

static void text(Tracker *t, int x, int y, int right, const char *string, bool black)
{
    span(t, x, y, string, fit(t, right-x, string), black);
}

static void field(Tracker *t, int x, int y, int w, const char *s, bool selected)
{
    if (selected) box(t, x, y, w, t->layout.row, true);
    text(t, x+2, y, x + w - 2, s, !selected);
}

static void right_field(Tracker *t, int x, int y, int w, const char *label, unsigned value, bool selected)
{
    char digits[12];
    snprintf(digits, sizeof(digits), "%u", value);
    int number_x = x+w-3 - (int)strlen(digits)*t->layout.advance;
    if (selected) box(t, x, y, w, t->layout.row, true);
    text(t, x+2, y, number_x-3, label, !selected);
    text(t, number_x, y, x+w-2, digits, !selected);
}

static void cursor(Tracker *t, int x, int y, const char *string, int count)
{
    box(t, x, y, count*t->layout.advance, t->layout.row, true);
    span(t, x, y, string, count, false);
}
