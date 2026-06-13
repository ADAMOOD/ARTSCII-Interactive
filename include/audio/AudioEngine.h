#pragma once
#include "audio/miniaudio.h"
#include <vector>

class AudioEngine
{
private:
    ma_device m_device;
    
    // Zvedáme na 12 hlasů pro absolutní "Wall of Sound"
    static const int NUM_VOICES = 12;
    ma_waveform m_voices[NUM_VOICES];
    std::vector<float> m_mixBuffers[NUM_VOICES];

    bool m_isInitialized = false;

    float m_targetFreq = 130.81f;
    float m_currentFreq = 130.81f;
    float m_targetVolume = 0.0f;
    float m_currentVolume = 0.0f;
    float m_targetShimmer = 0.0f;
    float m_currentShimmer = 0.0f;
    float m_targetDistort = 0.0f;
    float m_currentDistort = 0.0f;
    float m_targetCutoff = 0.0f;
    float m_currentCutoff = 0.0f;

    double m_timeEngine = 0.0;

    // Dvojitý (2-pole) Low-Pass filter pre hlbší, analogový zvuk
    float m_lpf1_L = 0.0f, m_lpf2_L = 0.0f;
    float m_lpf1_R = 0.0f, m_lpf2_R = 0.0f;

    static void data_callback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount);

public:
    AudioEngine() = default;
    ~AudioEngine();

    bool init();
    void updateTheremin(float pitchRatio, float melodyVolume, float shimmerVolume, float distortVolume, float motionRatio);
};