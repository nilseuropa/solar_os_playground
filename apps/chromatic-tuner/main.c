#include "pitch.h"
#include "solar_os_native_abi.h"
#include "solar_os_native_app_abi.h"
#include "solar_os_native_application_abi.h"
#include "solar_os_native_audio_routes_abi.h"
#include "solar_os_native_dsp_abi.h"
#include "solar_os_native_gfx_abi.h"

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
    .tick_interval_ms = 8,
    .id = "chromatic-tuner",
    .summary = "Chromatic instrument tuner",
};

static const int gains[] = {1, 2, 4, 8, 12, 16};
static const char *const notes[] = {"C", "C#", "D", "D#", "E", "F",
                                    "F#", "G", "G#", "A", "A#", "B"};
/* A through G and sharp, with each row packed low bit first. */
static const uint8_t glyphs[][7] = {
    {14, 17, 17, 31, 17, 17, 17}, {15, 17, 17, 15, 17, 17, 15},
    {30,  1,  1,  1,  1,  1, 30}, {15, 17, 17, 17, 17, 17, 15},
    {31,  1,  1, 15,  1,  1, 31}, {31,  1,  1, 15,  1,  1,  1},
    {30,  1,  1, 29, 17, 17, 30}, {10, 10, 31, 10, 31, 10, 10},
};

typedef struct {
    const solar_os_native_gfx_api_v1_t *gfx;
    solar_os_gfx_t *surface;
    int width, height;
} Display;

typedef struct {
    solar_os_native_handle_t handle;
    solar_os_native_stream_format_v1_t format;
    size_t frames;
    int16_t pcm[TUNER_CAPTURE_FRAMES * SOLAR_OS_AUDIO_CAPTURE_MAX_CHANNELS];
} Capture;

static int clamp(int value, int low, int high)
{
    return value < low ? low : (value > high ? high : value);
}

static void centered(const Display *d, int y, const char *text)
{
    int x = (d->width - (int)d->gfx->text_width(d->surface, text)) / 2;
    d->gfx->text(d->surface, x > 0 ? x : 0, y, text);
}

static void block_glyph(const Display *d, int x, int y, const uint8_t *rows, int scale)
{
    for (int row = 0; row < 7; ++row) {
        for (int column = 0; column < 5; ++column) {
            if (rows[row] & (1U << column)) {
                d->gfx->fill_rect(d->surface, x + column * scale,
                                  y + row * scale, scale, scale);
            }
        }
    }
}

static void draw_note(const Display *d, int y, int scale, const char *note, int octave)
{
    if (!note) {
        int x = (d->width - 11 * scale) / 2;
        d->gfx->fill_rect(d->surface, x, y + 3 * scale, 5 * scale, scale);
        d->gfx->fill_rect(d->surface, x + 6 * scale, y + 3 * scale, 5 * scale, scale);
        return;
    }
    int cells = note[1] ? 11 : 5;
    char text[12];
    snprintf(text, sizeof(text), "%d", octave);
    d->gfx->set_font(d->surface, SOLAR_OS_GFX_FONT_MONO_14);
    int octave_width = (int)d->gfx->text_width(d->surface, text);
    int x = (d->width - cells * scale - octave_width - 4) / 2;
    block_glyph(d, x, y, glyphs[note[0] - 'A'], scale);
    if (note[1]) block_glyph(d, x + 6 * scale, y, glyphs[7], scale);
    d->gfx->text(d->surface, x + cells * scale + 4, y + 7 * scale, text);
}

static void draw_meter(const Display *d, int y, int tick, float cents, bool labels)
{
    const solar_os_native_gfx_api_v1_t *gfx = d->gfx;
    solar_os_gfx_t *surface = d->surface;
    int left = clamp(d->width / 12, 6, 40);
    int right = d->width - left - 1;
    int span = right - left;
    int center = left + span / 2;
    int band = span / 20;

    gfx->set_color(surface, SOLAR_OS_GFX_COLOR_LIGHT);
    gfx->fill_rect(surface, center - band, y - tick, 2 * band + 1, 2 * tick + 1);
    gfx->set_color(surface, SOLAR_OS_GFX_COLOR_BLACK);
    gfx->line(surface, left, y, right, y);
    for (int i = 0; i <= 4; ++i) {
        int x = left + span * i / 4;
        int mark = i == 2 ? tick : tick / 2;
        gfx->line(surface, x, y - mark, x, y + mark);
    }
    int needle = clamp(left + (int)((cents + 50.0f) * span / 100.0f), left, right);
    gfx->fill_rect(surface, needle - 1, y - tick - 2, 3, 2 * tick + 5);
    if (labels) {
        gfx->set_font(surface, SOLAR_OS_GFX_FONT_SMALL);
        gfx->text(surface, left - 4, y + tick + 11, "-50");
        centered(d, y + tick + 11, "0");
        gfx->text(surface, right - 14, y + tick + 11, "+50");
    }
}

