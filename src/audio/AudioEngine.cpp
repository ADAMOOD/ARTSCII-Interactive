#include "audio/AudioEngine.h"
#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstdlib>

float AudioEngine::midiToFreq(float m) {
    return 440.0f * std::pow(2.0f, (m - 69.0f) / 12.0f);
}

// =============================================================================
//  16 AKORDOVÝCH TVARŮ
// =============================================================================
static const int CHORD_SHAPES[16][5] = {
    { 4,  7, 11, 14, 19},  // Maj9
    { 4,  7, 11, 14, 21},  // Maj13
    { 4,  7,  9, 14, 21},  // Maj6/9
    { 4,  7, 11, 18, 21},  // Maj9/11
    { 3,  7, 10, 14, 17},  // Min9/11   — Sigur Rós
    { 3,  7, 10, 17, 22},  // Min11+
    { 3,  7,  9, 14, 17},  // Min6/9
    { 3,  7, 10, 14, 21},  // Min9/13
    { 2,  7, 14, 19, 21},  // Sus2+     — Hoppipolla
    { 5,  7, 14, 17, 22},  // Sus4+     — anthem
    { 2,  7, 11, 14, 19},  // Sus2/Maj7
    { 5,  7, 10, 14, 19},  // Sus4/Min7
    { 2,  6,  9, 14, 21},  // Lydian
    { 3,  7, 10, 15, 19},  // Dorian
    { 4,  7,  9, 14, 18},  // Mixolydian
    { 3,  6, 10, 14, 20},  // Half-dim9
};

static const int ROOT_NOTES[] = {38, 40, 41, 43, 45, 47, 48, 50};

