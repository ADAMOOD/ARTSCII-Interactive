#pragma once
#include "audio/miniaudio.h"
#include <atomic>

class GuitarInput
{
private:
    ma_device m_captureDevice;
    bool m_isInitialized = false;

    // Bezpečná vlákna (miniaudio běží na pozadí, AsciiEngine čte na hlavním)
    std::atomic<float> m_rmsLevel{0.0f};
    std::atomic<float> m_peakLevel{0.0f};

    static void capture_callback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount);

public:
    GuitarInput() = default;
    ~GuitarInput();

    bool init();

    // Vrací plynulejší energii (vhodné pro barevné změny a shake)
    float getLevel() const { return m_rmsLevel.load(); }
    
    // Vrací okamžité agresivní špičky (vhodné pro tvrdý glitch / rozpad znaků)
    float getPeak() const { return m_peakLevel.load(); }
};