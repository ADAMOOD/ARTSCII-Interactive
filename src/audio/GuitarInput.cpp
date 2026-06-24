#include "audio/GuitarInput.h"
#include <cmath>
#include <iostream>
#include <algorithm>

float GuitarInput::detectPitch(const float* buf, int size, int sampleRate)
{
    const int minLag = sampleRate / 800;
    const int maxLag = sampleRate / 130;
    if (size <= maxLag * 2) return 0.0f;
    const int innerN = size - maxLag;
    float energy = 0.0f;
    for (int i = 0; i < innerN; ++i) energy += buf[i] * buf[i];
    if (energy < 0.0001f) return 0.0f;
    float bestCorr = 0.0f;
    int   bestLag  = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag) {
        float corr = 0.0f;
        for (int i = 0; i < innerN; ++i) corr += buf[i] * buf[i + lag];
        corr /= energy;
        if (corr > bestCorr) { bestCorr = corr; bestLag = lag; }
    }
    if (bestCorr < 0.20f) return 0.0f;
    if (bestLag > minLag && bestLag < maxLag) {
        float y0 = 0.0f, y2 = 0.0f;
        for (int i = 0; i < innerN; ++i) {
            y0 += buf[i] * buf[i + bestLag - 1];
            y2 += buf[i] * buf[i + bestLag + 1];
        }
        y0 /= energy; y2 /= energy;
        float denom = y0 - 2.0f * bestCorr + y2;
        if (std::abs(denom) > 0.001f)
            return (float)sampleRate / (bestLag + (y0 - y2) / (2.0f * denom));
    }
    return (float)sampleRate / (float)bestLag;
}

void GuitarInput::capture_callback(ma_device* pDevice, void* /*pOutput*/,
                                     const void* pInput, ma_uint32 frameCount)
{
    GuitarInput* gi = (GuitarInput*)pDevice->pUserData;
    if (!pInput || frameCount == 0) return;

    const float* samples = (const float*)pInput;
    const int    ch      = pDevice->capture.channels;

    // ── RMS + Peak ────────────────────────────────────────────────────────
    float sumSq = 0.0f, peakSamp = 0.0f;
    for (ma_uint32 i = 0; i < frameCount * ch; ++i) {
        float s = samples[i];
        sumSq  += s * s;
        if (std::abs(s) > peakSamp) peakSamp = std::abs(s);
    }
    float rms    = std::sqrt(sumSq / (frameCount * ch));
    float oldRms = gi->m_rmsLevel.load();
    gi->m_rmsLevel.store(rms > oldRms
                         ? oldRms + (rms - oldRms) * 0.4f
                         : oldRms + (rms - oldRms) * 0.08f);
    gi->m_peakLevel.store(std::min(peakSamp * 5.0f, 1.0f));

    // ── Waveform ring buffer ──────────────────────────────────────────────
    // Přidáme každý vzorek (jen první kanál) do ring bufferu.
    // Memory order relaxed je OK — čtoucí vlákno toleruje max 1 stale vzorek.
    int w = gi->m_waveWrite.load(std::memory_order_relaxed);
    for (ma_uint32 i = 0; i < frameCount; ++i) {
        gi->m_waveBuf[w] = samples[i * ch]; // první kanál
        w = (w + 1) % WAVE_BUF;
    }
    gi->m_waveWrite.store(w, std::memory_order_release);

    // ── Pitch buffer ──────────────────────────────────────────────────────
    for (ma_uint32 i = 0; i < frameCount; ++i) {
        gi->m_pitchBuf[gi->m_pitchWrite] = samples[i * ch];
        gi->m_pitchWrite = (gi->m_pitchWrite + 1) % PITCH_BUF;
    }
    gi->m_frameCounter++;
    if (gi->m_frameCounter >= 20) {
        gi->m_frameCounter = 0;
        float linearBuf[PITCH_BUF];
        int pw = gi->m_pitchWrite;
        for (int i = 0; i < PITCH_BUF; ++i)
            linearBuf[i] = gi->m_pitchBuf[(pw + i) % PITCH_BUF];
        gi->m_pitch.store(detectPitch(linearBuf, PITCH_BUF, pDevice->sampleRate));
    }
}

bool GuitarInput::init()
{
    ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
    cfg.capture.format   = ma_format_f32;
    cfg.capture.channels = 1;
    cfg.sampleRate       = 48000;
    cfg.dataCallback     = capture_callback;
    cfg.pUserData        = this;

    if (ma_device_init(NULL, &cfg, &m_captureDevice) != MA_SUCCESS) {
        std::cerr << "[GuitarInput] Nelze inicializovat zachytavani.\n";
        return false;
    }
    ma_device_start(&m_captureDevice);
    m_isInitialized = true;
    return true;
}

GuitarInput::~GuitarInput()
{
    if (m_isInitialized) ma_device_uninit(&m_captureDevice);
}