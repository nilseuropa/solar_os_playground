#include "cyber.h"

static const char *const tabs[] = {
    "Feed", "Notifications", "Email", "IRC", "Journal",
    "Bookmarks", "Guilds", "Topics", "Profile", "Settings",
};

bool active(const App *app) { return !app->quit && app->next_tab < 0; }

bool global_key(App *app, int key, bool quit)
{
    if (quit && key == 'q') app->quit = true;
    if (app->authenticated && (key == SOLAR_OS_KEY_CTRL_LEFT || key == SOLAR_OS_KEY_CTRL_RIGHT))
        app->next_tab = (app->tab + (key == SOLAR_OS_KEY_CTRL_LEFT ? 9 : 1)) % 10;
    return !active(app);
}

static int byte(App *app, unsigned timeout)
{
    uint64_t start = uptime(app);
    do {
        if (app->input_at < app->input_count) return app->input[app->input_at++];
        app->input_at = app->input_count = 0;
        int result = app->shell->poll_input(app->io, app->input, sizeof(app->input), &app->input_count);
        if (result && result != SOLAR_OS_NATIVE_ERROR_TIMEOUT) { app->quit = true; break; }
        if (app->input_count) return app->input[app->input_at++];
        if (!timeout) break;
        app->time->sleep_ms(10);
    } while (uptime(app) - start < timeout);
    return -1;
}

static int ansi_key(App *app)
{
    int next = byte(app, 35);
    if (next != '[' && next != 'O') {
        if (next >= 0) --app->input_at;
        return ESC;
    }
    int first = 0, modifier = 0;
    bool modified = false;
    for (int i = 0; i < 12; ++i) {
        int c = byte(app, 35);
        if (c >= '0' && c <= '9') {
            if (modified) modifier = modifier * 10 + c - '0';
            else first = first * 10 + c - '0';
            if (first > 10000 || modifier > 10000) break;
            continue;
        }
        if (c == ';') { modified = true; continue; }
        switch (c) {
        case 'A': return UP;
        case 'B': return DOWN;
        case 'C': return modifier == 5 ? SOLAR_OS_KEY_CTRL_RIGHT : RIGHT;
        case 'D': return modifier == 5 ? SOLAR_OS_KEY_CTRL_LEFT : LEFT;
        case 'H': return SOLAR_OS_KEY_HOME;
        case 'F': return SOLAR_OS_KEY_END;
        case '~':
            if (first == 5) return PGUP;
            if (first == 6) return PGDN;
            if (first == 3) return SOLAR_OS_KEY_DELETE;
            if (first == 1 || first == 7) return SOLAR_OS_KEY_HOME;
            if (first == 4 || first == 8) return SOLAR_OS_KEY_END;
            break;
        }
        break;
    }
    return -1;
}

int read_key(App *app, unsigned timeout, char utf8[5])
{
    utf8[0] = 0;
    int key = byte(app, timeout);
    if (key == '\n' && app->skip_lf) key = byte(app, 0);
    app->skip_lf = key == '\r';
    if (key == '\r') return ENTER;
    if (key == 3 || key == 29 || (!app->port && key == SOLAR_OS_KEY_APP_EXIT)) {
        app->quit = true;
        return -1;
    }
    if (key == ESC && app->port) return ansi_key(app);
    if (key == SOLAR_OS_KEY_SHIFT_PAGE_UP) return PGUP;
    if (key == SOLAR_OS_KEY_SHIFT_PAGE_DOWN) return PGDN;
    if (key >= 32 && key < 127) { utf8[0] = key; utf8[1] = 0; }
    if (key >= 0xc2 && key <= 0xf4) {
        int size = key < 0xe0 ? 2 : key < 0xf0 ? 3 : 4;
        utf8[0] = key;
        int i;
        for (i = 1; i < size; ++i) {
            int continuation = byte(app, app->port ? 35 : 0);
            if (continuation < 0x80 || continuation > 0xbf) {
                if (continuation >= 0) --app->input_at;
                break;
            }
            utf8[i] = continuation;
        }
        if (i == size) {
            utf8[size] = 0;
            uint32_t cp;
            if (solar_os_ui_utf8_decode_n(utf8, size, &cp) == (size_t)size && cp >= 0xa0)
                return cp;
        }
        utf8[0] = 0;
    }
    if (!app->port && key >= 0xa0 && key <= 0xff && key != SOLAR_OS_KEY_CTRL_LEFT &&
        key != SOLAR_OS_KEY_CTRL_RIGHT && key > (int)SOLAR_OS_KEY_LAYOUT_TEXT_CAPS) {
        utf8[2] = 0;
        solar_os_ui_utf8_encode(key, utf8);
        return key;
    }
    return key;
}

