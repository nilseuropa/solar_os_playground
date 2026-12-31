/* Lists and content actions share the same bounded paging and navigation. */
enum View {
    POSTS, THREAD, REPLIES, NOTICES, MAIL, ROOMS, NOTES, BOOKMARKS, WATCHES,
    GUILDS, TOPICS, USERS, FOLLOWS, REVISIONS, SEARCH,
};

typedef struct {
    enum View view;
    const char *title, *path, *id, *help;
    const Json *first;
    int limit;
} List;

static const Json *choose(App *app, const char *title, const Json *object, const char *label);
static void browse(App *app, const List *list);
static void profile(App *app, const char *username);
static void thread(App *app, const char *id);
static void guild(App *app, const char *slug);
static void post_action(App *app, int key, const Json *item, const char *root_id);
static void search(App *app);

#define ITEM_PATH_CAPACITY 512

static char *item_path(App *app, const char *prefix, const char *id, const char *suffix)
{
    char *path = malloc(ITEM_PATH_CAPACITY);
    if (!path) {
        status(app, "Out of memory");
        return NULL;
    }
    if (route(path, ITEM_PATH_CAPACITY, prefix, id, suffix)) return path;
    free(path);
    return NULL;
}

bool write_action(App *app, int method, const char *path, Buffer *body, const char *done)
{
    if (body) finish_object(body);
    Json *response = request(app, method, path, body);
    if (body) dispose(body);
    if (!response) {
        if (active(app)) message(app, "Request failed", app->status);
        return false;
    }
    drop(response);
    status(app, done);
    return true;
}

static void item_action(App *app, int method, const char *prefix, const char *id,
                        const char *suffix, const char *done)
{
    char *path = item_path(app, prefix, id, suffix);
    if (path) write_action(app, method, path, NULL, done);
    free(path);
}

static Json *read_item(App *app, const char *prefix, const char *id, const Json **item)
{
    char *path = item_path(app, prefix, id, "");
    *item = NULL;
    Json *doc = path ? data_request(app, GET, path, NULL, item) : NULL;
    free(path);
    return doc;
}

const char *label(const Json *item)
{
    const char *value = either(get(item, "title"), get(item, "displayName"));
    value = either(value, get(item, "name"));
    value = either(value, get(item, "username"));
    value = either(value, get(item, "slug"));
    value = either(value, get(item, "content"));
    return either(value, either(get(item, "type"), str(item)));
}

const char *author(const Json *item)
{
    return either(get(item, "authorUsername"), either(get(item, "senderUsername"),
        either(get(item, "username"), get(field(item, "from"), "username"))));
}

bool nonempty(const char *text)
{
    while (text && *text) {
        if (!strchr(" \t\r\n", *text)) return true;
        ++text;
    }
    return false;
}

static void field_line(Buffer *text, const Json *item, const char *key, const char *label_text)
{
    char number[32];
    const char *value = identifier(item, key, number, sizeof(number));
    if (*value) {
        append(text, label_text);
        append(text, value);
        append(text, "\n");
    }
}

static Buffer joined(const Json *array)
{
    Buffer text = {0};
    if (json_kind(array) == SOLAR_OS_NATIVE_JSON_ARRAY) {
        for (size_t i = 0; i < jcount(array) && i < 20; ++i) {
            if (i) append(&text, ", ");
            append(&text, str(element(array, i)));
        }
    }
    return text;
}

static const char *attachment(const Json *item, size_t index, const char **type)
{
    static const char *const keys[] = {"imageUrl", "gifUrl", "websiteUrl", "link"};
    static const char *const labels[] = {"image", "GIF", "website", "website"};
    if (index < 4) {
        *type = labels[index];
        return get(item, keys[index]);
    }
    if (index == 4) {
        *type = "audio";
        return get(field(item, "audioAttachment"), "src");
    }
    const Json *value = element(field(item, "attachments"), index - 5);
    *type = either(get(value, "type"), "attachment");
    return either(get(value, "url"), get(value, "src"));
}

