#include <assert.h>

#include "solar_os_native_json.h"
#include "solar_os_memory.h"
#include "chat.c"

static size_t allocations;

size_t strlcpy(char *out, const char *in, size_t capacity)
{
    size_t size = strlen(in);
    if (capacity) {
        size_t count = size < capacity - 1 ? size : capacity - 1;
        memcpy(out, in, count);
        out[count] = 0;
    }
    return size;
}

void *solar_os_memory_alloc(size_t size, solar_os_memory_class_t cls, const char *tag)
{
    assert(cls == SOLAR_OS_MEMORY_EXTERNAL_PREFERRED && tag);
    void *result = malloc(size);
    if (result) ++allocations;
    return result;
}

void solar_os_memory_free(void *memory)
{
    if (memory) --allocations;
    free(memory);
}

typedef struct {
    int method, status;
    const char *path, *body;
    unsigned flags;
} Reply;

static const Reply *replies;
static size_t reply_count, calls, closed;

static int http_request(solar_os_native_handle_t context, uint32_t connection,
                        const solar_os_native_http_options_v1_t *options, size_t capacity,
                        solar_os_native_handle_t *response)
{
    assert(context == 7 && connection == 4 && capacity == 65536);
    assert(calls < reply_count);
    const Reply *reply = &replies[calls];
    assert(options->method == (uint32_t)reply->method);
    assert(!strncmp(options->url, CYBER_ORIGIN, strlen(CYBER_ORIGIN)));
    assert(!strcmp(options->url + strlen(CYBER_ORIGIN), reply->path));
    assert(!options->flags);
    bool auth = strncmp(reply->path, "/v1/auth/", 9) != 0;
    assert(options->header_count == (auth ? 3U : 2U));
    if (auth) assert(!strncmp(options->headers[2].value, "Bearer ", 7));
    *response = ++calls;
    return 0;
}

static int http_info(solar_os_native_handle_t response, solar_os_native_http_result_v1_t *info)
{
    const Reply *reply = &replies[response - 1];
    info->status = reply->status;
    info->body_size = strlen(reply->body);
    info->flags = reply->flags;
    return 0;
}

static int http_read(solar_os_native_handle_t response, uint64_t offset, void *bytes,
                     size_t capacity, size_t *count)
{
    const char *body = replies[response - 1].body;
    assert(!offset && strlen(body) == capacity);
    memcpy(bytes, body, capacity);
    *count = capacity;
    return 0;
}

static int http_close(solar_os_native_handle_t response)
{
    assert(response);
    ++closed;
    return 0;
}

static void http_fixtures(const Reply *script, size_t count)
{
    assert(calls == closed);
    replies = script;
    reply_count = count;
    calls = closed = 0;
}

static void test_client(void)
{
    static const solar_os_native_http_api_v1_t http = {
        .request = http_request, .response_info = http_info, .response_read = http_read,
        .response_close = http_close,
    };
    App *app = calloc(1, sizeof(*app));
    assert(app);
    app->http = &http;
    app->context = 7;
    app->connection = 4;
    app->next_tab = -1;
    strcpy(app->email, "reader@example.invalid");
    strcpy(app->password, "mock password");
    const Reply login_replies[] = {
        {POST, 200, "/v1/auth/login", "{\"data\":{\"idToken\":\"first\",\"refreshToken\":\"refresh\"}}", 0},
    };
    http_fixtures(login_replies, 1);
    assert(login(app, false));
    assert(app->authenticated && !app->password[0] && !strcmp(app->token, "first"));
    const Reply read_replies[] = {
        {GET, 401, "/v1/posts", "{}", 0},
        {POST, 200, "/v1/auth/refresh", "{\"data\":{\"idToken\":\"second\"}}", 0},
        {GET, 200, "/v1/posts", "{\"data\":[{\"postId\":1234567890123456789}]}", 0},
    };
    http_fixtures(read_replies, 3);
    Json *response = request(app, GET, "/v1/posts", NULL);
    assert(response && calls == 3 && !strcmp(app->token, "second"));
    assert(!strcmp(get(element(field(response, "data"), 0), "postId"), "1234567890123456789"));
    drop(response);
    const Reply write_replies[] = {
        {POST, 401, "/v1/posts", "{}", 0},
        {POST, 200, "/v1/auth/refresh", "{\"idToken\":\"third\"}", 0},
    };
    http_fixtures(write_replies, 2);
    assert(!request(app, POST, "/v1/posts", NULL));
    assert(calls == 2 && strstr(app->status, "Submit again"));
    const Reply page_replies[] = {
        {GET, 200, "/v1/posts?cursor=a%2Fb&limit=5", "", SOLAR_OS_NATIVE_HTTP_BODY_TRUNCATED},
        {GET, 200, "/v1/posts?cursor=a%2Fb&limit=2", "{\"data\":[]}", 0},
    };
    http_fixtures(page_replies, 2);
    response = page(app, "/v1/posts", "cursor", "a/b", 5);
    assert(response && calls == 2);
    drop(response);
    assert(calls == closed);
    free(app);
}

