#include "app.h"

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
static const char hex[] = "0123456789ABCDEF";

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

static int limit(int value, int lo, int hi)
{
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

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
    const TrackerLayout *l = &t->layout;
    int a = l->advance, rh = l->row;
    bool playing = t->audio && !t->preview;
    int pos = playing ? t->playhead.position : t->pos;
    int row = playing ? t->playhead.row : t->row;
    unsigned channel = t->order_focus ? t->order_field / 2 : t->field / 6;
    int left = 3*a+8;
    int shown = limit((l->width-left)/(8*a+8), 1, AHX_CHANNELS);
    int first_ch = first_visible(channel, shown, AHX_CHANNELS);
    int lane = (l->width-left)/shown;
    char line[24];

    int available = (end-top)/rh;
    bool single_pane = available < 5;
    int order_rows = 0;
    if (single_pane && t->order_focus) order_rows = available;
    if (!single_pane) order_rows = limit(available/(t->order_focus ? 3 : 4), 1, 5);
    if (order_rows > s->positions) order_rows = s->positions;
    int order_first = first_visible(pos, order_rows, s->positions);
    for (int i = 0; i < order_rows; ++i) {
        int p = order_first + i, y = top + i*rh;
        snprintf(line, sizeof(line), "%03d", p);
        field(t, 2, y, left-4, line, p == pos);
        for (int c = 0; c < shown; ++c) {
            int ch = c+first_ch, x = left+c*lane;
            AhxOrder order = s->order[p][ch];
            bool focus = !playing && t->order_focus && p == pos && (unsigned)ch == channel;
            int track_w = 3*a+4;
            snprintf(line, sizeof(line), "%03u", order.track);
            field(t, x, y, track_w, line, focus && t->order_field % 2 == 0);
            snprintf(line, sizeof(line), "%+03d", (int8_t)order.transpose);
            field(t, x+track_w, y, lane-track_w, line, focus && t->order_field % 2 != 0);
        }
    }

    if (single_pane && t->order_focus) return;
    int header = top + order_rows*rh;
    int grid = header;
    if (available - order_rows >= 3) {
        box(t, 2, header, l->width-4, 1, true);
        for (int c = 0; c < shown; ++c) {
            int ch = c+first_ch, x = left+c*lane;
            snprintf(line, sizeof(line), "%c %03u", 'A'+ch, s->order[pos][ch].track);
            field(t, x, header+1, lane-1, line, false);
            if (playing) {
                int bar = limit((int)t->playhead.levels[ch], 0, 64) * (lane-6) / 64;
                box(t, x+2, header+rh+1, bar, 2, true);
            }
        }
        grid = header+rh+4;
        box(t, 2, grid-1, l->width-4, 1, true);
    }
    int rows = (end-grid)/rh;
    int first = first_visible(row, rows, s->rows);
    int group_gap = limit((lane-8*a-4)/2, 2, a);
    int instrument_x = 2+3*a+group_gap, effect_x = instrument_x+2*a+group_gap;
    const int starts[] = {2, instrument_x, instrument_x+a, effect_x, effect_x+a, effect_x+2*a};

    for (int i = 0; i < rows && first+i < s->rows; ++i) {
        int r = first+i, y = grid+i*rh;
        snprintf(line, sizeof(line), "%02X", r);
        field(t, 3, y, left-5, line, r == row);
        if (r % 4 == 0) box(t, 0, y+1, 2, rh-2, true);
        for (int c = 0; c < shown; ++c) {
            unsigned ch = c+first_ch;
            AhxStep step = s->track[s->order[pos][ch].track][r];
            int x = left+c*lane;
            char note[4];
            char instrument[2] = {hex[step.instrument>>4], hex[step.instrument&15]};
            char effect[3] = {hex[step.effect&15], hex[step.parameter>>4], hex[step.parameter&15]};
            note_name(step.note, note);
            if (!step.instrument) memset(instrument, '.', sizeof(instrument));
            if (!step.effect && !step.parameter) memset(effect, '.', sizeof(effect));
            span(t, x+starts[0], y, note, 3, true);
            span(t, x+starts[1], y, instrument, 2, true);
            span(t, x+starts[3], y, effect, 3, true);

            if (r == row && ch == channel && !t->order_focus && !playing) {
                unsigned f = t->field % 6;
                const char *selected = note;
                if (f >= 3) selected = effect+f-3;
                else if (f) selected = instrument+f-1;
                cursor(t, x+starts[f], y, selected, f ? 1 : 3);
            }
        }
    }
    for (int c = 0; c < shown; ++c)
        box(t, left+c*lane-1, header+1, 1, end-header-1, true);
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
    const TrackerLayout *l = &t->layout;
    int w = l->width, a = l->advance, rh = l->row;
    if (!t->song->instruments) {
        field(t, 3, top, w-6, "Add instruments on the Song page", false);
        return;
    }
    AhxInstrument *ins = &t->song->instrument[t->instrument];
    char line[AHX_NAME+8], note[4];
    bool compact = (end-top)/rh < 5;
    if (!compact) {
        snprintf(line, sizeof(line), "I%02X %s", t->instrument, ins->name);
        field(t, 3, top, w-6, line, false);
        top += rh+2;
    }

    int parameters = 17*a+5;
    int split = w >= parameters+20*a+10 ? parameters : (t->macro_focus ? 0 : w);
    if (split) {
        int y = top;
        if (!compact) {
            field(t, 3, y, split-5, "Parameters", !t->macro_focus);
            y += rh;
        }
        int rows = (end-y)/rh;
        int start = first_visible(t->property, rows, COUNT(properties));
        for (int i = 0; i < rows && start+i < (int)COUNT(properties); ++i) {
            unsigned p = start+i;
            bool selected = !t->macro_focus && p == t->property;
            if (properties[p].mask)
                right_field(t, 3, y+i*rh, split-5, properties[p].name, get_property(ins, p), selected);
            else field(t, 3, y+i*rh, split-5, "Name >", selected);
        }
    }
    if (split == w) return;
    if (split) box(t, split, top, 1, end-top, true);
    int x = split+2, room = w-x-2, y = top;
    int columns = (room-4)/a;
    static const uint8_t starts[] = {4, 9, 11, 13, 14, 15, 17, 18, 19};
    unsigned col = starts[t->macro_field];
    int selection_width = t->macro_field ? 1 : 3;
    int offset = limit((int)col+selection_width-columns, 0, 20);
    if (!t->macro_focus) offset = 0;
    if (!compact) {
        field(t, x, y, room, "Performance", t->macro_focus);
        field(t, x, y+rh, room, "STP NOTE W F FX1 FX2"+offset, false);
        y += 2*rh;
    }
    int rows = (end-y)/rh;
    int start = first_visible(t->macro_row, rows, ins->settings[21]);
    for (int i = 0; i < rows && start+i < ins->settings[21]; ++i) {
        unsigned r = start+i;
        const uint8_t *m = ins->macro[r];
        note_name(m[1]&63, note);
        snprintf(line, sizeof(line), "%03u %s  %u %c %c%02X %c%02X", r, note,
            ((m[0]<<1)&6) | (m[1]>>7), (m[1]&64) ? '*' : '.',
            effect_digits[(m[0]>>2)&7], m[2], effect_digits[m[0]>>5], m[3]);
        field(t, x, y+i*rh, room, line+offset, false);
        if (t->macro_focus && r == t->macro_row)
            cursor(t, x+2+(col-offset)*a, y+i*rh, line+col, selection_width);
    }
    if (!ins->settings[21]) field(t, x, y, room, "Set Macro steps", false);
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

static unsigned draw_help(Tracker *t, int top, int end, bool draw)
{
    int w = t->layout.width, rh = t->layout.row;
    unsigned row = 0;
    for (unsigned i = 0; i < COUNT(help); ++i) {
        const char *part = help[i];
        do {
            size_t chars = fit(t, w-10, part);
            if (!chars && *part) chars = 1;
            if (part[chars]) {
                size_t word = chars;
                while (word && part[word] != ' ') --word;
                if (word) chars = word;
            }
            if (draw && row >= t->help_top && top+rh <= end) {
                span(t, 5, top, part, chars, true);
                top += rh;
            }
            ++row;
            part += chars;
            while (*part == ' ') ++part;
        } while (*part);
    }
    return row;
}

static void draw_list(Tracker *t, int top, int end)
{
    char line[AHX_NAME+8];
    int rh = t->layout.row, w = t->layout.width, rows = (end-top)/rh;
    if (t->page == SONG) {
        int start = first_visible(t->song_field, rows, COUNT(song_fields));
        for (int i = 0; i < rows && start+i < (int)COUNT(song_fields); ++i) {
            unsigned p = start+i;
            bool selected = p == t->song_field;
            if (p) right_field(t, 3, top+i*rh, w-6, song_fields[p], song_value(t, p), selected);
            else {
                snprintf(line, sizeof(line), "Title %s", t->song->name);
                field(t, 3, top+i*rh, w-6, line, selected);
            }
        }
    } else if (t->page == FILES) {
        int start = first_visible(t->file_field, rows, COUNT(files));
        for (int i = 0; i < rows && start+i < (int)COUNT(files); ++i)
            field(t, 3, top+i*rh, w-6, files[start+i], (unsigned)(start+i) == t->file_field);
        if (rows > 5) field(t, 3, top+5*rh, w-6, t->path[0] ? t->path : "Unsaved song", false);
    } else draw_help(t, top, end, true);
}

static void draw_dialog(Tracker *t)
{
    int w = t->layout.width, rh = t->layout.row, a = t->layout.advance;
    int box_height = 3*rh+12, top = (t->layout.height-box_height)/2;
    box(t, 3, top, w-6, box_height, true);
    box(t, 4, top+1, w-8, box_height-2, false);
    const char *label = t->discard ? "Discard edits?" :
        t->dialog == OPEN ? "Open AHX file" :
        t->dialog == SAVE_AS ? "Save AHX file as" :
        t->dialog == TITLE ? "Song title" :
        t->dialog == NAME ? "Instrument name" : "Replace file?";
    field(t, 7, top+4, w-14, label, true);
    size_t caret = 0;
    size_t skip = t->gfx_api->text_tail(t->gfx, t->input, t->input_cursor, w-22-a, &caret);
    text(t, 9, top+rh+5, w-9, t->input+skip, true);
    if (!t->discard && t->dialog != REPLACE)
        box(t, 9+caret, top+2*rh+3, a, 1, true);
    text(t, 9, top+2*rh+7, w-9, "Enter / Esc", true);
}

void draw_tracker(Tracker *t)
{
    const TrackerLayout *l = &t->layout;
    int w = l->width, h = l->height, rh = l->row, a = l->advance;
    char line[AHX_NAME+8];
    t->gfx_api->set_font(t->gfx, l->font);
    t->gfx_api->clear(t->gfx, SOLAR_OS_GFX_COLOR_WHITE);
    if (w < 96 || h < 64) {
        text(t, 4, 0, w-4, "Display too small for AHX", true);
        return;
    }
    bool playing = t->audio && !t->preview;
    box(t, 0, 0, w, rh, true);
    const char *right = playing ? "PLAY" : t->preview ? "AUDITION" : t->subscription ? "MIDI" : "STOP";
    int status_x = w-4-(int)strlen(right)*a;
    text(t, status_x, 0, w-3, right, false);
    bool short_screen = h < 8*rh;
    if (!short_screen || w >= 23*a) text(t, 4, 0, w, "AHX", false);
    if (short_screen) {
        const char *page = pages[t->page];
        if (t->page == INSTRUMENT) page = t->macro_focus ? "Macro" : "Instr";
        if (t->page == TRACKS && t->order_focus) page = "Order";
        snprintf(line, sizeof(line), "%s%s", page, t->changed ? "*" : "");
        if (w < 23*a) text(t, 4, 0, status_x-2, line, false);
        else text(t, 5*a, 0, status_x-4, line, false);
    } else {
        snprintf(line, sizeof(line), "%s%s", t->changed ? "* " : "", t->song->name[0] ? t->song->name : "Untitled");
        text(t, 5*a, 0, status_x-4, line, false);
    }

    int top = rh+2;
    if (!short_screen) {
        int tabs_width = 0;
        for (unsigned i = 0; i < PAGE_COUNT; ++i) tabs_width += strlen(pages[i])*a+10;
        if (w >= tabs_width+6) {
            int x = 3;
            for (unsigned i = 0; i < PAGE_COUNT; ++i) {
                int tab = strlen(pages[i])*a+10;
                field(t, x, top, tab, pages[i], t->page == (Page)i);
                x += tab;
            }
        } else {
            field(t, 3, top, strlen(pages[t->page])*a+9, pages[t->page], true);
        }
        top += rh+2;
        box(t, 0, top-2, w, 1, true);
    }
    int end = h-rh-1;
    if (t->dialog == NONE && !t->discard) {
        if (t->page == TRACKS) draw_tracks(t, top, end);
        else if (t->page == INSTRUMENT) draw_instrument(t, top, end);
        else draw_list(t, top, end);
    } else {
        draw_dialog(t);
    }

    box(t, 0, end, w, 1, true);
    const char *details = t->message;
    if (!*details) {
        if (playing) {
            if (short_screen) snprintf(line, sizeof(line), "Pos %03u/%02X", t->playhead.position, t->playhead.row);
            else snprintf(line, sizeof(line), "Pos %03u/%03u Row %02X",
                t->playhead.position, t->song->positions-1, t->playhead.row);
            details = line;
        } else if (t->page == TRACKS) {
            if (short_screen) {
                unsigned ch = t->order_focus ? t->order_field/2 : t->field/6;
                snprintf(line, sizeof(line), "%c%03u I%02X Oct%u", 'A'+ch,
                    t->song->order[t->pos][ch].track, t->instrument, t->octave);
            } else {
                const char *pane = t->order_focus ? "Rows" : "Order";
                snprintf(line, sizeof(line), "I%02X Oct %u  Enter %s  Space Play", t->instrument, t->octave, pane);
            }
            details = line;
        } else if (t->page == INSTRUMENT) {
            const AhxInstrument *ins = &t->song->instrument[t->instrument];
            if (t->macro_focus && ins->settings[21]) {
                const uint8_t *m = ins->macro[t->macro_row];
                unsigned wave = ((m[0]<<1)&6) | (m[1]>>7);
                if (wave < COUNT(waves)) details = waves[wave];
                else details = "Reserved waveform";
            } else details = "Enter Performance  [/] Instrument";
        } else details = "Tab Page  Space Play/Stop";
    }
    text(t, 4, end+1, w-4, details, true);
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
        if (key == SOLAR_OS_KEY_UP && t->help_top) --t->help_top;
        if (key == SOLAR_OS_KEY_DOWN) {
            unsigned rows = draw_help(t, 0, 0, false);
            if (t->help_top+1 < rows) ++t->help_top;
        }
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