// =============================================================================
//  GENERÁTOR AKORDŮ + TEXTURE MODE
// =============================================================================
void AudioEngine::generateNextChord()
{
    if (rand() % 100 >= 40)
        m_curRoot = ROOT_NOTES[rand() % 8];

    m_curShapeIdx = rand() % 16;
    const int* s  = CHORD_SHAPES[m_curShapeIdx];

    // Frekvence hlasů — stejné pro všechny módy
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
    int pool[] = {m_curRoot+s[4], m_curRoot+s[3]+7, m_curRoot+24, m_curRoot+s[2]+12};
    m_targetFreqs[11] = midiToFreq(pool[rand() % 4]);

    // =========================================================================
    //  TEXTURE MODE — charakter celého zvuku
    //
    //  FULL (50%):      Sigur Rós — plné smyčce, vše v rovnováze
    //  CELESTIAL (25%): Brian Eno / Aphex Twin — basy skoro zmizí, jen výšky
    //  SPARSE (15%):    Radiohead ambient — jen root+kvinta+shimmer, ticho mluví
    //  GRITTY (10%):    My Bloody Valentine — tremolo, otevřený filtr, šum
    // =========================================================================
    int modeRoll = rand() % 100;

    if (modeRoll < 50) {
        // ── FULL ─────────────────────────────────────────────────────────────
        m_textureMode = TextureMode::FULL;
        m_targetVols[0] = 0.22f; m_targetVols[1] = 0.20f;
        m_targetVols[2] = 0.14f; m_targetVols[3] = 0.09f;
        m_targetVols[4] = 0.08f; m_targetVols[5] = 0.08f;
        m_targetVols[6] = 0.07f; m_targetVols[7] = 0.07f;
        m_targetVols[8] = 0.06f; m_targetVols[9] = 0.06f;
        m_targetVols[10]= 0.05f; m_targetVols[11]= 0.07f;
        m_filterTarget  = 0.048f + (rand()%15)/1000.0f; // 0.048–0.063
        m_echoWetTarget = 0.12f + (rand()%15)/100.0f;   // 0.12–0.27
        // LFO: normální organické dýchání
        for (int i = 0; i < 12; i++) m_lfoSpeeds[i] = 0.05f + i * 0.013f;

    } else if (modeRoll < 75) {
        // ── CELESTIAL ────────────────────────────────────────────────────────
        // Basy skoro zmizí — zůstanou jen čisté výšky a shimmer.
        // Jako Aphex Twin "Rhubarb" nebo Brian Eno "Discreet Music".
        // Paradox: bez basů to zní mnohem větší a nekonečnější.
        m_textureMode = TextureMode::CELESTIAL;
        m_targetVols[0] = 0.02f; m_targetVols[1] = 0.02f;  // sub-bas: skoro nic
        m_targetVols[2] = 0.03f; m_targetVols[3] = 0.02f;  // bas: šepot
        m_targetVols[4] = 0.04f; m_targetVols[5] = 0.04f;  // střed: jemný
        m_targetVols[6] = 0.04f; m_targetVols[7] = 0.04f;
        m_targetVols[8] = 0.05f; m_targetVols[9] = 0.13f;  // výšky: dominantní
        m_targetVols[10]= 0.12f; m_targetVols[11]= 0.15f;  // shimmer: zpívá
        m_filterTarget  = 0.068f; // otevřenější = více vzdušný přechod
        m_echoWetTarget = 0.45f;  // hodně echa — prázdný prostor mezi výškami
        // Výšky dýchají rychleji, bas skoro nehybný
        for (int i = 0;  i < 8;  i++) m_lfoSpeeds[i] = 0.03f + i * 0.007f;
        for (int i = 8;  i < 12; i++) m_lfoSpeeds[i] = 0.18f + (i-8) * 0.09f;

    } else if (modeRoll < 90) {
        // ── SPARSE ───────────────────────────────────────────────────────────
        // Jen 5 hlasů ze 12 — root, kvinta, melodie, shimmer.
        // Zbytek úplně ztichne. Ticho je součást hudby (Radiohead).
        m_textureMode = TextureMode::SPARSE;
        m_targetVols[0] = 0.16f; m_targetVols[1] = 0.14f;  // bas zůstane silný
        m_targetVols[2] = 0.08f; m_targetVols[3] = 0.00f;  // jen root, ne barva
        m_targetVols[4] = 0.06f; m_targetVols[5] = 0.00f;  // fundamentál
        m_targetVols[6] = 0.00f; m_targetVols[7] = 0.00f;  // střed: ticho
        m_targetVols[8] = 0.00f; m_targetVols[9] = 0.09f;  // oktáva výšky
        m_targetVols[10]= 0.08f; m_targetVols[11]= 0.10f;  // shimmer + melodie
        m_filterTarget  = 0.028f; // velmi tmavé — melancholická tma
        m_echoWetTarget = 0.58f;  // echo vyplňuje ticho po ztišených hlasech
        for (int i = 0; i < 12; i++) m_lfoSpeeds[i] = 0.022f + i * 0.004f; // nejpomalejší

    } else {
        // ── GRITTY ───────────────────────────────────────────────────────────
        // My Bloody Valentine efekt: tremolo na středních hlasech.
        // Pomalé amplitudové kolísání (0.3–0.6 Hz) = "wahání" jako trsátko.
        // Otevřenější filtr = slyšíš harmoniky sawtooth vlny.
        m_textureMode = TextureMode::GRITTY;
        m_targetVols[0] = 0.20f; m_targetVols[1] = 0.18f;
        m_targetVols[2] = 0.12f; m_targetVols[3] = 0.09f;
        m_targetVols[4] = 0.09f; m_targetVols[5] = 0.08f;
        m_targetVols[6] = 0.08f; m_targetVols[7] = 0.07f;
        m_targetVols[8] = 0.07f; m_targetVols[9] = 0.06f;
        m_targetVols[10]= 0.06f; m_targetVols[11]= 0.07f;
        m_filterTarget  = 0.088f; // otevřený filtr = slyšíš harmoniky = grit
        m_echoWetTarget = 0.22f;
        // TREMOLO: bas klidný, střed kolísá, výšky mírné flutter
        m_lfoSpeeds[0] = 0.05f;  m_lfoSpeeds[1] = 0.06f;  // bas: klidný
        m_lfoSpeeds[2] = 0.38f;  m_lfoSpeeds[3] = 0.45f;  // TREMOLO střed
        m_lfoSpeeds[4] = 0.55f;  m_lfoSpeeds[5] = 0.48f;  // TREMOLO
        m_lfoSpeeds[6] = 0.32f;  m_lfoSpeeds[7] = 0.41f;  // TREMOLO
        m_lfoSpeeds[8] = 0.18f;  m_lfoSpeeds[9] = 0.12f;  // výšky: flutter
        m_lfoSpeeds[10]= 0.09f;  m_lfoSpeeds[11]= 0.15f;
    }
}

