/* Each message owns its JSON. REST pages and SSE events can be freed as
 * soon as their records have been merged into the bounded conversation. */
#define CHAT_COUNT 50
#define SSE_LIMIT (16 * 1024)

typedef struct {
    char id[160], timestamp[48];
    Json *value;
    char *encoded;
    bool revealed;
} Message;

typedef struct {
    App *app;
    bool room, typing, other_typing, dirty, connected;
    char endpoint[512], older[512], input[191], stream_token[TOKEN_MAX];
    /* Scratch owned by this conversation across synchronous HTTP calls. */
    char request_path[1024], history_anchor[sizeof(((Message *)0)->id)];
    const char *menu_items[64];
    solar_os_tui_input_state_t edit;
    size_t count, back, visible_messages;
    Message messages[CHAT_COUNT];
    uint32_t stream;
    unsigned retries;
    uint64_t retry_at, heartbeat, poll_typing, last_edit, wait_for_response;
    size_t event_size, data_size, line_size;
    char event_type[32], event_data[SSE_LIMIT + 1], event_line[SSE_LIMIT + 1];
    solar_os_native_http_event_v1_t event;
} Chat;

static void json_value(Buffer *out, const Json *value, unsigned depth);

static void member(Buffer *out, const char *name, const Json *value, unsigned depth, bool *first)
{
    if (!name) return;
    if (!*first) append(out, ",");
    quoted(out, name);
    append(out, ":");
    json_value(out, value, depth + 1);
    *first = false;
}

static void json_value(Buffer *out, const Json *value, unsigned depth)
{
    if (depth > 32) { out->failed = true; return; }
    switch (json_kind(value)) {
    case SOLAR_OS_NATIVE_JSON_OBJECT: {
        append(out, "{");
        bool first = true;
        for (size_t i = 0; i < jcount(value); ++i) {
            const Json *child = element(value, i);
            member(out, json->key(child), child, depth, &first);
        }
        append(out, "}");
        break;
    }
    case SOLAR_OS_NATIVE_JSON_ARRAY:
        append(out, "[");
        for (size_t i = 0; i < jcount(value); ++i) {
            if (i) append(out, ",");
            json_value(out, element(value, i), depth + 1);
        }
        append(out, "]");
        break;
    case SOLAR_OS_NATIVE_JSON_BOOL: {
        bool flag = false;
        json->value_bool(value, &flag);
        append(out, flag ? "true" : "false");
        break;
    }
    case SOLAR_OS_NATIVE_JSON_NUMBER: {
        char number[32];
        int64_t n;
        if (!json->value_int64(value, &n)) {
            snprintf(number, sizeof(number), "%lld", (long long)n);
            append(out, number);
        } else append(out, "null");
        break;
    }
    case SOLAR_OS_NATIVE_JSON_STRING: quoted(out, str(value)); break;
    default: append(out, "null"); break;
    }
}

static const char *segment(const char *path, char *key, size_t capacity)
{
    if (*path == '/') ++path;
    size_t size = 0;
    while (*path && *path != '/' && size + 1 < capacity) {
        char c = *path++;
        if (c == '~' && (*path == '0' || *path == '1')) c = *path++ == '0' ? '~' : '/';
        key[size++] = c;
    }
    key[size] = 0;
    return *path == '/' || !*path ? path : NULL;
}

static void merge_value(Buffer *out, const Json *base, const Json *update, const char *path,
                        unsigned depth, char *key, size_t key_capacity)
{
    if (!*path) { json_value(out, update, depth); return; }
    if (depth >= 32) { out->failed = true; return; }
    const char *tail = segment(path, key, key_capacity);
    if (!tail || !*key) { out->failed = true; return; }
    bool first = true;
    append(out, "{");
    for (size_t i = 0; json_kind(base) == SOLAR_OS_NATIVE_JSON_OBJECT && i < jcount(base); ++i) {
        const Json *child = element(base, i);
        const char *name = json->key(child);
        if (name && strcmp(name, key)) member(out, name, child, depth, &first);
    }
    if (*tail || json_kind(update) != SOLAR_OS_NATIVE_JSON_NULL) {
        if (!first) append(out, ",");
        quoted(out, key);
        append(out, ":");
        const Json *child = field(base, key);
        merge_value(out, child, update, tail, depth + 1, key, key_capacity);
    }
    append(out, "}");
}

