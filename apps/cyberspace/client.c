#include "cyber.h"
#include "timestamp.inc"

const solar_os_native_json_api_v1_t *json;

const char *str(const Json *value) { return either(json->string(value), ""); }
const char *get(const Json *value, const char *key) { return str(field(value, key)); }
const char *either(const char *a, const char *b) { return a && *a ? a : b; }

const char *identifier(const Json *value, const char *key, char *out, size_t capacity)
{
    const Json *id = field(value, key);
    const char *text = json->string(id);
    if (text) return text;
    int64_t number;
    if (json_kind(id) == SOLAR_OS_NATIVE_JSON_NUMBER && !json->value_int64(id, &number)) {
        snprintf(out, capacity, "%lld", (long long)number);
        return out;
    }
    return "";
}

bool truth(const Json *value, const char *key)
{
    bool flag = false;
    return !json->value_bool(field(value, key), &flag) && flag;
}

Json *parse(const char *source, size_t size)
{
    /* The native JSON DOM uses doubles. Preserve large integer IDs and cursor
     * values as their exact decimal strings before passing them to the DOM. */
    Buffer lossless = {0};
    size_t copied = 0;
    bool string = false;
    for (size_t i = 0; i < size; ++i) {
        char c = source[i];
        if (string && c == '\\') { ++i; continue; }
        if (c == '"') { string = !string; continue; }
        if (string || !(c == '-' || (c >= '0' && c <= '9'))) continue;
        size_t start = i;
        if (c == '-') ++i;
        size_t digits = i;
        while (i < size && source[i] >= '0' && source[i] <= '9') ++i;
        bool integer = i == size || (source[i] != '.' && source[i] != 'e' && source[i] != 'E');
        if (integer && i - digits >= 16) {
            span(&lossless, source + copied, start - copied);
            append(&lossless, "\"");
            span(&lossless, source + start, i - start);
            append(&lossless, "\"");
            copied = i;
        }
        while (!integer && i < size && strchr("0123456789.eE+-", source[i]) && source[i]) ++i;
        if (i > start) --i;
    }
    if (copied) span(&lossless, source + copied, size - copied);
    Json *value = NULL;
    if (!lossless.failed) json->parse(lossless.text ? lossless.text : source,
                                    lossless.text ? lossless.size : size, &value);
    dispose(&lossless);
    return value;
}

void drop(Json *value) { if (value) json->free(value); }

void span(Buffer *b, const char *text, size_t size)
{
    if (b->failed) return;
    if (b->size + size + 1 > 256 * 1024) { b->failed = true; return; }
    if (b->size + size + 1 > b->capacity) {
        size_t capacity = b->capacity ? b->capacity : 128;
        while (capacity < b->size + size + 1) capacity *= 2;
        char *new_text = realloc(b->text, capacity);
        if (!new_text) { b->failed = true; return; }
        b->text = new_text;
        b->capacity = capacity;
    }
    memcpy(b->text + b->size, text, size);
    b->size += size;
    b->text[b->size] = 0;
}

void append(Buffer *b, const char *text) { span(b, text, strlen(text)); }

void quoted(Buffer *b, const char *text)
{
    static const char hex[] = "0123456789abcdef";
    append(b, "\"");
    for (; *text; ++text) {
        unsigned char c = *text;
        if (c == '\n') append(b, "\\n");
        else if (c == '\r') append(b, "\\r");
        else if (c == '\t') append(b, "\\t");
        else if (c < 32) {
            char escape[] = {'\\', 'u', '0', '0', hex[c >> 4], hex[c & 15]};
            span(b, escape, sizeof(escape));
        } else {
            if (c == '"' || c == '\\') append(b, "\\");
            span(b, text, 1);
        }
    }
    append(b, "\"");
}

static void property_name(Buffer *b, const char *key)
{
    append(b, b->size ? "," : "{");
    quoted(b, key);
    append(b, ":");
}

