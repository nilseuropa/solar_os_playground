#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    AHX_CHANNELS = 4,
    AHX_POSITIONS = 1000,
    AHX_TRACKS = 256,
    AHX_ROWS = 64,
    AHX_INSTRUMENTS = 63,
    AHX_SUBSONGS = 255,
    AHX_MACROS = 255,
    AHX_NOTES = 60,
    AHX_NAME = 128,
    AHX_PREVIEW_BYTES = 25 + 22 + AHX_MACROS * 4 + 2,
    AHX_FILE_LIMIT = 65535 + (AHX_INSTRUMENTS + 1) * AHX_NAME,
};

typedef struct {
    uint8_t track, transpose;
} AhxOrder;

typedef struct {
    uint8_t note, instrument, effect, parameter;
} AhxStep;

typedef struct {
    // Preserve the original instrument fields and packed performance commands.
    uint8_t settings[22];
    uint8_t macro[AHX_MACROS][4];
    char name[AHX_NAME];
} AhxInstrument;

typedef struct {
    char name[AHX_NAME];
    uint8_t revision, flags, rows, last_track, instruments, subsongs;
    uint16_t positions, restart;
    uint16_t subsong[AHX_SUBSONGS];
    AhxOrder order[AHX_POSITIONS][AHX_CHANNELS];
    AhxStep track[AHX_TRACKS][AHX_ROWS];
    AhxInstrument instrument[AHX_INSTRUMENTS + 1];
} AhxSong;

AhxSong *ahx_new_song(void);
const char *ahx_read_song(AhxSong *song, const uint8_t *data, size_t length);
uint8_t *ahx_write_song(const AhxSong *song, size_t *length);
void ahx_default_instrument(AhxInstrument *instrument);
size_t ahx_write_preview(const AhxSong *song, unsigned instrument, unsigned note,
                         uint8_t data[AHX_PREVIEW_BYTES]);