static void remove_message(Chat *chat, size_t index)
{
    drop(chat->messages[index].value);
    free(chat->messages[index].encoded);
    memmove(chat->messages + index, chat->messages + index + 1,
            (chat->count - index - 1) * sizeof(chat->messages[0]));
    --chat->count;
}

static bool digits(const char *s)
{
    if (!*s) return false;
    while (*s >= '0' && *s <= '9') ++s;
    return !*s;
}

static int order(const Message *a, const Message *b)
{
    const char *left = a->timestamp, *right = b->timestamp;
    bool numeric_a = digits(left), numeric_b = digits(right);
    if (numeric_a != numeric_b) return numeric_a ? 1 : -1;
    if (numeric_a) {
        while (*left == '0' && left[1]) ++left;
        while (*right == '0' && right[1]) ++right;
        if (strlen(left) != strlen(right)) return strlen(left) < strlen(right) ? -1 : 1;
    }
    int result = strcmp(left, right);
    return result ? result : strcmp(a->id, b->id);
}

static bool merge_message(Chat *chat, const char *id, const Json *value, const char *path, bool older)
{
    if (!*id || strlen(id) >= sizeof(chat->messages[0].id)) return true;
    size_t index = 0;
    while (index < chat->count && strcmp(chat->messages[index].id, id)) ++index;
    Message *old = index < chat->count ? &chat->messages[index] : NULL;
    if (!*path && json_kind(value) == SOLAR_OS_NATIVE_JSON_NULL) {
        if (old) { remove_message(chat, index); chat->dirty = true; }
        return true;
    }
    if (!*path && json_kind(value) != SOLAR_OS_NATIVE_JSON_OBJECT) return true;
    Buffer payload = {0};
    char key[sizeof(chat->messages[0].id)];
    merge_value(&payload, old ? old->value : NULL, value, path, 0, key, sizeof(key));
    if (payload.failed) { dispose(&payload); return false; }
    if (old && !strcmp(old->encoded, payload.text)) { dispose(&payload); return true; }
    Json *record = parse(payload.text, payload.size);
    if (!record) { dispose(&payload); return false; }
    Message next = { .value = record, .encoded = payload.text, .revealed = old && old->revealed };
    strcpy(next.id, id);
    char number[32], alternative[32];
    snprintf(next.timestamp, sizeof(next.timestamp), "%s",
        either(identifier(record, "timestamp", number, sizeof(number)),
               identifier(record, "createdAt", alternative, sizeof(alternative))));
    if (old) remove_message(chat, index);
    if (chat->count == CHAT_COUNT) {
        size_t remove = older ? chat->count - 1 : 0;
        int relative = order(&next, &chat->messages[remove]);
        if ((older && relative >= 0) || (!older && relative <= 0)) {
            drop(record); dispose(&payload); return true;
        }
        remove_message(chat, remove);
    }
    index = chat->count;
    while (index && order(&next, &chat->messages[index - 1]) < 0) {
        chat->messages[index] = chat->messages[index - 1];
        --index;
    }
    chat->messages[index] = next;
    ++chat->count;
    chat->dirty = true;
    return true;
}

static bool firebase(Chat *chat)
{
    if (!strcmp(chat->event_type, "cancel") || !strcmp(chat->event_type, "auth_revoked")) return false;
    bool patch = !strcmp(chat->event_type, "patch");
    if (!patch && strcmp(chat->event_type, "put")) return true;
    Json *doc = parse(chat->event_data, chat->data_size);
    const char *path = json->string(field(doc, "path"));
    const Json *data = field(doc, "data");
    bool ok = path && data;
    if (ok && (!*path || !strcmp(path, "/")) && json_kind(data) == SOLAR_OS_NATIVE_JSON_OBJECT) {
        for (size_t i = 0; ok && i < jcount(data); ++i) {
            const Json *child = element(data, i);
            const char *name = json->key(child);
            char id[160];
            const char *tail = name ? segment(name, id, sizeof(id)) : NULL;
            ok = tail && merge_message(chat, id, child, tail, false);
        }
    } else if (ok && *path && strcmp(path, "/")) {
        char id[160];
        const char *tail = segment(path, id, sizeof(id));
        if (!tail) ok = false;
        else if (patch && json_kind(data) == SOLAR_OS_NATIVE_JSON_OBJECT) {
            for (size_t i = 0; ok && i < jcount(data); ++i) {
                const Json *child = element(data, i);
                const char *name = json->key(child);
                char target[512];
                int size = name ? snprintf(target, sizeof(target), "%s/%s", tail, name) : -1;
                ok = size > 0 && size < (int)sizeof(target) && merge_message(chat, id, child, target, false);
            }
        } else ok = merge_message(chat, id, data, tail, false);
    }
    drop(doc);
    return ok;
}

