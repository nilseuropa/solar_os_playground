#include <assert.h>

#define main warpread_main
#include "../apps/warpread/main.c"
#undef main

static const char *blocks[2][4];
static size_t current_chapter;
static uint64_t now;
static bool playback_test;

const solar_os_native_host_api_v1_t *solar_os_native_host_v1(void) { return NULL; }
static bool stopped(void) { return now >= 2000000; }
static bool suspended(void) { return false; }
static void cooperate(void) {}
static void sleep_ms(uint32_t ms) { now += (uint64_t)ms * 1000; }
static uint64_t time_us(void) { return now; }

static int info(solar_os_native_handle_t doc, solar_os_native_document_info_v1_t *data)
{
    assert(doc == 1);
    *data = (solar_os_native_document_info_v1_t){.block_count = 4};
    return 0;
}

static int block(solar_os_native_handle_t doc, size_t index, solar_os_native_document_block_v1_t *data)
{
    assert(doc == 1 && index < 4);
    *data = (solar_os_native_document_block_v1_t){
        .type = index == 0 ? SOLAR_OS_DOC_BLOCK_IMAGE : SOLAR_OS_DOC_BLOCK_PARAGRAPH,
        .text_bytes = blocks[current_chapter][index] ? strlen(blocks[current_chapter][index]) : 0,
    };
    return 0;
}

static int read_block(solar_os_native_handle_t doc, size_t index, size_t offset,
                      char *buffer, size_t capacity, size_t *read)
{
    assert(doc == 1 && index < 4 && index != 0);
    const char *text = blocks[current_chapter][index];
    assert(text && offset <= strlen(text));
    *read = strlen(text) - offset;
    if (*read > capacity) *read = capacity;
    memcpy(buffer, text + offset, *read);
    return 0;
}

static int load_chapter(solar_os_native_handle_t doc, size_t chapter)
{
    assert(doc == 1 && chapter < 2);
    current_chapter = chapter;
    return 0;
}

static const solar_os_native_document_api_v1_t documents = {
    .info = info, .block = block, .read_block = read_block, .load_epub_chapter = load_chapter,
};

typedef struct { uint64_t time; uint8_t key, action; } Key;
static const Key keys[] = {
    {20000, SOLAR_OS_KEY_UP, SOLAR_OS_NATIVE_FOREGROUND_KEY_PRESS},
    {60000, ' ', SOLAR_OS_NATIVE_FOREGROUND_KEY_PRESS},
    {280000, ' ', SOLAR_OS_NATIVE_FOREGROUND_KEY_PRESS},
    {300000, ' ', SOLAR_OS_NATIVE_FOREGROUND_KEY_REPEAT},
    {700000, SOLAR_OS_KEY_DOWN, SOLAR_OS_NATIVE_FOREGROUND_KEY_PRESS},
    {800000, ' ', SOLAR_OS_NATIVE_FOREGROUND_KEY_PRESS},
    {1300000, 'q', SOLAR_OS_NATIVE_FOREGROUND_KEY_PRESS},
};
static size_t key_index;

static int read_key(solar_os_native_foreground_key_v1_t *event, bool *available)
{
    *available = playback_test && key_index < sizeof(keys) / sizeof(keys[0]) && now >= keys[key_index].time;
    if (*available) {
        *event = (solar_os_native_foreground_key_v1_t){.key = keys[key_index].key, .action = keys[key_index].action};
        ++key_index;
    }
    return 0;
}

static const solar_os_native_foreground_api_v1_t os = {
    .struct_size = sizeof(os), .stop_requested = stopped, .cooperate = cooperate,
    .sleep_ms = sleep_ms, .time_us = time_us, .read_key = read_key, .suspend_requested = suspended,
};

