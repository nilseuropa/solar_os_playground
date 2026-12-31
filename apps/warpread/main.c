#include "solar_os_native_abi.h"
#include "solar_os_native_app_abi.h"
#include "solar_os_native_application_abi.h"
#include "solar_os_native_client_ui_utf8.h"
#include "solar_os_native_document_abi.h"
#include "solar_os_native_gfx_abi.h"
#include "solar_os_native_storage_browser_abi.h"

#include <stdio.h>
#include <string.h>

SOLAR_OS_NATIVE_APP_MANIFEST = {
    .magic = SOLAR_OS_NATIVE_APP_MANIFEST_MAGIC,
    .lifecycle_abi = SOLAR_OS_NATIVE_APP_LIFECYCLE_ABI,
    .struct_size = sizeof(solar_os_native_app_manifest_v2_t),
    .app_class = SOLAR_OS_NATIVE_APP_CLASS_GUI,
    .flags = SOLAR_OS_NATIVE_APP_RESUMABLE,
    .worker_stack_bytes = 16384,
    .worker_priority = 4,
    .tick_interval_ms = 8,
    .id = "warpread",
    .summary = "Rapid Serial Visual Presentation reader",
    .file_extensions = ".txt .text .md .markdown .epub .html .htm .xhtml",
};

#define WORD_BYTES 128
#define READ_BYTES 512
#define MIN_WPM 100
#define MAX_WPM 1000
#define WPM_STEP 25

typedef enum { FORMAT_TEXT, FORMAT_MARKDOWN, FORMAT_HTML, FORMAT_EPUB, FORMAT_UNKNOWN } Format;

typedef struct {
    const solar_os_native_foreground_api_v1_t *os;
    const solar_os_native_application_api_v1_t *app;
    const solar_os_native_gfx_api_v1_t *gfx;
    const solar_os_native_document_api_v1_t *documents;
    const solar_os_native_storage_browser_api_v1_t *browser;
    solar_os_gfx_t *surface;
} Services;

typedef struct {
    solar_os_native_handle_t doc;
    solar_os_native_document_info_v1_t info;
    size_t chapter, chapters;
    size_t block, block_bytes, offset;
    size_t buffer_offset, buffer_bytes;
    char buffer[READ_BYTES];
    bool epub;
} Reader;

static Format file_format(const char *path)
{
    const char *suffix = strrchr(path, '.');
    if (!suffix) return FORMAT_UNKNOWN;
    char extension[12];
    size_t len = strlen(suffix);
    if (len >= sizeof(extension)) return FORMAT_UNKNOWN;
    for (size_t i = 0; i <= len; ++i) {
        char ch = suffix[i];
        extension[i] = ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch;
    }
    if (!strcmp(extension, ".txt") || !strcmp(extension, ".text")) return FORMAT_TEXT;
    if (!strcmp(extension, ".md") || !strcmp(extension, ".markdown")) return FORMAT_MARKDOWN;
    if (!strcmp(extension, ".html") || !strcmp(extension, ".htm") || !strcmp(extension, ".xhtml")) return FORMAT_HTML;
    if (!strcmp(extension, ".epub")) return FORMAT_EPUB;
    return FORMAT_UNKNOWN;
}

static bool supported_file(const char *path, void *user)
{
    (void)user;
    return file_format(path) != FORMAT_UNKNOWN;
}

static int graphics_start(Services *s)
{
    s->surface = s->app->gfx();
    if (!s->surface) return SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
    return s->app->set_graphics_active(true);
}

static int resume_if_needed(Services *s, bool *redraw)
{
    if (!s->os->suspend_requested()) return 0;
    s->surface = NULL;
    int code = s->os->suspend();
    if (code || s->os->stop_requested()) return code;
    *redraw = true;
    return graphics_start(s);
}

