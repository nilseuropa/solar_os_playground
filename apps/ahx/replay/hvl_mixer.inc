void hvl_set_audio( struct hvl_voice *voice, uint32 rate )
{
  if( voice->vc_TrackOn == 0 )
  {
    voice->vc_VoiceVolume = 0;
    return;
  }

  voice->vc_VoiceVolume = voice->vc_AudioVolume;

  if( voice->vc_PlantPeriod )
  {
    uint32  delta;

    voice->vc_PlantPeriod = 0;
    voice->vc_VoicePeriod = voice->vc_AudioPeriod;

    delta = (uint32)(((uint64_t)AMIGA_PAULA_PAL_CLK << 16) / ((uint32)(voice->vc_AudioPeriod) * rate));

    if( delta > (0x280<<16) ) delta -= (0x280<<16);
    if( delta == 0 ) delta = 1;
    voice->vc_Delta = delta;
  }

  if( voice->vc_NewWaveform )
  {
    const int8 *src;

    src = voice->vc_AudioSource;

    if( voice->vc_Waveform == 4-1 )
    {
      memcpy( &voice->vc_VoiceBuffer[0], src, 0x280 );
    } else {
      uint32 i, WaveLoops;

      WaveLoops = (1 << (5 - voice->vc_WaveLength)) * 5;

      for( i=0; i<WaveLoops; i++ )
        memcpy( &voice->vc_VoiceBuffer[i*4*(1<<voice->vc_WaveLength)], src, 4*(1<<voice->vc_WaveLength) );
    }

    voice->vc_VoiceBuffer[0x280] = voice->vc_VoiceBuffer[0];
    voice->vc_MixSource          = voice->vc_VoiceBuffer;
  }

  /* Ring Modulation */
  if( voice->vc_RingPlantPeriod )
  {
    uint32  delta;

    voice->vc_RingPlantPeriod = 0;
    delta = (uint32)(((uint64_t)AMIGA_PAULA_PAL_CLK << 16) / ((uint32)(voice->vc_RingAudioPeriod) * rate));

    if( delta > (0x280<<16) ) delta -= (0x280<<16);
    if( delta == 0 ) delta = 1;
    voice->vc_RingDelta = delta;
  }

  if( voice->vc_RingNewWaveform )
  {
    const int8 *src;
    uint32 i, WaveLoops;

    src = voice->vc_RingAudioSource;

    WaveLoops = (1 << (5 - voice->vc_WaveLength)) * 5;

    for( i=0; i<WaveLoops; i++ )
      memcpy( &voice->vc_RingVoiceBuffer[i*4*(1<<voice->vc_WaveLength)], src, 4*(1<<voice->vc_WaveLength) );

    voice->vc_RingVoiceBuffer[0x280] = voice->vc_RingVoiceBuffer[0];
    voice->vc_RingMixSource          = voice->vc_RingVoiceBuffer;
  }
}

