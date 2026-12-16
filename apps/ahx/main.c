#include "app.h"
#include "replay/hvl_replay.h"
#include "solar_os_native_abi.h"
#include "solar_os_native_application_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

SOLAR_OS_NATIVE_APP_MANIFEST = {
    .magic = SOLAR_OS_NATIVE_APP_MANIFEST_MAGIC,
    .lifecycle_abi = SOLAR_OS_NATIVE_APP_LIFECYCLE_ABI,
    .struct_size = sizeof(solar_os_native_app_manifest_v2_t),
    .app_class = SOLAR_OS_NATIVE_APP_CLASS_GUI,
    .flags = SOLAR_OS_NATIVE_APP_RESUMABLE,
    .worker_stack_bytes = 12288,
    .worker_priority = 4,
    .minimum_internal_bytes = 16384,
    .minimum_psram_bytes = 768 * 1024,
    .tick_interval_ms = 8,
    .id = "ahx",
    .summary = "AHX chip music tracker",
    .file_extensions = ".ahx",
};

void status(Tracker *t, const char *message)
{
    snprintf(t->message, sizeof(t->message), "%s", message);
    t->redraw = true;
}

static void error_status(Tracker *t, const char *operation, int code)
{
    snprintf(t->message, sizeof(t->message), "%s (%d)", operation, code);
    t->redraw = true;
}

bool open_song(Tracker *t, const char *path)
{
    char resolved[PATH_CAPACITY];
    uint32_t length = 0;
    int code = t->os->resolve_path(path, resolved, sizeof(resolved));
    if (!code) code = t->os->file_size(resolved, &length);
    if (code) {
        error_status(t, "Cannot open file", code);
        return false;
    }
    if (!length || length > AHX_FILE_LIMIT) {
        status(t, "Invalid AHX file size");
        return false;
    }

    AhxSong *song = malloc(sizeof(*song));
    uint8_t *data = malloc(length);
    const char *error = "Out of memory";
    if (song && data) {
        size_t used = 0;
        error = "Cannot read file";
        while (used < length && !t->os->stop_requested()) {
            size_t count = 0, bytes = length - used;
            if (bytes > 32768) bytes = 32768;
            if (t->os->read_file(resolved, used, data + used, bytes, &count) || !count) break;
            used += count;
        }
        if (used == length) error = ahx_read_song(song, data, length);
    }
    free(data);
    if (error) {
        status(t, error);
        free(song);
        return false;
    }

    stop_audio(t);
    free(t->song);
    t->song = song;
    reset_editor(t);
    strcpy(t->path, resolved);
    status(t, "Song opened");
    return true;
}

void save_song(Tracker *t, const char *path)
{
    char resolved[PATH_CAPACITY];
    int code = t->os->resolve_path(path, resolved, sizeof(resolved));
    if (code) {
        error_status(t, "Invalid save path", code);
        return;
    }
    size_t length;
    uint8_t *data = ahx_write_song(t->song, &length);
    if (!data) {
        status(t, "Song exceeds AHX size limit or memory");
        return;
    }
    code = t->os->replace_file(resolved, data, length);
    free(data);
    if (code) {
        error_status(t, "Cannot save file", code);
        return;
    }
    strcpy(t->path, resolved);
    t->changed = false;
    status(t, "Song saved");
}

#include "playback.inc"

static void close_midi(Tracker *t)
{
    if (t->subscription) t->midi->unsubscribe(t->subscription);
    t->subscription = 0;
}

static void read_midi(Tracker *t)
{
    if (!t->midi) return;
    uint32_t now = (uint32_t)t->os->time_us();
    if (now - t->last_midi_poll >= 1000000U) {
        t->last_midi_poll = now;
        solar_os_midi_status_t midi_status;
        bool running = !t->midi->status(&midi_status) && midi_status.running;
        if (running && !t->subscription) {
            t->midi->subscribe("ahx", &t->subscription);
            t->redraw = true;
        } else if (!running && t->subscription) {
            close_midi(t);
            if (t->preview && t->midi_channel < 16) {
                stop_audio(t);
                status(t, "");
            }
            t->redraw = true;
        }
    }
    if (!t->subscription) return;
    for (unsigned i = 0; i < 32; ++i) {
        solar_os_midi_message_t message;
        int code = t->midi->receive(t->subscription, &message);
        if (code == SOLAR_OS_NATIVE_ERROR_TIMEOUT) return;
        if (code) {
            close_midi(t);
            t->redraw = true;
            return;
        }
        unsigned kind = message.status & 0xf0, channel = message.status & 15;
        if (kind == 0xb0 && (message.data1 == 120 || message.data1 == 123) &&
            t->preview && channel == t->midi_channel) {
            stop_audio(t);
            status(t, "");
        }
        if (message.length != 3 || (kind != 0x80 && kind != 0x90) ||
            message.data1 < 24 || message.data1 >= 24 + AHX_NOTES) continue;
        unsigned note = message.data1 - 24 + 1;
        if (kind == 0x80 || !message.data2) {
            if (t->preview && t->midi_channel == channel && t->midi_note == note) {
                stop_audio(t);
                status(t, "");
            }
        } else if (t->dialog == NONE && (!t->audio || t->preview)) {
            if (t->page == INSTRUMENT) audition(t, note, message.data2, channel);
            if (t->page == TRACKS) enter_note(t, note);
        }
    }
}