static void draw_signal(const Display *d, int y, int height, unsigned rms)
{
    int x = clamp(d->width / 12, 6, 40);
    int width = d->width - 2 * x;
    int fill = (width - 2) * clamp((int)rms, 0, 5000) / 5000;
    d->gfx->rect(d->surface, x, y, width, height);
    if (fill) d->gfx->fill_rect(d->surface, x + 1, y + 1, fill, height - 2);
}

static void draw_reading(Display *d, const TunerReading *reading, int gain, const char *error)
{
    const solar_os_native_gfx_api_v1_t *gfx = d->gfx;
    solar_os_gfx_t *surface = d->surface;
    d->width = (int)gfx->width(surface);
    d->height = (int)gfx->height(surface);
    int height = d->height;
    bool locked = reading->frequency > 0.0f;
    const char *note = locked ? notes[(reading->midi % 12 + 12) % 12] : NULL;
    int octave = (reading->midi - (reading->midi % 12 + 12) % 12) / 12 - 1;
    const char *status = error ? error : "LISTENING";
    if (!error && reading->peak &&
        (reading->rms < TUNER_MIN_RMS || reading->peak < TUNER_MIN_PEAK)) {
        status = "SIGNAL LOW";
    }
    char text[80];
    gfx->clear(surface, SOLAR_OS_GFX_COLOR_WHITE);
    gfx->set_color(surface, SOLAR_OS_GFX_COLOR_BLACK);

    if (d->width >= 176 && height >= 144) {
        int frequency_y = height * 45 / 100;
        gfx->set_font(surface, SOLAR_OS_GFX_FONT_BOLD_14);
        centered(d, 18, "CHROMATIC TUNER");
        draw_note(d, 24, clamp((frequency_y - 40) / 7, 3, 12), note, octave);
        gfx->set_font(surface, SOLAR_OS_GFX_FONT_MONO_14);
        if (locked) {
            snprintf(text, sizeof(text), "%.1f Hz   %u%%", (double)reading->frequency,
                     (unsigned)(reading->confidence * 100.0f + 0.5f));
        } else {
            strcpy(text, "--.- Hz");
        }
        centered(d, frequency_y, text);
        draw_meter(d, height * 60 / 100, clamp(height / 20, 7, 18), reading->cents, true);

        gfx->set_font(surface, SOLAR_OS_GFX_FONT_BOLD_12);
        if (locked) {
            float cents = reading->cents;
            const char *direction = cents < -5.0f ? "TUNE UP" :
                                    (cents > 5.0f ? "TUNE DOWN" : "IN TUNE");
            snprintf(text, sizeof(text), "%+.1f cents  %s", (double)cents, direction);
            status = text;
        }
        centered(d, height - 27, status);
        draw_signal(d, height - 22, 8, reading->rms);
        snprintf(text, sizeof(text), "< Gain %dx >   Q / ESC exits", gain);
        gfx->set_font(surface, SOLAR_OS_GFX_FONT_SMALL);
        centered(d, height - 3, text);
    } else {
        gfx->set_font(surface, SOLAR_OS_GFX_FONT_SMALL);
        if (locked) {
            snprintf(text, sizeof(text), "%s%d  %.1f Hz", note, octave, (double)reading->frequency);
        } else {
            snprintf(text, sizeof(text), "%s", error ? error : "--  --.- Hz");
        }
        centered(d, 9, text);
        draw_meter(d, height / 2 - 2, clamp(height / 12, 2, 10), reading->cents, false);
        if (height >= 32) draw_signal(d, height - 12, 4, reading->rms);
        if (locked) {
            snprintf(text, sizeof(text), "%+.1fc  %dx", (double)reading->cents, gain);
        } else {
            snprintf(text, sizeof(text), "%s  %dx", !error && d->width >= 96 ? status : "Gain", gain);
        }
        centered(d, height - 2, text);
    }
    gfx->present(surface);
}

