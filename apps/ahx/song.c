#include "song.h"

#include <stdlib.h>
#include <string.h>

static unsigned be16(const uint8_t *bytes)
{
    return (unsigned)bytes[0] * 256 + bytes[1];
}

static void put16(uint8_t *bytes, unsigned value)
{
    bytes[0] = value >> 8;
    bytes[1] = value;
}

void ahx_default_instrument(AhxInstrument *instrument)
{
    memset(instrument, 0, sizeof(*instrument));
    const uint8_t settings[22] = {
        48, 5, 1, 64, 10, 48, 4, 12, 0, 0, 0, 0, 32, 0, 0, 0,
        16, 48, 2, 32, 1, 1
    };
    memcpy(instrument->settings, settings, sizeof(settings));
    instrument->macro[0][1] = 0x80 | 1; // Triangle at the pattern note.
    strcpy(instrument->name, "Triangle");
}

AhxSong *ahx_new_song(void)
{
    AhxSong *song = calloc(1, sizeof(*song));
    if (!song) return NULL;
    strcpy(song->name, "Untitled");
    song->revision = 1;
    song->positions = 1;
    song->rows = 32;
    song->last_track = AHX_CHANNELS;
    song->instruments = 1;
    for (unsigned ch = 0; ch < AHX_CHANNELS; ++ch) song->order[0][ch].track = ch + 1;
    ahx_default_instrument(&song->instrument[1]);
    return song;
}

static bool read_name(char *name, const uint8_t **cursor, const uint8_t *end)
{
    // Some writers omit trailing empty instrument names.
    if (*cursor == end) {
        *name = 0;
        return true;
    }
    const uint8_t *zero = memchr(*cursor, 0, end - *cursor);
    if (!zero || zero - *cursor >= AHX_NAME) return false;
    memcpy(name, *cursor, zero - *cursor + 1);
    *cursor = zero + 1;
    return true;
}

const char *ahx_read_song(AhxSong *song, const uint8_t *data, size_t length)
{
    if (length < 15 || length > AHX_FILE_LIMIT || memcmp(data, "THX", 3) || data[3] > 1)
        return "Expected an AHX0 or AHX1 module";

    unsigned names = be16(data + 4);
    unsigned positions = ((data[6] & 15) << 8) | data[7];
    unsigned rows = data[10], tracks = data[11], instruments = data[12], subsongs = data[13];
    unsigned first_track = (data[6] & 0x80) ? 1 : 0;
    size_t instruments_at = 14 + subsongs * 2 + positions * 8 + (tracks + 1 - first_track) * rows * 3;
    if (!positions || positions > AHX_POSITIONS || !rows || rows > AHX_ROWS ||
        instruments > AHX_INSTRUMENTS || names >= length || names < instruments_at)
        return "Invalid AHX dimensions or offsets";

    memset(song, 0, sizeof(*song));
    song->revision = data[3];
    song->flags = data[6] & 0x70;
    song->positions = positions;
    song->restart = be16(data + 8);
    if (song->restart >= positions) song->restart = positions - 1;
    song->rows = rows;
    song->last_track = tracks;
    song->instruments = instruments;
    song->subsongs = subsongs;

    const uint8_t *cursor = data + 14;
    for (unsigned i = 0; i < subsongs; ++i, cursor += 2) {
        unsigned pos = be16(cursor);
        song->subsong[i] = pos < positions ? pos : 0;
    }
    for (unsigned pos = 0; pos < positions; ++pos) {
        for (unsigned ch = 0; ch < AHX_CHANNELS; ++ch, cursor += 2) {
            if (cursor[0] > tracks) return "Order references an absent track";
            song->order[pos][ch] = (AhxOrder){cursor[0], cursor[1]};
        }
    }
    for (unsigned track = first_track; track <= tracks; ++track) {
        for (unsigned row = 0; row < rows; ++row, cursor += 3) {
            song->track[track][row] = (AhxStep){
                cursor[0] >> 2, ((cursor[0] & 3) << 4) | (cursor[1] >> 4),
                cursor[1] & 15, cursor[2]
            };
        }
    }
    const uint8_t *name_data = data + names;
    for (unsigned i = 1; i <= instruments; ++i) {
        AhxInstrument *ins = &song->instrument[i];
        if ((size_t)(name_data - cursor) < sizeof(ins->settings)) return "Truncated instrument";
        memcpy(ins->settings, cursor, sizeof(ins->settings));
        cursor += sizeof(ins->settings);
        size_t bytes = ins->settings[21] * 4U;
        if ((size_t)(name_data - cursor) < bytes) return "Truncated performance list";
        memcpy(ins->macro, cursor, bytes);
        cursor += bytes;
    }
    cursor = name_data;
    if (!read_name(song->name, &cursor, data + length)) return "Invalid title";
    for (unsigned i = 1; i <= instruments; ++i)
        if (!read_name(song->instrument[i].name, &cursor, data + length)) return "Invalid instrument name";
    return NULL;
}

