#include "audio/AudioEngine.h"
#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstdlib>

float AudioEngine::midiToFreq(float m) {
    return 440.0f * std::pow(2.0f, (m - 69.0f) / 12.0f);
}

// =============================================================================
//  16 AKORDOVÝCH TVARŮ  (semitóny od rootu)
// =============================================================================
static const int CHORD_SHAPES[16][5] = {
    { 4,  7, 11, 14, 19},  // Maj9
    { 4,  7, 11, 14, 21},  // Maj13
    { 4,  7,  9, 14, 21},  // Maj6/9
    { 4,  7, 11, 18, 21},  // Maj9/11

    { 3,  7, 10, 14, 17},  // Min9/11  — Sigur Rós
    { 3,  7, 10, 17, 22},  // Min11+
    { 3,  7,  9, 14, 17},  // Min6/9
    { 3,  7, 10, 14, 21},  // Min9/13

    { 2,  7, 14, 19, 21},  // Sus2+    — Hoppipolla
    { 5,  7, 14, 17, 22},  // Sus4+    — anthem
    { 2,  7, 11, 14, 19},  // Sus2/Maj7
    { 5,  7, 10, 14, 19},  // Sus4/Min7

    { 2,  6,  9, 14, 21},  // Lydian
    { 3,  7, 10, 15, 19},  // Dorian
    { 4,  7,  9, 14, 18},  // Mixolydian
    { 3,  6, 10, 14, 20},  // Half-dim9
};

static const int ROOT_NOTES[] = {38, 40, 41, 43, 45, 47, 48, 50};

// =============================================================================
//  GENERÁTOR AKORDŮ
// =============================================================================
void AudioEngine::generateNextChord()
{
    if (rand() % 100 >= 40)
        m_curRoot = ROOT_NOTES[rand() % 8];

    m_curShapeIdx = rand() % 16;
    const int* s  = CHORD_SHAPES[m_curShapeIdx];

    m_targetFreqs[0]  = midiToFreq(m_curRoot - 24);
    m_targetFreqs[1]  = midiToFreq(m_curRoot - 24) * 1.0015f;
    m_targetFreqs[2]  = midiToFreq(m_curRoot - 12);
    m_targetFreqs[3]  = midiToFreq(m_curRoot + s[0] - 12);
    m_targetFreqs[4]  = midiToFreq(m_curRoot);
    m_targetFreqs[5]  = midiToFreq(m_curRoot + s[0]);
    m_targetFreqs[6]  = midiToFreq(m_curRoot + s[1]);
    m_targetFreqs[7]  = midiToFreq(m_curRoot + s[2]);
    m_targetFreqs[8]  = midiToFreq(m_curRoot + s[3]);
    m_targetFreqs[9]  = midiToFreq(m_curRoot + 12);
    m_targetFreqs[10] = midiToFreq(m_curRoot + s[1] + 12);

    int melodyPool[] = {
        m_curRoot + s[4],
        m_curRoot + s[3] + 7,
        m_curRoot + 24,
        m_curRoot + s[2] + 12,
    };
    m_targetFreqs[11] = midiToFreq(melodyPool[rand() % 4]);

    m_targetVols[0] = 0.22f; m_targetVols[1] = 0.20f;
    m_targetVols[2] = 0.14f; m_targetVols[3] = 0.09f;
    m_targetVols[4] = 0.08f; m_targetVols[5] = 0.08f;
    m_targetVols[6] = 0.07f; m_targetVols[7] = 0.07f;
    m_targetVols[8] = 0.06f; m_targetVols[9] = 0.06f;
    m_targetVols[10]= 0.05f; m_targetVols[11]= 0.07f;
}