void property(Buffer *b, const char *key, const char *text)
{
    property_name(b, key);
    quoted(b, text);
}

void literal(Buffer *b, const char *key, const char *value)
{
    property_name(b, key);
    append(b, value);
}

void topics_property(Buffer *b, const char *key, const char *text)
{
    property_name(b, key);
    append(b, "[");
    bool first = true;
    char topic[513];
    int count = 0;
    while (*text && count < 20) {
        size_t size = 0;
        while (*text == ' ' || *text == '\t' || *text == '\n') ++text;
        while (*text && *text != ',') {
            unsigned char c = *text++;
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (c >= 32 && size + 1 < sizeof(topic)) topic[size++] = c;
        }
        if (*text == ',') ++text;
        while (size && topic[size - 1] == ' ') --size;
        if (!size) continue;
        topic[size] = 0;
        if (!first) append(b, ",");
        quoted(b, topic);
        first = false;
        ++count;
    }
    append(b, "]");
}

void finish_object(Buffer *b) { append(b, b->size ? "}" : "{}"); }

void dispose(Buffer *b)
{
    if (b->text) {
        volatile char *bytes = b->text;
        for (size_t i = 0; i < b->size; ++i) bytes[i] = 0;
    }
    free(b->text);
    memset(b, 0, sizeof(*b));
}

bool encode(char *out, size_t capacity, const char *text)
{
    static const char hex[] = "0123456789ABCDEF";
    if (!capacity) return false;
    for (; *text; ++text) {
        unsigned char c = *text;
        bool plain = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || strchr("-._~", c);
        size_t n = plain ? 1 : 3;
        if (n >= capacity) { *out = 0; return false; }
        if (plain) *out++ = c;
        else { *out++ = '%'; *out++ = hex[c >> 4]; *out++ = hex[c & 15]; }
        capacity -= n;
    }
    *out = 0;
    return true;
}

bool route(char *out, size_t cap, const char *prefix, const char *id, const char *suffix)
{
    size_t lead = strlen(prefix), tail = strlen(suffix);
    if (!*id || !strcmp(id, ".") || !strcmp(id, "..") || lead + tail + 1 >= cap) {
        if (cap) *out = 0;
        return false;
    }
    memcpy(out, prefix, lead);
    if (!encode(out + lead, cap - lead - tail, id)) {
        *out = 0;
        return false;
    }
    strcat(out, suffix);
    return true;
}

void param(char *path, size_t capacity, const char *key, const char *value)
{
    if (!*path || !value || !*value) return;
    bool query = strchr(path, '?') != NULL;
    size_t start = strlen(path), key_len = strlen(key);
    if (start + key_len + 3 >= capacity ||
        !encode(path + start + key_len + 2, capacity - start - key_len - 2, value)) {
        *path = 0;
        return;
    }
    path[start] = query ? '&' : '?';
    memcpy(path + start + 1, key, key_len);
    path[start + 1 + key_len] = '=';
}

