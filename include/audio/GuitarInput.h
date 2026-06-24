#pragma once
#include "audio/miniaudio.h"
#include <atomic>
#include <algorithm>
#include <cstring>

class GuitarInput
{
private:
    ma_device m_captureDevice;
    bool      m_isInitialized = false;

    // ── RMS + Peak ────────────────────────────────────────────────────────
    std::atomic<float> m_rmsLevel{0.0f};
    std::atomic<float> m_peakLevel{0.0f};

    // ── Pitch detection buffer ────────────────────────────────────────────
    static const int PITCH_BUF  = 2048;
    float m_pitchBuf[PITCH_BUF] = {};
    int   m_pitchWrite          = 0;
    int   m_frameCounter        = 0;
    std::atomic<float> m_pitch{0.0f};

    // ── Waveform ring buffer ──────────────────────────────────────────────
    // 8192 vzorků @ 48kHz = 170ms zásoby → víc než dost pro jakoukoliv šířku terminálu
    // Audio vlákno píše přes m_waveWrite, hlavní vlákno čte přes getSamples().
    // Lock-free: na x86 jsou float writes atomické, race condition způsobí
    // max 1 vzorek "tearing" → pro vizualizaci zcela přijatelné.
    static const int WAVE_BUF = 8192;
    float            m_waveBuf[WAVE_BUF] = {};
    std::atomic<int> m_waveWrite{0};

    static void capture_callback(ma_device* pDevice, void* pOutput,
                                  const void* pInput, ma_uint32 frameCount);
    static float detectPitch(const float* buf, int size, int sampleRate);

public:
    GuitarInput()  = default;
    ~GuitarInput();

    bool init();

    float getLevel() const { return m_rmsLevel.load();  }
    float getPeak()  const { return m_peakLevel.load(); }
    float getPitch() const { return m_pitch.load(); }

    float getPitchRatio() const {
        const float lo = 146.83f, hi = 659.26f;
        float p = m_pitch.load();
        if (p < lo) return 0.0f;
        if (p > hi) return 1.0f;
        return (p - lo) / (hi - lo);
    }

    /// Zkopíruje posledních `count` vzorků do `out` (range -1 .. +1).
    /// Bezpečné volat z libovolného vlákna — lock-free.
    /// @param count  musí být <= WAVE_BUF (8192)
    void getSamples(float* out, int count) const
    {
        int w = m_waveWrite.load(std::memory_order_acquire);
        for (int i = 0; i < count; ++i) {
            int idx = (w - count + i + WAVE_BUF * 4) % WAVE_BUF;
            out[i] = m_waveBuf[idx];
        }
    }
};