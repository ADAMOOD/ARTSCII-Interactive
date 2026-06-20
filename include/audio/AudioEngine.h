#pragma once
#include "audio/miniaudio.h"
#include <vector>
#include <cmath>

// =============================================================================
//  COMB FILTER  – základ Freeverb-style reverbu
//  Paralelně zapojené comb filtry dávají hustotu a "tělnatost" dozvuku.
//  L a R kanály mají záměrně různé délky → přirozený stereo spread.
// =============================================================================
struct CombFilter
{
    std::vector<float> bufL, bufR;
    int   idxL     = 0,    idxR     = 0;
    float dampL    = 0.0f, dampR    = 0.0f; // LPF stav ve zpětné vazbě
    float feedback = 0.84f;  // ovladatelné zvenku (shimmer mění délku dozvuku)
    float damp     = 0.20f;  // HF tlumení: analogové teplo, ne digitální ping

    void init(int sizeL, int sizeR)
    {
        bufL.assign(sizeL, 0.0f);
        bufR.assign(sizeR, 0.0f);
    }

    float processL(float in)
    {
        float out      = bufL[idxL];
        float filtered = out * (1.0f - damp) + dampL * damp;
        dampL          = filtered;
        bufL[idxL]     = in + filtered * feedback;
        idxL           = (idxL + 1 >= static_cast<int>(bufL.size())) ? 0 : idxL + 1;
        return out;
    }

    float processR(float in)
    {
        float out      = bufR[idxR];
        float filtered = out * (1.0f - damp) + dampR * damp;
        dampR          = filtered;
        bufR[idxR]     = in + filtered * feedback;
        idxR           = (idxR + 1 >= static_cast<int>(bufR.size())) ? 0 : idxR + 1;
        return out;
    }
};

// =============================================================================
//  ALL-PASS FILTER  – difúzní vrstva Freeverb-style reverbu
//  Rozmazává hrany dozvuku, výsledek zní jako skutečný prostor.
// =============================================================================
struct AllpassFilter
{
    std::vector<float> bufL, bufR;
    int   idxL     = 0,    idxR     = 0;
    float feedback = 0.5f;

    void init(int sizeL, int sizeR)
    {
        bufL.assign(sizeL, 0.0f);
        bufR.assign(sizeR, 0.0f);
    }

    float processL(float in)
    {
        float bufOut = bufL[idxL];
        float out    = -in + bufOut;
        bufL[idxL]   = in + bufOut * feedback;
        idxL         = (idxL + 1 >= static_cast<int>(bufL.size())) ? 0 : idxL + 1;
        return out;
    }

    float processR(float in)
    {
        float bufOut = bufR[idxR];
        float out    = -in + bufOut;
        bufR[idxR]   = in + bufOut * feedback;
        idxR         = (idxR + 1 >= static_cast<int>(bufR.size())) ? 0 : idxR + 1;
        return out;
    }
};

// =============================================================================
//  AUDIO ENGINE
// =============================================================================
/**
 * @class AudioEngine
 * @brief Real-time 12-hlasový ambientní syntezátor pro ASCII art instalaci.
 *
 * @details
 * Generuje "Wall of Sound" inspirovaný Sigur Rós / Slowdive:
 *  - Triangle vlny pro sub-bass a bass (teplo)
 *  - Sawtooth vlny pro střední harmonie (filtrované na hedvábné smyčce)
 *  - Sine vlny pro shimmer (oktávy a nóny)
 *
 * Signálový řetězec (per-sample):
 *   mix 12 hlasů → tanh soft-clip → 2-pole Moog LPF → Freeverb reverb → M/S stereo
 *
 * Všechny parametry mají slew limitery → žádné skoky, vše "pluje".
 * Pohyb (motionRatio) otevírá LPF filtr, roztažené ruce (stereoWidth)
 * otvírají stereo pole a prodlužují reverb.
 * Tichá scéna = tichý drone, nikdy absolutní ticho.
 */
class AudioEngine
{
private:
    ma_device m_device;

    static const int NUM_VOICES = 12;
    ma_waveform        m_voices[NUM_VOICES];
    std::vector<float> m_mixBuffers[NUM_VOICES];
    bool               m_isInitialized = false;

    // --- Cílové hodnoty (zapisuje hlavní vlákno) ---
    float m_targetFreq    = 130.81f;
    float m_targetVolume  = 0.0f;
    float m_targetShimmer = 0.0f;
    float m_targetDistort = 0.0f;
    float m_targetCutoff  = 0.0f;
    float m_targetWidth   = 0.0f;

    // --- Aktuální hodnoty (slew-limited, pouze v audio callbacku) ---
    float m_currentFreq    = 130.81f;
    float m_currentVolume  = 0.0f;
    float m_currentShimmer = 0.0f;
    float m_currentDistort = 0.0f;
    float m_currentCutoff  = 0.0f;
    float m_currentWidth   = 0.0f;

    double m_timeEngine = 0.0;

    // --- 2-pole Moog-style low-pass filter ---
    float m_lpf1_L = 0.0f, m_lpf2_L = 0.0f;
    float m_lpf1_R = 0.0f, m_lpf2_R = 0.0f;

    // --- Freeverb-style stereo reverb (4 comb + 2 allpass) ---
    CombFilter    m_comb[4];
    AllpassFilter m_ap[2];

    static void data_callback(ma_device* pDevice, void* pOutput,
                               const void* pInput, ma_uint32 frameCount);

    /**
     * @brief tanh soft-clip waveshaper pro analogové zkreslení.
     * @param x    Vstupní vzorek.
     * @param drive Intenzita 0–1 (basy se "lepí", high-end zmizí).
     * @return     Zkreslený vzorek normalizovaný na ±1.
     */
    static float softClip(float x, float drive)
    {
        return tanhf(x * (1.0f + drive * 5.0f)) / (1.0f + drive * 0.5f);
    }

public:
    AudioEngine()  = default;
    ~AudioEngine();

    /**
     * @brief Inicializuje audio zařízení, hlasy a reverb buffery.
     * @return true při úspěchu.
     */
    bool init();

    /**
     * @brief Předá výsledky vizuální analýzy ASCII bufferu do syntezátoru.
     *
     * @param pitchRatio    0–1  Nejvyšší bod v obraze → index v Lydické stupnici.
     * @param melodyVolume  0–1  Podíl edge znaků  → hlasitost harmonické vrstvy.
     * @param shimmerVolume 0–1  Rozpažení + filler znaky → délka a výška reverbu.
     * @param distortVolume 0–1  Podíl hmotných znaků (@,#) → bas + zkreslení.
     * @param motionRatio   0–1  Podíl změněných pixelů → otevření LPF filtru.
     * @param stereoWidth   0–1  Fyzické rozpažení rukou → šíře stereo pole.
     */
    void updateTheremin(float pitchRatio, float melodyVolume, float shimmerVolume,
                        float distortVolume, float motionRatio, float stereoWidth);
};