static int poll_key(const Services *s, int *key, bool *repeat)
{
    *key = 0;
    *repeat = false;
    for (int i = 0; i < 16; ++i) {
        solar_os_native_foreground_key_v1_t event;
        bool available = false;
        int code = s->os->read_key(&event, &available);
        if (code || !available) return code;
        if (event.reset || event.action == SOLAR_OS_NATIVE_FOREGROUND_KEY_RELEASE) continue;
        *key = event.key;
        *repeat = event.action == SOLAR_OS_NATIVE_FOREGROUND_KEY_REPEAT;
        return 0;
    }
    return 0;
}

static bool exit_key(int key)
{
    return key == SOLAR_OS_KEY_ESCAPE || key == SOLAR_OS_KEY_APP_EXIT || key == 'q' || key == 'Q';
}

static void label(const Services *s, int x, int y, int width, const char *text, bool center)
{
    if (width <= 0) return;
    size_t advance;
    size_t fit = s->gfx->text_fit(s->surface, text, strlen(text), (size_t)width, &advance);
    if (center && advance < (size_t)width) x += (width - (int)advance) / 2;
    s->gfx->text_span(s->surface, x, y, text, fit);
}

static int browser_rows(int height)
{
    int rows = (height - 24) / 12;
    return rows > 0 ? rows : 1;
}

static int browse_file(Services *s, char *path, size_t capacity)
{
    if (!s->browser) return SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
    solar_os_native_handle_t browser = 0;
    int code = s->browser->create(&browser);
    if (!code) code = s->os->resolve_path(".", path, capacity);
    if (!code) code = s->browser->open(browser, path, supported_file, NULL);
    bool redraw = true, selected = false, quit = false;
    size_t top = 0;
    const char *message = NULL;
    while (!code && !selected && !quit && !s->os->stop_requested()) {
        code = resume_if_needed(s, &redraw);
        if (code || s->os->stop_requested()) break;
        int width = (int)s->gfx->width(s->surface);
        int height = (int)s->gfx->height(s->surface);
        int rows = browser_rows(height);
        if (redraw) {
            solar_os_native_storage_browser_info_v1_t info;
            code = s->browser->info(browser, &info);
            if (code) break;
            if (info.cursor < top) top = info.cursor;
            if (info.cursor >= top + (size_t)rows) top = info.cursor - (size_t)rows + 1;
            s->gfx->clear(s->surface, SOLAR_OS_GFX_COLOR_WHITE);
            s->gfx->set_color(s->surface, SOLAR_OS_GFX_COLOR_BLACK);
            s->gfx->set_font(s->surface, SOLAR_OS_GFX_FONT_SMALL);
            label(s, 3, 10, width - 6, info.path, false);
            if (!info.count) label(s, 3, 22, width - 6, "No documents", false);
            for (int row = 0; row < rows && top + (size_t)row < info.count; ++row) {
                solar_os_storage_browser_entry_t entry;
                code = s->browser->entry(browser, top + (size_t)row, &entry);
                if (code) break;
                char text[SOLAR_OS_STORAGE_BROWSER_NAME_MAX + 3];
                snprintf(text, sizeof(text), "%s%s", entry.name, entry.is_directory ? "/" : "");
                int y = 12 + row * 12;
                bool active = top + (size_t)row == info.cursor;
                s->gfx->set_color(s->surface, SOLAR_OS_GFX_COLOR_BLACK);
                if (active) {
                    s->gfx->fill_rect(s->surface, 0, y, width, 12);
                    s->gfx->set_color(s->surface, SOLAR_OS_GFX_COLOR_WHITE);
                }
                label(s, 3, y + 10, width - 6, text, false);
            }
            if (code) break;
            s->gfx->set_color(s->surface, SOLAR_OS_GFX_COLOR_BLACK);
            if (height >= 36) label(s, 3, height - 2, width - 6,
                message ? message : "Up/Down  Enter open  Esc", false);
            s->gfx->present(s->surface);
            redraw = false;
        }
        int key;
        bool repeat;
        code = poll_key(s, &key, &repeat);
        if (code) break;
        if (exit_key(key)) quit = true;
        if (key == SOLAR_OS_KEY_UP || key == SOLAR_OS_KEY_DOWN ||
            key == SOLAR_OS_KEY_PAGE_UP || key == SOLAR_OS_KEY_PAGE_DOWN) {
            int amount = (key == SOLAR_OS_KEY_UP || key == SOLAR_OS_KEY_DOWN) ? 1 : rows;
            code = s->browser->move(browser, (key == SOLAR_OS_KEY_UP || key == SOLAR_OS_KEY_PAGE_UP) ? -amount : amount);
            message = NULL;
            redraw = true;
        } else if (key == SOLAR_OS_KEY_ENTER && !repeat) {
            int result = s->browser->activate(browser, path, capacity, &selected, supported_file, NULL);
            message = result ? "Cannot open selection" : NULL;
            if (!result && !selected) top = 0;
            redraw = true;
        }
        s->os->sleep_ms(20);
    }
    if (browser) s->browser->close(browser);
    if (!code && !selected) code = SOLAR_OS_NATIVE_ERROR_CANCELLED;
    return code;
}

