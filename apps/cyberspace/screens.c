#include "cyber.h"
#include "content.inc"

static bool list_action(App *app, const List *list, const Json *item, int key)
{
    char number[32];
    if (key == ENTER && item) open_item(app, list, item);
    else if (list->view == POSTS && key == 'n' && (!list->id || list->first))
        create_content(app, POSTS, list->first ? list->path : NULL);
    else if (list->view == POSTS && key == 'g' && list->first) guild_actions(app, list);
    else if (list->view == POSTS && key == '/' && !strcmp(list->path, "/v1/posts")) search(app);
    else if ((list->view == THREAD || list->view == POSTS || list->view == REPLIES) &&
             item && (item != list->first || list->view == THREAD) && key > 0 && key < 128 &&
             strchr("rbwlm", key)) post_action(app, key, item, list->view == THREAD ? list->id : NULL);
    else if (list->view == NOTES && key == 'n') create_content(app, NOTES, NULL);
    else if (list->view == MAIL && key == 'n') {
        char *name = edit(app, "Recipient username", "", 20, false);
        if (nonempty(name)) {
            Buffer body = {0};
            property(&body, "recipientUsername", name);
            finish_object(&body);
            const Json *data;
            Json *doc = data_request(app, POST, "/v1/cmail", &body, &data);
            if (doc) open_item(app, list, data);
            else message(app, "C-Mail", app->status);
            drop(doc);
            dispose(&body);
        }
        free(name);
    } else if (list->view == NOTICES && key == 'a' && confirm(app, "Mark all notifications read?", "")) {
        bool more;
        do {
            const Json *data;
            Json *doc = data_request(app, POST, "/v1/notifications/read-all", NULL, &data);
            more = truth(data, "hasMore");
            if (!doc) message(app, "Notifications", app->status);
            drop(doc);
            char utf8[5];
            read_key(app, 0, utf8);
        } while (more && active(app));
    } else if (list->view == BOOKMARKS && key == 'w') {
        browse(app, &(List){WATCHES, "Watched threads", "/v1/watches", NULL,
            "Enter open  u unwatch  Esc back", NULL, 10});
    } else if (item && list->view == BOOKMARKS && key == 'd') {
        const char *id = either(identifier(item, "id", number, sizeof(number)), get(item, "bookmarkId"));
        if (confirm(app, "Remove bookmark?", label(item)))
            item_action(app, DELETE, "/v1/bookmarks/", id, "", "Bookmark removed");
    } else if (item && list->view == WATCHES && key == 'u') {
        item_action(app, DELETE, "/v1/posts/", identifier(item, "postId", number, sizeof(number)),
                    "/watch", "Watch removed");
    } else if (item && list->view == FOLLOWS && list->id && key == 'u') {
        const char *id = either(identifier(item, "id", number, sizeof(number)), get(item, "followId"));
        if (confirm(app, "Unfollow?", label(item)))
            item_action(app, DELETE, "/v1/follows/", id, "", "Unfollowed");
    } else return false;
    return true;
}

static void card(App *app, const List *list, const Json *item, int row, int height, bool selected)
{
    char *title = app->rendered_line;
    size_t capacity = sizeof(app->rendered_line);
    const char *name = label(item);
    if (list->view == NOTICES)
        snprintf(title, capacity, "%s%s from @%s", truth(item, "read") ? "" : "* ",
                 get(item, "type"), either(get(item, "actorUsername"), "system"));
    else if (list->view == MAIL) {
        const Json *other = field(item, "otherUser");
        snprintf(title, capacity, "%s", either(label(other), "Unknown participant"));
    } else {
        const char *username = author(item);
        snprintf(title, capacity, "%s%s%s", name, *username && strcmp(name, username) ? "  @" : "",
                 strcmp(name, username) ? username : "");
    }
    int attr = selected ? BOLD | INVERSE : BOLD;
    if (height == 1) { line(app, row, 1, app->cols - 2, title, attr); return; }
    app->tui->box(app->screen, row, 0, height, app->cols, selected ? INVERSE : NORMAL);
    line(app, row + 1, 2, app->cols - 4, title, attr);
    if (height > 3) {
        const char *brief = get(item, "content");
        if (list->view == MAIL) brief = either(get(item, "lastMessage"), get(field(item, "lastMessage"), "content"));
        if (list->view == GUILDS) brief = get(item, "bio");
        if (list->view == ROOMS) brief = get(item, "description");
        char number[32], time[32];
        if (!*brief) {
            const char *created = identifier(item, "createdAt", number, sizeof(number));
            brief = format_timestamp(app, created, time, true);
        }
        line(app, row + 2, 2, app->cols - 4, brief, NORMAL);
    }
}

