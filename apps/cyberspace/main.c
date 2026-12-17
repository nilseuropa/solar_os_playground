#include "cyber.h"

#define SERVICE(host, name, type, member) \
    (host)->get_service(name, 1, offsetof(type, member) + sizeof(((type *)0)->member))

int main(int argc, char **argv)
{
    const solar_os_native_host_api_v1_t *host = solar_os_native_host_v1();
    App *app = calloc(1, sizeof(*app));
    if (!app) { puts("Cyberspace: out of memory"); return 1; }
    app->http = SERVICE(host, "http", solar_os_native_http_api_v1_t, origin_parse);
    app->tui = SERVICE(host, "tui", solar_os_native_tui_api_v1_t, draw_input_ex);
    app->shell = SERVICE(host, "shell_io", solar_os_native_shell_io_api_v1_t, poll_input);
    app->storage = SERVICE(host, "storage", solar_os_native_storage_api_v1_t, remove_path);
    app->clipboard = SERVICE(host, "clipboard", solar_os_native_clipboard_api_v1_t, set);
    app->clock = SERVICE(host, "clock", solar_os_native_clock_api_v1_t, epoch_ms);
    app->time = SERVICE(host, "time", solar_os_native_time_api_v1_t, sleep_ms);
    json = SERVICE(host, "json", solar_os_native_json_api_v1_t, scan_uint64);
    if (!app->http || !app->shell || !app->tui || !app->time || !json) {
        puts("Cyberspace requires the native HTTP, terminal, TUI, time and JSON services.");
        free(app);
        return 1;
    }
    app->io = app->shell->current();
    if (!app->io) {
        puts("Cyberspace could not acquire the launch terminal.");
        free(app);
        return 1;
    }
    int tui_result = app->tui->screen_begin(&app->screen);
    if (tui_result) {
        printf("Cyberspace could not open the terminal UI (%d).\n", tui_result);
        free(app);
        return 1;
    }
    app->port = app->shell->kind(app->io) == SOLAR_OS_SHELL_IO_KIND_PORT;
    if (app->storage && argc && strlen(argv[0]) < sizeof(app->session_path) &&
        !app->storage->resolve_path(app->storage->context, argv[0],
                                    app->session_path, sizeof(app->session_path))) {
        char *slash = strrchr(app->session_path, '/');
        if (slash && slash - app->session_path >= 6 && !memcmp(slash - 6, "/build", 6))
            slash -= 6;
        if (slash && (size_t)(slash - app->session_path) + sizeof("/session.json") <= sizeof(app->session_path))
            strcpy(slash, "/session.json");
        else app->session_path[0] = 0;
    }
    app->next_tab = -1;
    int result = 0;
    if (app->http->create(&app->context) ||
        app->http->connection_open(app->context, CYBER_ORIGIN, "SolarOS Cyberspace", &app->connection)) {
        message(app, "Cyberspace", "Could not initialize HTTPS");
        result = 1;
    } else {
        while (!app->quit && authenticate(app)) {
            const Json *me;
            Json *doc = data_request(app, SOLAR_OS_NATIVE_HTTP_GET, "/v1/users/me", NULL, &me);
            char number[32];
            snprintf(app->me, sizeof(app->me), "%s", get(me, "username"));
            snprintf(app->me_id, sizeof(app->me_id), "%s", identifier(me, "userId", number, sizeof(number)));
            drop(doc);
            while (app->authenticated && !app->quit) {
                if (app->next_tab >= 0) app->tab = app->next_tab;
                app->next_tab = -1;
                screen(app);
            }
        }
    }
    if (app->context) {
        while (app->http->close(app->context) == SOLAR_OS_NATIVE_ERROR_TIMEOUT)
            app->time->sleep_ms(20);
    }
    app->tui->clear(app->screen);
    app->tui->move(app->screen, 0, 0);
    app->tui->refresh(app->screen);
    app->tui->end(app->screen);
    memset(app, 0, sizeof(*app));
    free(app);
    return result;
}