static int load_html(const Services *s, const solar_os_native_host_api_v1_t *host,
                     Reader *reader, const char *path)
{
    const solar_os_native_memory_api_v1_t *memory = host->get_service(
        SOLAR_OS_NATIVE_MEMORY_SERVICE, SOLAR_OS_NATIVE_MEMORY_ABI,
        offsetof(solar_os_native_memory_api_v1_t, alloc_internal));
    if (!memory) return SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
    uint32_t bytes;
    int code = s->os->file_size(path, &bytes);
    if (code) return code;
    if (bytes > SOLAR_OS_DOCUMENT_MAX_BYTES) return SOLAR_OS_NATIVE_ERROR_INVALID_SIZE;
    char *source = memory->alloc((size_t)bytes + 1);
    if (!source) return SOLAR_OS_NATIVE_ERROR_NO_MEMORY;
    size_t offset = 0;
    while (offset < bytes && !code && !s->os->stop_requested()) {
        size_t length = bytes - offset;
        if (length > 4096) length = 4096;
        size_t read = 0;
        code = s->os->read_file(path, (uint32_t)offset, source + offset, length, &read);
        if (!code && read != length) code = SOLAR_OS_NATIVE_ERROR_IO;
        offset += read;
    }
    if (!code && s->os->stop_requested()) code = SOLAR_OS_NATIVE_ERROR_CANCELLED;
    if (!code) {
        source[bytes] = '\0';
        code = s->documents->parse(reader->doc, SOLAR_OS_DOCUMENT_HTML, source, bytes, path);
    }
    memory->free(source);
    return code;
}

static int load_document(const Services *s, const solar_os_native_host_api_v1_t *host,
                         Reader *reader, const char *path)
{
    Format format = file_format(path);
    int code = s->documents->create(&reader->doc);
    if (code) return code;
    reader->chapters = 1;
    if (format == FORMAT_EPUB) {
        reader->epub = true;
        code = s->documents->open_epub(reader->doc, path, &reader->chapters);
    } else if (format == FORMAT_HTML) {
        code = load_html(s, host, reader, path);
    } else if (format == FORMAT_TEXT || format == FORMAT_MARKDOWN) {
        code = s->documents->load(reader->doc, format == FORMAT_MARKDOWN ?
            SOLAR_OS_DOCUMENT_MARKDOWN : SOLAR_OS_DOCUMENT_TEXT, path);
    } else {
        code = SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
    }
    if (!code) code = s->documents->info(reader->doc, &reader->info);
    return code;
}

/* Move through parsed blocks and EPUB spine entries without copying a chapter. */
static int select_block(const Services *s, Reader *r)
{
    while (!s->os->stop_requested()) {
        if (r->block >= r->info.block_count) {
            if (r->chapter + 1 >= r->chapters) return 0;
            int code = s->documents->load_epub_chapter(r->doc, ++r->chapter);
            if (!code) code = s->documents->info(r->doc, &r->info);
            if (code) return code;
            r->block = 0;
        }
        if (r->block >= r->info.block_count) continue;
        solar_os_native_document_block_v1_t block;
        int code = s->documents->block(r->doc, r->block, &block);
        if (code) return code;
        if (block.text_bytes && block.type != SOLAR_OS_DOC_BLOCK_IMAGE &&
            block.type != SOLAR_OS_DOC_BLOCK_RULE && block.type != SOLAR_OS_DOC_BLOCK_BLANK) {
            r->block_bytes = block.text_bytes;
            r->offset = r->buffer_bytes = 0;
            return 1;
        }
        ++r->block;
        solar_os_native_foreground_cooperate(s->os);
    }
    return SOLAR_OS_NATIVE_ERROR_CANCELLED;
}