static Json *perform(App *app, int method, const char *path, const Buffer *body, bool auth)
{
    solar_os_native_http_result_v1_t info = {0};
    solar_os_native_handle_t response = 0;
    Json *result = NULL;
    char *url = NULL, *bearer = NULL, *bytes = NULL;
    app->http_status = 0;
    app->error_code[0] = 0;
    if (strncmp(path, "/v1/", 4) || (body && body->failed)) {
        status(app, "Request is too large or missing a target");
        return NULL;
    }
    size_t url_size = sizeof(CYBER_ORIGIN) + strlen(path);
    url = malloc(url_size);
    if (auth) bearer = malloc(strlen(app->token) + 8);
    if (!url || (auth && !bearer)) {
        status(app, "Out of memory");
        goto done;
    }
    strcpy(url, CYBER_ORIGIN);
    strcat(url, path);
    if (auth) { strcpy(bearer, "Bearer "); strcat(bearer, app->token); }
    solar_os_native_http_header_v1_t headers[] = {
        {"Accept", "application/json"}, {"Content-Type", "application/json"},
        {"Authorization", bearer},
    };
    solar_os_native_http_options_v1_t options = {
        .url = url, .headers = headers, .header_count = auth ? 3 : 2,
        .body = body ? body->text : NULL, .body_size = body ? body->size : 0,
        .method = method, .timeout_ms = app->quit ? 2000 : 15000,
        .deadline_ms = app->quit ? 2000 : 15000,
    };
    int err = app->http->request(app->context, app->connection, &options, 65536, &response);
    if (response) app->http->response_info(response, &info);
    app->http_status = info.status;
    if (info.flags & SOLAR_OS_NATIVE_HTTP_BODY_TRUNCATED || info.body_size > 65536) {
        strcpy(app->error_code, "RESPONSE_TOO_LARGE");
        status(app, "Response exceeded 64 KiB");
        goto done;
    }
    if (err || !response) {
        snprintf(app->status, sizeof(app->status), "HTTPS request failed (%d)", err);
        goto done;
    }
    if (!info.body_size) {
        result = parse("{}", 2);
    } else {
        size_t count = 0;
        bytes = malloc((size_t)info.body_size);
        if (bytes && !app->http->response_read(response, 0, bytes, (size_t)info.body_size, &count)
            && count == info.body_size) result = parse(bytes, count);
    }
    const Json *error = field(result, "error");
    if (info.status < 200 || info.status >= 300 || error) {
        const char *code = get(error, "code");
        snprintf(app->error_code, sizeof(app->error_code), "%s", code);
        if (!auth && !strcmp(path, "/v1/auth/login") && !strcmp(code, "EMAIL_NOT_VERIFIED")) {
            const char *verification = either(get(field(error, "details"), "idToken"),
                                             get(field(result, "data"), "idToken"));
            if (strlen(verification) < sizeof(app->verification))
                strcpy(app->verification, verification);
        }
        char *safe = app->sanitized_line;
        sanitize(safe, 180, get(error, "message"), false);
        snprintf(app->status, sizeof(app->status), "HTTP %d  %.179s", (int)info.status, safe);
        for (uint32_t i = 0; i < info.header_count; ++i) {
            char name[64], value[48];
            uint32_t name_size, value_size;
            if (!app->http->response_header(response, i, name, sizeof(name), value,
                                           sizeof(value), &name_size, &value_size) &&
                (!strcmp(name, "Retry-After") || !strcmp(name, "retry-after"))) {
                sanitize(safe, 180, value, false);
                size_t size = strlen(app->status);
                snprintf(app->status + size, sizeof(app->status) - size, "  Retry after %s", safe);
                break;
            }
        }
        drop(result);
        result = NULL;
    } else if (json_kind(result) != SOLAR_OS_NATIVE_JSON_OBJECT) {
        drop(result);
        result = NULL;
        status(app, "Server returned invalid JSON");
    }
done:
    if (response) app->http->response_close(response);
    if (bearer) memset(bearer, 0, strlen(bearer));
    free(bearer);
    if (bytes && !auth) memset(bytes, 0, (size_t)info.body_size);
    free(bytes);
    free(url);
    return result;
}

char *base64(const char *text)
{
    const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t size = strlen(text);
    char *out = malloc(size + 1);
    if (!out) return NULL;
    unsigned bits = 0, value = 0;
    size_t written = 0;
    for (size_t i = 0; i < size; ++i) {
        char c = text[i];
        if (c == '=') break;
        if (c == '-') c = '+';
        if (c == '_') c = '/';
        const char *found = strchr(alphabet, c);
        if (!found) { free(out); return NULL; }
        value = (value << 6) | (unsigned)(found - alphabet);
        bits += 6;
        if (bits >= 8) { bits -= 8; out[written++] = (char)(value >> bits); }
    }
    out[written] = 0;
    return out;
}