uint8_t *ahx_write_song(const AhxSong *song, size_t *length)
{
    unsigned first_track = 1;
    for (unsigned i = 0; i < song->rows; ++i) {
        const AhxStep *step = &song->track[0][i];
        if (step->note || step->instrument || step->effect || step->parameter) {
            first_track = 0;
            break;
        }
    }
    size_t offset = 14 + song->subsongs * 2 + song->positions * 8 +
                    (song->last_track + 1 - first_track) * song->rows * 3;
    size_t names = strlen(song->name) + 1;
    for (unsigned i = 1; i <= song->instruments; ++i) {
        const AhxInstrument *ins = &song->instrument[i];
        offset += sizeof(ins->settings) + ins->settings[21] * 4;
        names += strlen(ins->name) + 1;
    }
    *length = offset + names;
    if (offset > 65535) return NULL;
    uint8_t *data = malloc(*length);
    if (!data) return NULL;
    memcpy(data, "THX", 3);
    data[3] = song->revision;
    put16(data + 4, offset);
    put16(data + 6, song->positions);
    data[6] |= song->flags | (first_track ? 0x80 : 0);
    put16(data + 8, song->restart);
    data[10] = song->rows;
    data[11] = song->last_track;
    data[12] = song->instruments;
    data[13] = song->subsongs;

    uint8_t *cursor = data + 14;
    for (unsigned i = 0; i < song->subsongs; ++i, cursor += 2) put16(cursor, song->subsong[i]);
    for (unsigned pos = 0; pos < song->positions; ++pos) {
        for (unsigned ch = 0; ch < AHX_CHANNELS; ++ch) {
            *cursor++ = song->order[pos][ch].track;
            *cursor++ = song->order[pos][ch].transpose;
        }
    }
    for (unsigned track = first_track; track <= song->last_track; ++track) {
        for (unsigned row = 0; row < song->rows; ++row) {
            const AhxStep *step = &song->track[track][row];
            *cursor++ = (step->note << 2) | (step->instrument >> 4);
            *cursor++ = (step->instrument << 4) | step->effect;
            *cursor++ = step->parameter;
        }
    }
    for (unsigned i = 1; i <= song->instruments; ++i) {
        const AhxInstrument *ins = &song->instrument[i];
        memcpy(cursor, ins->settings, sizeof(ins->settings));
        cursor += sizeof(ins->settings);
        size_t bytes = ins->settings[21] * 4U;
        memcpy(cursor, ins->macro, bytes);
        cursor += bytes;
    }
    strcpy((char *)cursor, song->name);
    cursor += strlen(song->name) + 1;
    for (unsigned i = 1; i <= song->instruments; ++i) {
        strcpy((char *)cursor, song->instrument[i].name);
        cursor += strlen(song->instrument[i].name) + 1;
    }
    return data;
}

// One order, one row and one instrument. Called only with an existing instrument.
size_t ahx_write_preview(const AhxSong *song, unsigned instrument, unsigned note,
                         uint8_t data[AHX_PREVIEW_BYTES])
{
    const AhxInstrument *ins = &song->instrument[instrument];
    const unsigned macro_bytes = ins->settings[21] * 4U;
    memset(data, 0, 25);
    memcpy(data, "THX", 3);
    data[3] = song->revision;
    unsigned names = 25 + sizeof(ins->settings) + macro_bytes;
    put16(data + 4, names);
    data[6] = 0x80 | song->flags;
    data[7] = 1;
    data[10] = data[11] = data[12] = data[14] = 1;
    data[22] = note << 2;
    data[23] = 0x10;
    memcpy(data + 25, ins->settings, sizeof(ins->settings));
    memcpy(data + 25 + sizeof(ins->settings), ins->macro, macro_bytes);
    data[names] = data[names + 1] = 0;
    return names + 2;
}