void sanitize(char *out, size_t capacity, const char *text, bool multiline)
{
    size_t written = 0, left = strlen(text);
    while (left && written + 1 < capacity) {
        uint32_t cp;
        size_t bytes = solar_os_ui_utf8_decode_n(text, left, &cp);
        if (!bytes) break;
        bool control = cp < 32 || (cp >= 127 && cp <= 159) || (bytes == 1 && cp >= 128);
        if (control) {
            out[written++] = multiline && cp == '\n' ? '\n' : ' ';
        } else {
            if (written + bytes >= capacity) break;
            memcpy(out + written, text, bytes);
            written += bytes;
        }
        text += bytes;
        left -= bytes;
    }
    if (capacity) out[written] = 0;
}

void line(App *app, int row, int col, int width, const char *text, int attr)
{
    if (row < 0 || row >= app->rows || col < 0 || col >= app->cols || width <= 0) return;
    if (width > app->cols - col) width = app->cols - col;
    sanitize(app->sanitized_line, sizeof(app->sanitized_line), text, false);
    app->tui->write_cell(app->screen, row, col, width, app->sanitized_line, attr);
}

void status(App *app, const char *text) { sanitize(app->status, sizeof(app->status), text, false); }

void chrome(App *app, const char *title, const char *help)
{
    app->rows = (int)app->tui->rows(app->screen);
    app->cols = (int)app->tui->cols(app->screen);
    app->tui->clear(app->screen);
    app->tui->set_cursor_visible(app->screen, false);
    line(app, 0, 0, app->cols, title, BOLD | INVERSE);
    if (app->authenticated) {
        int start = app->tab;
        int width = (int)strlen(tabs[start]) + 2;
        while (start && width + (int)strlen(tabs[start - 1]) + 2 <= app->cols / 2)
            width += (int)strlen(tabs[--start]) + 2;
        int col = 0;
        for (int i = start; i < 10; ++i) {
            int n = (int)strlen(tabs[i]) + 2;
            if (col + n > app->cols) break;
            app->tui->draw_tab(app->screen, 1, col, n, tabs[i], i == app->tab);
            col += n;
        }
    }
    line(app, app->rows - 2, 0, app->cols, app->status, NORMAL);
    line(app, app->rows - 1, 0, app->cols, help, INVERSE);
}

void show(App *app) { app->tui->refresh(app->screen); }

void wrapped(App *app, const char *text, int row, int col, int width, int height,
             size_t top, size_t *count, size_t cursor, int *cursor_row, int *cursor_col)
{
    size_t index = 0, offset = 0;
    uint32_t cp;
    if (width < 1) width = 1;
    if (width > 160) width = 160;
    do {
        char *result = app->rendered_line;
        size_t size = 0;
        int cell = 0;
        while (text[offset] && text[offset] != '\n' && cell < width) {
            if (offset == cursor && cursor_row) { *cursor_row = (int)index; *cursor_col = cell; }
            size_t bytes = solar_os_ui_utf8_decode(text + offset, &cp);
            if (!bytes) break;
            memcpy(result + size, text + offset, bytes);
            size += bytes; offset += bytes; ++cell;
        }
        if (offset == cursor && cursor_row && cell < width) { *cursor_row = (int)index; *cursor_col = cell; }
        if (index >= top && index - top < (size_t)height) {
            result[size] = 0;
            line(app, row + (int)(index - top), col, width, result, NORMAL);
        }
        ++index;
        if (!text[offset]) {
            if (offset == cursor && cell == width && cursor_row) {
                *cursor_row = (int)index; *cursor_col = 0;
                ++index;
            }
            break;
        }
        if (text[offset] == '\n') ++offset;
    } while (true);
    if (count) *count = index;
}

int reader(App *app, const char *title, const char *text, const char *help, const char *keys)
{
    size_t top = 0;
    char utf8[5];
    if (!text) text = "";
    while (active(app)) {
        chrome(app, title, help);
        int height = app->rows - 5;
        if (height < 1) height = 1;
        size_t count = 0;
        wrapped(app, text, 2, 1, app->cols - 2, height, top, &count, (size_t)-1, NULL, NULL);
        show(app);
        int key;
        do { key = read_key(app, 200, utf8); } while (key < 0 && active(app));
        if (global_key(app, key, true) || key == ESC) break;
        if (key == UP || key == 'k' || key == PGUP) {
            size_t step = key == PGUP ? (size_t)height : 1;
            top = top > step ? top - step : 0;
        } else if (key == DOWN || key == 'j' || key == PGDN) {
            top += key == PGDN ? height : 1;
            if (top + height > count) top = count > (size_t)height ? count - height : 0;
        } else if (key > 0 && key < 128 && strchr(keys, key)) {
            return key;
        }
    }
    return 0;
}