static solar_os_gfx_font_t selected_font;
static char shown[WORD_BYTES], previous[WORD_BYTES];
static char speed_status[WORD_BYTES];
static size_t changes;
static int word_x, word_baseline;
static solar_os_gfx_font_t word_font;
static uint32_t word_scale, playback_scale;
static int playback_baseline;
static size_t display_width = 320;
static size_t width(const solar_os_gfx_t *s) { (void)s; return display_width; }
static size_t height(const solar_os_gfx_t *s) { (void)s; return 240; }
static void clear(solar_os_gfx_t *s, solar_os_gfx_color_t color) { (void)s; (void)color; }
static void font(solar_os_gfx_t *s, solar_os_gfx_font_t f) { (void)s; selected_font = f; }
static void color(solar_os_gfx_t *s, solar_os_gfx_color_t c) { (void)s; (void)c; }
static void line(solar_os_gfx_t *s, int x, int y, int x2, int y2)
{ (void)s; (void)x; (void)y; (void)x2; (void)y2; }

static size_t cell_width(solar_os_gfx_font_t font)
{
    if (font == SOLAR_OS_GFX_FONT_SMALL) return 5;
    if (font == SOLAR_OS_GFX_FONT_BOLD_24) return 12;
    if (font == SOLAR_OS_GFX_FONT_BOLD_22) return 11;
    if (font == SOLAR_OS_GFX_FONT_BOLD_20) return 10;
    if (font == SOLAR_OS_GFX_FONT_BOLD_18) return 9;
    if (font == SOLAR_OS_GFX_FONT_BOLD_16) return 8;
    if (font == SOLAR_OS_GFX_FONT_BOLD_14) return 7;
    return 6;
}

static size_t text_advance(solar_os_gfx_t *s, const char *text, size_t length)
{
    (void)s;
    size_t advance = cell_width(selected_font);
    size_t cells = 0;
    for (size_t i = 0; i < length;) {
        uint32_t ch;
        size_t bytes = solar_os_ui_utf8_decode_n(text + i, length - i, &ch);
        assert(bytes);
        i += bytes;
        ++cells;
    }
    return cells * advance;
}

static size_t fit(solar_os_gfx_t *s, const char *text, size_t length, size_t pixels, size_t *advance)
{
    (void)s;
    size_t fit_bytes = 0, used = 0;
    size_t step = cell_width(selected_font);
    while (fit_bytes < length && used + step <= pixels) {
        uint32_t ch;
        size_t bytes = solar_os_ui_utf8_decode_n(text + fit_bytes, length - fit_bytes, &ch);
        assert(bytes);
        fit_bytes += bytes;
        used += step;
    }
    if (advance) *advance = used;
    return fit_bytes;
}

static void span(solar_os_gfx_t *s, int x, int y, const char *text, size_t length)
{
    (void)s;
    if (selected_font != SOLAR_OS_GFX_FONT_SMALL) {
        word_x = x;
        word_baseline = y;
        word_scale = SOLAR_OS_GFX_TEXT_SCALE_ONE;
        word_font = selected_font;
    }
    char *destination = selected_font != SOLAR_OS_GFX_FONT_SMALL ? shown : y == 9 ? speed_status : NULL;
    if (destination) {
        assert(length < WORD_BYTES);
        memcpy(destination, text, length);
        destination[length] = '\0';
    }
}

static void present(solar_os_gfx_t *s)
{
    (void)s;
    if (!playback_test) return;
    if (!strcmp(previous, shown)) return;
    const char *expected[] = {"one", "two", "three", "Finished"};
    const uint64_t timing[] = {0, 250000, 1000000, 1200000};
    assert(changes < sizeof(expected) / sizeof(expected[0]));
    assert(!strcmp(shown, expected[changes]));
    assert(now == timing[changes]);
    /* The focal glyph stays at the same left-of-center point for every word. */
    size_t focus = recognition_point(shown, strlen(shown));
    assert(word_font == SOLAR_OS_GFX_FONT_BOLD_24);
    if (changes == 0) {
        playback_scale = word_scale;
        playback_baseline = word_baseline;
    }
    assert(word_scale == playback_scale && word_baseline == playback_baseline);
    int left = scale_coordinate((int)(focus * cell_width(word_font)), word_scale);
    int right = scale_coordinate((int)((focus + 1) * cell_width(word_font)), word_scale);
    assert(word_x + left + (right - left) / 2 == 120);
    if (changes == 1) assert(!strcmp(speed_status, "Reading  325 WPM"));
    if (changes == 2) assert(!strcmp(speed_status, "Reading  300 WPM"));
    ++changes;
    strcpy(previous, shown);
}