static bool sse_data(Chat *chat, const uint8_t *input, size_t size)
{
    for (size_t i = 0; i < size; ++i) {
        if (++chat->event_size > SSE_LIMIT) return false;
        unsigned char c = input[i];
        if (!c) return false;
        if (c != '\n') { chat->event_line[chat->line_size++] = c; continue; }
        if (chat->line_size && chat->event_line[chat->line_size - 1] == '\r') --chat->line_size;
        chat->event_line[chat->line_size] = 0;
        if (!chat->line_size) {
            if (!firebase(chat)) return false;
            chat->event_size = chat->data_size = 0;
            chat->event_type[0] = 0;
        } else if (!strncmp(chat->event_line, "event:", 6)) {
            const char *type = chat->event_line + 6;
            if (*type == ' ') ++type;
            snprintf(chat->event_type, sizeof(chat->event_type), "%s", type);
        } else if (!strncmp(chat->event_line, "data:", 5)) {
            const char *data = chat->event_line + 5;
            if (*data == ' ') ++data;
            if (chat->data_size) chat->event_data[chat->data_size++] = '\n';
            size_t n = strlen(data);
            memcpy(chat->event_data + chat->data_size, data, n);
            chat->data_size += n;
            chat->event_data[chat->data_size] = 0;
        }
        chat->line_size = 0;
    }
    return true;
}

static bool history(Chat *chat, bool older)
{
    if (older && !*chat->older) return false;
    Json *doc = page(chat->app, chat->endpoint, "before", older ? chat->older : NULL, 20);
    if (!doc) { chat->dirty = true; return false; }
    const Json *items = field(doc, "data");
    char number[32];
    const char *cursor = identifier(doc, "cursor", number, sizeof(number));
    if ((older || !*chat->older) && strlen(cursor) < sizeof(chat->older))
        strcpy(chat->older, cursor);
    for (size_t i = 0; i < jcount(items) && i < CHAT_COUNT; ++i) {
        const Json *item = element(items, i);
        if (!merge_message(chat, identifier(item, "id", number, sizeof(number)), item, "", older))
            status(chat->app, "Could not load a message");
    }
    drop(doc);
    return true;
}

static bool firebase_origin(App *app, const char *url)
{
    solar_os_native_http_origin_v1_t origin;
    if (strncmp(url, "https://", 8) || strchr(url, '?') || strchr(url, '#') ||
        strchr(url, '@') || app->http->origin_parse(url, &origin) || !origin.tls || origin.port != 443)
        return false;
    size_t length = strlen(origin.host);
    const char *suffixes[] = {".firebaseio.com", ".firebasedatabase.app"};
    for (size_t i = 0; i < 2; ++i) {
        size_t tail = strlen(suffixes[i]);
        if (length > tail && !strcmp(origin.host + length - tail, suffixes[i])) return true;
    }
    return false;
}

static void close_stream(Chat *chat)
{
    if (!chat->stream) return;
    App *app = chat->app;
    int result;
    do {
        result = app->http->stream_close(app->context, chat->stream, 250);
    } while (result == SOLAR_OS_NATIVE_ERROR_TIMEOUT);
    chat->stream = 0;
    chat->connected = false;
    chat->dirty = true;
}

