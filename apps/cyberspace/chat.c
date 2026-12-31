#include "cyber.h"
#include "realtime.inc"

static bool styled(const Json *item, const char *style_name)
{
    const Json *style = field(item, "style");
    return !strcmp(str(style), style_name) || json->contains_string(style, style_name);
}

static bool mine(App *app, const Json *item)
{
    char number[32], other[32];
    return (*app->me && !strcmp(author(item), app->me)) ||
        (*app->me_id && !strcmp(app->me_id, either(identifier(item, "senderId", number, sizeof(number)),
                                             identifier(item, "userId", other, sizeof(other)))));
}

static Buffer rendered(const App *app, const Message *message, bool room)
{
    Buffer text = {0};
    const Json *item = message->value;
    if (truth(item, "deleted")) { append(&text, "[deleted message]"); return text; }
    bool action = truth(item, "isAction");
    append(&text, action ? "* " : room ? "<" : "");
    append(&text, either(author(item), "?"));
    append(&text, action ? " " : room ? ">  " : "\n");
    const Json *style = field(item, "style");
    size_t size = json_kind(style) == SOLAR_OS_NATIVE_JSON_ARRAY ? jcount(style) : *str(style) != 0;
    for (size_t i = 0; i < size && i < 8; ++i) {
        const char *name = size == 1 && *str(style) ? str(style) : str(element(style, i));
        if (strcmp(name, "art") && strcmp(name, "spoiler")) {
            append(&text, "["); append(&text, name); append(&text, "] ");
        }
    }
    const char *body = either(get(item, "content"), either(get(item, "text"), get(item, "body")));
    if (styled(item, "spoiler") && !message->revealed) {
        append(&text, "[spoiler hidden]");   /* This also covers attachments. */
    } else {
        if (styled(item, "art")) {
            char *art = base64(body);
            append(&text, art ? art : "[invalid art]");
            free(art);
        } else append(&text, body);
        describe_attachment(&text, item);
    }
    if (*message->timestamp) {
        char time[32];
        append(&text, room ? "  " : "\n");
        append(&text, format_timestamp(app, message->timestamp, time, false));
    }
    return text;
}

static int chat_width(const Chat *chat)
{
    return chat->room ? chat->app->cols - 2 : chat->app->cols * 3 / 4;
}

static int message_height(Chat *chat, const char *body, bool words, int width, int inset)
{
    size_t lines;
    wrapped(chat->app, body, words, 0, 0, width - 2 * inset, 0, 0, &lines, (size_t)-1, NULL, NULL);
    return (int)lines + 2 * inset;
}

static void draw_chat(Chat *chat, const char *title)
{
    App *app = chat->app;
    char heading[144];
    snprintf(heading, sizeof(heading), "%s%s%s", title, chat->other_typing ? "  typing..." : "",
             chat->connected ? "" : chat->retry_at == (uint64_t)-1 ? "  offline" : "  connecting...");
    chrome(app, heading, "PgUp/Dn history  Ctrl-R reconnect  Ctrl-G actions  Esc back");
    int width = chat_width(chat);
    int inset = chat->room ? 0 : 1;
    int row = app->rows - 6;
    if (chat->back && chat->back >= chat->count) chat->back = chat->count ? chat->count - 1 : 0;
    size_t end = chat->count - chat->back;
    chat->visible_messages = 0;
    while (end && row >= 2) {
        const Message *message = &chat->messages[--end];
        Buffer text = rendered(app, message, chat->room);
        const char *body = either(text.text, "");
        bool words = !styled(message->value, "art");
        int height = message_height(chat, body, words, width, inset);
        int visible = height < row - 1 ? height : row - 1;
        /* Leave a clipped message for the next page, while still advancing past
         * a message tall enough to fill the whole viewport on its own. */
        if (height == visible || !chat->visible_messages) ++chat->visible_messages;
        int col = !chat->room && mine(app, message->value) ? app->cols - width - 1 : 1;
        row -= visible;
        if (!chat->room && visible > 2)
            app->tui->box(app->screen, row + 1, col, visible, width, NORMAL);
        wrapped(app, body, words, row + 1 + inset, col + inset, width - 2 * inset,
                visible > 2 * inset ? visible - 2 * inset : 0,
                height - visible, NULL, (size_t)-1, NULL, NULL);
        dispose(&text);
    }
    app->tui->box(app->screen, app->rows - 5, 0, 3, app->cols, NORMAL);
    app->tui->draw_input(app->screen, app->rows - 4, 1, app->cols - 2, "",
                         chat->input, &chat->edit, INVERSE);
    show(app);
    chat->dirty = false;
}

static void page_older(Chat *chat, bool fetch)
{
    size_t end = chat->count - chat->back - chat->visible_messages;
    if ((fetch || !end) && chat->count && *chat->older) {
        /* Loading history can evict newer messages from the bounded window. */
        strcpy(chat->history_anchor, chat->messages[end ? end - 1 : 0].id);
        history(chat, true);
        for (size_t i = 0; i < chat->count; ++i) {
            if (!strcmp(chat->messages[i].id, chat->history_anchor)) {
                end = i + (end != 0);
                break;
            }
        }
    }
    if (end) chat->back = chat->count - end;
    chat->dirty = true;
}