static bool whitespace(uint32_t ch)
{
    return ch <= 0x20U || ch == 0x7fU || ch == 0x85U || ch == 0xa0U || ch == 0x1680U ||
        (ch >= 0x2000U && ch <= 0x200aU) || ch == 0x2028U || ch == 0x2029U ||
        ch == 0x202fU || ch == 0x205fU || ch == 0x3000U || ch == 0xfeffU;
}

/* One UTF-8 token (or a bounded fragment). Whitespace and block boundaries
 * delimit words; malformed UTF-8 becomes a replacement character. */
static int next_word(const Services *s, Reader *r, char word[WORD_BYTES])
{
    size_t length = 0;
    word[0] = '\0';
    while (!s->os->stop_requested()) {
        if (!r->block_bytes) {
            int result = select_block(s, r);
            if (result <= 0) return result;
        }
        if (r->offset >= r->block_bytes) {
            ++r->block;
            r->block_bytes = 0;
            if (length) break;
            continue;
        }
        size_t remaining = r->block_bytes - r->offset;
        size_t needed = remaining < 4 ? remaining : 4;
        if (!r->buffer_bytes || r->offset - r->buffer_offset + needed > r->buffer_bytes) {
            int code = s->documents->read_block(r->doc, r->block, r->offset,
                r->buffer, sizeof(r->buffer), &r->buffer_bytes);
            if (code) return code;
            if (r->buffer_bytes < needed) return SOLAR_OS_NATIVE_ERROR_IO;
            r->buffer_offset = r->offset;
            solar_os_native_foreground_cooperate(s->os);
        }
        size_t index = r->offset - r->buffer_offset;
        uint32_t ch;
        size_t consumed = solar_os_ui_utf8_decode_checked(r->buffer + index, r->buffer_bytes - index, &ch);
        if (!consumed) {
            ch = '?';
            consumed = 1;
        }
        if (whitespace(ch)) {
            r->offset += consumed;
            if (length) break;
            continue;
        }
        char encoded[4];
        size_t bytes = solar_os_ui_utf8_encode(ch, encoded);
        if (length + bytes >= WORD_BYTES) break;
        memcpy(word + length, encoded, bytes);
        length += bytes;
        r->offset += consumed;
    }
    word[length] = '\0';
    if (s->os->stop_requested()) return SOLAR_OS_NATIVE_ERROR_CANCELLED;
    return length ? 1 : 0;
}

static bool recognition_character(uint32_t ch)
{
    if (ch < 0x80U) {
        return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9');
    }
    /* Punctuation and combining marks should not become fixation targets. */
    return !(ch >= 0x0300U && ch <= 0x036fU) &&
        !(ch >= 0x2000U && ch <= 0x206fU) &&
        !(ch >= 0x3000U && ch <= 0x303fU) &&
        ch != 0x00abU && ch != 0x00bbU;
}

/* Approximate the optimal viewing position for left-to-right words at about
 * one third of the letter sequence. Work in UTF-8 byte offsets so punctuation
 * at the ends and multibyte characters do not move the fixation target. */
static size_t recognition_point(const char *text, size_t bytes)
{
    size_t positions[WORD_BYTES];
    size_t count = 0;
    for (size_t at = 0; at < bytes;) {
        uint32_t ch;
        size_t length = solar_os_ui_utf8_decode_n(text + at, bytes - at, &ch);
        if (!length) break;
        if (recognition_character(ch)) positions[count++] = at;
        at += length;
    }
    return count ? positions[count / 3] : 0;
}

/* Reserve more space after the recognition letter, which falls near the
 * first third of a typical word. */