void describe_attachment(Buffer *text, const Json *item)
{
    size_t size = jcount(field(item, "attachments")) + 5;
    for (size_t i = 0; i < size && i < 32; ++i) {
        const char *type;
        const char *url = attachment(item, i, &type);
        if (!*url) continue;
        append(text, "\n[");
        append(text, type);
        append(text, "] ");
        append(text, url);
    }
}

void copy_attachment(App *app, const Json *item)
{
    const char *items[32];
    size_t count = 0;
    for (size_t i = 0; i < jcount(field(item, "attachments")) + 5 && i < 32; ++i) {
        const char *type;
        const char *url = attachment(item, i, &type);
        if (*url) items[count++] = url;
    }
    if (!count) { status(app, "No attachments"); return; }
    int selected = menu(app, "Copy attachment URL", items, count);
    if (selected >= 0) {
        const char *url = items[selected];
        char *clean = malloc(strlen(url) + 1);
        if (!clean) { status(app, "Out of memory"); return; }
        sanitize(clean, strlen(url) + 1, url, false);
        status(app, app->clipboard && !app->clipboard->set(clean, strlen(clean)) ?
               "Attachment URL copied" : "Clipboard unavailable");
        free(clean);
    }
}

static void create_content(App *app, enum View view, const char *root)
{
    bool entry = view == POSTS;
    char *title = entry ? edit(app, "Title (optional)", "", 100, false) : NULL;
    if (entry && !title) return;
    char *topics = edit(app, "Topics (comma separated)", "", 512, false);
    char *content = topics ? edit(app, entry ? "New entry" : "New journal note", "", CONTENT_MAX, true) : NULL;
    if (nonempty(content)) {
        Buffer body = {0};
        property(&body, "content", content);
        if (title && *title) property(&body, "title", title);
        if (*topics) topics_property(&body, "topics", topics);
        if (entry && !root) {
            bool public_post = confirm(app, "Public entry?", "Allow viewing without login?");
            bool nsfw = confirm(app, "NSFW?", "Mark this entry as sensitive content?");
            literal(&body, "isPublic", public_post ? "true" : "false");
            literal(&body, "isNSFW", nsfw ? "true" : "false");
        }
        if (active(app)) write_action(app, POST, root ? root : entry ? "/v1/posts" : "/v1/notes",
                                      &body, entry ? "Entry created" : "Note created");
        else dispose(&body);
    }
    free(content); free(topics); free(title);
}

void report(App *app, const char *path)
{
    char *reason = edit(app, "Report reason (optional)", "", 500, true);
    if (reason && confirm(app, "Submit report?", "Reports cannot be withdrawn.")) {
        Buffer body = {0};
        property(&body, "reason", reason);
        write_action(app, POST, path, &body, "Report submitted");
    }
    free(reason);
}

static void copy_link(App *app, const Json *item)
{
    const char *user = author(item), *slug = get(item, "slug");
    if (!*user || !*slug) { status(app, "No entry link available"); return; }
    struct {
        char url[768], slug[384];
    } *link = malloc(sizeof(*link));
    if (!link) { status(app, "Out of memory"); return; }
    if (encode(link->slug, sizeof(link->slug), slug) &&
        route(link->url, sizeof(link->url), "https://cyberspace.online/", user, "/") &&
        strlen(link->url) + strlen(link->slug) < sizeof(link->url)) {
        strcat(link->url, link->slug);
        status(app, app->clipboard && !app->clipboard->set(link->url, strlen(link->url)) ?
               "Link copied" : "Clipboard unavailable");
    }
    free(link);
}