void message(App *app, const char *title, const char *text)
{
    reader(app, title, text, "Enter or Esc to close", "\n");
}

bool confirm(App *app, const char *title, const char *text)
{
    return reader(app, title, text, "y confirm  n or Esc cancel", "yn") == 'y';
}

int menu(App *app, const char *title, const char *const *items, size_t count)
{
    solar_os_tui_viewport_t view = {0};
    char utf8[5];
    while (active(app)) {
        chrome(app, title, "Enter select  Esc back");
        size_t visible = app->rows > 5 ? app->rows - 5 : 1;
        app->tui->viewport_reconcile(&view, count, visible);
        for (size_t i = 0; i < visible && i + view.top < count; ++i) {
            size_t idx = i + view.top;
            line(app, (int)i + 2, 1, app->cols - 2, items[idx], idx == view.cursor ? INVERSE : NORMAL);
        }
        show(app);
        int key;
        do { key = read_key(app, 200, utf8); } while (key < 0 && active(app));
        if (global_key(app, key, true) || key == ESC) break;
        if (key == ENTER && count) return (int)view.cursor;
        app->tui->viewport_key(&view, key == 'j' ? (int)DOWN : key == 'k' ? (int)UP : key,
                               count, visible, false);
    }
    return -1;
}

static void insert(char *text, size_t capacity, solar_os_tui_input_state_t *state, const char *utf8)
{
    size_t size = strlen(utf8), n = strlen(text);
    if (!size || n + size >= capacity) return;
    memmove(text + state->cursor + size, text + state->cursor, n - state->cursor + 1);
    memcpy(text + state->cursor, utf8, size);
    state->cursor += size;
}

char *edit(App *app, const char *title, const char *initial, size_t limit, bool multi)
{
    char *text = calloc(limit + 1, 1);
    if (!text) { status(app, "Out of memory"); return NULL; }
    sanitize(text, limit + 1, initial, multi);
    solar_os_tui_input_state_t state = { .cursor = strlen(text) };
    size_t top = 0;
    char utf8[5];
    while (active(app)) {
        chrome(app, title, multi ? "Ctrl-S or Ctrl-D submit  Esc cancel" : "Enter submit  Esc cancel");
        int width = app->cols > 4 ? app->cols - 4 : 1;
        if (multi) {
            int y = 0, x = 0, height = app->rows > 6 ? app->rows - 6 : 1;
            wrapped(app, text, 3, 2, width, 0, 0, NULL, state.cursor, &y, &x);
            if ((size_t)y < top) top = y;
            if ((size_t)y >= top + height) top = y - height + 1;
            wrapped(app, text, 3, 2, width, height, top, NULL, state.cursor, NULL, NULL);
            app->tui->move(app->screen, (size_t)y - top + 3, x + 2);
            app->tui->set_cursor_visible(app->screen, true);
        } else {
            app->tui->box(app->screen, 2, 1, 3, app->cols - 2, NORMAL);
            app->tui->draw_input(app->screen, 3, 2, width, "", text, &state, INVERSE);
        }
        show(app);
        int key;
        do { key = read_key(app, 200, utf8); } while (key < 0 && active(app));
        if (!active(app) || key == ESC) break;
        if ((!multi && key == ENTER) || (multi && (key == 19 || key == 4))) {
            app->tui->set_cursor_visible(app->screen, false);
            return text;
        }
        if (multi && key == ENTER) insert(text, limit + 1, &state, "\n");
        else if (*utf8) insert(text, limit + 1, &state, utf8);
        else if (multi && (key == UP || key == DOWN)) {
            size_t start = state.cursor, end = state.cursor;
            while (start && text[start - 1] != '\n') --start;
            while (text[end] && text[end] != '\n') ++end;
            size_t offset = state.cursor - start;
            if (key == UP && start) {
                end = --start;
                while (start && text[start - 1] != '\n') --start;
            } else if (key == DOWN && text[end]) {
                start = ++end;
                while (text[end] && text[end] != '\n') ++end;
            } else continue;
            state.cursor = offset < end - start ? start + offset : end;
            while (state.cursor > start && ((unsigned char)text[state.cursor] & 0xc0) == 0x80)
                --state.cursor;
        } else app->tui->input_key(text, limit + 1, &state, key, width);
    }
    app->tui->set_cursor_visible(app->screen, false);
    free(text);
    return NULL;
}

