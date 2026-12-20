#include "pitch.h"

#include <assert.h>
#include <math.h>

static int dot(const int16_t *a, const int16_t *b, size_t count, int64_t *result)
{
    *result = 0;
    for (size_t i = 0; i < count; ++i) *result += (int)a[i] * b[i];
    return 0;
}

static TunerReading analyze_tone(float frequency, unsigned rate, unsigned channels,
                                int amplitude, int gain)
{
    int16_t pcm[TUNER_CAPTURE_FRAMES * 2];
    for (size_t i = 0; i < TUNER_CAPTURE_FRAMES; ++i) {
        int16_t sample = 100 + (int)(amplitude * sin(6.28318530718 * frequency * i / rate));
        if (channels == 2) pcm[2 * i] = 50;
        pcm[i * channels + channels - 1] = sample;
    }
    TunerReading reading;
    assert(!tuner_analyze(pcm, TUNER_CAPTURE_FRAMES, channels, rate, gain, dot, &reading));
    return reading;
}

static void check_pitch(float frequency, unsigned rate, unsigned channels, int amplitude, int gain)
{
    TunerReading reading = analyze_tone(frequency, rate, channels, amplitude, gain);
    assert(fabsf(reading.frequency - frequency) / frequency < 0.005f);
    assert(reading.confidence > 0.9f);
}

int main(void)
{
    check_pitch(82.4069f, 8000, 1, 12000, 1);
    check_pitch(261.6256f, 44100, 2, 1000, 8);
    check_pitch(440.0f, 48000, 2, 32000, 16);
    check_pitch(880.0f, 8000, 1, 12000, 1);
    check_pitch(52.0f, 48000, 1, 12000, 1);
    check_pitch(440.0f, 15999, 1, 12000, 1);

    TunerReading quiet = analyze_tone(440.0f, 16000, 1, 10, 8);
    assert(quiet.frequency == 0.0f && quiet.rms < TUNER_MIN_RMS);
    TunerReading silence = analyze_tone(440.0f, 16000, 2, 0, 16);
    assert(silence.frequency == 0.0f && silence.peak == 0);

    TunerTracker tracker = {0};
    TunerReading reading = {.frequency = 440.0f};
    tuner_track(&tracker, &reading);
    assert(reading.midi == 69 && reading.cents == 0.0f);
    reading.frequency = 445.0f;
    tuner_track(&tracker, &reading);
    assert(reading.frequency == 442.5f && reading.cents > 0.0f);
    reading.frequency = 435.0f;
    tuner_track(&tracker, &reading);
    assert(reading.frequency == 440.0f);
    reading.frequency = 432.0f;
    tuner_track(&tracker, &reading);
    assert(reading.frequency == 435.0f && fabsf(reading.cents + 19.79f) < 0.05f);
    reading.frequency = 220.0f;
    tuner_track(&tracker, &reading);
    assert(reading.frequency == 220.0f && reading.midi == 57 && tracker.count == 1);
    tuner_track(&tracker, &quiet);
    assert(tracker.count == 0);
    return 0;
}