static int reading_anchor(int width)
{
    return width * 3 / 8;
}

/* Align the selected glyph's advance midpoint with a fixed screen point.
 * Check both edges of the word before accepting a font or fragment. */
static bool anchored_word(const Services *s, const char *text, size_t bytes,
                          int width, int anchor, int *x, int *focus_width)
{
    size_t focus = recognition_point(text, bytes);
    size_t focus_end = solar_os_ui_utf8_next(text, focus);
    size_t preceding = s->gfx->text_advance(s->surface, text, focus);
    size_t glyph = s->gfx->text_advance(s->surface, text + focus, focus_end - focus);
    int start = anchor - (int)preceding - (int)glyph / 2;
    int margin = width > 8 ? 4 : 0;
    if (start < margin || start >= width - margin) return false;
    if (s->gfx->text_fit(s->surface, text, bytes, (size_t)(width - margin - start), NULL) != bytes) {
        return false;
    }
    *x = start;
    *focus_width = glyph ? (int)glyph : 1;
    return true;
}

typedef struct {
    int x, baseline, top, bottom, focus_width;
    uint32_t scale;
} WordPlacement;

static int scale_coordinate(int value, uint32_t scale)
{
    int64_t product = (int64_t)value * scale;
    return product >= 0 ? (int)(product / SOLAR_OS_GFX_TEXT_SCALE_ONE) :
        (int)(-((-product + SOLAR_OS_GFX_TEXT_SCALE_ONE - 1) / SOLAR_OS_GFX_TEXT_SCALE_ONE));
}

static bool scaled_font_available(const Services *s)
{
    return s->gfx->struct_size >= offsetof(solar_os_native_gfx_api_v1_t, text_scaled) +
        sizeof(s->gfx->text_scaled) && s->gfx->text_metrics && s->gfx->text_scaled;
}

static bool scaled_placement(const Services *s, const char *text, size_t bytes,
                            int width, int top, int bottom, uint32_t scale,
                            WordPlacement *placement)
{
    solar_os_native_gfx_text_metrics_v1_t metrics;
    if (s->gfx->text_metrics(s->surface, text, bytes, &metrics)) return false;
    size_t focus = recognition_point(text, bytes);
    size_t end = solar_os_ui_utf8_next(text, focus);
    int preceding = (int)s->gfx->text_advance(s->surface, text, focus);
    int glyph = (int)s->gfx->text_advance(s->surface, text + focus, end - focus);
    int focus_start = scale_coordinate(preceding, scale);
    int focus_end = scale_coordinate(preceding + glyph, scale);
    int x = reading_anchor(width) - focus_start - (focus_end - focus_start) / 2;
    int ink_top = scale_coordinate(-metrics.ascent, scale);
    int ink_bottom = scale_coordinate(-metrics.descent, scale);
    int ink_height = ink_bottom - ink_top;
    int margin = width > 8 ? 4 : 0;
    if (x + scale_coordinate(metrics.left, scale) < margin ||
        x + scale_coordinate(metrics.right, scale) > width - margin ||
        ink_height <= 0 || ink_height > bottom - top) return false;
    int y = top + (bottom - top - ink_height) / 2;
    *placement = (WordPlacement){
        .x = x, .baseline = y - ink_top, .top = y, .bottom = y + ink_height,
        .focus_width = focus_end > focus_start ? focus_end - focus_start : 1, .scale = scale,
    };
    return true;
}

typedef struct {
    int width, height, area_top, area_bottom;
    solar_os_gfx_font_t font;
    WordPlacement placement;
} ReadingLayout;

