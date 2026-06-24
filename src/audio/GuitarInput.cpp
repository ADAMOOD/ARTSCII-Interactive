#include "audio/GuitarInput.h"
#include <iostream>
#include <cmath>
#include <algorithm>

void GuitarInput::capture_callback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount)
{
    GuitarInput* gi = (GuitarInput*)pDevice->pUserData;
    if (!pInput) return;

    const float* pInF32 = (const float*)pInput;
    float sumSquares = 0.0f;
    float currentPeak = 0.0f;

    for (ma_uint32 i = 0; i < frameCount * pDevice->capture.channels; ++i) {
        float sample = pInF32[i];
        sumSquares += sample * sample;
        if (std::abs(sample) > currentPeak) {
            currentPeak = std::abs(sample);
        }
    }

    float rms = std::sqrt(sumSquares / (frameCount * pDevice->capture.channels));

// Noise Gate zvedneme jen nepatrně, ať chytne mutnutí strun
    if (rms < 0.005f) {
        rms = 0.0f;
        currentPeak = 0.0f;
    }

    float targetRms = std::min(rms * 10.0f, 1.0f);
    float targetPeak = std::min(currentPeak * 5.0f, 1.0f);

    float oldRms = gi->m_rmsLevel.load();
    // OPRAVA: Pád (release) už není líný (0.01), ale velmi rychlý (0.4f)!
    // To znamená, že to zrcadlí fyzický zvuk struny. Ztlumíš = spadne to.
    float newRms = oldRms + (targetRms - oldRms) * (targetRms > oldRms ? 0.8f : 0.4f); 
    
    gi->m_rmsLevel.store(newRms); 
    gi->m_peakLevel.store(targetPeak);
}

bool GuitarInput::init()
{
    ma_device_config captureConfig = ma_device_config_init(ma_device_type_capture);
    captureConfig.capture.format   = ma_format_f32;
    captureConfig.capture.channels = 1; // Kytara z komba je mono
    captureConfig.sampleRate       = 48000;
    captureConfig.dataCallback     = capture_callback;
    captureConfig.pUserData        = this;

    // NULL znamená výchozí nahrávací zařízení z Windows
    if (ma_device_init(NULL, &captureConfig, &m_captureDevice) != MA_SUCCESS) {
        std::cerr << "[GuitarInput] Nelze inicializovat zachytavani kytary.\n";
        return false;
    }
    
    ma_device_start(&m_captureDevice);
    m_isInitialized = true;
    return true;
}

GuitarInput::~GuitarInput()
{
    if (m_isInitialized) {
        ma_device_uninit(&m_captureDevice);
    }
}