static bool wrap_space(char c) { return c == ' ' || c == '\t'; }

static bool wrap_newline(const char *text) { return *text == '\n' || (*text == '\r' && text[1] == '\n'); }

void wrapped(App *app, const char *text, bool words, int row, int col, int width, int height,
             size_t top, size_t *count, size_t cursor, int *cursor_row, int *cursor_col)
{
    size_t index = 0, offset = 0;
    uint32_t cp;
    if (width < 1) width = 1;
    if (width > 160) width = 160;
    do {
        size_t start = offset, gap_start = offset, gap_end = offset;
        int cell = 0;
        bool have_word = false;
        while (text[offset] && !wrap_newline(text + offset) && cell < width) {
            if (offset == cursor && cursor_row) { *cursor_row = (int)index; *cursor_col = cell; }
            size_t bytes = solar_os_ui_utf8_decode(text + offset, &cp);
            if (!bytes) break;
            if (!wrap_space(text[offset])) have_word = true;
            else if (words && have_word) {
                if (gap_end != offset) gap_start = offset;
                gap_end = offset + bytes;
            }
            offset += bytes;
            ++cell;
        }
        if (offset == cursor && cursor_row && cell < width) { *cursor_row = (int)index; *cursor_col = cell; }
        size_t end = offset;
        if (words && cell == width && text[offset] && !wrap_newline(text + offset)) {
            if (wrap_space(text[offset])) {
                if (gap_end == offset && gap_start > start) end = gap_start;
                while (wrap_space(text[offset])) ++offset;
            } else if (gap_start > start) {
                end = gap_start;
                offset = gap_end;
            }
        }
        if (height > 0 && index >= top && index - top < (size_t)height) {
            memcpy(app->rendered_line, text + start, end - start);
            app->rendered_line[end - start] = 0;
            line(app, row + (int)(index - top), col, width, app->rendered_line, NORMAL);
        }
        ++index;
        if (!text[offset]) {
            if (offset == cursor && cell == width && cursor_row) {
                *cursor_row = (int)index; *cursor_col = 0;
                ++index;
            }
            break;
        }
        if (wrap_newline(text + offset)) offset += text[offset] == '\r' ? 2 : 1;
    } while (true);
    if (count) *count = index;
}