static ReadingLayout choose_layout(const Services *s, int width, int height)
{
    const solar_os_gfx_font_t fonts[] = {SOLAR_OS_GFX_FONT_BOLD_24, SOLAR_OS_GFX_FONT_BOLD_22,
        SOLAR_OS_GFX_FONT_BOLD_20, SOLAR_OS_GFX_FONT_BOLD_18, SOLAR_OS_GFX_FONT_BOLD_16,
        SOLAR_OS_GFX_FONT_BOLD_14, SOLAR_OS_GFX_FONT_BOLD_12, SOLAR_OS_GFX_FONT_BITMAP_8};
    const int font_heights[] = {24, 22, 20, 18, 16, 14, 12, 8};
    /* Reserve enough width for a twelve-letter word around the recognition
     * point. Calibrate once per display so neither glyph size nor baseline
     * shifts as the text advances. */
    const char reference[] = "presentation";
    const size_t reference_bytes = sizeof(reference) - 1;
    ReadingLayout layout = {
        .width = width, .height = height,
        .area_top = height >= 100 ? 36 : 12,
        .area_bottom = height >= 80 ? height - 31 : height >= 54 ? height - 12 : height - 2,
    };
    bool scaled = scaled_font_available(s);
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); ++i) {
        layout.font = fonts[i];
        s->gfx->set_font(s->surface, layout.font);
        int baseline = height / 2 + font_heights[i] / 3;
        layout.placement = (WordPlacement){
            .baseline = baseline, .top = baseline - font_heights[i], .bottom = baseline + 4,
        };
        if (scaled) {
            solar_os_native_gfx_text_metrics_v1_t metrics;
            if (s->gfx->text_metrics(s->surface, reference, reference_bytes, &metrics)) continue;
            int natural_height = metrics.ascent - metrics.descent;
            if (natural_height <= 0) continue;
            int low = natural_height, high = layout.area_bottom - layout.area_top;
            while (low <= high) {
                int target_height = low + (high - low) / 2;
                uint32_t scale = (uint32_t)((uint64_t)target_height * SOLAR_OS_GFX_TEXT_SCALE_ONE / natural_height);
                WordPlacement candidate;
                if (scaled_placement(s, reference, reference_bytes, width, layout.area_top,
                                     layout.area_bottom, scale, &candidate)) {
                    layout.placement = candidate;
                    low = target_height + 1;
                } else high = target_height - 1;
            }
            if (layout.placement.scale) break;
        } else {
            int x, focus_width;
            if (font_heights[i] + 20 <= height &&
                anchored_word(s, reference, reference_bytes, width, reading_anchor(width), &x, &focus_width)) break;
        }
    }
    return layout;
}

static bool place_word(const Services *s, const ReadingLayout *layout, const char *text, size_t bytes,
                       int *x, int *focus_width)
{
    if (!layout->placement.scale) {
        return anchored_word(s, text, bytes, layout->width, reading_anchor(layout->width), x, focus_width);
    }
    WordPlacement word;
    if (!scaled_placement(s, text, bytes, layout->width, layout->area_top, layout->area_bottom,
                          layout->placement.scale, &word)) return false;
    /* A fallback glyph can have different vertical metrics. Keep the chosen
     * baseline and check its actual position in the reading area. */
    int shift = layout->placement.baseline - word.baseline;
    if (word.top + shift < layout->area_top || word.bottom + shift > layout->area_bottom) return false;
    *x = word.x;
    *focus_width = word.focus_width;
    return true;
}