static bool start_graphics(Tracker *t, const solar_os_native_application_api_v1_t *application)
{
    t->gfx = application->gfx();
    if (!t->gfx || application->set_graphics_active(true)) return false;
    t->layout.width = 0;
    update_layout(t);
    return true;
}

static int report_exit(const solar_os_native_host_api_v1_t *host, const char *reason, int code)
{
    char message[100];
    snprintf(message, sizeof(message), "AHX: %s (%d)", reason, code);
    host->write_utf8(message, strlen(message));
    return code;
}

int main(int argc, char **argv)
{
    const solar_os_native_host_api_v1_t *host = solar_os_native_host_v1();
    const solar_os_native_foreground_api_v1_t *os = host->get_service(
        SOLAR_OS_NATIVE_FOREGROUND_SERVICE, 1, offsetof(solar_os_native_foreground_api_v1_t, console_gfx_acquire));
    if (!os) return report_exit(host, "foreground API unavailable", 1);
    const char *path = NULL;
    if (argc == 2 && strcmp(argv[1], "--file")) path = argv[1];
    else if (argc == 3 && !strcmp(argv[1], "--file")) path = argv[2];
    else if (argc > 1) return report_exit(host, "use ahx [--file path.ahx]", 2);

    const solar_os_native_application_api_v1_t *application = host->get_service(
        SOLAR_OS_NATIVE_APPLICATION_SERVICE, 1, offsetof(solar_os_native_application_api_v1_t, set_streaming_graphics_active));
    const solar_os_native_gfx_api_v1_t *gfx = host->get_service(SOLAR_OS_NATIVE_GFX_SERVICE, 1,
        offsetof(solar_os_native_gfx_api_v1_t, present_regions));
    if (!application || !gfx) return report_exit(host, "graphics API unavailable", SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED);

    Tracker *t = calloc(1, sizeof(*t));
    if (!t) return report_exit(host, "cannot allocate editor", SOLAR_OS_NATIVE_ERROR_NO_MEMORY);
    t->os = os;
    t->gfx_api = gfx;
    t->last_midi_poll = (uint32_t)os->time_us() - 1000000U;
    t->midi = host->get_service(SOLAR_OS_NATIVE_MIDI_SERVICE, 1,
        offsetof(solar_os_native_midi_api_v1_t, cc_add));
    t->song = ahx_new_song();
    const char *failure = "cannot allocate editor";
    int code = SOLAR_OS_NATIVE_ERROR_NO_MEMORY;
    if (!t->song) goto done;
    failure = "cannot start display";
    if (!start_graphics(t, application)) {
        code = SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
        goto done;
    }
    code = os->enable_suspend();
    if (code) goto done;
    failure = "foreground session failed";
    reset_editor(t);
    if (path) open_song(t, path);
    if (!os->stop_requested()) hvl_InitReplayer();

    while (!t->quit && !os->stop_requested()) {
        if (os->suspend_requested()) {
            stop_audio(t);
            close_midi(t);
            code = os->suspend();
            if (code || os->stop_requested()) break;
            if (!start_graphics(t, application)) {
                code = SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
                break;
            }
            t->last_midi_poll = (uint32_t)os->time_us() - 1000000U;
            status(t, "");
        }
        for (unsigned i = 0; i < 24 && !t->quit; ++i) {
            solar_os_native_foreground_key_v1_t key;
            bool available = false;
            code = os->read_key(&key, &available);
            if (code || !available) break;
            if (!key.reset && key.action != SOLAR_OS_NATIVE_FOREGROUND_KEY_RELEASE)
                handle_key(t, key.key, key.action == SOLAR_OS_NATIVE_FOREGROUND_KEY_REPEAT);
        }
        if (code || t->quit) break;
        read_midi(t);
        uint32_t now = (uint32_t)os->time_us();
        uint32_t interval = t->audio ? 120000U : 40000U;
        if (!t->last_draw || now - t->last_draw >= interval) {
            if (update_layout(t)) t->redraw = true;
            if (t->redraw || (t->audio && !t->preview)) {
                report_playhead(t);
                draw_tracker(t);
                gfx->present(t->gfx);
                t->redraw = false;
            }
            t->last_draw = now;
        }
        if (t->audio && !t->audio_worker) write_pcm(t);
        else os->sleep_ms(8);
    }

done:
    close_midi(t);
    stop_audio(t);
    free(t->song);
    free(t);
    os->set_exit_code(code);
    if (code && !os->stop_requested()) return report_exit(host, failure, code);
    return code;
}