static uint64_t jwt_expiry(const char *token)
{
    const char *start = strchr(token, '.');
    const char *end = start ? strchr(start + 1, '.') : NULL;
    uint64_t expiry = 0;
    if (end) {
        size_t n = end - start - 1;
        char *segment = malloc(n + 1);
        if (!segment) return 0;
        memcpy(segment, start + 1, n);
        segment[n] = 0;
        char *decoded = base64(segment);
        if (decoded) json->scan_uint64(decoded, "exp", &expiry);
        free(decoded);
        free(segment);
    }
    return expiry;
}

static bool apply_auth(App *app, const Json *data)
{
    const char *id = get(data, "idToken"), *refresh = get(data, "refreshToken");
    const char *rtdb = get(data, "rtdbUrl");
    if (!*id || strlen(id) >= sizeof(app->token) || strlen(refresh) >= sizeof(app->refresh)) {
        status(app, "Invalid authentication response");
        return false;
    }
    for (const char *p = id; *p; ++p) {
        if ((unsigned char)*p <= 32 || (unsigned char)*p >= 127) {
            status(app, "Invalid authentication response");
            return false;
        }
    }
    strcpy(app->token, id);
    if (*refresh) strcpy(app->refresh, refresh);
    app->rtdb[0] = 0;
    if (strlen(rtdb) < sizeof(app->rtdb)) strcpy(app->rtdb, rtdb);
    app->expiry = jwt_expiry(app->token);
    app->authenticated = true;
    return true;
}

static void save(App *app)
{
    if (!app->remember || !*app->session_path || !*app->email || !*app->refresh) return;
    Buffer body = {0};
    property(&body, "email", app->email);
    property(&body, "refreshToken", app->refresh);
    finish_object(&body);
    if (body.failed || app->storage->replace_file(app->storage->context, app->session_path,
                                                body.text, body.size))
        status(app, "Could not save refresh token");
    dispose(&body);
}

static Json *saved_session(App *app)
{
    if (!*app->session_path) return NULL;
    uint32_t size = 0;
    if (app->storage->file_size(app->storage->context, app->session_path, &size) ||
        !size || size > 8192) return NULL;
    char *bytes = malloc(size);
    if (!bytes) return NULL;
    size_t read = 0;
    Json *doc = NULL;
    if (!app->storage->read_file(app->storage->context, app->session_path, 0, bytes, size, &read)
        && read == size) doc = parse(bytes, read);
    memset(bytes, 0, size);
    free(bytes);
    return doc;
}

bool saved_exists(App *app)
{
    uint32_t size;
    return *app->session_path &&
        !app->storage->file_size(app->storage->context, app->session_path, &size);
}

void read_saved_email(App *app)
{
    Json *saved = saved_session(app);
    const char *email = get(saved, "email");
    if (strlen(email) < sizeof(app->email)) strcpy(app->email, email);
    app->remember = *app->email != 0;
    drop(saved);
}

bool refresh_login(App *app)
{
    if (!*app->refresh) return false;
    Buffer body = {0};
    property(&body, "refreshToken", app->refresh);
    finish_object(&body);
    Json *doc = perform(app, SOLAR_OS_NATIVE_HTTP_POST, "/v1/auth/refresh", &body, false);
    dispose(&body);
    const Json *data = field(doc, "data");
    bool ok = doc && apply_auth(app, data ? data : doc);
    drop(doc);
    if (ok) save(app);
    return ok;
}

static void clear_saved(App *app)
{
    if (!*app->session_path) return;
    int result = app->storage->remove_path(app->storage->context, app->session_path, false);
    if (result && result != SOLAR_OS_NATIVE_ERROR_NOT_FOUND)
        status(app, "Could not delete saved login");
}

