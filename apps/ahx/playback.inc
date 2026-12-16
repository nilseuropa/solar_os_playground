void stop_audio(Tracker *t)
{
    if (t->audio_worker) t->os->synth_close();
    else if (t->audio) t->os->audio_close();
    t->audio_worker = t->audio = t->preview = false;
    free(t->player);
    t->player = NULL;
    t->redraw = true;
}

static bool start_audio(Tracker *t)
{
    if (t->audio) return true;
    uint32_t rate = 0;
    uint8_t channels = 0;
    int code = t->os->audio_open(&rate, &channels);
    if (code) {
        error_status(t, "Audio output unavailable", code);
        return false;
    }
    if (rate < 8000 || rate > MAX_AUDIO_RATE || (channels != 1 && channels != 2)) {
        t->os->audio_close();
        status(t, "Unsupported audio output format");
        return false;
    }
    t->audio = true;
    t->rate = rate;
    t->channels = channels;
    return true;
}

static void reset_playhead(Tracker *t)
{
    t->audio_fraction = t->samples_to_tick = 0;
    t->playback_ended = false;
    t->live_playhead = (Playhead){
        .position = t->player->ht_PosNr,
        .row = t->player->ht_NoteNr,
    };
    t->playhead = t->live_playhead;
}

static void render_pcm(int16_t *samples, size_t frames, uint32_t rate, void *user)
{
    Tracker *t = user;
    struct hvl_tune *player = t->player;
    while (frames && !t->playback_ended) {
        if (!t->samples_to_tick) {
            if (t->preview && player->ht_StepWaitFrames == 1) player->ht_StepWaitFrames = 2;
            t->live_playhead.position = player->ht_PosNr;
            t->live_playhead.row = player->ht_NoteNr;
            hvl_play_irq(player);
            if (!player->ht_Tempo) {
                t->playback_ended = true;
                break;
            }
            unsigned ticks_per_second = 50 * player->ht_SpeedMultiplier;
            t->audio_fraction += rate;
            t->samples_to_tick = t->audio_fraction / ticks_per_second;
            t->audio_fraction %= ticks_per_second;
            for (unsigned ch = 0; ch < AHX_CHANNELS; ++ch)
                t->live_playhead.levels[ch] = player->ht_Voices[ch].vc_VoiceVolume;
        }
        size_t count = frames < t->samples_to_tick ? frames : t->samples_to_tick;
        hvl_mixchunk(player, count, samples);
        samples += count * 2;
        frames -= count;
        t->samples_to_tick -= count;
    }
    if (frames) memset(samples, 0, frames * 2 * sizeof(*samples));
}

static bool handoff_audio(Tracker *t)
{
    if (!t->os->synth_open || !t->os->synth_lock || !t->os->synth_unlock || !t->os->synth_close)
        return true;
    t->os->audio_close();
    t->audio = false;
    if (!t->os->synth_open(render_pcm, t, AUDIO_BLOCK, t->rate)) {
        t->audio_worker = t->audio = true;
        return true;
    }
    if (!start_audio(t)) return false;
    t->player->ht_Frequency = t->rate;
    reset_playhead(t);
    return true;
}

void play_song(Tracker *t, bool from_cursor)
{
    stop_audio(t);
    size_t length;
    uint8_t *data = ahx_write_song(t->song, &length);
    if (!data) {
        status(t, "Song exceeds AHX size limit or memory");
        return;
    }
    if (start_audio(t)) t->player = hvl_load_ahx(data, length, 2, t->rate);
    free(data);
    if (!t->player) {
        if (t->audio) status(t, "Cannot allocate replayer");
        stop_audio(t);
        return;
    }
    hvl_InitSubsong(t->player, t->subsong);
    if (from_cursor) {
        t->player->ht_PosNr = t->pos;
        t->player->ht_NoteNr = t->row;
    }
    reset_playhead(t);
    if (handoff_audio(t)) status(t, "");
    else stop_audio(t);
}

void audition(Tracker *t, unsigned note, unsigned velocity, unsigned channel)
{
    if ((t->audio && !t->preview) || !t->song->instruments || !start_audio(t)) return;
    uint8_t data[AHX_PREVIEW_BYTES];
    size_t bytes = ahx_write_preview(t->song, t->instrument, note, data);
    struct hvl_tune *preview = hvl_load_ahx(data, bytes, 2, t->rate);
    if (!preview) {
        stop_audio(t);
        status(t, "Cannot allocate audition voice");
        return;
    }
    free(t->player);
    t->player = preview;
    t->preview = true;
    t->midi_note = note;
    t->midi_channel = channel;
    t->velocity = velocity;
    t->preview_start = (uint32_t)t->os->time_us();
    reset_playhead(t);
    status(t, "Auditioning instrument");
}

static void report_playhead(Tracker *t)
{
    if (!t->audio || t->preview) return;
    if (t->audio_worker && !t->os->synth_lock()) return;
    t->playhead = t->live_playhead;
    bool ended = t->playback_ended;
    if (t->audio_worker) t->os->synth_unlock();
    if (ended) {
        stop_audio(t);
        status(t, "Playback ended");
    }
}

static void write_pcm(Tracker *t)
{
    if (t->preview) {
        uint32_t duration = t->midi_channel == 16 ? 280000U : 10000000U;
        if ((uint32_t)t->os->time_us() - t->preview_start >= duration) {
            stop_audio(t);
            status(t, "");
            return;
        }
    }
    render_pcm(t->pcm, AUDIO_BLOCK, t->rate, t);
    if (t->preview || t->channels == 1) {
        for (unsigned i = 0; i < AUDIO_BLOCK; ++i) {
            int left = t->pcm[2*i], right = t->pcm[2*i+1];
            if (t->preview) {
                left = left * (int)t->velocity / 127;
                right = right * (int)t->velocity / 127;
            }
            if (t->channels == 1) t->pcm[i] = (left + right) / 2;
            else {
                t->pcm[2*i] = left;
                t->pcm[2*i+1] = right;
            }
        }
    }
    int code = t->os->audio_write(t->pcm, AUDIO_BLOCK);
    if (code) {
        stop_audio(t);
        error_status(t, "Audio write failed", code);
    }
}
