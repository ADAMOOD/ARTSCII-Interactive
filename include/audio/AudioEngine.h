#pragma once
#include "audio/miniaudio.h"
#include <vector>
#include <chrono>
#include <atomic>

class AudioEngine
{
private:
    ma_device m_device;

    static const int NUM_VOICES = 12;
    ma_waveform        m_voices[NUM_VOICES];
    std::vector<float> m_mixBuffers[NUM_VOICES];
    bool               m_isInitialized = false;

    // ── Generátor akordů ─────────────────────────────────────────────────
    std::chrono::steady_clock::time_point m_lastChordTime;
    std::chrono::steady_clock::time_point m_lastMelodyTime;
    float m_chordDuration  = 0.0f;
    float m_melodyDuration = 5.0f;
    int   m_curRoot        = 45;
    int   m_curShapeIdx    = 0;

    float m_targetFreqs[NUM_VOICES]  = {};
    float m_currentFreqs[NUM_VOICES] = {};
    float m_targetVols[NUM_VOICES]   = {};
    float m_currentVols[NUM_VOICES]  = {};

    double m_timeEngine = 0.0;

    // ── Low-Pass filtr (cíl se mění per textureMode) ─────────────────────
    float m_filterTarget = 0.048f;
    float m_filterCur    = 0.048f;
    float m_lpf1_L = 0.0f, m_lpf2_L = 0.0f;
    float m_lpf1_R = 0.0f, m_lpf2_R = 0.0f;

    // ── TextureMode — duše zvuku ──────────────────────────────────────────
    // Každý akord dostane náhodný mód, který změní karakter zvuku.
    enum class TextureMode {
        FULL,       // Sigur Rós: plné smyčce, bas+střed+výšky, vše spolu
        CELESTIAL,  // Brian Eno / Aphex Twin Rhubarb: basy zmizí, jen čisté výšky
        SPARSE,     // Radiohead slow: jen root+kvinta+shimmer, hodně prostoru
        GRITTY,     // My Bloody Valentine: tremolo na středních hlasech, otevřený filtr
    };
    TextureMode m_textureMode = TextureMode::FULL;

    // Per-voice LFO rychlosti (nastavuje textureMode)
    float m_lfoSpeeds[NUM_VOICES] = {
        0.05f,0.055f,0.06f,0.065f,0.07f,0.075f,
        0.08f,0.085f,0.09f,0.095f,0.10f,0.11f
    };

    // ── Ping-pong echo (shoegaze efekt) ──────────────────────────────────
    // L a R echa si navzájem "přehazují" zvuk → slyšíš ho skákat mezi kanály
    static const int ECHO_SIZE  = 48000 * 2;  // 2s buffer
    static const int ECHO_TAP_L = 14400;       // 0.30s — první odraz (levý kanál)
    static const int ECHO_TAP_R = 28800;       // 0.60s — druhý odraz (pravý kanál)
    std::vector<float> m_echoBufL, m_echoBufR;
    int   m_echoIdx        = 0;
    float m_echoWetTarget  = 0.15f;  // cíl hlasitosti echa
    float m_echoWetCur     = 0.0f;   // slew-limited aktuální hodnota

    // ── Stereo katedrální delay-reverb ───────────────────────────────────
    static const int DELAY_SIZE = 48000 * 3;
    static const int DELAY_L    = 48000 * 2;
    static const int DELAY_R    = 48000 * 2 + 14400;
    std::vector<float> m_delayBufL, m_delayBufR;
    int m_delayWriteIdx = 0;

    static void data_callback(ma_device* pDevice, void* pOutput,
                               const void* pInput, ma_uint32 frameCount);
    void  generateNextChord();
    float midiToFreq(float midiNote);

public:
    AudioEngine()  = default;
    ~AudioEngine();
    bool init();
    void updateTheremin(float pitchRatio, float volHigh, float volMid,
                        float volLow, float filterMotion, float stereoWidth);
};