static void page_newer(Chat *chat)
{
    int remaining = chat->app->rows - 7;
    int width = chat_width(chat);
    int inset = chat->room ? 0 : 1;
    size_t step = 0;
    while (step < chat->back && remaining > 0) {
        const Message *message = &chat->messages[chat->count - chat->back + step];
        Buffer text = rendered(chat->app, message, chat->room);
        int height = message_height(chat, either(text.text, ""), !styled(message->value, "art"), width, inset);
        dispose(&text);
        if (height > remaining && step) break;
        remaining -= height;
        ++step;
    }
    chat->back -= step;
    if (!chat->back) history(chat, false);
    chat->dirty = true;
}

static void chat_actions(Chat *chat)
{
    App *app = chat->app;
    if (!chat->count) return;
    char (*names)[64] = malloc(chat->count * sizeof(*names));
    if (!names) { status(app, "Out of memory"); return; }
    for (size_t i = 0; i < chat->count; ++i) {
        Message *message = &chat->messages[chat->count - i - 1];
        char time[32];
        snprintf(names[i], sizeof(names[i]), "%s  %s", author(message->value),
                 format_timestamp(app, message->timestamp, time, true));
        chat->menu_items[i] = names[i];
    }
    int selected = menu(app, "Messages", chat->menu_items, chat->count);
    free(names);
    if (selected < 0) return;
    Message *item = &chat->messages[chat->count - (size_t)selected - 1];
    bool own = mine(app, item->value);
    const char *actions[] = {"Reveal spoiler", "Copy attachment", own ? "Delete message" : "Report message"};
    int action = menu(app, "Message actions", actions, chat->room ? 3 : 2);
    if (action == 0) item->revealed = true;
    else if (action == 1 && (!styled(item->value, "spoiler") || item->revealed))
        copy_attachment(app, item->value);
    else if (action == 2) {
        size_t endpoint_length = strlen(chat->endpoint);
        memcpy(chat->request_path, chat->endpoint, endpoint_length);
        if (route(chat->request_path + endpoint_length, sizeof(chat->request_path) - endpoint_length,
                  "/messages/", item->id, own ? "" : "/flag")) {
            if (own && confirm(app, "Delete message?", "This cannot be undone."))
                write_action(app, DELETE, chat->request_path, NULL, "Message deleted");
            else if (!own) report(app, chat->request_path);
        }
    }
    chat->dirty = true;
}

static void room_users(Chat *chat)
{
    Json *doc = signal_chat(chat, GET, "/users");
    const Json *items = field(doc, "data");
    size_t size = jcount(items);
    size_t capacity = sizeof(chat->menu_items) / sizeof(chat->menu_items[0]);
    if (size > capacity) size = capacity;
    for (size_t i = 0; i < size; ++i) chat->menu_items[i] = label(element(items, i));
    if (doc) menu(chat->app, "Room users", chat->menu_items, size);
    drop(doc);
    chat->dirty = true;
}

void chat(App *app, bool room, const char *id, const char *title)
{
    Chat *state = calloc(1, sizeof(*state));
    if (!state) { status(app, "Out of memory"); return; }
    if (!route(state->endpoint, sizeof(state->endpoint), room ? "/v1/circ/" : "/v1/cmail/", id, "")) {
        free(state);
        return;
    }
    state->app = app;
    state->room = room;
    state->dirty = true;
    history(state, false);
    drop(signal_chat(state, POST, "/read"));
    char utf8[5];
    while (active(app)) {
        poll_stream(state, id);
        presence(state);
        if (state->dirty) draw_chat(state, title);
        int key = read_key(app, 100, utf8);
        if (global_key(app, key, false) || key == ESC) break;
        if (key == ENTER && nonempty(state->input)) {
            Buffer body = {0};
            property(&body, "content", state->input);
            if (write_action(app, POST, state->endpoint, &body, "Sent")) {
                if (state->typing) drop(signal_chat(state, DELETE, "/typing"));
                state->typing = false;
                state->input[0] = 0;
                state->edit = (solar_os_tui_input_state_t){0};
                state->back = 0;
                history(state, false);
            }
            state->dirty = true;
        } else if (key == PGUP || key == 15) {
            page_older(state, key == 15);
        } else if (key == PGDN) {
            page_newer(state);
        } else if (key == 18) {
            close_stream(state);
            state->retries = 0;
            state->retry_at = 0;
        } else if (key == 7) chat_actions(state);
        else if (key == 21 && room) room_users(state);
        else if (key >= 0) {
            solar_os_tui_input_action_t action = SOLAR_OS_TUI_INPUT_NONE;
            if (*utf8) action = solar_os_ui_input_text(state->input, sizeof(state->input),
                    &state->edit, utf8, strlen(utf8), app->cols - 3);
            else action = app->tui->input_key(state->input, sizeof(state->input),
                    &state->edit, key, app->cols - 3);
            if (action == SOLAR_OS_TUI_INPUT_CHANGED) {
                uint64_t now = uptime(app);
                state->last_edit = now;
                if (!room && (!state->typing || now >= state->heartbeat)) {
                    Json *doc = signal_chat(state, POST, "/typing");
                    state->typing = doc != NULL;
                    state->heartbeat = now + interval(doc, 3000);
                    drop(doc);
                }
            }
            app->tui->draw_input(app->screen, app->rows - 4, 1, app->cols - 2, "",
                                 state->input, &state->edit, INVERSE);
            show(app);
        }
    }
    close_stream(state);
    if (room || state->typing) {
        signal_path(state, room ? "/presence" : "/typing");
        end_presence(app, state->request_path);
    }
    while (state->count) remove_message(state, state->count - 1);
    memset(state, 0, sizeof(*state));
    free(state);
}