void hvl_play_irq( struct hvl_tune *ht )
{
  uint32 i;

  if( ht->ht_StepWaitFrames == 0 )
  {
    if( ht->ht_GetNewPosition )
    {
      int32 nextpos = (ht->ht_PosNr+1==ht->ht_PositionNr)?0:(ht->ht_PosNr+1);

      for( i=0; i<ht->ht_Channels; i++ )
      {
        ht->ht_Voices[i].vc_Track         = ht->ht_Positions[ht->ht_PosNr].pos_Track[i];
        ht->ht_Voices[i].vc_Transpose     = ht->ht_Positions[ht->ht_PosNr].pos_Transpose[i];
        ht->ht_Voices[i].vc_NextTrack     = ht->ht_Positions[nextpos].pos_Track[i];
        ht->ht_Voices[i].vc_NextTranspose = ht->ht_Positions[nextpos].pos_Transpose[i];
      }
      ht->ht_GetNewPosition = 0;
    }

    for( i=0; i<ht->ht_Channels; i++ )
      hvl_process_step( ht, &ht->ht_Voices[i] );

    ht->ht_StepWaitFrames = ht->ht_Tempo ? ht->ht_Tempo : 1;
  }

  for( i=0; i<ht->ht_Channels; i++ )
    hvl_process_frame( ht, &ht->ht_Voices[i] );

  ht->ht_PlayingTime++;
  if( --ht->ht_StepWaitFrames == 0 )
  {
    if( !ht->ht_PatternBreak )
    {
      ht->ht_NoteNr++;
      if( ht->ht_NoteNr >= ht->ht_TrackLength )
      {
        ht->ht_PosJump      = ht->ht_PosNr+1;
        ht->ht_PosJumpNote  = 0;
        ht->ht_PatternBreak = 1;
      }
    }

    if( ht->ht_PatternBreak )
    {
      ht->ht_PatternBreak = 0;
      ht->ht_NoteNr       = ht->ht_PosJumpNote;
      if( ht->ht_PosJump >= ht->ht_PositionNr )
      {
        ht->ht_SongEndReached = 1;
        ht->ht_PosNr          = ht->ht_Restart;
      } else {
        ht->ht_PosNr          = ht->ht_PosJump;
      }
      ht->ht_PosJumpNote  = 0;
      ht->ht_PosJump      = 0;

      ht->ht_GetNewPosition = 1;
    }
  }

  for( i=0; i<ht->ht_Channels; i++ )
    hvl_set_audio( &ht->ht_Voices[i], ht->ht_Frequency );
}

static int16 clip_pcm(int32 sample)
{
  if (sample < -32768) return -32768;
  if (sample > 32767) return 32767;
  return sample;
}

void hvl_mixchunk(struct hvl_tune *ht, uint32 samples, int16 *pcm)
{
  // AHX has four voices. Ring modulation uses HVL-only performance commands.
  const int8 *source[4];
  uint32 delta[4], position[4];
  int32 left_gain[4], right_gain[4];
  const uint32 cycle = 0x280U << 16;
  for (uint32 i = 0; i < 4; ++i) {
    const struct hvl_voice *voice = &ht->ht_Voices[i];
    source[i] = voice->vc_MixSource;
    delta[i] = voice->vc_Delta;
    position[i] = voice->vc_SamplePos;
    left_gain[i] = voice->vc_VoiceVolume * voice->vc_PanMultLeft;
    right_gain[i] = voice->vc_VoiceVolume * voice->vc_PanMultRight;
  }
  while (samples) {
    uint32 count = samples;
    for (uint32 i = 0; i < 4; ++i) {
      if (position[i] >= cycle) position[i] -= cycle;
      uint32 remaining = (cycle - position[i] - 1) / delta[i] + 1;
      if (count > remaining) count = remaining;
    }
    samples -= count;
    while (count--) {
      int32 a = source[0][position[0] >> 16];
      int32 b = source[1][position[1] >> 16];
      int32 c = source[2][position[2] >> 16];
      int32 d = source[3][position[3] >> 16];
      int32 left = ((a * left_gain[0]) >> 7) + ((b * left_gain[1]) >> 7) +
                   ((c * left_gain[2]) >> 7) + ((d * left_gain[3]) >> 7);
      int32 right = ((a * right_gain[0]) >> 7) + ((b * right_gain[1]) >> 7) +
                    ((c * right_gain[2]) >> 7) + ((d * right_gain[3]) >> 7);
      *pcm++ = clip_pcm((left * ht->ht_mixgain) >> 8);
      *pcm++ = clip_pcm((right * ht->ht_mixgain) >> 8);
      position[0] += delta[0];
      position[1] += delta[1];
      position[2] += delta[2];
      position[3] += delta[3];
    }
  }
  for (uint32 i = 0; i < 4; ++i) ht->ht_Voices[i].vc_SamplePos = position[i];
}
