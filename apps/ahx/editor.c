#include "app.h"
#include "font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const pages[] = {"Tracks", "Instrument", "Song", "Files", "Help"};
static const char *const files[] = {"Open AHX", "Save", "Save as", "New song"};
static const char *const song_fields[] = {
    "Title", "Positions", "Track rows", "Restart position", "Tick multiplier",
    "Add instrument", "Extra subsongs", "Subsong to play", "Subsong start",
};
static const char *const waves[] = {"Hold", "Triangle", "Saw", "Square", "Noise"};
static const char effect_digits[] = "012345CF";

typedef struct {
    const char *name;
    uint8_t offset, mask, shift, maximum;
} Property;

static const Property properties[] = {
    {"Volume", 0, 0xff, 0, 64}, {"Wave length", 1, 7, 0, 5},
    {"Attack ticks", 2, 0xff, 0, 255}, {"Attack vol", 3, 0xff, 0, 64},
    {"Decay ticks", 4, 0xff, 0, 255}, {"Decay vol", 5, 0xff, 0, 64},
    {"Sustain ticks", 6, 0xff, 0, 255}, {"Release ticks", 7, 0xff, 0, 255},
    {"Release vol", 8, 0xff, 0, 64}, {"Vibrato delay", 13, 0xff, 0, 255},
    {"Vibrato depth", 14, 15, 0, 15}, {"Vibrato speed", 15, 0xff, 0, 255},
    {"Hard cut", 14, 0x70, 4, 7}, {"Release cut", 14, 0x80, 7, 1},
    {"Square low", 16, 0xff, 0, 63}, {"Square high", 17, 0xff, 0, 63},
    {"Square speed", 18, 0xff, 0, 255}, {"Filter low", 12, 0x7f, 0, 63},
    {"Filter high", 19, 0x3f, 0, 63}, {"Filter speed", 1, 0xf8, 3, 63},
    {"Macro speed", 20, 0xff, 0, 255}, {"Macro steps", 21, 0xff, 0, 255},
    {"Name", 0, 0, 0, 0},
};