static void browse(App *app, const List *list)
{
    /* Nested views retain their parent's page. Keep their buffers off the
     * display shell's main task stack. */
    struct {
        char path[PATH_MAX_CYBER], cursor[512];
    } *page_buffer;
    static unsigned depth;
    if (depth >= 3) { status(app, "Close a view to open another"); return; }
    page_buffer = malloc(sizeof(*page_buffer));
    if (!page_buffer) { status(app, "Out of memory"); return; }
    ++depth;
    char *path = page_buffer->path;
    char *cursor = page_buffer->cursor;
    snprintf(path, PATH_MAX_CYBER, "%s", list->path);
    Json *doc = NULL;
    solar_os_tui_viewport_t view = {0};
    char utf8[5], number[32];
    const char *initial_page = list->view == SEARCH && list->limit ? "0" : "";
    strcpy(cursor, initial_page);
    bool reload = true, previous = false, overlap = list->first != NULL;
    while (active(app)) {
        if (reload) {
            drop(doc);
            doc = page(app, path, list->view == SEARCH ? "page" : "cursor", cursor, list->limit);
            reload = false;
        }
        const Json *data = field(doc, "data");
        const Json *groups[3] = {field(data, "users"), field(data, "posts"), field(data, "replies")};
        bool grouped = list->view == SEARCH && json_kind(data) == SOLAR_OS_NATIVE_JSON_OBJECT;
        size_t count = grouped ? jcount(groups[0]) + jcount(groups[1]) + jcount(groups[2]) :
            (json_kind(data) == SOLAR_OS_NATIVE_JSON_ARRAY ? jcount(data) : 0);
        count += overlap ? 1 : 0;
        chrome(app, list->title, list->help);
        int height = list->view == POSTS || list->view == THREAD || list->view == GUILDS ||
            list->view == MAIL || list->view == ROOMS ? 4 : 1;
        size_t visible = app->rows > 6 && (app->rows - 4) / height > 0 ? (app->rows - 4) / height : 1;
        app->tui->viewport_reconcile(&view, count, visible);
        if (!count) line(app, 3, 1, app->cols - 2, doc ? "No entries" : "Unavailable. Press R to retry.", NORMAL);
        const Json *item = NULL;
        for (size_t offset = 0; offset < visible && view.top + offset < count; ++offset) {
            size_t index = view.top + offset;
            const Json *record;
            if (overlap && index == 0) record = list->first;
            else if (grouped) {
                size_t group = 0, row = index;
                while (group < 2 && row >= jcount(groups[group])) row -= jcount(groups[group++]);
                record = element(groups[group], row);
            } else record = element(data, index - (overlap ? 1 : 0));
            bool selected = index == view.cursor;
            if (selected) item = record;
            card(app, list, record, 2 + (int)offset * height, height, selected);
        }
        show(app);
        int key;
        do { key = read_key(app, 200, utf8); } while (key < 0 && active(app));
        if (global_key(app, key, true) || key == ESC) break;
        const char *next = identifier(doc, "cursor", number, sizeof(number));
        if (list->view == SEARCH && !grouped && !*next)
            next = identifier(doc, "nextPage", number, sizeof(number));
        if ((key == PGDN || key == RIGHT || ((key == DOWN || key == 'j') && view.cursor + 1 >= count)) &&
            *next && strcmp(next, cursor) && strlen(next) < sizeof(page_buffer->cursor)) {
            strcpy(cursor, next);
            previous = true;
            overlap = false;
            view = (solar_os_tui_viewport_t){0};
            reload = true;
        } else if (key == '?') {
            message(app, list->title, list->help);
        } else if (key == 'R' || ((list->view == NOTICES || list->view == ROOMS || list->view == MAIL ||
                                  list->view == GUILDS) && key == 'r') ||
                   (previous && key == LEFT)) {
            strcpy(cursor, initial_page);
            previous = false;
            overlap = list->first != NULL;
            reload = true;
        } else if (list->view == NOTICES && key == 'f') {
            const char *filters[] = {"All", "Unread", "Read", "Types"};
            int which = menu(app, "Notifications filter", filters, 4);
            char *types = which == 3 ? edit(app, "Notification types (comma separated)", "", 512, false) : NULL;
            if (which >= 0 && (which != 3 || types)) {
                strcpy(path, list->path);
                if (which == 1 || which == 2)
                    param(path, PATH_MAX_CYBER, "read", which == 1 ? "false" : "true");
                if (types) param(path, PATH_MAX_CYBER, "type", types);
                cursor[0] = 0;
                reload = true;
            }
            free(types);
        } else if (key == 'j' || key == 'k' || key == UP || key == DOWN || key == PGUP || key == PGDN) {
            app->tui->viewport_key(&view, key == 'j' ? (int)DOWN : key == 'k' ? (int)UP : key,
                                  count, visible, false);
        } else if (list_action(app, list, item, key)) {
            reload = active(app);
        }
    }
    drop(doc);
    free(page_buffer);
    --depth;
}

static void search(App *app)
{
    char *query = edit(app, "Search", "", 512, false);
    if (nonempty(query)) {
        const char *names[] = {"All", "Entries", "Replies", "Users"};
        const char *types[] = {"all", "posts", "replies", "users"};
        int selection = menu(app, "Search scope", names, 4);
        char *path = malloc(PATH_MAX_CYBER);
        if (path && selection >= 0) {
            strcpy(path, "/v1/search");
            param(path, PATH_MAX_CYBER, "q", query);
            param(path, PATH_MAX_CYBER, "type", types[selection]);
            browse(app, &(List){SEARCH, "Search results", path, NULL, "Enter open  Esc back", NULL,
                selection ? 10 : 0});
        }
        free(path);
    }
    free(query);
}