static void content_reader(App *app, const Json *item, const char *post_id)
{
    bool reply = field(item, "replyId") != NULL && !field(item, "title");
    Buffer text = {0};
    field_line(&text, item, "authorUsername", "By @");
    char number[32], time[32];
    const char *created = identifier(item, "createdAt", number, sizeof(number));
    if (*created) {
        append(&text, format_timestamp(app, created, time, true));
        append(&text, "\n");
    }
    Buffer topics = joined(field(item, "topics"));
    if (topics.size) { append(&text, "Topics "); append(&text, topics.text); append(&text, "\n"); }
    dispose(&topics);
    if (truth(item, "isPublic")) append(&text, "[public] ");
    if (truth(item, "isNSFW")) append(&text, "[NSFW] ");
    append(&text, "\n");
    append(&text, truth(item, "deleted") ? "[deleted]" : get(item, "content"));
    describe_attachment(&text, item);
    append(&text, "\n");
    field_line(&text, item, "repliesCount", "Replies ");
    field_line(&text, item, "bookmarksCount", "Bookmarks ");
    int key = reader(app, either(label(item), reply ? "Reply" : "Entry"), text.text,
                     "r reply  b bookmark  w watch  l link  m more", "rbwlm");
    dispose(&text);
    if (key) post_action(app, key, item, post_id);
}

static void edit_post(App *app, const Json *item, const char *path, bool reply)
{
    static const char *const labels[] = {"Content", "Title", "Topics", "Public", "NSFW"};
    static const char *const keys[] = {"content", "title", "topics", "isPublic", "isNSFW"};
    int which = reply ? 0 : menu(app, "Edit entry", labels, 5);
    if (which < 0) return;
    Buffer body = {0}, topics = {0};
    if (which >= 3) literal(&body, keys[which], truth(item, keys[which]) ? "false" : "true");
    else {
        const char *initial = get(item, keys[which]);
        if (which == 2) { topics = joined(field(item, "topics")); initial = either(topics.text, ""); }
        char *value = edit(app, labels[which], initial, which == 0 ? CONTENT_MAX : which == 1 ? 100 : 512, which == 0);
        dispose(&topics);
        if (!value) return;
        if (which == 2) topics_property(&body, keys[which], value);
        else property(&body, keys[which], value);
        free(value);
    }
    write_action(app, PATCH, path, &body, reply ? "Reply updated" : "Entry updated");
}

static void post_action(App *app, int key, const Json *item, const char *root_id)
{
    char post_number[32], reply_number[32];
    const char *post_id = either(root_id, identifier(item, "postId", post_number, sizeof(post_number)));
    const char *reply_id = identifier(item, "replyId", reply_number, sizeof(reply_number));
    bool reply = *reply_id != 0;
    const char *id = reply ? reply_id : post_id;
    if (!*id) return;
    Buffer body = {0};
    if (key == 'r' && *post_id) {
        char *content = edit(app, "Reply", "", CONTENT_MAX, true);
        if (nonempty(content)) {
            property(&body, "postId", post_id);
            property(&body, "content", content);
            if (reply) property(&body, "parentReplyId", reply_id);
            write_action(app, POST, "/v1/replies", &body, "Reply posted");
        }
        free(content);
    } else if (key == 'b') {
        property(&body, reply ? "replyId" : "postId", id);
        property(&body, "type", reply ? "reply" : "post");
        write_action(app, POST, "/v1/bookmarks", &body, "Bookmarked");
    } else if (key == 'w') {
        char *path = item_path(app, "/v1/posts/", post_id, "/watch");
        if (!path) return;
        const Json *data;
        Json *doc = data_request(app, GET, path, NULL, &data);
        if (doc) {
            bool watched = truth(data, "watching");
            drop(doc);
            write_action(app, watched ? DELETE : POST, path, NULL,
                         watched ? "Watch removed" : "Watching thread");
        } else message(app, "Watch status", app->status);
        free(path);
    } else if (key == 'l') {
        if (!reply) copy_link(app, item);
        else {
            const Json *post;
            Json *doc = read_item(app, "/v1/posts/", post_id, &post);
            if (doc) copy_link(app, post);
            drop(doc);
        }
    } else if (key == 'm') {
        bool own = *app->me && !strcmp(author(item), app->me);
        const char *actions[] = {"Author profile", "Copy attachment", own ? "Edit" : "Report", "Delete"};
        int selected = menu(app, reply ? "Reply actions" : "Entry actions", actions, own ? 4 : 3);
        if (selected == 0 && *author(item)) profile(app, author(item));
        else if (selected == 1) copy_attachment(app, item);
        else if (selected >= 2) {
            char *path = item_path(app, reply ? "/v1/replies/" : "/v1/posts/", id, own ? "" : "/flag");
            if (!path) return;
            if (selected == 2) {
                if (own) edit_post(app, item, path, reply);
                else report(app, path);
            } else if (confirm(app, "Delete?", "This cannot be undone.")) {
                write_action(app, DELETE, path, NULL, "Deleted");
            }
            free(path);
        }
    }
}