bool authenticate(App *app)
{
    read_saved_email(app);
    solar_os_tui_input_state_t email = { .cursor = strlen(app->email) }, password = {0};
    int focus = 0;
    char utf8[5];
    while (!app->quit) {
        bool saved = saved_exists(app);
        int actions = saved ? 6 : 4;
        chrome(app, "Cyberspace", "Up/Down/Tab move  Enter select  Esc exit");
        if (app->cols < 36 || app->rows < 13) {
            line(app, 2, 1, app->cols - 2, "Terminal too small. Need 36x13.", NORMAL);
            show(app);
            if (read_key(app, 250, utf8) == ESC) break;
            continue;
        }
        int width = app->cols > 62 ? 58 : app->cols - 4;
        int left = (app->cols - width) / 2;
        bool wide_logo = app->rows >= 19 && width >= 46;
        int row = wide_logo ? 7 : app->rows >= 15 ? 3 : 2;
        if (wide_logo) {
            static const char *const logo[] = {
                "   ___     _             ___",
                "  / __|  _| |__  ___ _ _/ __|_ __  __ _ __ ___",
                " | (_| || | '_ \\/ -_) '_\\__ \\ '_ \\/ _` / _/ -_)",
                "  \\___\\_, |_.__/\\___|_| |___/ .__/\\__,_\\__\\___|",
                "      |__/                  |_|",
            };
            for (int i = 0; i < 5; ++i) line(app, 1 + i, left, width, logo[i], BOLD);
        } else if (row == 3) line(app, 1, left, width, "CYBERSPACE", BOLD);
        app->tui->box(app->screen, row - 1, left, 3, width, focus == 0 ? BOLD : NORMAL);
        app->tui->box(app->screen, row + 2, left, 3, width, focus == 1 ? BOLD : NORMAL);
        line(app, row + 5, left, width, app->remember ? "[x] Remember login" : "[ ] Remember login",
             focus == 2 ? INVERSE : NORMAL);
        line(app, row + 6, left, width, "[ Login ]", focus == 3 ? INVERSE : NORMAL);
        if (saved) {
            line(app, row + 7, left, width, "[ Use saved login ]", focus == 4 ? INVERSE : NORMAL);
            line(app, row + 8, left, width, "[ Forget saved login ]", focus == 5 ? INVERSE : NORMAL);
        }
        app->tui->draw_input_ex(app->screen, row, left + 1, width - 2, "Email ", app->email,
                               &email, focus == 0 ? INVERSE : NORMAL, false);
        app->tui->draw_input_ex(app->screen, row + 3, left + 1, width - 2, "Password ", app->password,
                               &password, focus == 1 ? INVERSE : NORMAL, true);
        if (focus == 0) {
            app->tui->draw_input_ex(app->screen, row, left + 1, width - 2, "Email ", app->email,
                                   &email, INVERSE, false);
        } else if (focus != 1) app->tui->set_cursor_visible(app->screen, false);
        show(app);
        int key;
        do { key = read_key(app, 200, utf8); } while (key < 0 && !app->quit);
        if (app->quit || key == ESC) break;
        if (key == UP) focus = (focus + actions - 1) % actions;
        else if (key == DOWN || key == '\t') focus = (focus + 1) % actions;
        else if (key == ENTER && (focus == 1 || focus >= 3)) {
            if (focus == 5) {
                status(app, "Saved login removed");
                logout(app);
                email = (solar_os_tui_input_state_t){0};
                focus = 0;
                continue;
            }
            if ((focus == 1 || focus == 3) && (!*app->email || !*app->password)) {
                status(app, "Enter your email and password");
                continue;
            }
            status(app, "Connecting...");
            chrome(app, "Cyberspace", "");
            show(app);
            memset(&password, 0, sizeof(password));
            if (focus == 4) memset(app->password, 0, sizeof(app->password));
            if (login(app, focus == 4)) return true;
        } else if (focus == 2 && (key == ENTER || key == ' ')) {
            if (*app->session_path) app->remember = !app->remember;
            else status(app, "Storage is unavailable");
        } else if (focus < 2) {
            if (key == ENTER) { ++focus; continue; }
            char *text = focus ? app->password : app->email;
            size_t capacity = focus ? sizeof(app->password) : sizeof(app->email);
            solar_os_tui_input_state_t *state = focus ? &password : &email;
            if (*utf8) insert(text, capacity, state, utf8);
            else app->tui->input_key(text, capacity, state, key, width - 12);
        }
    }
    memset(app->password, 0, sizeof(app->password));
    return false;
}
