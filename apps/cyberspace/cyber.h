#ifndef CYBERSPACE_H
#define CYBERSPACE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "solar_os_native_abi.h"
#include "solar_os_native_app_abi.h"
#include "solar_os_native_clock_abi.h"
#include "solar_os_native_data_abi.h"
#include "solar_os_native_diagnostics_abi.h"
#include "solar_os_native_http_abi.h"
#include "solar_os_native_shell_io_abi.h"
#include "solar_os_native_storage_abi.h"
#include "solar_os_native_time_abi.h"
#include "solar_os_native_tui_abi.h"
#include "solar_os_native_client_ui.h"

#define CYBER_ORIGIN "https://api.cyberspace.online"
#define CONTENT_MAX 32768
#define TOKEN_MAX 4096
#define PATH_MAX_CYBER 1536
#define GET SOLAR_OS_NATIVE_HTTP_GET
#define POST SOLAR_OS_NATIVE_HTTP_POST
#define PATCH SOLAR_OS_NATIVE_HTTP_PATCH
#define DELETE SOLAR_OS_NATIVE_HTTP_DELETE
#define ENTER SOLAR_OS_KEY_ENTER
#define ESC SOLAR_OS_KEY_ESCAPE
#define UP SOLAR_OS_KEY_UP
#define DOWN SOLAR_OS_KEY_DOWN
#define LEFT SOLAR_OS_KEY_LEFT
#define RIGHT SOLAR_OS_KEY_RIGHT
#define PGUP SOLAR_OS_KEY_PAGE_UP
#define PGDN SOLAR_OS_KEY_PAGE_DOWN
#define NORMAL SOLAR_OS_TUI_ATTR_NORMAL
#define BOLD SOLAR_OS_TUI_ATTR_BOLD
#define INVERSE SOLAR_OS_TUI_ATTR_INVERSE

typedef solar_os_native_json_value_t Json;
typedef struct {
    char *text;
    size_t size, capacity;
    bool failed;
} Buffer;
typedef struct {
    const solar_os_native_http_api_v1_t *http;
    const solar_os_native_tui_api_v1_t *tui;
    const solar_os_native_clock_api_v1_t *clock;
    const solar_os_native_time_api_v1_t *time;
    const solar_os_native_shell_io_api_v1_t *shell;
    const solar_os_native_storage_api_v1_t *storage;
    const solar_os_native_clipboard_api_v1_t *clipboard;
    solar_os_shell_io_t *io;
    solar_os_native_handle_t screen, context;
    uint32_t connection;
    bool authenticated, remember, quit, port;
    int tab, next_tab, rows, cols, http_status;
    uint64_t expiry;
    char status[256], error_code[64], session_path[SOLAR_OS_NATIVE_STORAGE_PATH_MAX];
    char email[321], token[TOKEN_MAX], refresh[TOKEN_MAX], rtdb[512], me[128], me_id[128];
    char password[1025], verification[TOKEN_MAX];
    /* A render pass borrows these buffers only until the TUI call returns. */
    char rendered_line[641], sanitized_line[641];
    unsigned char input[64];
    size_t input_at, input_count;
    bool skip_lf;
} App;

extern const solar_os_native_json_api_v1_t *json;

#define field json->get
#define element json->at
#define jcount json->count
#define json_kind(value) json->value_kind(value)

const char *str(const Json *value);
const char *get(const Json *value, const char *key);
const char *either(const char *a, const char *b);
const char *identifier(const Json *value, const char *key, char *out, size_t capacity);
const char *format_timestamp(const App *app, const char *value, char out[32], bool date);
bool truth(const Json *value, const char *key);
Json *parse(const char *source, size_t size);
void drop(Json *value);
void append(Buffer *buffer, const char *text);
void span(Buffer *buffer, const char *text, size_t size);
void quoted(Buffer *buffer, const char *text);
void property(Buffer *buffer, const char *key, const char *text);
void literal(Buffer *buffer, const char *key, const char *value);
void topics_property(Buffer *buffer, const char *key, const char *text);
void finish_object(Buffer *buffer);
void dispose(Buffer *buffer);
bool encode(char *dst, size_t cap, const char *text);
bool route(char *path, size_t cap, const char *prefix, const char *id, const char *suffix);
void param(char *path, size_t capacity, const char *key, const char *value);
Json *request(App *app, int method, const char *path, const Buffer *body);
Json *data_request(App *app, int method, const char *path, const Buffer *body, const Json **data);
void end_presence(App *app, const char *path);
Json *page(App *app, const char *path, const char *parameter, const char *cursor, int limit);
bool refresh_login(App *app);
bool login(App *app, bool saved);
bool saved_exists(App *app);
void read_saved_email(App *app);
void logout(App *app);
char *base64(const char *text);
uint64_t uptime(App *app);

bool active(const App *app);
bool global_key(App *app, int key, bool quit);
int read_key(App *app, unsigned timeout, char utf8[5]);
void chrome(App *app, const char *title, const char *help);
void line(App *app, int row, int col, int width, const char *text, int attr);
void sanitize(char *out, size_t capacity, const char *text, bool multiline);
void wrapped(App *app, const char *text, bool words, int row, int col, int width, int height,
             size_t top, size_t *count, size_t cursor, int *cursor_row, int *cursor_col);
void show(App *app);
void message(App *app, const char *title, const char *text);
bool confirm(App *app, const char *title, const char *text);
char *edit(App *app, const char *title, const char *initial, size_t limit, bool multi);
int menu(App *app, const char *title, const char *const *items, size_t count);
int reader(App *app, const char *title, const char *text, const char *help, const char *keys);
bool authenticate(App *app);
void screen(App *app);
const char *label(const Json *item);
const char *author(const Json *item);
bool nonempty(const char *text);
void report(App *app, const char *path);
void chat(App *app, bool room, const char *id, const char *title);
void copy_attachment(App *app, const Json *item);
void describe_attachment(Buffer *text, const Json *item);
void status(App *app, const char *text);
bool write_action(App *app, int method, const char *path, Buffer *body, const char *done);
#endif
