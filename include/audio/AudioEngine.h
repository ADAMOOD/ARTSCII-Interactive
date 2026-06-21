#pragma once
#include "audio/miniaudio.h"
#include <vector>
#include <chrono>

class AudioEngine
{
private:
    ma_device m_device;
    
    static const int NUM_VOICES = 12;
    ma_waveform m_voices[NUM_VOICES];
    std::vector<float> m_mixBuffers[NUM_VOICES];

    bool m_isInitialized = false;

    // Generativní hodiny a plynulé klouzání tónů
    std::chrono::steady_clock::time_point m_lastChordTime;
    float m_chordDuration = 0.0f;
    float m_targetFreqs[NUM_VOICES];
    float m_currentFreqs[NUM_VOICES];
    float m_targetVols[NUM_VOICES];
    float m_currentVols[NUM_VOICES];

    double m_timeEngine = 0.0;

    // Extrémní "podvodní" Low-Pass Filtr
    float m_lpf1_L = 0.0f, m_lpf2_L = 0.0f;
    float m_lpf1_R = 0.0f, m_lpf2_R = 0.0f;

    // Paměť pro 2 sekundy dlouhý Katedrální Reverb / Tape Delay
    std::vector<float> m_delayBufferL;
    std::vector<float> m_delayBufferR;
    int m_delayIndex = 0;

    static void data_callback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount);

    // Interní generátor akordů
    void generateNextChord();
    float midiToFreq(float midiNote);

public:
    AudioEngine() = default;
    ~AudioEngine();

    bool init();
    // Signatura zůstává stejná, aby si AsciiEngine nestěžoval, ale parametry už zvuk neřídí!
    void updateTheremin(float pitchRatio, float volHigh, float volMid, float volLow, float filterMotion, float stereoWidth);
};