// =============================================================================
//  AUDIO CALLBACK
// =============================================================================
void AudioEngine::data_callback(ma_device* pDevice, void* pOutput,
                                  const void* /*pInput*/, ma_uint32 frameCount)
{
    AudioEngine* e = (AudioEngine*)pDevice->pUserData;
    e->m_timeEngine += (double)frameCount / 48000.0;

    // Slew limitery frekvencí (různé rychlosti = hlasy se přelívají postupně)
    static const float FREQ_SLEW[12] = {
        0.08f, 0.08f, 0.05f, 0.04f,
        0.03f, 0.03f, 0.025f, 0.025f,
        0.018f, 0.015f, 0.010f, 0.020f,
    };

    for (int i = 0; i < 12; ++i) {
        e->m_currentFreqs[i] += (e->m_targetFreqs[i] - e->m_currentFreqs[i]) * FREQ_SLEW[i];
        e->m_currentVols[i]  += (e->m_targetVols[i]  - e->m_currentVols[i])  * 0.012f;
    }

    // Slew pro filtr a echo wet (pomalé = hladký přechod mezi módy)
    e->m_filterCur   += (e->m_filterTarget   - e->m_filterCur)   * 0.006f;
    e->m_echoWetCur  += (e->m_echoWetTarget  - e->m_echoWetCur)  * 0.008f;

    // LFO + amplitudy: každý hlas používá SVOU rychlost z textureMode
    for (int i = 0; i < 12; ++i) {
        float lfo1 = sinf((float)e->m_timeEngine * e->m_lfoSpeeds[i]);
        float lfo2 = sinf((float)e->m_timeEngine * e->m_lfoSpeeds[i] * 1.618f) * 0.25f;
        float lfo  = 0.70f + 0.30f * (lfo1 + lfo2);

        ma_waveform_set_frequency(&e->m_voices[i], e->m_currentFreqs[i]);
        ma_waveform_set_amplitude(&e->m_voices[i], (double)(e->m_currentVols[i] * lfo));
    }

    // Mix hlasů
    float* pOut = (float*)pOutput;
    ma_waveform_read_pcm_frames(&e->m_voices[0], pOut, frameCount, NULL);
    for (int i = 1; i < 12; ++i)
        ma_waveform_read_pcm_frames(&e->m_voices[i], e->m_mixBuffers[i].data(), frameCount, NULL);

    // LPF s pomalým LFO pohybem (m_filterCur = nastavuje textureMode)
    float filterLFO = e->m_filterCur + 0.010f * sinf((float)e->m_timeEngine * 0.07f);

    for (ma_uint32 n = 0; n < frameCount; ++n) {
        ma_uint32 si = n * 2;
        float rawL = pOut[si], rawR = pOut[si + 1];

        for (int v = 1; v < 12; ++v) {
            float pan = (v % 2 == 0) ? 0.25f : 0.85f;
            rawL += e->m_mixBuffers[v][si]     * (1.0f - pan);
            rawR += e->m_mixBuffers[v][si + 1] * pan;
        }

        // 2-pole Moog LPF
        e->m_lpf1_L += filterLFO * (rawL - e->m_lpf1_L);
        e->m_lpf2_L += filterLFO * (e->m_lpf1_L - e->m_lpf2_L);
        e->m_lpf1_R += filterLFO * (rawR - e->m_lpf1_R);
        e->m_lpf2_R += filterLFO * (e->m_lpf1_R - e->m_lpf2_R);
        float dryL = e->m_lpf2_L;
        float dryR = e->m_lpf2_R;

        // ─────────────────────────────────────────────────────────────────────
        //  PING-PONG ECHO  (shoegaze klasika)
        //
        //  L kanál čte odraz po 0.3s, R kanál čte odraz po 0.6s.
        //  Navíc si navzájem přehazují signál (cross-feed) → zvuk "skáče" L→R→L
        //  Hlasitost echa se mění s textureMode (CELESTIAL = hodně, FULL = méně)
        // ─────────────────────────────────────────────────────────────────────
        int eRL = (e->m_echoIdx - ECHO_TAP_L + ECHO_SIZE) % ECHO_SIZE;
        int eRR = (e->m_echoIdx - ECHO_TAP_R + ECHO_SIZE) % ECHO_SIZE;
        float echoL = e->m_echoBufL[eRL];
        float echoR = e->m_echoBufR[eRR];

        // Cross-ping: L čte z R bufferu a naopak → ping-pong mezi kanály
        e->m_echoBufL[e->m_echoIdx] = dryL + echoR * 0.55f;
        e->m_echoBufR[e->m_echoIdx] = dryR + echoL * 0.55f;
        float echoMixL = dryL + echoL * e->m_echoWetCur;
        float echoMixR = dryR + echoR * e->m_echoWetCur;
        e->m_echoIdx = (e->m_echoIdx + 1) % ECHO_SIZE;

        // ─────────────────────────────────────────────────────────────────────
        //  KATEDRÁLNÍ REVERB (echoMix → reverb → výstup)
        // ─────────────────────────────────────────────────────────────────────
        int chorus = (int)(sinf((float)e->m_timeEngine * 0.4f) * 60.0f);
        int rIdxL  = (e->m_delayWriteIdx - DELAY_L + DELAY_SIZE + chorus)  % DELAY_SIZE;
        int rIdxR  = (e->m_delayWriteIdx - DELAY_R + DELAY_SIZE - chorus)  % DELAY_SIZE;

        float wetL = e->m_delayBufL[rIdxL];
        float wetR = e->m_delayBufR[rIdxR];
        float cL   = wetL * 0.85f + wetR * 0.15f;
        float cR   = wetR * 0.85f + wetL * 0.15f;

        e->m_delayBufL[e->m_delayWriteIdx] = std::tanh(echoMixL + cL * 0.82f);
        e->m_delayBufR[e->m_delayWriteIdx] = std::tanh(echoMixR + cR * 0.82f);

        pOut[si]     = std::tanh(echoMixL * 0.55f + cL * 0.95f);
        pOut[si + 1] = std::tanh(echoMixR * 0.55f + cR * 0.95f);

        e->m_delayWriteIdx = (e->m_delayWriteIdx + 1) % DELAY_SIZE;
    }
}