static void thread(App *app, const char *id)
{
    char *path = item_path(app, "/v1/posts/", id, "");
    if (!path) return;
    const Json *post;
    Json *doc = data_request(app, GET, path, NULL, &post);
    if (doc) {
        if (route(path, ITEM_PATH_CAPACITY, "/v1/posts/", id, "/replies"))
            browse(app, &(List){THREAD, "Thread", path, id,
                "Enter read  r reply  b save  w watch  l link  m more", post, 5});
        drop(doc);
    } else if (active(app)) message(app, "Thread", app->status);
    free(path);
}

static void notes(App *app, const char *id, const char *revision)
{
    char *path = item_path(app, "/v1/notes/", id, "");
    if (!path) return;
    param(path, ITEM_PATH_CAPACITY, "revision", revision);
    const Json *note;
    Json *doc = data_request(app, GET, path, NULL, &note);
    if (!doc) { free(path); message(app, "Journal", app->status); return; }
    Buffer text = {0};
    field_line(&text, note, "revision", "Revision ");
    Buffer topics = joined(field(note, "topics"));
    if (topics.size) { append(&text, "Topics "); append(&text, topics.text); append(&text, "\n"); }
    append(&text, "\n");
    append(&text, get(note, "content"));
    int key = reader(app, "Journal note", text.text, revision ? "Esc back" :
                     "e edit  r revisions  d delete  Esc back", revision ? "" : "erd");
    dispose(&text);
    if (key == 'e') {
        char *content = edit(app, "Edit note", get(note, "content"), CONTENT_MAX, true);
        char *new_topics = content ? edit(app, "Topics", either(topics.text, ""), 512, false) : NULL;
        if (new_topics) {
            Buffer body = {0};
            property(&body, "content", content);
            topics_property(&body, "topics", new_topics);
            write_action(app, PATCH, path, &body, "Note updated");
        }
        free(content); free(new_topics);
    } else if (key == 'r' && route(path, ITEM_PATH_CAPACITY, "/v1/notes/", id, "/revisions")) {
        browse(app, &(List){REVISIONS, "Revisions", path, id, "Enter view  Esc back", NULL, 10});
    } else if (key == 'd' && confirm(app, "Delete note?", "This deletes every revision.")) {
        write_action(app, DELETE, path, NULL, "Note deleted");
    }
    dispose(&topics);
    drop(doc);
    free(path);
}

static bool coordinate(const char *text, double limit)
{
    if (!*text) return false;
    const char *p = text;
    if (*p == '-') ++p;
    if (*p < '0' || *p > '9') return false;
    if (*p == '0' && p[1] >= '0' && p[1] <= '9') return false;
    while (*p >= '0' && *p <= '9') ++p;
    if (*p == '.') {
        ++p;
        if (*p < '0' || *p > '9') return false;
        while (*p >= '0' && *p <= '9') ++p;
    }
    double value = atof(text);
    return !*p && value >= -limit && value <= limit;
}

