#include "audio/AudioEngine.h"
#include <iostream>
#include <algorithm>
#include <cmath>
#include <random>

// Převodník z MIDI noty na Frekvenci (Herz)
float AudioEngine::midiToFreq(float midiNote) {
    return 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
}

// =============================================================================
// GENERÁTOR AKORDŮ A ČASU (Hudební mozek)
// =============================================================================
void AudioEngine::generateNextChord()
{
    // Základní noty, které k sobě pěkně ladí (D, E, F, G, A, C)
    static int lastRoot = 38;
    int rootNotes[] = { 38, 40, 41, 43, 45, 48 }; 
    int root = rootNotes[rand() % 6];

    // HUDENÍ KOUZLO: 40% šance, že bas zůstane stejný a změní se jen vrchní barva akordu!
    // Vytváří to nádherné, plynulé "nebeské" přechody.
    if ((rand() % 100) < 40) {
        root = lastRoot;
    }
    lastRoot = root;

    // Nádherné, melancholické a zasněné akordy (posuny vůči kořenové notě)
    std::vector<std::vector<int>> chordShapes = {
        {0, 4, 7, 11, 14}, // Maj9 (Krásný, snový, optimistický)
        {0, 3, 7, 10, 14}, // Min9 (Smutný, hluboký)
        {0, 5, 7, 10, 15}, // Min11 (Filmový, tajemný)
        {0, 2, 7, 14, 19}, // Sus2/add9 (Velmi otevřený, levitující)
        {0, 5, 7, 14, 17}  // Sus4 (Sigur Rós klasika)
    };
    
    auto shape = chordShapes[rand() % chordShapes.size()];

    // ROZLOŽENÍ 12 HLASŮ DO OBŘÍHO PROSTORU (Voicing)
    // Basy
    m_targetFreqs[0] = midiToFreq(root - 12);     
    m_targetFreqs[1] = midiToFreq(root - 12) * 1.002f; 
    
    // Tělo akordu (středy)
    m_targetFreqs[2] = midiToFreq(root);
    m_targetFreqs[3] = midiToFreq(root) * 0.995f; 
    m_targetFreqs[4] = midiToFreq(root + shape[1]);
    m_targetFreqs[5] = midiToFreq(root + shape[2]);
    m_targetFreqs[6] = midiToFreq(root + shape[2]) * 1.008f;
    
    // Výšky a barva (Micro-harmonies)
    m_targetFreqs[7] = midiToFreq(root + shape[3]); 
    m_targetFreqs[8] = midiToFreq(root + shape[4]);
    m_targetFreqs[9] = midiToFreq(root + shape[4]) * 0.990f;
    
    // Andělský prach úplně nahoře (Shimmer)
    m_targetFreqs[10] = midiToFreq(root + shape[1] + 12);
    m_targetFreqs[11] = midiToFreq(root + shape[4] + 12);

    // Náhodné, ale silnější hlasitosti, ať zvuk nevymírá
    for(int i = 0; i < NUM_VOICES; i++) {
        m_targetVols[i] = 0.08f + static_cast<float>(rand() % 100) / 1500.0f;
    }
    // Basy drží stabilitu
    m_targetVols[0] = 0.30f; 
    m_targetVols[1] = 0.30f;
}

void AudioEngine::updateTheremin(float pitchRatio, float volHigh, float volMid, float volLow, float filterMotion, float stereoWidth)
{
    if (!m_isInitialized) return;

    auto now = std::chrono::steady_clock::now();
    float elapsedSeconds = std::chrono::duration<float>(now - m_lastChordTime).count();

    // Akordy se střídají rychleji a plynuleji
    if (elapsedSeconds > m_chordDuration) {
        generateNextChord();
        m_lastChordTime = now;
        
        // Nový akord se vygeneruje každých 5 až 10 vteřin (nedovolí to ticho!)
        m_chordDuration = 5.0f + static_cast<float>(rand() % 100) / 20.0f;
    }
}

