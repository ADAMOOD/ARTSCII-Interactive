#include "audio/AudioEngine.h"
#include <algorithm>
#include <cmath>
#include <iostream>

// =============================================================================
//  LYDICKÁ STUPNICE  C1 – F#4  (32 Hz → 370 Hz)
//  Tón se nyní vybírá podle VÝŠKY pohybu v obraze:
//    kopání nohama dole → C1/C2 (hluboke tóny)
//    pohyb rukou uprostřed → C3/D3
//    zvednuté ruce nahoře → E4/F#4 (vysoké tóny)
// =============================================================================
static const float LYDIAN_SCALE[] = {
    32.70f, 36.71f, 41.20f, 46.25f, 49.00f, 55.00f, 61.74f,   // C1–B1
    65.41f, 73.42f, 82.41f, 92.50f, 98.00f,110.00f,123.47f,   // C2–B2
   130.81f,146.83f,164.81f,185.00f,196.00f,220.00f,246.94f,   // C3–B3
   261.63f,293.66f,329.63f,369.99f,                            // C4–F#4
};
static const int SCALE_SIZE = 25;

// =============================================================================
//  12 HLASŮ
//  Shimmer SNÍŽEN z 4.0× na 2.0× → místo pisklavého aliasu teplá oktáva.
//  Beating 1.99 vs 2.01 vytváří jemný ~2Hz chvějivý efekt (shoegaze shimmer).
// =============================================================================
static const float VOICE_RATIOS[12] = {
    0.250f,   //  0: Sub Bass         (Triangle) — řízen bottomMotion (nohy)
    0.500f,   //  1: Bass             (Triangle) — řízen bottomMotion
    0.985f,   //  2: Základ –         (Sawtooth) — řízen midMotion (trup)
    1.000f,   //  3: Základ           (Sawtooth)
    1.015f,   //  4: Základ +         (Sawtooth)
    1.493f,   //  5: Kvinta –         (Sawtooth)
    1.510f,   //  6: Kvinta +         (Sawtooth)
    1.875f,   //  7: Maj7             (Sawtooth)
    2.000f,   //  8: Oktáva           (Sine)
    2.250f,   //  9: Nóna             (Sine)
    1.990f,   // 10: Shimmer Low      (Sine) — řízen topMotion (ruce nahoře)
    2.010f,   // 11: Shimmer High     (Sine) — beating ~base*0.02 Hz
};