static size_t draw_word(const Services *s, const Reader *reader, ReadingLayout *layout, const char *name,
                        const char *word, int wpm, bool paused, bool done)
{
    int width = (int)s->gfx->width(s->surface);
    int height = (int)s->gfx->height(s->surface);
    if (layout->width != width || layout->height != height) *layout = choose_layout(s, width, height);
    char status[96];
    s->gfx->clear(s->surface, SOLAR_OS_GFX_COLOR_WHITE);
    s->gfx->set_color(s->surface, SOLAR_OS_GFX_COLOR_BLACK);
    s->gfx->set_font(s->surface, SOLAR_OS_GFX_FONT_SMALL);
    snprintf(status, sizeof(status), "%s  %d WPM", done ? "Done" : paused ? "Paused" : "Reading", wpm);
    label(s, 2, 9, width - 4, status, true);
    if (height >= 100) {
        label(s, 4, 22, width - 8, name, true);
        s->gfx->line(s->surface, 4, 27, width - 5, 27);
    }
    const char *text = done ? "Finished" : word;
    size_t bytes = strlen(text), fit = bytes;
    int anchor = reading_anchor(width);
    int x = anchor, focus_width = 1;
    s->gfx->set_font(s->surface, layout->font);
    if (!place_word(s, layout, text, fit, &x, &focus_width)) {
        /* Keep the same size for every fragment of an overlong token. */
        size_t pixels = width > 8 ? (size_t)(width - 8) : 0;
        if (layout->placement.scale) {
            pixels = (size_t)((uint64_t)pixels * SOLAR_OS_GFX_TEXT_SCALE_ONE / layout->placement.scale);
        }
        fit = s->gfx->text_fit(s->surface, text, bytes, pixels, NULL);
        while (fit && !place_word(s, layout, text, fit, &x, &focus_width)) {
            fit = solar_os_ui_utf8_previous(text, fit);
        }
    }
    if (!fit && bytes) {
        fit = solar_os_ui_utf8_next(text, 0);
        focus_width = (int)s->gfx->text_advance(s->surface, text, fit);
        if (layout->placement.scale) focus_width = scale_coordinate(focus_width, layout->placement.scale);
        x = anchor - focus_width / 2;
    }
    int baseline = layout->placement.baseline;
    int word_top = layout->placement.top;
    int word_bottom = layout->placement.bottom;
    if (height >= 80) {
        s->gfx->line(s->surface, anchor, word_top - 7, anchor, word_top - 3);
        s->gfx->line(s->surface, anchor, word_bottom + 5, anchor, word_bottom + 9);
    }
    if (layout->placement.scale) s->gfx->text_scaled(s->surface, x, baseline, text, fit, layout->placement.scale);
    else s->gfx->text_span(s->surface, x, baseline, text, fit);
    /* The underline identifies the recognition letter on monochrome and
     * color displays, independent of the current display palette. */
    if (word_bottom + 1 < height && !done) {
        s->gfx->line(s->surface, anchor - focus_width / 2, word_bottom + 1,
                     anchor + (focus_width - 1) / 2, word_bottom + 1);
    }
    s->gfx->set_font(s->surface, SOLAR_OS_GFX_FONT_SMALL);
    if (height >= 54) {
        if (reader->epub) {
            snprintf(status, sizeof(status), "Chapter %u/%u", (unsigned)(reader->chapter + 1), (unsigned)reader->chapters);
        } else {
            unsigned progress = done ? 100 : reader->info.block_count ?
                (unsigned)(reader->block * 100U / reader->info.block_count) : 0;
            snprintf(status, sizeof(status), "%u%%", progress);
        }
        label(s, 3, height - (height >= 80 ? 15 : 2), width - 6, status, true);
    }
    if (height >= 80) label(s, 3, height - 3, width - 6,
        "Up/Down: speed  Space: pause  Esc", true);
    s->gfx->present(s->surface);
    return done ? 0 : fit;
}

static int play(Services *s, Reader *reader, const char *name)
{
    char word[WORD_BYTES];
    int result = next_word(s, reader, word);
    if (result < 0) return result;
    bool paused = true, done = result == 0, redraw = true;
    size_t at = 0, visible = 0;
    int wpm = 300;
    uint64_t deadline = 0;
    ReadingLayout layout = {0};
    while (!s->os->stop_requested()) {
        int code = resume_if_needed(s, &redraw);
        if (code || s->os->stop_requested()) return code;
        int key;
        bool repeat;
        code = poll_key(s, &key, &repeat);
        if (code || exit_key(key)) return code;
        if (key == ' ' && !repeat && !done) {
            paused = !paused;
            redraw = true;
        } else if (key == SOLAR_OS_KEY_UP || key == SOLAR_OS_KEY_DOWN) {
            int speed = wpm + (key == SOLAR_OS_KEY_UP ? WPM_STEP : -WPM_STEP);
            if (speed >= MIN_WPM && speed <= MAX_WPM) {
                wpm = speed;
                redraw = true;
            }
        }
        if (!redraw && !paused && !done && s->os->time_us() >= deadline) {
            at += visible;
            if (!word[at]) {
                result = next_word(s, reader, word);
                if (result < 0) return result;
                at = 0;
                done = result == 0;
            }
            redraw = true;
        }
        if (redraw) {
            visible = draw_word(s, reader, &layout, name, word + at, wpm, paused, done);
            deadline = s->os->time_us() + 60000000U / (unsigned)wpm;
            redraw = false;
        }
        s->os->sleep_ms(10);
    }
    return 0;
}