// =============================================================================
//  UPDATE + CHORD TIMING
// =============================================================================
void AudioEngine::updateTheremin(float, float, float, float, float, float)
{
    if (!m_isInitialized) return;

    auto now = std::chrono::steady_clock::now();
    float elapsed = std::chrono::duration<float>(now - m_lastChordTime).count();
    if (elapsed >= m_chordDuration) {
        generateNextChord();
        m_lastChordTime = now;
        int roll = rand() % 100;
        if      (roll < 40) m_chordDuration = 3.0f  + (rand() % 40) / 10.0f;
        else if (roll < 80) m_chordDuration = 7.0f  + (rand() % 60) / 10.0f;
        else                m_chordDuration = 13.0f + (rand() % 70) / 10.0f;
    }

    // Melodický hlas se přeladí každých 2–6 s
    float mElapsed = std::chrono::duration<float>(now - m_lastMelodyTime).count();
    if (mElapsed >= m_melodyDuration) {
        m_lastMelodyTime = now;
        m_melodyDuration = 2.0f + (rand() % 40) / 10.0f;
        const int* s = CHORD_SHAPES[m_curShapeIdx];
        int pool[] = {
            m_curRoot + s[4],       m_curRoot + s[4] + 7,
            m_curRoot + s[3] + 12, m_curRoot + s[2] + 12,
            m_curRoot + s[4] - 7,  m_curRoot + s[3] + 5,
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
    m_echoBufL.assign(ECHO_SIZE, 0.0f);
    m_echoBufR.assign(ECHO_SIZE, 0.0f);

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

    m_chordDuration = 9.0f + (rand() % 60) / 10.0f;
    ma_device_start(&m_device);
    m_isInitialized = true;
    return true;
}

AudioEngine::~AudioEngine()
{
    if (m_isInitialized) ma_device_uninit(&m_device);
}