void AudioEngine::data_callback(ma_device* pDevice, void* pOutput,
                                  const void* /*pInput*/, ma_uint32 frameCount)
{
    AudioEngine* e = static_cast<AudioEngine*>(pDevice->pUserData);

    // ------------------------------------------------------------------
    // SLEW LIMITERY  (asymetrické – rychlé otevření, pomalé zavření)
    // ------------------------------------------------------------------
    {
        float d = e->m_targetCutoff - e->m_currentCutoff;
        e->m_currentCutoff += d * ((d > 0) ? 0.06f : 0.015f);
    }
    {
        float d = e->m_targetShimmer - e->m_currentShimmer;
        e->m_currentShimmer += d * ((d > 0) ? 0.003f : 0.0008f); // katedrální dozvuk
    }
    e->m_currentFreq    += (e->m_targetFreq    - e->m_currentFreq)    * 0.004f;
    e->m_currentVolume  += (e->m_targetVolume  - e->m_currentVolume)  * 0.003f;
    e->m_currentDistort += (e->m_targetDistort - e->m_currentDistort) * 0.04f; // rychlá odezva na nohy
    e->m_currentWidth   += (e->m_targetWidth   - e->m_currentWidth)   * 0.005f;

    const double dt = static_cast<double>(frameCount) / 48000.0;

    // ------------------------------------------------------------------
    // AMPLITUDY 12 HLASŮ  – tři oddělené pohybové zóny:
    //   m_currentDistort = bottomMotion (nohy/chodidla)
    //   m_currentVolume  = midMotion    (trup/paže)
    //   m_currentShimmer = topMotion    (ruce nahoře)
    // ------------------------------------------------------------------
    const float droneFloor = 0.035f; // instalace nikdy zcela neutichne

    for (int i = 0; i < 12; ++i)
    {
        ma_waveform_set_frequency(&e->m_voices[i],
            static_cast<double>(e->m_currentFreq * VOICE_RATIOS[i]));

        // LFO: rychlost se mění s pohybem (klid = pomalé, tanec = živé)
        float lfoRate = (0.04f + i * 0.02f) + e->m_currentCutoff * 0.25f;
        float lfo1 = sinf(static_cast<float>(e->m_timeEngine) * lfoRate);
        float lfo2 = sinf(static_cast<float>(e->m_timeEngine) * lfoRate * 1.618f) * 0.3f;
        float lfo  = 0.5f + 0.4f * (lfo1 + lfo2); // 0.1 – 0.9

        float amp = 0.0f;

        if (i <= 1)
        {
            // SUB-BASS + BASS: pohyb dole (kopání, chůze) = basy se probouzí
            // Garantovaný základní dron i v klidu (droneFloor)
            float bass = std::max(e->m_currentDistort, droneFloor * 0.8f);
            amp = 0.035f + bass * 0.35f;
        }
        else if (i >= 10)
        {
            // SHIMMER (hlasy 10–11): pohyb nahoře (ruce) = teplá oktáva
            // Velmi nízký základ – slyšíš je jen když zvednete ruce
            float shim = std::max(e->m_currentShimmer, droneFloor * 0.3f);
            amp = 0.010f + shim * 0.28f;
        }
        else
        {
            // STŘEDNÍ HLASY (2–9): pohyb trupu/paží = bohatá harmonická vrstva
            float mid = std::max(e->m_currentVolume, droneFloor * 0.6f);
            amp = mid * (0.60f + lfo * 0.40f) * 0.18f;
        }

        ma_waveform_set_amplitude(&e->m_voices[i], static_cast<double>(amp));
    }
    e->m_timeEngine += dt;

    // Mix všech hlasů
    float* pOut = static_cast<float*>(pOutput);
    ma_waveform_read_pcm_frames(&e->m_voices[0], pOut, frameCount, NULL);
    for (int i = 1; i < 12; ++i)
        ma_waveform_read_pcm_frames(&e->m_voices[i],
                                    e->m_mixBuffers[i].data(), frameCount, NULL);

    // ------------------------------------------------------------------
    // PER-SAMPLE: soft-clip → LPF → reverb → stereo width → limiter
    //
    // LPF range: 0.012 (klid, ~90Hz cutoff) → 0.052 (pohyb, ~400Hz)
    // Sawtooth harmoniky zůstávají VŽDY muffled, nikdy nebude "čistý"
    // ------------------------------------------------------------------
    const float fc     = 0.012f + e->m_currentCutoff * 0.040f;
    const float revFB  = 0.82f  + e->m_currentShimmer * 0.12f; // max 0.94
    const float revMix = 0.62f  + e->m_currentShimmer * 0.33f; // vždy hodně reverbu

    for (int ci = 0; ci < 4; ++ci)
        e->m_comb[ci].feedback = revFB;

    const float distDrive = e->m_currentDistort * 0.45f;

    for (ma_uint32 n = 0; n < frameCount; ++n)
    {
        float rawL = pOut[n * 2];
        float rawR = pOut[n * 2 + 1];
        for (int i = 1; i < 12; ++i) {
            rawL += e->m_mixBuffers[i][n * 2];
            rawR += e->m_mixBuffers[i][n * 2 + 1];
        }

        // Soft-clip (basy při pohybu nohama)
        if (distDrive > 0.01f) {
            rawL = softClip(rawL, distDrive);
            rawR = softClip(rawR, distDrive);
        }

        // 2-pole Moog LPF
        e->m_lpf1_L += fc * (rawL - e->m_lpf1_L);
        e->m_lpf2_L += fc * (e->m_lpf1_L - e->m_lpf2_L);
        e->m_lpf1_R += fc * (rawR - e->m_lpf1_R);
        e->m_lpf2_R += fc * (e->m_lpf1_R - e->m_lpf2_R);
        float dryL = e->m_lpf2_L;
        float dryR = e->m_lpf2_R;

        // Freeverb reverb
        float revL = 0.0f, revR = 0.0f;
        for (int ci = 0; ci < 4; ++ci) {
            revL += e->m_comb[ci].processL(dryL * 0.015f);
            revR += e->m_comb[ci].processR(dryR * 0.015f);
        }
        revL = e->m_ap[0].processL(revL);
        revL = e->m_ap[1].processL(revL);
        revR = e->m_ap[0].processR(revR);
        revR = e->m_ap[1].processR(revR);

        float outL = dryL + revL * revMix;
        float outR = dryR + revR * revMix;

        // Mid/Side stereo width
        float w    = 1.0f + e->m_currentWidth * 2.0f;
        float mid  = (outL + outR) * 0.5f;
        float side = (outL - outR) * 0.5f;
        outL = mid + side * w;
        outR = mid - side * w;

        // Safety limiter
        outL = tanhf(outL * 1.2f) * 0.85f;
        outR = tanhf(outR * 1.2f) * 0.85f;

        pOut[n * 2]     = outL;
        pOut[n * 2 + 1] = outR;
    }
}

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

    // Freeverb comb filtry (48 kHz délky, L a R záměrně různé pro stereo)
    const int combL[4] = {1215, 1390, 1548, 1695};
    const int combR[4] = {1238, 1413, 1571, 1718};
    for (int i = 0; i < 4; ++i) m_comb[i].init(combL[i], combR[i]);
    m_ap[0].init(605, 605);
    m_ap[1].init(480, 480);

    // Hlasy: Triangle pro sub/bas (teplo), Sawtooth pro střed, Sine pro shimmer
    for (int i = 0; i < 12; ++i)
    {
        m_mixBuffers[i].resize(48000 * 2, 0.0f);
        ma_waveform_type type = ma_waveform_type_sawtooth;
        if (i <= 1) type = ma_waveform_type_triangle;
        if (i >= 8) type = ma_waveform_type_sine;

        // Výchozí frekvence: A2 = 110 Hz (hluboký ambientní drone)
        ma_waveform_config wcfg = ma_waveform_config_init(
            m_device.playback.format, m_device.playback.channels,
            m_device.sampleRate, type, 0.0, 110.0
        );
        ma_waveform_init(&wcfg, &m_voices[i]);
    }

    m_targetFreq = 110.0f;
    m_currentFreq = 110.0f;

    ma_device_start(&m_device);
    m_isInitialized = true;
    return true;
}

AudioEngine::~AudioEngine()
{
    if (m_isInitialized) ma_device_uninit(&m_device);
}

void AudioEngine::updateTheremin(float pitchRatio,    float melodyVolume,
                                   float shimmerVolume, float distortVolume,
                                   float motionRatio,   float stereoWidth)
{
    if (!m_isInitialized) return;

    int noteIndex = static_cast<int>(pitchRatio * (SCALE_SIZE - 1));
    m_targetFreq  = LYDIAN_SCALE[std::clamp(noteIndex, 0, SCALE_SIZE - 1)];

    // Volume s drone floor
    m_targetVolume  = std::max(melodyVolume,  0.035f);
    m_targetShimmer = shimmerVolume;
    m_targetDistort = distortVolume;
    m_targetCutoff  = motionRatio;
    m_targetWidth   = stereoWidth;
}