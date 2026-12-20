#ifndef CHROMATIC_TUNER_PITCH_H
#define CHROMATIC_TUNER_PITCH_H

#include <stddef.h>
#include <stdint.h>

#define TUNER_CAPTURE_FRAMES 4096
#define TUNER_MIN_RMS 140
#define TUNER_MIN_PEAK 500

typedef int (*tuner_dot_fn)(const int16_t *, const int16_t *, size_t, int64_t *);

typedef struct {
    float frequency, confidence, cents;
    int midi;
    unsigned peak, rms;
} TunerReading;

typedef struct {
    float frequencies[3];
    unsigned count;
} TunerTracker;

/* Analyze up to TUNER_CAPTURE_FRAMES of mono or stereo S16 PCM in place.
 * Returns a DSP error, or zero with frequency zero when no note locks. */
int tuner_analyze(int16_t *pcm, size_t frames, unsigned channels,
                  unsigned sample_rate, int gain, tuner_dot_fn dot,
                  TunerReading *reading);
void tuner_track(TunerTracker *tracker, TunerReading *reading);

#endif