static int open_capture(const solar_os_native_audio_routes_api_v1_t *routes,
                        const solar_os_native_stream_api_v1_t *stream, Capture *capture)
{
    const solar_os_native_stream_options_v1_t options = {
        .direction = SOLAR_OS_NATIVE_STREAM_SOURCE,
        .format = {.audio_format = SOLAR_OS_NATIVE_STREAM_AUDIO_S16_LE, .bits_per_sample = 16},
    };
    int code = routes->open_default("chromatic-tuner", &options, &capture->handle);
    if (code) return code;

    solar_os_native_stream_info_v1_t info;
    code = stream->handle_info(capture->handle, &info);
    if (code) return code;
    capture->format = info.media;
    if (info.media.audio_format != SOLAR_OS_NATIVE_STREAM_AUDIO_S16_LE ||
        info.media.bits_per_sample != 16 || !info.media.sample_rate ||
        !info.media.channels || info.media.channels > SOLAR_OS_AUDIO_CAPTURE_MAX_CHANNELS) {
        return SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
    }
    return 0;
}

static int read_capture(const solar_os_native_stream_api_v1_t *stream, Capture *capture)
{
    size_t frames = TUNER_CAPTURE_FRAMES - capture->frames;
    size_t block = capture->format.frames_per_block;
    if (!block) block = 512;
    if (frames > block) frames = block;
    size_t channels = capture->format.channels;
    size_t frame_bytes = channels * sizeof(capture->pcm[0]);
    size_t bytes = 0;
    int code = stream->read(capture->handle, capture->pcm + capture->frames * channels,
                            frames * frame_bytes, 150, &bytes);
    if (code) return code;
    if (!bytes || bytes > frames * frame_bytes || bytes % frame_bytes) {
        return SOLAR_OS_NATIVE_ERROR_INVALID_SIZE;
    }
    capture->frames += bytes / frame_bytes;
    return 0;
}

static int close_capture(const solar_os_native_stream_api_v1_t *stream, Capture *capture)
{
    capture->frames = 0;
    if (!capture->handle) return 0;
    int code = stream->close(capture->handle);
    if (!code) capture->handle = 0;
    return code;
}

static const char *audio_error(int code)
{
    switch (code) {
    case SOLAR_OS_NATIVE_ERROR_NOT_FOUND: return "No audio input";
    case SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED: return "Unsupported audio input";
    case SOLAR_OS_NATIVE_ERROR_BUSY:
    case SOLAR_OS_NATIVE_ERROR_INVALID_STATE: return "Audio input busy";
    case SOLAR_OS_NATIVE_ERROR_TIMEOUT: return "Audio input timed out";
    default: return "Audio input error";
    }
}

static int read_controls(const solar_os_native_foreground_api_v1_t *os, int *gain, bool *quit)
{
    for (int i = 0; i < 24; ++i) {
        solar_os_native_foreground_key_v1_t key;
        bool available;
        int code = os->read_key(&key, &available);
        if (code || !available) return code;
        if (key.reset || key.action == SOLAR_OS_NATIVE_FOREGROUND_KEY_RELEASE) continue;
        switch (key.key) {
        case SOLAR_OS_KEY_ESCAPE:
        case SOLAR_OS_KEY_APP_EXIT:
        case 'q':
        case 'Q': *quit = true; return 0;
        case SOLAR_OS_KEY_LEFT:
        case SOLAR_OS_KEY_DOWN:
        case '-': *gain = clamp(*gain - 1, 0, (int)(sizeof(gains) / sizeof(gains[0])) - 1); break;
        case SOLAR_OS_KEY_RIGHT:
        case SOLAR_OS_KEY_UP:
        case '+':
        case '=': *gain = clamp(*gain + 1, 0, (int)(sizeof(gains) / sizeof(gains[0])) - 1); break;
        }
    }
    return 0;
}

static int start_graphics(const solar_os_native_application_api_v1_t *app, Display *display)
{
    display->surface = app->gfx();
    if (!display->surface) return SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED;
    return app->set_graphics_active(true);
}

static int report_error(const solar_os_native_host_api_v1_t *host, const char *message, int code)
{
    char text[100];
    snprintf(text, sizeof(text), "Chromatic Tuner: %s (%d)\n", message, code);
    host->write_utf8(text, strlen(text));
    return code;
}