static const char *const help[] = {
    "Navigation",
    "Tab / PgUp / PgDn   Change page",
    "Arrows              Move or adjust",
    "Enter               Switch pane / act",
    "Space               Play from cursor / stop",
    "F5                  Play selected subsong",
    "Esc                 Close app / cancel",
    "",
    "Tracks",
    "Enter toggles positions and rows.",
    "+ / - sets order track or transpose.",
    "Z S X D C V G B H N J M enters notes.",
    "+ / - changes octave in note column.",
    "[ / ] selects the instrument.",
    "Hex digits enter instrument and effect.",
    "Backspace clears the selected step.",
    "MIDI notes enter notes in the selected lane.",
    "",
    "Instrument",
    "Arrows adjust parameters or select macro fields.",
    "Enter switches parameters and performance.",
    "[ / ] selects the instrument.",
    "+ / - adjusts performance fields.",
    "Piano keys enter macro notes in its note column.",
    "MIDI auditions the selected instrument.",
    "",
    "Song and files",
    "Edit song settings with Left / Right.",
    "Use Files to open, save or start a song.",
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define ROW_HEIGHT 11

static int limit(int value, int lo, int hi)
{
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

static int width(const Tracker *t) { return t->width / t->scale; }
static int height(const Tracker *t) { return t->height / t->scale; }

#include "canvas.inc"

static int first_visible(int selected, int visible, int total)
{
    return limit(selected - visible / 2, 0, total > visible ? total - visible : 0);
}

static void note_name(unsigned note, char result[4])
{
    static const char *const names[] = {
        "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"
    };
    if (note == 0 || note > AHX_NOTES) {
        strcpy(result, note ? "???" : "---");
        return;
    }
    --note;
    const char *name = names[note % 12];
    result[0] = name[0];
    result[1] = name[1];
    result[2] = '1' + note / 12;
    result[3] = 0;
}

static void draw_tracks(Tracker *t, int top, int end)
{
    const AhxSong *s = t->song;
    bool playing = t->audio && !t->preview;
    int pos = playing ? t->playhead.position : t->pos;
    int row = playing ? t->playhead.row : t->row;
    unsigned channel = t->order_focus ? t->order_field / 2 : t->field / 6;
    int w = width(t);
    const int left = 26;
    int shown = limit((w - left) / 62, 1, AHX_CHANNELS);
    int first_ch = first_visible(channel, shown, AHX_CHANNELS);
    int lane = (w - left) / shown;
    char line[80], note[4];

    int order_rows = end - top >= 164 ? 5 : end - top >= 90 ? 3 : 1;
    if (order_rows > s->positions) order_rows = s->positions;
    int order_first = first_visible(pos, order_rows, s->positions);
    for (int i = 0; i < order_rows && order_first + i < s->positions; ++i) {
        int p = order_first + i, y = top + i * ROW_HEIGHT;
        snprintf(line, sizeof(line), "%03d", p);
        field(t, 2, y, left-3, line, p == pos);
        for (int c = 0; c < shown; ++c) {
            int ch = c + first_ch, x = left + c * lane;
            AhxOrder order = s->order[p][ch];
            bool focus = !playing && t->order_focus && p == pos && (unsigned)ch == channel;
            snprintf(line, sizeof(line), "%03u", order.track);
            field(t, x, y, 22, line, focus && t->order_field % 2 == 0);
            snprintf(line, sizeof(line), "%+03d", (int8_t)order.transpose);
            field(t, x+23, y, lane-24, line, focus && t->order_field % 2 != 0);
        }
    }

    int header = top + order_rows * ROW_HEIGHT + 3;
    box(t, 2, header, w-4, 1, true);
    for (int c = 0; c < shown; ++c) {
        int ch = c + first_ch, x = left + c * lane;
        snprintf(line, sizeof(line), "%c  %03u", 'A'+ch, s->order[pos][ch].track);
        field(t, x, header+3, lane-1, line, false);
        if (playing) {
            int bar = limit((int)t->playhead.levels[ch], 0, 64) * (lane-6) / 64;
            box(t, x+2, header+14, bar, 2, true);
        }
    }
    int grid = header + 19;
    box(t, 2, grid-1, w-4, 1, true);
    int rows = (end - grid) / ROW_HEIGHT;
    int first = first_visible(row, rows, s->rows);
    static const uint8_t starts[] = {0, 4, 5, 7, 8, 9};
    static const uint8_t spans[] = {3, 1, 1, 1, 1, 1};

    for (int i = 0; i < rows && first+i < s->rows; ++i) {
        int r = first + i, y = grid + i * ROW_HEIGHT;
        snprintf(line, sizeof(line), "%02X", r);
        field(t, 3, y, left-5, line, r == row);
        if (r % 4 == 0) box(t, 0, y+1, 2, ROW_HEIGHT-2, true);
        for (int c = 0; c < shown; ++c) {
            unsigned ch = c + first_ch;
            AhxStep step = s->track[s->order[pos][ch].track][r];
            int x = left + c * lane;
            note_name(step.note, note);
            snprintf(line, sizeof(line), "%s %02X %1X%02X",
                note, step.instrument, step.effect, step.parameter);
            if (!step.instrument) line[4] = line[5] = '.';
            if (!step.effect && !step.parameter) line[7] = line[8] = line[9] = '.';

            if (r == row && ch == channel && !t->order_focus && !playing) {
                unsigned field_no = t->field % 6;
                box(t, x + starts[field_no]*6 + 1, y, spans[field_no]*6+1, ROW_HEIGHT, true);
                for (unsigned j = 0; j < 10; ++j) {
                    char glyph[] = {line[j], 0};
                    bool selected = j >= starts[field_no] && j < starts[field_no] + spans[field_no];
                    text(t, x+2+j*6, y+2, x + lane, glyph, !selected);
                }
            } else {
                field(t, x, y, lane, line, false);
            }
        }
    }
    for (int c = 0; c < shown; ++c)
        box(t, left + c*lane - 2, header+1, 1, end-header-1, true);
}

static unsigned get_property(const AhxInstrument *ins, unsigned index)
{
    const Property *p = &properties[index];
    unsigned value = (ins->settings[p->offset] & p->mask) >> p->shift;
    if (p->mask == 0xf8) value |= (ins->settings[12] >> 2) & 32;
    return value;
}

static void draw_instrument(Tracker *t, int top, int end)
{
    if (!t->song->instruments) {
        field(t, 3, top, width(t)-6, "Add instruments on the Song page", false);
        return;
    }
    AhxInstrument *ins = &t->song->instrument[t->instrument];
    int w = width(t), split = w >= 280 ? 120 : (t->macro_focus ? 0 : w);
    char line[96], value[24], note[4];
    int rows = (end-top-ROW_HEIGHT-3) / ROW_HEIGHT;
    if (split) {
        field(t, 3, top, split-5, "Parameters", !t->macro_focus);
        int start = first_visible(t->property, rows, COUNT(properties));
        for (int i = 0; i < rows && start+i < (int)COUNT(properties); ++i) {
            unsigned p = start+i;
            snprintf(value, sizeof(value), "%3u", get_property(ins, p));
            snprintf(line, sizeof(line), "%-13s %s", properties[p].name, properties[p].mask ? value : " >");
            field(t, 3, top+ROW_HEIGHT+3+i*ROW_HEIGHT, split-5, line, !t->macro_focus && p == t->property);
        }
    }
    if (split == w) return;
    if (split) box(t, split, top, 1, end-top, true);
    int x = split + 3, room = w-x-3;
    field(t, x, top, room, "Performance", t->macro_focus);
    int start = first_visible(t->macro_row, rows-1, ins->settings[21]);
    field(t, x, top+ROW_HEIGHT, room, "STP NOTE W F FX1 FX2", false);
    static const uint8_t starts[] = {4, 9, 11, 13, 14, 15, 17, 18, 19};
    for (int i = 0; i < rows-1 && start+i < ins->settings[21]; ++i) {
        unsigned r = start + i;
        const uint8_t *m = ins->macro[r];
        int y = top+ROW_HEIGHT*2+3+i*ROW_HEIGHT;
        note_name(m[1]&63, note);
        snprintf(line, sizeof(line), "%03u %s  %u %c %c%02X %c%02X", r, note,
            ((m[0]<<1)&6) | (m[1]>>7), (m[1]&64) ? '*' : '.',
            effect_digits[(m[0]>>2)&7], m[2], effect_digits[m[0]>>5], m[3]);
        field(t, x, y, room, line, false);
        if (t->macro_focus && r == t->macro_row) {
            unsigned col = starts[t->macro_field], count = t->macro_field ? 1 : 3;
            int cursor_x = x+2+col*6;
            box(t, cursor_x-1, y, count*6+1, ROW_HEIGHT, true);
            memcpy(value, line+col, count);
            value[count] = 0;
            text(t, cursor_x, y+2, w-1, value, false);
        }
    }
    if (!ins->settings[21])
        field(t, x, top+ROW_HEIGHT*2+3, room, "Set Macro steps to add rows", false);
}

static unsigned song_value(const Tracker *t, unsigned field_no)
{
    const AhxSong *s = t->song;
    switch (field_no) {
    case 1: return s->positions;
    case 2: return s->rows;
    case 3: return s->restart;
    case 4: return ((s->flags >> 5) & 3) + 1;
    case 5: return s->instruments;
    case 6: return s->subsongs;
    case 7: return t->subsong;
    case 8: return t->subsong ? s->subsong[t->subsong-1] : 0;
    default: return 0;
    }
}

static void draw_list(Tracker *t, int top, int end)
{
    char line[AHX_NAME+32];
    int w = width(t), rows = (end-top) / ROW_HEIGHT;
    if (t->page == SONG) {
        int start = first_visible(t->song_field, rows, COUNT(song_fields));
        for (int i = 0; i < rows && start+i < (int)COUNT(song_fields); ++i) {
            unsigned p = start+i;
            if (p == 0) snprintf(line, sizeof(line), "Title  %.100s", t->song->name);
            else snprintf(line, sizeof(line), "%-18s  %3u", song_fields[p], song_value(t, p));
            field(t, 3, top+i*ROW_HEIGHT, w-6, line, p == t->song_field);
        }
    } else if (t->page == FILES) {
        for (unsigned i = 0; i < COUNT(files); ++i)
            field(t, 3, top+i*ROW_HEIGHT, w-6, files[i], i == t->file_field);
        if (rows > 5) field(t, 3, top+5*ROW_HEIGHT, w-6, t->path[0] ? t->path : "Unsaved song", false);
    } else {
        for (int i = 0; i < rows && t->help_top+i < COUNT(help); ++i)
            field(t, 3, top+i*ROW_HEIGHT, w-6, help[t->help_top+i], false);
    }
}

static void draw_dialog(Tracker *t)
{
    int w = width(t), top = (height(t)-63)/2;
    box(t, 3, top, w-6, 63, true);
    box(t, 4, top+1, w-8, 61, false);
    const char *label = t->discard ? "Discard unsaved edits?" :
        t->dialog == OPEN ? "Open AHX file" :
        t->dialog == SAVE_AS ? "Save AHX file as" :
        t->dialog == TITLE ? "Song title" :
        t->dialog == NAME ? "Instrument name" : "Replace existing file?";
    field(t, 7, top+4, w-14, label, true);
    unsigned capacity = limit((w-25)/6, 1, PATH_CAPACITY);
    unsigned skip = t->input_cursor >= capacity ? t->input_cursor-capacity+1 : 0;
    text(t, 10, top+25, w-10, t->input+skip, true);
    if (!t->discard && t->dialog != REPLACE)
        box(t, 10+(t->input_cursor-skip)*6, top+34, 5, 1, true);
    text(t, 10, top+47, w-10, "Enter confirm   Esc cancel", true);
}

void draw_tracker(Tracker *t)
{
    memset(t->frame, 0, t->stride * t->height);
    int w = width(t), h = height(t);
    char line[192];
    bool playing = t->audio && !t->preview;
    box(t, 0, 0, w, 14, true);
    text(t, 4, 3, w, "AHX", false);
    const char *right = playing ? "PLAY" : t->preview ? "AUDITION" : t->subscription ? "MIDI" : "STOP";
    text(t, w-4-(int)strlen(right)*6, 3, w, right, false);

    if (w >= 276) {
        int x = 3;
        for (unsigned i = 0; i < PAGE_COUNT; ++i) {
            int tab = strlen(pages[i])*6+12;
            field(t, x, 17, tab, pages[i], t->page == (Page)i);
            x += tab;
        }
    } else {
        field(t, 3, 17, 64, pages[t->page], true);
    }
    box(t, 0, 30, w, 1, true);
    snprintf(line, sizeof(line), "%s%s", t->song->name[0] ? t->song->name : "Untitled", t->changed ? " *" : "");
    unsigned reserve = t->page == TRACKS && w >= 240 ? 123 : 4;
    text(t, 4, 35, w-reserve, line, true);
    if (t->page == TRACKS && w >= 240) {
        snprintf(line, sizeof(line), "I%02X  Oct %u  %ux", t->instrument, t->octave,
            ((t->song->flags >> 5) & 3) + 1);
        text(t, w-116, 35, w-3, line, true);
    }
    if (t->page == INSTRUMENT) {
        snprintf(line, sizeof(line), "I%02X  %s", t->instrument,
            t->song->instruments ? t->song->instrument[t->instrument].name : "");
        text(t, 4, 47, w-4, line, true);
    }

    int end = h-26;
    if (t->dialog == NONE && !t->discard) {
        if (t->page == TRACKS) draw_tracks(t, 47, end);
        else if (t->page == INSTRUMENT) draw_instrument(t, 60, end);
        else draw_list(t, 47, end);
    } else {
        draw_dialog(t);
    }
    box(t, 0, end, w, 1, true);
    const char *details = t->message;
    if (!*details) {
        if (playing) {
            snprintf(line, sizeof(line), "Pos %03u/%03u  Row %02X",
                t->playhead.position, t->song->positions-1, t->playhead.row);
            details = line;
        } else if (t->page == TRACKS) {
            details = t->order_focus ? "+/- Track or transpose" : "Notes  Z S X D C V G B H N J M";
        } else if (t->page == INSTRUMENT) {
            const AhxInstrument *ins = &t->song->instrument[t->instrument];
            if (t->macro_focus && ins->settings[21]) {
                const uint8_t *m = ins->macro[t->macro_row];
                unsigned wave = ((m[0]<<1)&6) | (m[1]>>7);
                if (wave < COUNT(waves)) details = waves[wave];
                else details = "Reserved waveform";
            } else details = "MIDI or piano keys audition";
        }
    }
    text(t, 4, end+4, w-4, details, true);
    const char *hint = "Tab Page  Space Play/Stop";
    if (t->page == TRACKS)
        hint = t->order_focus ? "Enter Rows  Tab Page  Space Play" : "Enter Order  Tab Page  Space Play";
    if (t->page == INSTRUMENT)
        hint = t->macro_focus ? "Enter Parameters  [/] Instrument" : "Enter Performance  [/] Instrument";
    text(t, 4, end+15, w-4, hint, true);
}

void reset_editor(Tracker *t)
{
    t->pos = t->row = t->field = t->order_field = t->subsong = 0;
    t->property = t->macro_row = t->macro_field = t->song_field = 0;
    t->order_focus = t->macro_focus = t->changed = false;
    t->instrument = t->song->instruments ? 1 : 0;
    t->octave = 3;
    t->page = TRACKS;
    t->path[0] = 0;
    status(t, "");
}

static void edited(Tracker *t)
{
    t->changed = true;
    status(t, "");
}

static AhxStep *selected_step(Tracker *t)
{
    unsigned track = t->song->order[t->pos][t->field / 6].track;
    return &t->song->track[track][t->row];
}

void enter_note(Tracker *t, unsigned note)
{
    if (t->order_focus) t->field = (t->order_field / 2) * 6;
    t->order_focus = false;
    t->field -= t->field % 6;
    AhxStep *step = selected_step(t);
    step->note = note;
    step->instrument = t->instrument;
    t->row = (t->row + 1) % t->song->rows;
    edited(t);
}

static unsigned key_note(const Tracker *t, unsigned key)
{
    const char *layout = "zsxdcvgbhnjm";
    const char *semitone = key && key < 128 ? strchr(layout, key) : NULL;
    return semitone ? (t->octave-1)*12 + (semitone-layout) + 1 : 0;
}

static int hex_digit(unsigned key)
{
    if (key >= '0' && key <= '9') return key-'0';
    if (key >= 'a' && key <= 'f') return key-'a'+10;
    return -1;
}

static void track_key(Tracker *t, unsigned key, int delta)
{
    AhxSong *s = t->song;
    unsigned *column = t->order_focus ? &t->order_field : &t->field;
    unsigned *line = t->order_focus ? &t->pos : &t->row;
    unsigned max_row = (t->order_focus ? s->positions : s->rows) - 1;
    unsigned max_field = AHX_CHANNELS * (t->order_focus ? 2 : 6) - 1;
    if (key == SOLAR_OS_KEY_UP) *line = limit((int)*line-1, 0, max_row);
    else if (key == SOLAR_OS_KEY_DOWN) *line = limit(*line+1, 0, max_row);
    else if (key == SOLAR_OS_KEY_HOME) *line = 0;
    else if (key == SOLAR_OS_KEY_END) *line = max_row;
    else if (key == SOLAR_OS_KEY_LEFT) *column = limit((int)*column-1, 0, max_field);
    else if (key == SOLAR_OS_KEY_RIGHT) *column = limit(*column+1, 0, max_field);
    else if (key == SOLAR_OS_KEY_ENTER) {
        if (t->order_focus) t->field = t->order_field / 2 * 6;
        else t->order_field = t->field / 6 * 2;
        t->order_focus = !t->order_focus;
        status(t, "");
    } else if (t->order_focus && delta) {
        AhxOrder *order = &s->order[t->pos][t->order_field / 2];
        if (t->order_field & 1)
            order->transpose = (uint8_t)limit((int8_t)order->transpose+delta, -128, 127);
        else {
            order->track = limit(order->track+delta, 0, AHX_TRACKS-1);
            if (order->track > s->last_track) s->last_track = order->track;
        }
        edited(t);
    } else if (!t->order_focus) {
        AhxStep *step = selected_step(t);
        unsigned subfield = t->field % 6;
        int digit = hex_digit(key);
        if (key == SOLAR_OS_KEY_DELETE || key == 8 || key == 127) {
            *step = (AhxStep){0};
            edited(t);
        } else if (!subfield) {
            unsigned note = key_note(t, key);
            if (note) enter_note(t, note);
            else if (delta) t->octave = limit((int)t->octave+delta, 1, 5);
        } else if (digit >= 0) {
            switch (subfield) {
            case 1:
                if (digit > 3) return;
                step->instrument = (step->instrument & 15) | (digit << 4);
                break;
            case 2: step->instrument = (step->instrument & 48) | digit; break;
            case 3: step->effect = digit; break;
            case 4: step->parameter = (step->parameter & 15) | (digit << 4); break;
            case 5: step->parameter = (step->parameter & 240) | digit; break;
            }
            if (subfield == 1 || subfield == 4) ++t->field;
            else t->row = (t->row + 1) % s->rows;
            edited(t);
        }
    }
}

static void prompt(Tracker *t, Dialog dialog, const char *value)
{
    snprintf(t->input, sizeof(t->input), "%s", value);
    t->input_cursor = strlen(t->input);
    t->dialog = dialog;
    t->redraw = true;
}

static void replace_song(Tracker *t, Dialog dialog, bool confirmed)
{
    stop_audio(t);
    if (t->changed && !confirmed) {
        t->discard = dialog;
        t->input[0] = 0;
        return;
    }
    if (dialog == OPEN) {
        prompt(t, OPEN, t->path);
    } else if (dialog == QUIT) {
        t->quit = true;
    } else if (dialog == NEW) {
        AhxSong *song = ahx_new_song();
        if (!song) {
            status(t, "Out of memory");
            return;
        }
        free(t->song);
        t->song = song;
        reset_editor(t);
    }
}

static void dialog_key(Tracker *t, unsigned key)
{
    if (key == SOLAR_OS_KEY_ESCAPE || key == SOLAR_OS_KEY_APP_EXIT) {
        t->dialog = t->discard = NONE;
        return;
    }
    if (t->discard != NONE) {
        if (key == SOLAR_OS_KEY_ENTER) {
            Dialog action = t->discard;
            t->discard = NONE;
            replace_song(t, action, true);
        }
        return;
    }
    if (key == SOLAR_OS_KEY_ENTER) {
        Dialog action = t->dialog;
        t->dialog = NONE;
        if (action == OPEN && t->input[0]) open_song(t, t->input);
        if (action == REPLACE) save_song(t, t->input);
        if (action == SAVE_AS && t->input[0]) {
            char path[PATH_CAPACITY];
            uint32_t ignored;
            int code = t->os->resolve_path(t->input, path, sizeof(path));
            if (!code && !t->os->file_size(path, &ignored) && strcmp(path, t->path))
                t->dialog = REPLACE;
            else save_song(t, t->input);
        }
        if (action == TITLE || action == NAME) {
            char *name = action == TITLE ? t->song->name : t->song->instrument[t->instrument].name;
            snprintf(name, AHX_NAME, "%.127s", t->input);
            edited(t);
        }
        return;
    }
    if (t->dialog == REPLACE) return;
    size_t count = strlen(t->input);
    if (key == SOLAR_OS_KEY_LEFT) {
        if (t->input_cursor) --t->input_cursor;
    } else if (key == SOLAR_OS_KEY_RIGHT) {
        if (t->input_cursor < count) ++t->input_cursor;
    } else if (key == SOLAR_OS_KEY_HOME) t->input_cursor = 0;
    else if (key == SOLAR_OS_KEY_END) t->input_cursor = count;
    else if (key == 8 || key == 127) {
        if (t->input_cursor) {
            --t->input_cursor;
            memmove(t->input+t->input_cursor, t->input+t->input_cursor+1, count-t->input_cursor);
        }
    } else if (key == SOLAR_OS_KEY_DELETE) {
        if (t->input_cursor < count)
            memmove(t->input+t->input_cursor, t->input+t->input_cursor+1, count-t->input_cursor);
    } else if (key >= 32 && key <= 126 && count+1 < sizeof(t->input)) {
        memmove(t->input+t->input_cursor+1, t->input+t->input_cursor, count-t->input_cursor+1);
        t->input[t->input_cursor++] = key;
    }
}

static void macro_key(Tracker *t, AhxInstrument *ins, unsigned key, int delta)
{
    if (!ins->settings[21]) return;
    if (key == SOLAR_OS_KEY_UP) t->macro_row = limit((int)t->macro_row-1, 0, ins->settings[21]-1);
    else if (key == SOLAR_OS_KEY_DOWN) t->macro_row = limit(t->macro_row+1, 0, ins->settings[21]-1);
    else if (key == SOLAR_OS_KEY_LEFT) t->macro_field = limit((int)t->macro_field-1, 0, 8);
    else if (key == SOLAR_OS_KEY_RIGHT) t->macro_field = limit(t->macro_field+1, 0, 8);
    else {
        uint8_t *m = ins->macro[t->macro_row];
        unsigned f = t->macro_field;
        int digit = hex_digit(key);
        if (key == SOLAR_OS_KEY_DELETE || key == 8 || key == 127) memset(m, 0, 4);
        else if (!f) {
            unsigned note = key_note(t, key);
            if (delta) note = limit((m[1]&63)+delta, 0, AHX_NOTES);
            if (!note && !delta) return;
            m[1] = (m[1]&192) | note;
            if (!delta) t->macro_row = (t->macro_row + 1) % ins->settings[21];
        } else if (f == 1 && delta) {
            unsigned wave = limit((((m[0]<<1)&6) | (m[1]>>7)) + delta, 0, 4);
            m[0] = (m[0]&252) | (wave>>1);
            m[1] = (m[1]&127) | ((wave&1)<<7);
        } else if (f == 2 && delta) {
            m[1] ^= 64;
        } else if (f == 3 || f == 6) {
            unsigned shift = f == 3 ? 2 : 5;
            if (delta) digit = limit(((m[0] >> shift) & 7) + delta, 0, 7);
            else if (digit == 12) digit = 6;
            else if (digit == 15) digit = 7;
            else if (digit > 5) return;
            if (digit < 0) return;
            m[0] = (m[0]&~(7U<<shift)) | (digit<<shift);
        } else if (f >= 4 && f != 6 && digit >= 0) {
            unsigned shift = (f == 4 || f == 7) ? 4 : 0;
            unsigned offset = f <= 5 ? 2 : 3;
            m[offset] = (m[offset]&~(15U<<shift)) | (digit<<shift);
            if (shift) ++t->macro_field;
        } else {
            return;
        }
        edited(t);
    }
}

static void instrument_key(Tracker *t, unsigned key, int delta)
{
    if (!t->song->instruments) return;
    AhxInstrument *ins = &t->song->instrument[t->instrument];
    const Property *p = &properties[t->property];
    if (key == SOLAR_OS_KEY_ENTER) {
        if (!t->macro_focus && !p->mask) prompt(t, NAME, ins->name);
        else t->macro_focus = !t->macro_focus;
        return;
    }
    if (t->macro_focus) {
        macro_key(t, ins, key, delta);
        return;
    }
    if (key == SOLAR_OS_KEY_UP) t->property = limit((int)t->property-1, 0, COUNT(properties)-1);
    else if (key == SOLAR_OS_KEY_DOWN) t->property = limit(t->property+1, 0, COUNT(properties)-1);
    else {
        if (key == SOLAR_OS_KEY_LEFT) delta = -1;
        if (key == SOLAR_OS_KEY_RIGHT) delta = 1;
        if (delta && p->mask) {
            unsigned value = limit((int)get_property(ins, t->property)+delta, 0, p->maximum);
            ins->settings[p->offset] = (ins->settings[p->offset]&~p->mask) | ((value<<p->shift)&p->mask);
            if (p->mask == 0xf8) ins->settings[12] = (ins->settings[12]&127) | ((value&32)<<2);
            if (p->offset == 21) t->macro_row = limit(t->macro_row, 0, value ? value-1 : 0);
            edited(t);
        } else {
            unsigned note = key_note(t, key);
            if (note) audition(t, note, 100, 16);
        }
    }
}

static void song_key(Tracker *t, unsigned key, int delta)
{
    unsigned field_no = t->song_field;
    if (key == SOLAR_OS_KEY_UP) t->song_field = limit((int)field_no-1, 0, COUNT(song_fields)-1);
    if (key == SOLAR_OS_KEY_DOWN) t->song_field = limit(field_no+1, 0, COUNT(song_fields)-1);
    if (key == SOLAR_OS_KEY_ENTER && field_no == 0) prompt(t, TITLE, t->song->name);
    if (key == SOLAR_OS_KEY_LEFT) delta = -1;
    if (key == SOLAR_OS_KEY_RIGHT) delta = 1;
    if (!delta || !field_no) return;
    AhxSong *s = t->song;
    int value = (int)song_value(t, field_no)+delta;
    switch (field_no) {
    case 1:
        s->positions = limit(value, 1, AHX_POSITIONS);
        t->pos = limit(t->pos, 0, s->positions-1);
        s->restart = limit(s->restart, 0, s->positions-1);
        for (unsigned i = 0; i < s->subsongs; ++i)
            s->subsong[i] = limit(s->subsong[i], 0, s->positions-1);
        break;
    case 2:
        s->rows = limit(value, 1, AHX_ROWS);
        t->row = limit(t->row, 0, s->rows-1);
        break;
    case 3: s->restart = limit(value, 0, s->positions-1); break;
    case 4: s->flags = (s->flags&0x10) | ((limit(value, 1, 4)-1)<<5); break;
    case 5:
        if (delta < 0) {
            status(t, "Right adds an instrument");
            return;
        }
        if (s->instruments == AHX_INSTRUMENTS) return;
        ahx_default_instrument(&s->instrument[++s->instruments]);
        t->instrument = s->instruments;
        t->macro_row = 0;
        break;
    case 6:
        s->subsongs = limit(value, 0, AHX_SUBSONGS);
        t->subsong = limit(t->subsong, 0, s->subsongs);
        break;
    case 7:
        t->subsong = limit(value, 0, s->subsongs);
        return;
    case 8:
        if (!t->subsong) return;
        s->subsong[t->subsong-1] = limit(value, 0, s->positions-1);
        break;
    }
    edited(t);
}

static void file_key(Tracker *t, unsigned key)
{
    if (key == SOLAR_OS_KEY_UP) t->file_field = limit((int)t->file_field-1, 0, COUNT(files)-1);
    else if (key == SOLAR_OS_KEY_DOWN) t->file_field = limit(t->file_field+1, 0, COUNT(files)-1);
    else if (key == SOLAR_OS_KEY_ENTER) {
        if (t->file_field == 0) replace_song(t, OPEN, false);
        else if (t->file_field == 1 && t->path[0]) save_song(t, t->path);
        else if (t->file_field <= 2) prompt(t, SAVE_AS, t->path[0] ? t->path : "song.ahx");
        else replace_song(t, NEW, false);
    }
}

void handle_key(Tracker *t, unsigned key, bool repeat)
{
    t->redraw = true;
    if (repeat && (key == SOLAR_OS_KEY_ENTER || key == SOLAR_OS_KEY_ESCAPE ||
        key == SOLAR_OS_KEY_APP_EXIT || key == '\t' || key == ' ' || key == SOLAR_OS_KEY_F5)) return;
    if (t->dialog != NONE || t->discard != NONE) {
        dialog_key(t, key);
        return;
    }
    if (key >= 'A' && key <= 'Z') key += 'a'-'A';
    int delta = key == '+' || key == '=' ? 1 : key == '-' ? -1 : 0;
    if (key == SOLAR_OS_KEY_ESCAPE || key == SOLAR_OS_KEY_APP_EXIT) {
        replace_song(t, QUIT, false);
    } else if (key == ' ' || key == SOLAR_OS_KEY_F5) {
        if (t->audio && !t->preview && key == ' ') {
            stop_audio(t);
            status(t, "");
        } else play_song(t, key == ' ');
    } else if (key == '\t' || key == SOLAR_OS_KEY_PAGE_UP || key == SOLAR_OS_KEY_PAGE_DOWN || key == '?') {
        if (t->preview) stop_audio(t);
        t->page = key == '?' ? HELP : (t->page + (key == SOLAR_OS_KEY_PAGE_UP ? PAGE_COUNT-1 : 1)) % PAGE_COUNT;
        status(t, "");
    } else if (t->page == HELP) {
        if (key == SOLAR_OS_KEY_UP) t->help_top = limit((int)t->help_top-1, 0, COUNT(help)-1);
        if (key == SOLAR_OS_KEY_DOWN) t->help_top = limit(t->help_top+1, 0, COUNT(help)-1);
    } else if (!t->audio || t->preview) {
        if ((t->page == TRACKS || t->page == INSTRUMENT) && (key == '[' || key == ']')) {
            if (t->song->instruments)
                t->instrument = limit((int)t->instrument + (key == ']' ? 1 : -1), 1, t->song->instruments);
            t->macro_row = 0;
        } else if (t->page == TRACKS) track_key(t, key, delta);
        else if (t->page == INSTRUMENT) instrument_key(t, key, delta);
        else if (t->page == SONG) song_key(t, key, delta);
        else if (t->page == FILES) file_key(t, key);
    }
}