static void edit_profile(App *app, const Json *item)
{
    static const char *const labels[] = {"Bio", "Pinned entry", "Display name", "Website URL",
        "Website name", "Website image URL", "Location name", "Coordinates"};
    static const char *const keys[] = {"bio", "pinnedPostId", "displayName", "websiteUrl",
        "websiteName", "websiteImageUrl", "locationName"};
    static const size_t limits[] = {640, 128, 64, 2048, 64, 2048, 64};
    int selected = menu(app, "Edit profile", labels, 8);
    if (selected < 0) return;
    Buffer body = {0};
    if (selected == 7) {
        char *lat = edit(app, "Latitude (blank clears)", "", 32, false);
        char *lon = lat ? edit(app, "Longitude (blank clears)", "", 32, false) : NULL;
        if (lon && !*lat && !*lon) {
            literal(&body, "locationLatitude", "null");
            literal(&body, "locationLongitude", "null");
        } else if (lon && coordinate(lat, 90) && coordinate(lon, 180)) {
            literal(&body, "locationLatitude", lat);
            literal(&body, "locationLongitude", lon);
        } else if (lon) status(app, "Invalid coordinates");
        free(lat); free(lon);
        if (!body.size) return;
    } else {
        char *value = edit(app, labels[selected], get(item, keys[selected]), limits[selected], selected == 0);
        if (!value) return;
        if (*value) property(&body, keys[selected], value);
        else literal(&body, keys[selected], "null");
        free(value);
    }
    write_action(app, PATCH, "/v1/users/me", &body, "Profile updated");
}

static void profile(App *app, const char *username)
{
    char *path = item_path(app, "/v1/users/", either(username, "me"), "");
    if (!path) return;
    while (active(app)) {
        const Json *item;
        Json *doc = data_request(app, GET, path, NULL, &item);
        if (!doc) { message(app, "Profile", app->status); break; }
        char number[32];
        const char *name = get(item, "username"), *id = identifier(item, "userId", number, sizeof(number));
        bool own = !username || (*id && !strcmp(id, app->me_id));
        Buffer text = {0};
        field_line(&text, item, "username", "@");
        field_line(&text, item, "displayName", "Name ");
        field_line(&text, item, "guildName", "Guild ");
        field_line(&text, item, "locationName", "Location ");
        field_line(&text, item, "websiteUrl", "Website ");
        field_line(&text, item, "bio", "\n");
        field_line(&text, item, "followerCount", "\nFollowers ");
        field_line(&text, item, "followingCount", "Following ");
        field_line(&text, item, "postCount", "Entries ");
        int key = reader(app, "Profile", text.text, own ? "p entries  r replies  g guilds  o follows  e edit" :
                         "p entries  r replies  g guilds  o follows  f follow  k poke", own ? "prgoe" : "prgofk");
        dispose(&text);
        if (key == 'p' || key == 'r' || key == 'g') {
            const char *suffix = key == 'p' ? "/posts" : key == 'r' ? "/replies" : "/guilds";
            char *child = item_path(app, "/v1/users/", name, suffix);
            if (child) {
                enum View view = key == 'p' ? POSTS : key == 'r' ? REPLIES : GUILDS;
                browse(app, &(List){view, name, child, NULL, "Enter open  Esc back", NULL, 5});
            }
            free(child);
        } else if (key == 'o') {
            const char *choices[] = {"Followers", "Following"};
            int selection = menu(app, "Social graph", choices, 2);
            if (selection >= 0) {
                char *child = malloc(ITEM_PATH_CAPACITY);
                if (child) {
                    snprintf(child, ITEM_PATH_CAPACITY, "/v1/follows?type=%s",
                             selection ? "following" : "followers");
                    if (!own) param(child, ITEM_PATH_CAPACITY, "userId", id);
                    browse(app, &(List){FOLLOWS, choices[selection], child, own ? "own" : NULL,
                        own ? "Enter profile  u unfollow  Esc back" : "Enter profile  Esc back", NULL, 10});
                    free(child);
                } else status(app, "Out of memory");
            }
        } else if (key == 'f' && *id && confirm(app, "Follow user?", name)) {
            Buffer body = {0};
            property(&body, "followedId", id);
            write_action(app, POST, "/v1/follows", &body, "Followed");
        } else if (key == 'k' && confirm(app, "Poke user?", name)) {
            item_action(app, POST, "/v1/users/", name, "/poke", "Poke sent");
        } else if (key == 'e') edit_profile(app, item);
        drop(doc);
        if (!key) break;
    }
    free(path);
}

