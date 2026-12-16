#pragma once

#include "song.h"
#include "solar_os_native_app_abi.h"
#include "solar_os_native_midi_abi.h"
#include "solar_os_native_gfx_abi.h"

enum { PATH_CAPACITY = 160, MAX_AUDIO_RATE = 96000, AUDIO_BLOCK = 512 };
typedef enum { TRACKS, INSTRUMENT, SONG, FILES, HELP, PAGE_COUNT } Page;
typedef enum { NONE, OPEN, SAVE_AS, NEW, QUIT, TITLE, NAME, REPLACE } Dialog;

typedef struct {
    unsigned position, row, levels[AHX_CHANNELS];
} Playhead;

typedef struct {
    int width, height, advance, row, baseline;
    solar_os_gfx_font_t font;
} TrackerLayout;

typedef struct {
    const solar_os_native_foreground_api_v1_t *os;
    const solar_os_native_midi_api_v1_t *midi;
    solar_os_native_handle_t subscription;
    AhxSong *song;
    struct hvl_tune *player;
    const solar_os_native_gfx_api_v1_t *gfx_api;
    solar_os_gfx_t *gfx;
    TrackerLayout layout;
    int16_t pcm[AUDIO_BLOCK * 2];
    unsigned rate, channels, audio_fraction, samples_to_tick;
    Playhead live_playhead, playhead;
    unsigned midi_note, midi_channel, velocity;
    unsigned pos, row, field, order_field, instrument, property, macro_row, macro_field;
    unsigned octave, subsong, song_field, file_field;
    unsigned help_top;
    uint32_t last_midi_poll, last_draw, preview_start;
    Page page;
    Dialog dialog, discard;
    bool order_focus, macro_focus, changed, redraw, quit, audio, preview;
    bool audio_worker, playback_ended;
    char path[PATH_CAPACITY], input[PATH_CAPACITY], message[PATH_CAPACITY];
    unsigned input_cursor;
} Tracker;

bool update_layout(Tracker *tracker);
void draw_tracker(Tracker *tracker);
void handle_key(Tracker *tracker, unsigned key, bool repeat);
void enter_note(Tracker *tracker, unsigned note);
void reset_editor(Tracker *tracker);
void status(Tracker *tracker, const char *message);
bool open_song(Tracker *tracker, const char *path);
void save_song(Tracker *tracker, const char *path);
void stop_audio(Tracker *tracker);
void play_song(Tracker *tracker, bool from_cursor);
void audition(Tracker *tracker, unsigned note, unsigned velocity, unsigned channel);
