#include "pitch.h"

#include <math.h>

#define ANALYSIS_RATE 8000
#define MIN_HZ 50
#define MAX_HZ 900
#define MAX_LAG (2 * ANALYSIS_RATE / MIN_HZ + 1)
#define LOG_TWO 0.69314718056f
#define PCM_MIN (-32768)
#define PCM_MAX 32767

static unsigned magnitude(int value)
{
    return value < 0 ? -value : value;
}

static unsigned strongest_channel(const int16_t *pcm, size_t frames, unsigned channels)
{
    if (channels == 1) return 0;
    unsigned left = 0, right = 0;
    for (size_t i = 0; i < frames; i += 4) {
        left += magnitude(pcm[2 * i]);
        right += magnitude(pcm[2 * i + 1]);
    }
    return right > left ? 1 : 0;
}

static size_t condition_samples(int16_t *pcm, size_t frames, unsigned channels,
                                unsigned factor, int gain, TunerReading *reading)
{
    unsigned channel = strongest_channel(pcm, frames, channels);
    int total = 0;
    for (size_t i = 0; i < frames; ++i) total += pcm[i * channels + channel];
    int mean = total / (int)frames;
    int block_sum = 0;
    unsigned in_block = 0;
    int64_t energy = 0;
    size_t reduced = 0;
    for (size_t i = 0; i < frames; ++i) {
        int sample = (pcm[i * channels + channel] - mean) * gain;
        if (sample < PCM_MIN) sample = PCM_MIN;
        if (sample > PCM_MAX) sample = PCM_MAX;
        unsigned peak = magnitude(sample);
        if (peak > reading->peak) reading->peak = peak;
        energy += sample * sample;
        block_sum += sample;
        if (++in_block == factor) {
            pcm[reduced++] = block_sum / (int)factor;
            block_sum = 0;
            in_block = 0;
        }
    }
    reading->rms = (unsigned)sqrtf((float)energy / (float)frames);
    return reduced;
}

static int detect_pitch(const int16_t *samples, size_t count, float rate,
                        tuner_dot_fn dot, TunerReading *reading)
{
    unsigned first = (unsigned)(rate / MAX_HZ);
    if (first < 2) first = 2;
    unsigned last = (unsigned)(rate / MIN_HZ) + 1;
    if (last > count / 2) last = count / 2;
    if (count <= 32 || first + 2 >= last) return 0;

    float normalized[MAX_LAG + 1];
    float correlations[MAX_LAG + 1];
    int64_t left_energy;
    int code = dot(samples, samples, count, &left_energy);
    if (code) return code;
    int64_t right_energy = left_energy;
    float cumulative = 0;
    for (unsigned lag = 1; lag <= last; ++lag) {
        /* Both windows shrink by one sample per lag. Only the cross product
         * needs to be recomputed, and the native DSP dot returns 64 bits. */
        int left_tail = samples[count - lag], right_head = samples[lag - 1];
        left_energy -= left_tail * left_tail;
        right_energy -= right_head * right_head;
        int64_t cross;
        code = dot(samples, samples + lag, count - lag, &cross);
        if (code) return code;
        float difference = (float)(left_energy + right_energy - 2 * cross);
        cumulative += difference;
        normalized[lag] = cumulative > 0 ? difference * lag / cumulative : 1.0f;
        float energy = (float)left_energy * (float)right_energy;
        correlations[lag] = energy > 0 ? (float)cross / sqrtf(energy) : 0.0f;
    }

    unsigned candidate = first;
    for (unsigned lag = first; lag <= last; ++lag) {
        if (normalized[lag] < 0.20f) {
            while (lag < last && normalized[lag + 1] < normalized[lag]) ++lag;
            candidate = lag;
            break;
        }
        if (normalized[lag] < normalized[candidate]) candidate = lag;
    }

    float confidence = 1.0f - normalized[candidate];
    if (confidence < 0.55f) return 0;
    float period = (float)candidate;
    if (candidate > first && candidate < last) {
        float before = correlations[candidate - 1];
        float center = correlations[candidate];
        float after = correlations[candidate + 1];
        float denominator = before - 2.0f * center + after;
        if (denominator != 0.0f) {
            float offset = 0.5f * (before - after) / denominator;
            if (offset > -1.0f && offset < 1.0f) period += offset;
        }
    }
    reading->frequency = rate / period;
    reading->confidence = confidence;
    return 0;
}

int tuner_analyze(int16_t *pcm, size_t frames, unsigned channels,
                  unsigned sample_rate, int gain, tuner_dot_fn dot,
                  TunerReading *reading)
{
    *reading = (TunerReading){0};
    if (!frames || frames > TUNER_CAPTURE_FRAMES || !sample_rate ||
        (channels != 1 && channels != 2)) return 0;
    unsigned factor = sample_rate / ANALYSIS_RATE;
    if (!factor) factor = 1;
    size_t count = condition_samples(pcm, frames, channels, factor, gain, reading);
    if (reading->rms < TUNER_MIN_RMS || reading->peak < TUNER_MIN_PEAK) return 0;
    return detect_pitch(pcm, count, (float)sample_rate / factor, dot, reading);
}

void tuner_track(TunerTracker *tracker, TunerReading *reading)
{
    float frequency = reading->frequency;
    if (frequency <= 0.0f) {
        tracker->count = 0;
        return;
    }
    float *history = tracker->frequencies;
    if (tracker->count &&
        fabsf(logf(frequency / history[tracker->count - 1])) > LOG_TWO / 12.0f) {
        tracker->count = 0;
    }
    if (tracker->count == 3) {
        history[0] = history[1];
        history[1] = history[2];
        --tracker->count;
    }
    history[tracker->count++] = frequency;
    if (tracker->count == 2) frequency = (history[0] + history[1]) * 0.5f;
    if (tracker->count == 3) {
        float low = history[0] < history[1] ? history[0] : history[1];
        float high = history[0] > history[1] ? history[0] : history[1];
        frequency = history[2] < low ? low : (history[2] > high ? high : history[2]);
    }

    float midi = 69.0f + 12.0f * logf(frequency / 440.0f) / LOG_TWO;
    reading->frequency = frequency;
    reading->midi = (int)floorf(midi + 0.5f);
    reading->cents = (midi - reading->midi) * 100.0f;
}
