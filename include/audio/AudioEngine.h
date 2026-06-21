#pragma once
#include "audio/miniaudio.h"
#include <vector>
#include <chrono>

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
    float m_chordDuration  = 0.0f;   // jak dlouho hraje aktuální akord
    float m_melodyDuration = 5.0f;   // jak dlouho drží melodický hlas svůj tón
    int   m_curRoot        = 45;     // MIDI root aktuálního akordu
    int   m_curShapeIdx    = 0;      // index do CHORD_SHAPES[]

    // Cílové a aktuální (slew-limited) frekvence a hlasitosti
    float m_targetFreqs[NUM_VOICES]  = {};
    float m_currentFreqs[NUM_VOICES] = {};
    float m_targetVols[NUM_VOICES]   = {};
    float m_currentVols[NUM_VOICES]  = {};

    double m_timeEngine = 0.0;

    // ── Podvodní Low-Pass filtr ───────────────────────────────────────────
    float m_lpf1_L = 0.0f, m_lpf2_L = 0.0f;
    float m_lpf1_R = 0.0f, m_lpf2_R = 0.0f;

    // ── Stereo katedrální delay-reverb ───────────────────────────────────
    // L a R mají záměrně různé délky → přirozený stereo spread
    static const int DELAY_SIZE = 48000 * 3; // 3 sekundy buffer
    static const int DELAY_L    = 48000 * 2;         // 2.0s pro levý kanál
    static const int DELAY_R    = 48000 * 2 + 14400; // 2.3s pro pravý kanál
    std::vector<float> m_delayBufL;
    std::vector<float> m_delayBufR;
    int m_delayWriteIdx = 0;

    static void data_callback(ma_device* pDevice, void* pOutput,
                               const void* pInput, ma_uint32 frameCount);

    void  generateNextChord();
    float midiToFreq(float midiNote);

public:
    AudioEngine()  = default;
    ~AudioEngine();
    bool init();
    // Signatura zachována – AsciiEngine ji volá, ale noty řídí interní generátor
    void updateTheremin(float pitchRatio, float volHigh, float volMid,
                        float volLow, float filterMotion, float stereoWidth);
};