int main(int argc, char **argv)
{
    const solar_os_native_host_api_v1_t *host = solar_os_native_host_v1();
    const char *argument = argc == 2 ? argv[1] : argc == 3 && !strcmp(argv[1], "--file") ? argv[2] : NULL;
    if ((argc > 1 && !argument) || (argument && !strcmp(argument, "--file"))) {
        const char *usage = "Usage: warpread [--file PATH]\n";
        host->write_utf8(usage, strlen(usage));
        return 2;
    }
    Services s = {
        .os = host->get_service(SOLAR_OS_NATIVE_FOREGROUND_SERVICE, SOLAR_OS_NATIVE_FOREGROUND_ABI,
            offsetof(solar_os_native_foreground_api_v1_t, video_open_index2)),
        .app = host->get_service(SOLAR_OS_NATIVE_APPLICATION_SERVICE, SOLAR_OS_NATIVE_APPLICATION_ABI,
            offsetof(solar_os_native_application_api_v1_t, set_streaming_graphics_active)),
        .gfx = host->get_service(SOLAR_OS_NATIVE_GFX_SERVICE, SOLAR_OS_NATIVE_GFX_ABI,
            offsetof(solar_os_native_gfx_api_v1_t, text_tail)),
        .documents = host->get_service(SOLAR_OS_NATIVE_DOCUMENT_SERVICE, SOLAR_OS_NATIVE_DOCUMENT_ABI,
            offsetof(solar_os_native_document_api_v1_t, load_epub_chapter) +
                sizeof(((solar_os_native_document_api_v1_t *)0)->load_epub_chapter)),
        .browser = host->get_service(SOLAR_OS_NATIVE_STORAGE_BROWSER_SERVICE, SOLAR_OS_NATIVE_STORAGE_BROWSER_ABI,
            offsetof(solar_os_native_storage_browser_api_v1_t, select_directory)),
    };
    Reader reader = {0};
    char path[SOLAR_OS_DOCUMENT_PATH_MAX];
    const char *failure = "requires graphics and media.document with EPUB support";
    int code = SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
    if (s.os && s.app && s.gfx && s.documents) {
        failure = "cannot start display";
        code = graphics_start(&s);
        if (!code) code = s.os->enable_suspend();
        if (!code) {
            failure = argument ? "cannot resolve file" : "cannot browse files; supply --file PATH";
            code = argument ? s.os->resolve_path(argument, path, sizeof(path)) : browse_file(&s, path, sizeof(path));
        }
        if (!code) {
            failure = "cannot load document";
            s.gfx->clear(s.surface, SOLAR_OS_GFX_COLOR_WHITE);
            s.gfx->set_font(s.surface, SOLAR_OS_GFX_FONT_SMALL);
            s.gfx->set_color(s.surface, SOLAR_OS_GFX_COLOR_BLACK);
            label(&s, 2, 12, (int)s.gfx->width(s.surface) - 4, "Loading...", true);
            s.gfx->present(s.surface);
            code = load_document(&s, host, &reader, path);
        }
        if (!code) {
            failure = "cannot read document";
            const char *name = strrchr(path, '/');
            code = play(&s, &reader, name ? name + 1 : path);
        }
    }
    if (reader.doc) s.documents->close(reader.doc);
    if (s.surface) s.app->set_graphics_active(false);
    if (code == SOLAR_OS_NATIVE_ERROR_CANCELLED || (s.os && s.os->stop_requested())) code = 0;
    if (s.os) s.os->set_exit_code(code);
    if (code) {
        char error[128];
        snprintf(error, sizeof(error), "Warpread: %s (%d)\n", failure, code);
        host->write_utf8(error, strlen(error));
    }
    return code;
}