bool login(App *app, bool saved)
{
    if (saved) {
        Json *doc = saved_session(app);
        const char *email = get(doc, "email"), *token = get(doc, "refreshToken");
        bool valid = *email && *token && strlen(email) < sizeof(app->email) &&
            strlen(token) < sizeof(app->refresh);
        if (valid) { strcpy(app->email, email); strcpy(app->refresh, token); }
        drop(doc);
        if (!valid) { status(app, "Saved login is unavailable"); return false; }
        app->remember = true;
        status(app, "");
        bool ok = refresh_login(app);
        if (!ok) memset(app->refresh, 0, sizeof(app->refresh));
        return ok;
    }

    Buffer body = {0};
    memset(app->refresh, 0, sizeof(app->refresh));
    property(&body, "email", app->email);
    property(&body, "password", app->password);
    memset(app->password, 0, sizeof(app->password));
    finish_object(&body);
    Json *doc = perform(app, SOLAR_OS_NATIVE_HTTP_POST, "/v1/auth/login", &body, false);
    dispose(&body);
    const Json *data = field(doc, "data");
    bool ok = doc && apply_auth(app, data);
    if (!ok && *app->verification &&
        confirm(app, "Email not verified", "Send verification email again?")) {
        property(&body, "idToken", app->verification);
        finish_object(&body);
        Json *sent = perform(app, POST, "/v1/auth/resend-verification", &body, false);
        if (sent) status(app, "Verification email sent");
        drop(sent);
        dispose(&body);
    }
    memset(app->verification, 0, sizeof(app->verification));
    drop(doc);
    if (ok) {
        status(app, "");
        if (app->remember) save(app);
        else clear_saved(app);
    }
    return ok;
}

void logout(App *app)
{
    app->authenticated = app->remember = false;
    memset(app->token, 0, sizeof(app->token));
    memset(app->refresh, 0, sizeof(app->refresh));
    app->rtdb[0] = app->email[0] = app->me[0] = app->me_id[0] = 0;
    app->expiry = 0;
    clear_saved(app);
}

Json *request(App *app, int method, const char *path, const Buffer *body)
{
    uint64_t now;
    if (!active(app) || !app->authenticated) return NULL;
    if (app->expiry && app->clock && !app->clock->epoch_ms(&now) &&
        app->expiry <= now / 1000 + 120 && !refresh_login(app)) return NULL;
    Json *result = perform(app, method, path, body, true);
    if (!result && app->http_status == 401 && refresh_login(app)) {
        if (method == SOLAR_OS_NATIVE_HTTP_GET) return perform(app, method, path, body, true);
        status(app, "Session refreshed. Submit again to retry the action.");
    }
    return result;
}

void end_presence(App *app, const char *path)
{
    if (app->authenticated) drop(perform(app, DELETE, path, NULL, true));
}

Json *data_request(App *app, int method, const char *path, const Buffer *body, const Json **data)
{
    Json *doc = request(app, method, path, body);
    *data = field(doc, "data");
    return doc;
}

Json *page(App *app, const char *path, const char *parameter, const char *cursor, int limit)
{
    char *url = malloc(PATH_MAX_CYBER);
    if (!url) { status(app, "Out of memory"); return NULL; }
    Json *result;
    do {
        char number[16];
        snprintf(url, PATH_MAX_CYBER, "%s", path);
        if (parameter) param(url, PATH_MAX_CYBER, parameter, cursor);
        if (limit) {
            snprintf(number, sizeof(number), "%d", limit);
            param(url, PATH_MAX_CYBER, "limit", number);
        }
        result = request(app, SOLAR_OS_NATIVE_HTTP_GET, url, NULL);
        if (result || limit <= 1 || strcmp(app->error_code, "RESPONSE_TOO_LARGE")) break;
        limit /= 2;
    } while (active(app));
    free(url);
    return result;
}

uint64_t uptime(App *app) { return app->time->now_us() / 1000; }