static bool feed_one_byte(Chat *chat, const char *event)
{
    for (; *event; ++event) {
        if (!sse_data(chat, (const uint8_t *)event, 1)) return false;
    }
    return true;
}

static int convert_timestamp(uint32_t zone, const solar_os_native_datetime_v1_t *utc,
                             solar_os_native_datetime_v1_t *local)
{
    assert(zone == SOLAR_OS_NATIVE_CLOCK_LOCAL);
    assert(utc->year == 2023 && utc->month == 11 && utc->day == 14 && utc->weekday == 2);
    assert(utc->hour == 22 && utc->minute == 13 && utc->second == 20);
    *local = *utc;
    local->hour = 0;
    ++local->day;
    return 0;
}

static void test_timestamps(void)
{
    App app = {0};
    char time[32];
    assert(!strcmp(format_timestamp(&app, "1700000000", time, true), "2023-11-14 22:13 UTC"));
    assert(!strcmp(format_timestamp(&app, "1700000000000", time, false), "22:13 UTC"));
    assert(!strcmp(format_timestamp(&app, "1709251199000", time, true), "2024-02-29 23:59 UTC"));
    assert(!strcmp(format_timestamp(&app, "2147483648", time, true), "2038-01-19 03:14 UTC"));
    assert(!strcmp(format_timestamp(&app, "2024-02-29T23:59:59Z", time, true), "2024-02-29T23:59:59Z"));
    assert(!strcmp(format_timestamp(&app, "", time, true), ""));
    assert(!strcmp(format_timestamp(&app, "999999999999999999999", time, true), "Unknown time"));
    static const solar_os_native_clock_api_v1_t clock = {
        .struct_size = sizeof(clock), .convert = convert_timestamp,
    };
    app.clock = &clock;
    const char *source = "{\"content\":\"hello\",\"timestamp\":1700000000000}";
    Json *record = parse(source, strlen(source));
    Message item = { .value = record };
    char number[32];
    strcpy(item.timestamp, identifier(record, "timestamp", number, sizeof(number)));
    assert(!strcmp(format_timestamp(&app, item.timestamp, time, true), "2023-11-15 00:13"));
    for (int room = 0; room < 2; ++room) {
        Buffer text = rendered(&app, &item, room);
        assert(strstr(text.text, "00:13") && !strstr(text.text, item.timestamp));
        dispose(&text);
    }
    drop(record);
}

static void test_stream(void)
{
    Chat *chat = calloc(1, sizeof(*chat));
    assert(chat);
    const char *old = "{\"content\":\"old\",\"timestamp\":\"1700000000000\"}";
    Json *record = parse(old, strlen(old));
    assert(record && merge_message(chat, "old", record, "", false));
    drop(record);
    assert(feed_one_byte(chat, "event: put\r\ndata: {\"path\":\"/\",\"data\":{"
        "\"new\":{\"content\":\"live\",\"timestamp\":1700000000001}}}\r\n\r\n"));
    assert(chat->count == 2 && !strcmp(chat->messages[1].id, "new"));
    chat->dirty = false;
    assert(feed_one_byte(chat, "event: put\ndata: {\"path\":\"/new\","
        "\"data\":{\"content\":\"live\",\"timestamp\":1700000000001}}\n\n"));
    assert(!chat->dirty);
    assert(feed_one_byte(chat, "event: patch\ndata: {\"path\":\"/new\",\n"
        "data: \"data\":{\"content\":\"updated\",\"from/username\":\"neo\"}}\n\n"));
    assert(!strcmp(get(chat->messages[1].value, "content"), "updated"));
    assert(!strcmp(author(chat->messages[1].value), "neo"));
    assert(feed_one_byte(chat, "event: put\ndata: {\"path\":\"/new\",\"data\":null}\n\n"));
    assert(chat->count == 1 && !strcmp(chat->messages[0].id, "old"));
    assert(!feed_one_byte(chat, "event: auth_revoked\ndata: \"expired\"\n\n"));
    remove_message(chat, 0);
    free(chat);
}

static unsigned visible_messages;

static size_t test_rows(solar_os_native_handle_t id) { (void)id; return 24; }
static size_t test_cols(solar_os_native_handle_t id) { (void)id; return 80; }
static int test_tui_ok(solar_os_native_handle_t id) { (void)id; return 0; }

static int test_cursor(solar_os_native_handle_t id, bool visible)
{
    (void)visible;
    return test_tui_ok(id);
}

static int test_box(solar_os_native_handle_t id, size_t row, size_t col,
                    size_t height, size_t width, uint8_t attr)
{
    (void)row; (void)col; (void)height; (void)width; (void)attr;
    return test_tui_ok(id);
}