// =============================================================================
//  AUDIO CALLBACK
// =============================================================================
void AudioEngine::data_callback(ma_device* pDevice, void* pOutput,
                                  const void* /*pInput*/, ma_uint32 frameCount)
{
    AudioEngine* e = (AudioEngine*)pDevice->pUserData;
    e->m_timeEngine += (double)frameCount / 48000.0;

    // ─────────────────────────────────────────────────────────────────────────
    //  SLEW LIMITERY — OPRAVA HLAVNÍHO BUGU
    //
    //  DŘÍVE: 0.001–0.012  → přeladění trvalo 10–50 sekund, slyšet NIC
    //  NYNÍ:  0.04–0.10    → přeladění za 0.5–3 sekundy, slyšet VŽDY
    //
    //  Výpočet: při 94 callbacků/s, aby hlas dosáhl 99 % nové hodnoty za T sekund:
    //    rate = 1 - 0.01^(1 / (T * 94))
    //    T=0.5s → rate ≈ 0.095   T=1s → rate ≈ 0.049   T=2s → rate ≈ 0.024
    // ─────────────────────────────────────────────────────────────────────────
    static const float FREQ_SLEW[12] = {
        0.08f,  // [0]  sub-bas:   T≈0.7s  — kotví rychle
        0.08f,  // [1]  sub-bas 2: T≈0.7s
        0.05f,  // [2]  bas:       T≈1s    — usadí se za vteřinu
        0.04f,  // [3]  mid-bas:   T≈1.2s
        0.03f,  // [4]  střed 1:   T≈1.7s  — plynulé sweep
        0.03f,  // [5]  střed 2
        0.025f, // [6]  střed 3:   T≈2s
        0.025f, // [7]  střed 4
        0.018f, // [8]  barva:     T≈2.8s  — pomalu se přelévá
        0.015f, // [9]  oktáva:    T≈3.2s
        0.010f, // [10] shimmer:   T≈5s    — vznáší se
        0.020f, // [11] melodie:   T≈2.5s  — slyšitelný ebow glide
    };

    for (int i = 0; i < 12; ++i) {
        e->m_currentFreqs[i] += (e->m_targetFreqs[i] - e->m_currentFreqs[i]) * FREQ_SLEW[i];
        e->m_currentVols[i]  += (e->m_targetVols[i]  - e->m_currentVols[i])  * 0.015f;
    }

    for (int i = 0; i < 12; ++i) {
        float lfoRate = 0.05f + i * 0.013f;
        float lfo1 = sinf((float)e->m_timeEngine * lfoRate);
        float lfo2 = sinf((float)e->m_timeEngine * lfoRate * 1.618f) * 0.25f;
        float lfo  = 0.70f + 0.30f * (lfo1 + lfo2);

        ma_waveform_set_frequency(&e->m_voices[i], e->m_currentFreqs[i]);
        ma_waveform_set_amplitude(&e->m_voices[i], (double)(e->m_currentVols[i] * lfo));
    }

    float* pOut = (float*)pOutput;
    ma_waveform_read_pcm_frames(&e->m_voices[0], pOut, frameCount, NULL);
    for (int i = 1; i < 12; ++i)
        ma_waveform_read_pcm_frames(&e->m_voices[i], e->m_mixBuffers[i].data(), frameCount, NULL);

    // ─────────────────────────────────────────────────────────────────────────
    //  LPF: mírně otevřenější (0.04–0.07) než dřív (0.025–0.037)
    //  Harmoniky jsou víc slyšet → změny akordů jsou výrazné
    // ─────────────────────────────────────────────────────────────────────────
    float filterLFO = 0.048f + 0.018f * sinf((float)e->m_timeEngine * 0.07f);

    for (ma_uint32 n = 0; n < frameCount; ++n) {
        ma_uint32 si = n * 2;
        float rawL = pOut[si], rawR = pOut[si + 1];

        for (int v = 1; v < 12; ++v) {
            float pan = (v % 2 == 0) ? 0.25f : 0.85f;
            rawL += e->m_mixBuffers[v][si]     * (1.0f - pan);
            rawR += e->m_mixBuffers[v][si + 1] * pan;
        }

        e->m_lpf1_L += filterLFO * (rawL - e->m_lpf1_L);
        e->m_lpf2_L += filterLFO * (e->m_lpf1_L - e->m_lpf2_L);
        e->m_lpf1_R += filterLFO * (rawR - e->m_lpf1_R);
        e->m_lpf2_R += filterLFO * (e->m_lpf1_R - e->m_lpf2_R);
        float dryL = e->m_lpf2_L;
        float dryR = e->m_lpf2_R;

        // Stereo delay reverb (L=2.0s, R=2.3s, cross-feed 15%)
        int chorus = (int)(sinf((float)e->m_timeEngine * 0.4f) * 60.0f);
        int rIdxL  = (e->m_delayWriteIdx - DELAY_L + DELAY_SIZE + chorus)  % DELAY_SIZE;
        int rIdxR  = (e->m_delayWriteIdx - DELAY_R + DELAY_SIZE - chorus)  % DELAY_SIZE;

        float wetL = e->m_delayBufL[rIdxL];
        float wetR = e->m_delayBufR[rIdxR];
        float cL   = wetL * 0.85f + wetR * 0.15f;
        float cR   = wetR * 0.85f + wetL * 0.15f;

        // ─────────────────────────────────────────────────────────────────
        //  REVERB FEEDBACK: snížen z 0.88 → 0.82
        //  Kratší dozvuk → přechod mezi akordy je slyšitelný (ne zamazaný)
        //  Stále krásný a prostorový, jen se "vyčistí" rychleji
        // ─────────────────────────────────────────────────────────────────
        e->m_delayBufL[e->m_delayWriteIdx] = std::tanh(dryL + cL * 0.82f);
        e->m_delayBufR[e->m_delayWriteIdx] = std::tanh(dryR + cR * 0.82f);

        pOut[si]     = std::tanh(dryL * 0.60f + cL * 0.95f);
        pOut[si + 1] = std::tanh(dryR * 0.60f + cR * 0.95f);

        e->m_delayWriteIdx = (e->m_delayWriteIdx + 1) % DELAY_SIZE;
    }
}