// =============================================================================
// ZVUKOVÝ ENGING A EFEKTY
// =============================================================================
void AudioEngine::data_callback(ma_device* pDevice, void* pOutput, const void* /*pInput*/, ma_uint32 frameCount)
{
    AudioEngine* engine = (AudioEngine*)pDevice->pUserData;
    double dt = (double)frameCount / 48000.0;
    engine->m_timeEngine += dt;

    for(int i = 0; i < NUM_VOICES; i++) {
        // KOUZLO MIKROHARMONIÍ: Každý hlas cestuje do nové noty JINOU rychlostí!
        // To způsobuje, že se akord během těch 5 vteřin přelévá jak živý organismus.
        float glideSpeed = 0.002f + (i * 0.0005f); 
        
        engine->m_currentFreqs[i] += (engine->m_targetFreqs[i] - engine->m_currentFreqs[i]) * glideSpeed;
        engine->m_currentVols[i]  += (engine->m_targetVols[i] - engine->m_currentVols[i]) * 0.02f;
        
        ma_waveform_set_frequency(&engine->m_voices[i], engine->m_currentFreqs[i]);
        
        // Pomalé LFO, aby zvuk dýchal a "pulzoval"
        float lfo = 0.7f + 0.3f * sin(engine->m_timeEngine * (0.05 + i * 0.013));
        ma_waveform_set_amplitude(&engine->m_voices[i], engine->m_currentVols[i] * lfo);
    }

    float* pOutF32 = (float*)pOutput;
    ma_waveform_read_pcm_frames(&engine->m_voices[0], pOutF32, frameCount, NULL);
    
    for(int i = 1; i < NUM_VOICES; ++i) {
        ma_waveform_read_pcm_frames(&engine->m_voices[i], engine->m_mixBuffers[i].data(), frameCount, NULL);
    }

    // Filtr je o něco otevřenější, aby vynikly harmonie středů
    float filterLFO = 0.03f + 0.02f * sin(engine->m_timeEngine * 0.1f);

    for (ma_uint32 i = 0; i < frameCount * 2; i += 2) { 
        float rawSampleL = pOutF32[i]; 
        float rawSampleR = pOutF32[i+1];
        
        for(int v = 1; v < NUM_VOICES; ++v) {
            float panL = (v % 2 == 0) ? 0.2f : 1.0f;
            float panR = (v % 2 == 0) ? 1.0f : 0.2f;
            rawSampleL += engine->m_mixBuffers[v][i] * panL;
            rawSampleR += engine->m_mixBuffers[v][i+1] * panR;
        }

        engine->m_lpf1_L += filterLFO * (rawSampleL - engine->m_lpf1_L);
        engine->m_lpf2_L += filterLFO * (engine->m_lpf1_L - engine->m_lpf2_L);
        engine->m_lpf1_R += filterLFO * (rawSampleR - engine->m_lpf1_R);
        engine->m_lpf2_R += filterLFO * (engine->m_lpf1_R - engine->m_lpf2_R);

        float dryL = engine->m_lpf2_L;
        float dryR = engine->m_lpf2_R;
        float wetL = engine->m_delayBufferL[engine->m_delayIndex];
        float wetR = engine->m_delayBufferR[engine->m_delayIndex];

        engine->m_delayBufferL[engine->m_delayIndex] = std::tanh(dryL + (wetL * 0.88f));
        engine->m_delayBufferR[engine->m_delayIndex] = std::tanh(dryR + (wetR * 0.88f));

        pOutF32[i]   = std::tanh((dryL * 0.6f) + (wetL * 1.0f));
        pOutF32[i+1] = std::tanh((dryR * 0.6f) + (wetR * 1.0f));

        engine->m_delayIndex = (engine->m_delayIndex + 1) % (48000 * 2);
    }
}

bool AudioEngine::init()
{
    ma_device_config deviceConfig = ma_device_config_init(ma_device_type_playback);
    deviceConfig.playback.format   = ma_format_f32;
    deviceConfig.playback.channels = 2;
    deviceConfig.sampleRate        = 48000;
    deviceConfig.dataCallback      = data_callback;
    deviceConfig.pUserData         = this;

    if (ma_device_init(NULL, &deviceConfig, &m_device) != MA_SUCCESS) {
        return false;
    }

    m_delayBufferL.resize(48000 * 2, 0.0f);
    m_delayBufferR.resize(48000 * 2, 0.0f);

    m_lastChordTime = std::chrono::steady_clock::now();
    generateNextChord();

    for(int i=0; i<NUM_VOICES; i++) {
        m_currentFreqs[i] = m_targetFreqs[i];
        m_currentVols[i]  = 0.0f; 
    }

    for(int i = 0; i < NUM_VOICES; ++i) {
        m_mixBuffers[i].resize(48000 * 2, 0.0f);
        
        ma_waveform_type type = ma_waveform_type_sawtooth;
        if (i == 0 || i == 1) type = ma_waveform_type_triangle;
        
        ma_waveform_config config = ma_waveform_config_init(
            m_device.playback.format, m_device.playback.channels, m_device.sampleRate,
            type, 0.0, m_targetFreqs[i]
        );
        ma_waveform_init(&config, &m_voices[i]);
    }

    ma_device_start(&m_device);
    m_isInitialized = true;
    return true;
}

AudioEngine::~AudioEngine()
{
    if (m_isInitialized) {
        ma_device_uninit(&m_device);
    }
}