static void guild(App *app, const char *slug)
{
    char *path = item_path(app, "/v1/guilds/", slug, "");
    if (!path) return;
    const Json *data;
    Json *doc = data_request(app, GET, path, NULL, &data);
    if (doc) {
        if (route(path, ITEM_PATH_CAPACITY, "/v1/guilds/", slug, "/posts"))
            browse(app, &(List){POSTS, either(label(data), slug), path, slug,
                "Enter open  n new  g guild actions  r reply  b save", data, 5});
        drop(doc);
    } else message(app, "Guild", app->status);
    free(path);
}

static void guild_actions(App *app, const List *list)
{
    const char *actions[] = {"Members", "Join", "Leave", "Promote", "Copy website"};
    int chosen = menu(app, list->title, actions, 5);
    if (chosen < 0) return;
    if (chosen == 0) {
        char *path = item_path(app, "/v1/guilds/", list->id, "/members");
        if (path) browse(app, &(List){USERS, "Members", path, NULL, "Enter profile  Esc back", NULL, 10});
        free(path);
    } else if (chosen == 4) copy_attachment(app, list->first);
    else if (chosen > 0 && chosen < 4 && confirm(app, actions[chosen], list->title)) {
        const char *suffixes[] = {"", "/join", "/leave", "/promote"};
        item_action(app, POST, "/v1/guilds/", list->id, suffixes[chosen], "Guild updated");
    }
}

static void open_item(App *app, const List *list, const Json *item)
{
    char first[32], second[32];
    const char *post = identifier(item, "postId", first, sizeof(first));
    const char *id = identifier(item, "id", second, sizeof(second));
    const char *slug = get(item, "slug");
    switch (list->view) {
    case THREAD: content_reader(app, item, list->id); break;
    case REPLIES: content_reader(app, item, NULL); break;
    case NOTICES:
        if (!truth(item, "read")) item_action(app, PATCH, "/v1/notifications/", id, "", "Marked read");
        thread(app, identifier(item, "targetId", first, sizeof(first)));
        break;
    case SEARCH:
        if (!strcmp(get(item, "type"), "user") || (*get(item, "username") && !*post))
            profile(app, get(item, "username"));
        else if (!strcmp(get(item, "type"), "reply") || field(item, "replyId"))
            content_reader(app, item, NULL);
        else thread(app, post);
        break;
    case POSTS:
        if (item == list->first) {
            Buffer text = {0};
            field_line(&text, item, "bio", "");
            field_line(&text, item, "memberCount", "Members ");
            field_line(&text, item, "apprenticeCount", "Apprentices ");
            field_line(&text, item, "role", "Your role ");
            describe_attachment(&text, item);
            reader(app, list->title, text.text, "Esc back", "");
            dispose(&text);
        } else thread(app, post);
        break;
    case BOOKMARKS:
        if (!strcmp(get(item, "type"), "reply")) {
            const Json *reply;
            Json *doc = read_item(app, "/v1/replies/", identifier(item, "replyId", second, sizeof(second)), &reply);
            if (doc) content_reader(app, reply, post);
            drop(doc);
        } else thread(app, post);
        break;
    case WATCHES: thread(app, post); break;
    case GUILDS: guild(app, slug); break;
    case TOPICS: {
        char *path = item_path(app, "/v1/topics/", either(slug, get(item, "name")), "/posts");
        if (path) browse(app, &(List){POSTS, label(item), path, NULL, "Enter thread  Esc back", NULL, 5});
        free(path);
        break;
    }
    case USERS: case FOLLOWS: profile(app, get(item, "username")); break;
    case NOTES: notes(app, either(id, identifier(item, "noteId", first, sizeof(first))), NULL); break;
    case REVISIONS:
        notes(app, list->id, either(identifier(item, "revision", first, sizeof(first)),
                                    identifier(item, "revisionNumber", second, sizeof(second))));
        break;
    case MAIL: {
        const Json *other = field(item, "otherUser");
        chat(app, false, identifier(item, "conversationId", first, sizeof(first)),
             either(get(other, "displayName"), either(get(other, "username"), "C-Mail")));
        break;
    }
    case ROOMS: chat(app, true, either(id, slug), either(label(item), "cIRC")); break;
    }
}