// =============================================================================
//  UPDATE THEREMIN — chord timing a melodický hlas
// =============================================================================
void AudioEngine::updateTheremin(float, float, float, float, float, float)
{
    if (!m_isInitialized) return;

    auto now = std::chrono::steady_clock::now();

    // ─────────────────────────────────────────────────────────────────────────
    //  DÉLKA AKORDŮ: přerozdělena k rychlejšímu střídání
    //
    //  DŘÍVE: 25% quick(4–8s) / 40% medium(9–15s) / 35% long(16–24s)
    //         → průměr ≈ 13s, PLUS hlasy nestihly přeladit (bug slew)
    //
    //  NYNÍ:  40% quick(3–7s) / 40% medium(7–13s) / 20% long(13–20s)
    //         → průměr ≈ 9s, A hlasy se teď přeladí za 1–3s = slyšíš vše
    // ─────────────────────────────────────────────────────────────────────────
    float elapsed = std::chrono::duration<float>(now - m_lastChordTime).count();
    if (elapsed >= m_chordDuration) {
        generateNextChord();
        m_lastChordTime = now;

        int roll = rand() % 100;
        if      (roll < 40) m_chordDuration = 3.0f  + (rand() % 40) / 10.0f;  // 3–7s
        else if (roll < 80) m_chordDuration = 7.0f  + (rand() % 60) / 10.0f;  // 7–13s
        else                m_chordDuration = 13.0f + (rand() % 70) / 10.0f;  // 13–20s
    }

    // Melodický hlas: přeladí se každých 2–6 s uvnitř akordu
    float mElapsed = std::chrono::duration<float>(now - m_lastMelodyTime).count();
    if (mElapsed >= m_melodyDuration) {
        m_lastMelodyTime = now;
        m_melodyDuration = 2.0f + (rand() % 40) / 10.0f; // 2–6s

        const int* s = CHORD_SHAPES[m_curShapeIdx];
        int pool[] = {
            m_curRoot + s[4],
            m_curRoot + s[4] + 7,
            m_curRoot + s[3] + 12,
            m_curRoot + s[2] + 12,
            m_curRoot + s[4] - 7,
            m_curRoot + s[3] + 5,
        };
        m_targetFreqs[11] = midiToFreq((float)pool[rand() % 6]);
    }
}

// =============================================================================
//  INIT
// =============================================================================
bool AudioEngine::init()
{
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format   = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate        = 48000;
    cfg.dataCallback      = data_callback;
    cfg.pUserData         = this;

    if (ma_device_init(NULL, &cfg, &m_device) != MA_SUCCESS) {
        std::cerr << "[AudioEngine] Nelze inicializovat audio.\n";
        return false;
    }

    m_delayBufL.assign(DELAY_SIZE, 0.0f);
    m_delayBufR.assign(DELAY_SIZE, 0.0f);
    m_lastChordTime  = std::chrono::steady_clock::now();
    m_lastMelodyTime = std::chrono::steady_clock::now();
    generateNextChord();

    for (int i = 0; i < 12; ++i) {
        m_mixBuffers[i].resize(48000 * 2, 0.0f);
        m_currentFreqs[i] = m_targetFreqs[i];
        m_currentVols[i]  = 0.0f;

        ma_waveform_type type = ma_waveform_type_sawtooth;
        if (i <= 1) type = ma_waveform_type_triangle;
        if (i >= 9) type = ma_waveform_type_sine;

        ma_waveform_config wc = ma_waveform_config_init(
            m_device.playback.format, m_device.playback.channels,
            m_device.sampleRate, type, 0.0, m_targetFreqs[i]);
        ma_waveform_init(&wc, &m_voices[i]);
    }

    m_chordDuration = 7.0f + (rand() % 60) / 10.0f; // první akord 7–13s

    ma_device_start(&m_device);
    m_isInitialized = true;
    return true;
}

AudioEngine::~AudioEngine()
{
    if (m_isInitialized) ma_device_uninit(&m_device);
}