static void settings(App *app)
{
    const char *keys[] = {"filterNSFW", "showFollowerCount", "hideImagesInFeed", "hideAudioInFeed",
        "autoWatchOnReply", "defaultPublicPost", "notifications", "followedTopics", "mutedTopics", "timeDisplayFormat"};
    const char *labels[] = {"Filter NSFW", "Show follower count", "Hide images in feed", "Hide audio in feed",
        "Auto-watch on reply", "Default public entry", "Notification types", "Followed topics",
        "Muted topics", "Time display format", "Logout and forget saved login"};
    while (active(app) && app->authenticated) {
        const Json *data;
        Json *doc = data_request(app, GET, "/v1/settings", NULL, &data);
        if (!doc) { message(app, "Settings", app->status); return; }
        char toggles[6][72];
        const char *options[11];
        for (int i = 0; i < 11; ++i) {
            options[i] = labels[i];
            if (i < 6) {
                snprintf(toggles[i], sizeof(toggles[i]), "%s  %s", labels[i], truth(data, keys[i]) ? "on" : "off");
                options[i] = toggles[i];
            }
        }
        int key = menu(app, "Settings", options, 11);
        Buffer body = {0};
        if (key >= 0 && key < 6) literal(&body, keys[key], truth(data, keys[key]) ? "false" : "true");
        else if (key == 6) {
            const Json *values = field(data, "notifications");
            const Json *chosen = choose(app, "Notification types", values, "notification type");
            if (chosen) {
                Buffer object = {0};
                for (size_t i = 0; i < jcount(values); ++i) {
                    const Json *value = element(values, i);
                    const char *name = json->key(value);
                    if (name) literal(&object, name, truth(values, name) != (value == chosen) ? "true" : "false");
                }
                finish_object(&object);
                if (!object.failed) literal(&body, keys[key], object.text);
                dispose(&object);
            }
        } else if (key == 7 || key == 8) {
            Buffer topics = joined(field(data, keys[key]));
            char *value = edit(app, labels[key], either(topics.text, ""), 512, false);
            if (value) topics_property(&body, keys[key], value);
            free(value); dispose(&topics);
        } else if (key == 9) {
            char *value = edit(app, labels[key], get(data, keys[key]), 64, false);
            if (value) property(&body, keys[key], value);
            free(value);
        } else if (key == 10 && confirm(app, "Logout?", "This also deletes remembered login data.")) {
            status(app, "Logged out");
            logout(app);
        }
        drop(doc);
        if (body.size) write_action(app, PATCH, "/v1/settings", &body, "Settings updated");
        else dispose(&body);
        if (key < 0) break;
    }
}

static const Json *choose(App *app, const char *title, const Json *object, const char *empty)
{
    size_t items = jcount(object);
    if (!items) { status(app, empty); return NULL; }
    struct {
        const char *names[32];
        char labels[32][64];
    } *options = malloc(sizeof(*options));
    if (!options) { status(app, "Out of memory"); return NULL; }
    size_t count = 0;
    while (count < 32 && count < items) {
        const char *name = json->key(element(object, count));
        if (!name) break;
        snprintf(options->labels[count], sizeof(options->labels[count]), "%s  %s", name,
                 truth(object, name) ? "on" : "off");
        options->names[count] = options->labels[count];
        ++count;
    }
    int key = count ? menu(app, title, options->names, count) : -1;
    if (!count) status(app, empty);
    free(options);
    return key < 0 ? NULL : element(object, key);
}

void screen(App *app)
{
    static const List views[] = {
        {POSTS, "Feed", "/v1/posts", NULL, "Enter thread  / search  n new  r reply  b save  w watch", NULL, 5},
        {NOTICES, "Notifications", "/v1/notifications", NULL, "Enter open  a mark all  f filter  r refresh", NULL, 10},
        {MAIL, "Email", "/v1/cmail", NULL, "Enter chat  n new  r refresh", NULL, 0},
        {ROOMS, "IRC", "/v1/circ", NULL, "Enter room  r refresh", NULL, 0},
        {NOTES, "Journal", "/v1/notes", NULL, "Enter open  n new note", NULL, 5},
        {BOOKMARKS, "Bookmarks", "/v1/bookmarks", NULL, "Enter open  d remove  w watched threads", NULL, 10},
        {GUILDS, "Guilds", "/v1/guilds", NULL, "Enter open  r refresh", NULL, 10},
        {TOPICS, "Topics", "/v1/topics", NULL, "Enter open  Ctrl-Left/Right tabs", NULL, 0},
    };
    if (app->tab == 8) profile(app, NULL);
    else if (app->tab == 9) settings(app);
    else browse(app, &views[app->tab]);
    if (active(app) && app->authenticated) app->next_tab = 0;
}