static const solar_os_native_gfx_api_v1_t gfx = {
    .width = width, .height = height, .clear = clear, .set_font = font, .set_color = color,
    .line = line, .text_advance = text_advance, .text_fit = fit, .text_span = span, .present = present,
};

static int text_metrics(solar_os_gfx_t *s, const char *text, size_t length,
                        solar_os_native_gfx_text_metrics_v1_t *metrics)
{
    int advance = (int)text_advance(s, text, length);
    int font_height = selected_font == SOLAR_OS_GFX_FONT_BOLD_24 ? 24 :
                      selected_font == SOLAR_OS_GFX_FONT_BOLD_22 ? 22 : 20;
    *metrics = (solar_os_native_gfx_text_metrics_v1_t){
        .advance = advance, .right = advance, .ascent = font_height - 4, .descent = -4,
    };
    return 0;
}

static int text_scaled(solar_os_gfx_t *s, int x, int baseline, const char *text,
                       size_t length, uint32_t scale)
{
    span(s, x, baseline, text, length);
    word_scale = scale;
    return 0;
}

static Reader new_reader(size_t chapters)
{
    current_chapter = 0;
    Reader reader = {.doc = 1, .chapters = chapters};
    assert(!info(reader.doc, &reader.info));
    return reader;
}

int main(void)
{
    Services services = {.os = &os, .documents = &documents, .gfx = &gfx};
    assert(file_format("book.EPUB") == FORMAT_EPUB);
    assert(file_format("notes.MARKDOWN") == FORMAT_MARKDOWN);
    assert(file_format("book.xhtml") == FORMAT_HTML);
    assert(file_format("notes.TEXT") == FORMAT_TEXT);
    assert(file_format("photo.jpg") == FORMAT_UNKNOWN);
    assert(recognition_point("I", 1) == 0);
    assert(recognition_point("the", 3) == 1);
    assert(recognition_point("recognition", 11) == 3);
    assert(recognition_point("\"caf\xc3\xa9,\"", 8) == 2);
    /* UTF-8 offsets and letter width are distinct from raw byte counts. */
    assert(recognition_point("\xc3\xa9lan", 5) == 2);
    assert(reading_anchor(320) == 120);
    assert(reading_anchor(64) == 24);
    int x, glyph_width;
    selected_font = SOLAR_OS_GFX_FONT_BOLD_20;
    assert(anchored_word(&services, "I", 1, 320, 160, &x, &glyph_width));
    assert(x == 155 && glyph_width == 10);
    assert(anchored_word(&services, "recognition", 11, 320, 160, &x, &glyph_width));
    assert(x == 125 && glyph_width == 10);
    assert(anchored_word(&services, "\xc3\xa9lan", 5, 320, 160, &x, &glyph_width));
    assert(x == 145 && glyph_width == 10);
    assert(!anchored_word(&services, "recognition", 11, 64, 32, &x, &glyph_width));
    solar_os_native_gfx_api_v1_t scaling_gfx = gfx;
    scaling_gfx.struct_size = sizeof(scaling_gfx);
    scaling_gfx.text_metrics = text_metrics;
    scaling_gfx.text_scaled = text_scaled;
    services.gfx = &scaling_gfx;
    ReadingLayout layout = {0};
    Reader font_reader = {.chapters = 1};
    assert(draw_word(&services, &font_reader, &layout, "test", "Warpread", 300, true, false) == 8);
    uint32_t fixed_scale = word_scale;
    int fixed_baseline = word_baseline;
    assert(fixed_scale > SOLAR_OS_GFX_TEXT_SCALE_ONE && word_font == SOLAR_OS_GFX_FONT_BOLD_24);
    assert(fixed_scale > 2 * SOLAR_OS_GFX_TEXT_SCALE_ONE);
    assert(fixed_scale < 3 * SOLAR_OS_GFX_TEXT_SCALE_ONE);
    int glyph_left = word_x + scale_coordinate(2 * 12, fixed_scale);
    int glyph_right = word_x + scale_coordinate(3 * 12, fixed_scale);
    assert(glyph_left + (glyph_right - glyph_left) / 2 == 120);
    assert(word_x >= 4 && word_x + scale_coordinate(8 * 12, fixed_scale) <= 316);
    assert(draw_word(&services, &font_reader, &layout, "test", "I", 300, true, false) == 1);
    assert(word_scale == fixed_scale && word_baseline == fixed_baseline && word_font == SOLAR_OS_GFX_FONT_BOLD_24);
    assert(draw_word(&services, &font_reader, &layout, "test", "presentation", 300, true, false) == 12);
    assert(word_scale == fixed_scale && word_baseline == fixed_baseline);
    const char *long_word = "electroencephalograms";
    size_t fragment = draw_word(&services, &font_reader, &layout, "test", long_word, 300, true, false);
    assert(fragment > 0 && fragment < strlen(long_word));
    assert(word_scale == fixed_scale && word_baseline == fixed_baseline);
    assert(draw_word(&services, &font_reader, &layout, "test", long_word + fragment, 300, true, false) == strlen(long_word) - fragment);
    assert(word_scale == fixed_scale && word_baseline == fixed_baseline);
    services.gfx = &gfx;
    display_width = 136;
    assert(draw_word(&services, &font_reader, &layout, "test", "Warpread", 300, true, false) == 8);
    assert(word_font == SOLAR_OS_GFX_FONT_BOLD_20);
    assert(draw_word(&services, &font_reader, &layout, "test", "I", 300, true, false) == 1);
    assert(word_font == SOLAR_OS_GFX_FONT_BOLD_20);
    display_width = 320;

    char long_block[800];
    memset(long_block, ' ', 510);
    strcpy(long_block + 510, "caf\xc3\xa9\xc2\xa0next ");
    size_t offset = strlen(long_block);
    memset(long_block + offset, 'x', 200);
    strcpy(long_block + offset + 200, " tail");
    blocks[0][0] = "ignored image";
    blocks[0][1] = long_block;
    blocks[0][2] = "\t\n";
    blocks[0][3] = "end";
    blocks[1][1] = "chapter two";
    Reader reader = new_reader(2);
    char word[WORD_BYTES];
    assert(next_word(&services, &reader, word) == 1 && !strcmp(word, "caf\xc3\xa9"));
    assert(next_word(&services, &reader, word) == 1 && !strcmp(word, "next"));
    assert(next_word(&services, &reader, word) == 1 && strlen(word) == WORD_BYTES - 1);
    assert(next_word(&services, &reader, word) == 1 && strlen(word) == 200 - (WORD_BYTES - 1));
    assert(next_word(&services, &reader, word) == 1 && !strcmp(word, "tail"));
    assert(next_word(&services, &reader, word) == 1 && !strcmp(word, "end"));
    assert(next_word(&services, &reader, word) == 1 && !strcmp(word, "chapter"));
    assert(next_word(&services, &reader, word) == 1 && !strcmp(word, "two"));
    assert(next_word(&services, &reader, word) == 0);

    blocks[0][1] = "one two three";
    blocks[0][2] = blocks[0][3] = NULL;
    reader = new_reader(1);
    playback_test = true;
    assert(!play(&services, &reader, "test.txt"));
    assert(changes == 4 && key_index == sizeof(keys) / sizeof(keys[0]));
    now = key_index = changes = 0;
    previous[0] = '\0';
    services.gfx = &scaling_gfx;
    reader = new_reader(1);
    assert(!play(&services, &reader, "test.txt"));
    assert(changes == 4 && playback_scale == fixed_scale && playback_baseline == fixed_baseline);
    puts("Warpread token streaming, chapter order, pacing and pause passed");
    return 0;
}