int main(void)
{
    const solar_os_native_host_api_v1_t *host = solar_os_native_host_v1();
    const solar_os_native_foreground_api_v1_t *os = host->get_service(
        SOLAR_OS_NATIVE_FOREGROUND_SERVICE, SOLAR_OS_NATIVE_FOREGROUND_ABI,
        offsetof(solar_os_native_foreground_api_v1_t, video_open_index2));
    const solar_os_native_application_api_v1_t *app = host->get_service(
        SOLAR_OS_NATIVE_APPLICATION_SERVICE, SOLAR_OS_NATIVE_APPLICATION_ABI,
        offsetof(solar_os_native_application_api_v1_t, set_streaming_graphics_active));
    Display display = {.gfx = host->get_service(
        SOLAR_OS_NATIVE_GFX_SERVICE, SOLAR_OS_NATIVE_GFX_ABI,
        offsetof(solar_os_native_gfx_api_v1_t, text_advance))};
    if (!os || !app || !display.gfx) {
        return report_error(host, "graphics API unavailable", SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED);
    }
    const solar_os_native_audio_routes_api_v1_t *routes = host->get_service(
        SOLAR_OS_NATIVE_AUDIO_ROUTES_SERVICE, SOLAR_OS_NATIVE_AUDIO_ROUTES_ABI,
        offsetof(solar_os_native_audio_routes_api_v1_t, capture_frames));
    const solar_os_native_stream_api_v1_t *stream = host->get_service(
        SOLAR_OS_NATIVE_STREAM_SERVICE, SOLAR_OS_NATIVE_STREAM_ABI,
        offsetof(solar_os_native_stream_api_v1_t, type_name));
    const solar_os_native_dsp_api_v1_t *dsp = host->get_service(
        SOLAR_OS_NATIVE_DSP_SERVICE, SOLAR_OS_NATIVE_DSP_ABI,
        offsetof(solar_os_native_dsp_api_v1_t, gain_q15));
    if (!routes || !stream || !dsp) {
        return report_error(host, "audio capture or DSP service unavailable", SOLAR_OS_NATIVE_ERROR_NOT_SUPPORTED);
    }

    Capture *capture = calloc(1, sizeof(*capture));
    if (!capture) return report_error(host, "cannot allocate capture buffer", SOLAR_OS_NATIVE_ERROR_NO_MEMORY);
    int gain = 3;
    TunerReading reading = {0};
    TunerTracker tracker = {0};
    uint64_t retry_at = 0;
    const char *error = NULL;
    const char *failure = "cannot start display session";
    int code = start_graphics(app, &display);
    if (!code) code = os->enable_suspend();
    bool quit = false;
    bool redraw = true;

    while (!code && !quit && !os->stop_requested()) {
        if (os->suspend_requested()) {
            failure = "cannot suspend tuner";
            code = close_capture(stream, capture);
            if (code) break;
            display.surface = NULL;
            code = os->suspend();
            if (code || os->stop_requested()) break;
            code = start_graphics(app, &display);
            if (code) break;
            reading = (TunerReading){0};
            tracker.count = 0;
            retry_at = 0;
            error = NULL;
            redraw = true;
        }

        failure = "cannot read controls";
        int previous_gain = gain;
        code = read_controls(os, &gain, &quit);
        if (code || quit) break;
        if (gain != previous_gain) {
            tracker.count = 0;
            redraw = true;
        }
        if (redraw) {
            draw_reading(&display, &reading, gains[gain], error);
            redraw = false;
        }
        if (os->time_us() < retry_at) {
            os->sleep_ms(20);
            continue;
        }

        int result = capture->handle ? 0 : open_capture(routes, stream, capture);
        if (!result) result = read_capture(stream, capture);
        if (result) {
            failure = "cannot close audio input";
            code = close_capture(stream, capture);
            reading = (TunerReading){0};
            tracker.count = 0;
            const char *status = audio_error(result);
            redraw = error != status;
            error = status;
            retry_at = os->time_us() + 500000U;
            continue;
        }
        if (capture->frames == TUNER_CAPTURE_FRAMES) {
            failure = "pitch analysis failed";
            code = tuner_analyze(capture->pcm, capture->frames, capture->format.channels,
                                 capture->format.sample_rate, gains[gain], dsp->dot_s16, &reading);
            capture->frames = 0;
            tuner_track(&tracker, &reading);
            error = NULL;
            redraw = true;
        }
    }

    int closed = close_capture(stream, capture);
    if (!code && closed) {
        failure = "cannot close audio input";
        code = closed;
    }
    free(capture);
    if (display.surface) app->set_graphics_active(false);
    os->set_exit_code(code);
    if (code && !os->stop_requested()) return report_error(host, failure, code);
    return code;
}