static int test_input(solar_os_native_handle_t id, size_t row, size_t col, size_t width,
                      const char *label, const char *text, solar_os_tui_input_state_t *state,
                      uint8_t attr)
{
    (void)label; (void)text; (void)state;
    return test_box(id, row, col, 0, width, attr);
}

static int test_cell(solar_os_native_handle_t id, size_t row, size_t col, size_t width,
                     const char *text, uint8_t attr)
{
    unsigned number;
    if (sscanf(text, "test-message-%u", &number) == 1) {
        assert(number <= 20);
        visible_messages |= 1U << number;
    }
    return test_box(id, row, col, 0, width, attr);
}

static const char *const *expected_lines;
static size_t expected_count, written_lines;

static int test_wrapped_cell(solar_os_native_handle_t id, size_t row, size_t col, size_t width,
                             const char *text, uint8_t attr)
{
    assert(row == written_lines && written_lines < expected_count);
    assert(!strcmp(text, expected_lines[written_lines++]));
    return test_box(id, row, col, 0, width, attr);
}

static void test_wrapping(void)
{
    static const solar_os_native_tui_api_v1_t tui = { .write_cell = test_wrapped_cell };
    App app = { .tui = &tui, .rows = 20, .cols = 40 };
    size_t count;
    const char *prose[] = {"café alpha", "beta", "", "123456789Ω", "Z"};
    expected_lines = prose;
    expected_count = sizeof(prose) / sizeof(prose[0]);
    written_lines = 0;
    wrapped(&app, "café alpha  beta\r\n\r\n123456789ΩZ", true, 0, 0, 10, 20, 0,
            &count, (size_t)-1, NULL, NULL);
    assert(written_lines == expected_count && count == expected_count);

    const char *scrolled[] = {"beta", "gamma"};
    expected_lines = scrolled;
    expected_count = sizeof(scrolled) / sizeof(scrolled[0]);
    written_lines = 0;
    wrapped(&app, "alpha beta gamma", true, 0, 0, 8, 2, 1, &count, (size_t)-1, NULL, NULL);
    assert(written_lines == expected_count && count == 3);

    const char *verbatim[] = {"  a b", "c"};
    expected_lines = verbatim;
    expected_count = sizeof(verbatim) / sizeof(verbatim[0]);
    written_lines = 0;
    int row = -1, col = -1;
    wrapped(&app, "  a bc", false, 0, 0, 5, 20, 0, &count, 5, &row, &col);
    assert(written_lines == expected_count && count == expected_count && row == 1 && col == 0);
}

static void test_chat_paging(void)
{
    static const solar_os_native_tui_api_v1_t tui = {
        .rows = test_rows, .cols = test_cols, .clear = test_tui_ok, .refresh = test_tui_ok,
        .set_cursor_visible = test_cursor, .box = test_box, .draw_input = test_input,
        .write_cell = test_cell,
    };
    App app = { .tui = &tui, .next_tab = -1 };
    Chat *state = calloc(1, sizeof(*state));
    assert(state);
    state->app = &app;
    for (unsigned i = 1; i <= 20; ++i) {
        char data[160], id[8];
        snprintf(data, sizeof(data),
                 "{\"content\":\"test-message-%u\",\"senderUsername\":\"fixture\",\"timestamp\":%u}", i, i);
        snprintf(id, sizeof(id), "%u", i);
        Json *record = parse(data, strlen(data));
        assert(record && merge_message(state, id, record, "", false));
        drop(record);
    }

    visible_messages = 0;
    draw_chat(state, "Fixture");
    const unsigned newest_page = (1U << 18) | (1U << 19) | (1U << 20);
    assert(visible_messages == newest_page);
    page_older(state, false);
    visible_messages = 0;
    draw_chat(state, "Fixture");
    assert(visible_messages == ((1U << 15) | (1U << 16) | (1U << 17)));
    page_newer(state);
    visible_messages = 0;
    draw_chat(state, "Fixture");
    assert(state->back == 0 && visible_messages == newest_page);

    while (state->count) remove_message(state, state->count - 1);
    free(state);
}

int main(void)
{
    json = solar_os_native_json_get_service("json", 1, sizeof(*json));
    assert(json);

    char output[128];
    assert(route(output, sizeof(output), "/v1/posts/", "café/1", "/watch"));
    assert(!strcmp(output, "/v1/posts/caf%C3%A9%2F1/watch"));
    assert(!route(output, sizeof(output), "/v1/posts/", "..", ""));
    sanitize(output, sizeof(output), "\x1b[31m café\xc2\x85", false);
    assert(!strcmp(output, " [31m café "));
    Buffer body = {0};
    property(&body, "content", "line\nquote\"");
    finish_object(&body);
    assert(!strcmp(body.text, "{\"content\":\"line\\nquote\\\"\"}"));
    dispose(&body);
    test_client();
    test_timestamps();
    test_stream();
    test_wrapping();
    test_chat_paging();
    assert(!allocations);
}