static bool open_stream(Chat *chat, const char *id)
{
    App *app = chat->app;
    if (!firebase_origin(app, app->rtdb)) return false;
    char *url = malloc(3 * TOKEN_MAX + 1024);
    if (!url) return false;
    size_t size = strlen(app->rtdb);
    while (size && app->rtdb[size - 1] == '/') --size;
    memcpy(url, app->rtdb, size);
    const char *node = chat->room ? "/chat_messages/" : "/dm_messages/";
    bool ok = route(url + size, 3 * TOKEN_MAX + 1024 - size, node, id, ".json");
    if (ok) {
        param(url, 3 * TOKEN_MAX + 1024, "auth", app->token);
        param(url, 3 * TOKEN_MAX + 1024, "orderBy", "\"timestamp\"");
        param(url, 3 * TOKEN_MAX + 1024, "limitToLast", "1");
        solar_os_native_http_header_v1_t accept = {"Accept", "text/event-stream"};
        solar_os_native_http_options_v1_t options = {
            .url = url, .headers = &accept, .header_count = 1,
            .timeout_ms = 15000, .read_poll_ms = 250,
        };
        ok = *url && !app->http->stream_open(app->context, &options, &chat->stream);
    }
    free(url);
    chat->line_size = chat->data_size = chat->event_size = 0;
    chat->event_type[0] = 0;
    if (ok) strcpy(chat->stream_token, app->token);
    chat->wait_for_response = uptime(app) + 15000;
    return ok;
}

static void retry_stream(Chat *chat)
{
    static const unsigned delays[] = {1000, 2000, 4000, 8000, 15000};
    close_stream(chat);
    if (chat->retries < sizeof(delays) / sizeof(delays[0]))
        chat->retry_at = uptime(chat->app) + delays[chat->retries++];
    else chat->retry_at = (uint64_t)-1;
    chat->dirty = true;
}

static void poll_stream(Chat *chat, const char *id)
{
    App *app = chat->app;
    if (chat->stream && strcmp(chat->stream_token, app->token)) {
        close_stream(chat);
        chat->retry_at = 0;
        chat->retries = 0;
    }
    if (!chat->stream && uptime(app) >= chat->retry_at) {
        if (!open_stream(chat, id)) { retry_stream(chat); return; }
    }
    if (!chat->stream) return;
    if (!chat->connected && uptime(app) >= chat->wait_for_response) { retry_stream(chat); return; }
    for (int i = 0; i < 8; ++i) {
        solar_os_native_http_event_v1_t *event = &chat->event;
        int result = app->http->stream_read(app->context, chat->stream, 0, event);
        if (result == SOLAR_OS_NATIVE_ERROR_TIMEOUT) return;
        if (result || event->type == SOLAR_OS_NATIVE_HTTP_COMPLETE || event->type == SOLAR_OS_NATIVE_HTTP_ERROR) {
            retry_stream(chat);
            return;
        }
        if (event->type == SOLAR_OS_NATIVE_HTTP_RESPONSE) {
            if (event->status < 200 || event->status >= 300) {
                if (event->status == 401) refresh_login(app);
                retry_stream(chat);
                return;
            }
            chat->connected = chat->dirty = true;
            chat->retries = 0;
            history(chat, false);
        } else if (event->type == SOLAR_OS_NATIVE_HTTP_DATA && !sse_data(chat, event->data, event->data_size)) {
            if (!strcmp(chat->event_type, "auth_revoked")) refresh_login(app);
            retry_stream(chat);
            return;
        }
    }
}

static void signal_path(Chat *chat, const char *suffix)
{
    snprintf(chat->request_path, sizeof(chat->request_path), "%s%s", chat->endpoint, suffix);
}

static Json *signal_chat(Chat *chat, int method, const char *suffix)
{
    signal_path(chat, suffix);
    return request(chat->app, method, chat->request_path, NULL);
}

static uint64_t interval(const Json *doc, uint32_t fallback)
{
    uint32_t millis;
    if (json->value_uint32(field(field(doc, "data"), "heartbeatMs"), &millis) ||
        millis < 1000 || millis > 120000) return fallback;
    return millis;
}

static void presence(Chat *chat)
{
    uint64_t now = uptime(chat->app);
    if (chat->room && now >= chat->heartbeat) {
        Json *doc = signal_chat(chat, POST, "/presence");
        chat->heartbeat = now + interval(doc, 30000);
        drop(doc);
    } else if (!chat->room) {
        if (chat->typing && now - chat->last_edit >= 2500) {
            drop(signal_chat(chat, DELETE, "/typing"));
            chat->typing = false;
        }
        if (now >= chat->poll_typing) {
            Json *doc = signal_chat(chat, GET, "/typing");
            bool typing = truth(field(doc, "data"), "typing");
            if (typing != chat->other_typing) chat->dirty = true;
            chat->other_typing = typing;
            chat->poll_typing = now + 3000;
            drop(doc);
        }
    }
}
