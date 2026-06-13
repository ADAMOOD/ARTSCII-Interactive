#include "audio/AudioEngine.h"
#include <iostream>
#include <algorithm>
#include <cmath>

// "Microtonal" Shoegaze stupnica - oveľa hustejšia, obsahuje pôltóny pre tiahle kĺzanie
const float AMBIENT_SCALE[] = {
    65.41f, 69.30f, 73.42f, 77.78f, 82.41f, 87.31f, 92.50f, 98.00f, 103.83f, 
    110.00f, 116.54f, 123.47f, 130.81f, 138.59f, 146.83f, 155.56f, 164.81f, 
    174.61f, 185.00f, 196.00f, 207.65f, 220.00f, 233.08f, 246.94f, 261.63f
};
const int SCALE_SIZE = 25;

// 12 hlasov pre gigantickú orchestrálnu stenu zvuku (Wall of Sound)
const float VOICE_RATIOS[12] = {
    0.250f,  // 0: Sub Bass
    0.500f,  // 1: Bass
    0.992f,  // 2: Základ Detuned (Rozladenie vytvára efekt starej pásky / warble)
    1.000f,  // 3: Základ
    1.008f,  // 4: Základ Detuned +
    1.498f,  // 5: Kvinta (Hustá harmónia)
    1.505f,  // 6: Kvinta Detuned
    1.875f,  // 7: Maj7 (Dáva ten nostalgický, smutný Sigur Rós feel)
    2.000f,  // 8: Oktáva
    2.250f,  // 9: Nóna
    3.980f,  // 10: Shimmer Low (Reverb chvost)
    4.020f   // 11: Shimmer High (Reverb chvost)
};

// Hlasitosti sú znížené, aby 12 hlasov nechrčalo
const float VOICE_VOLUMES[12] = {
    0.35f, 0.25f, 0.15f, 0.15f, 0.15f, 0.12f, 0.12f, 0.10f, 0.10f, 0.08f, 0.06f, 0.06f
};

void AudioEngine::data_callback(ma_device* pDevice, void* pOutput, const void* /*pInput*/, ma_uint32 frameCount)
{
    AudioEngine* engine = (AudioEngine*)pDevice->pUserData;
    
    // SLEW LIMITERS: Ešte viac spomalené. Zvuk "pláva" v priestore ako hmla.
    engine->m_currentFreq += (engine->m_targetFreq - engine->m_currentFreq) * 0.003f; 
    engine->m_currentVolume += (engine->m_targetVolume - engine->m_currentVolume) * 0.001f;
    // Shimmer (vysoké tóny) doznieva extrémne dlho po tom, čo sa prestaneš hýbať (ako jaskyňa)
    engine->m_currentShimmer += (engine->m_targetShimmer - engine->m_currentShimmer) * 0.0002f;
    engine->m_currentDistort += (engine->m_targetDistort - engine->m_currentDistort) * 0.001f;
    engine->m_currentCutoff += (engine->m_targetCutoff - engine->m_currentCutoff) * 0.005f;

    double dt = (double)frameCount / 48000.0;

    for(int i = 0; i < 12; ++i) {
        ma_waveform_set_frequency(&engine->m_voices[i], engine->m_currentFreq * VOICE_RATIOS[i]);

        // "Tape Warble" LFO - zvuk neustále jemne dýcha a vlní sa
        float lfo = 0.5f + 0.5f * sin(engine->m_timeEngine * (0.1 + i * 0.05));

        if (i == 0 || i == 1) {
            // Drone Basy reagujú na blízke objekty (Distort objem)
            ma_waveform_set_amplitude(&engine->m_voices[i], (engine->m_currentVolume * 0.1f) + (engine->m_currentDistort * 0.3f));
        }
        else if (i >= 10) {
            // Shimmer vrstvy reagujú na roztiahnuté ruky
            ma_waveform_set_amplitude(&engine->m_voices[i], engine->m_currentVolume * 0.02f + (engine->m_currentShimmer * 0.15f));
        } 
        else {
            // Stredné harmonické vrstvy
            ma_waveform_set_amplitude(&engine->m_voices[i], engine->m_currentVolume * VOICE_VOLUMES[i] * lfo);
        }
    }
    engine->m_timeEngine += dt;

    float* pOutF32 = (float*)pOutput;
    
    ma_waveform_read_pcm_frames(&engine->m_voices[0], pOutF32, frameCount, NULL);
    for(int i = 1; i < 12; ++i) {
        ma_waveform_read_pcm_frames(&engine->m_voices[i], engine->m_mixBuffers[i].data(), frameCount, NULL);
    }

    // MATEMATIKA KASKÁDOVÉHO FILTRA (2-pole Moog style LPF)
    // Toto mení ten "bzučivý" Sawtooth na temný, nádherne hrejivý ambient.
    float filterCutoff = 0.01f + (engine->m_currentCutoff * 0.15f); // Otvára sa pomaly a nikdy nie naplno

    for (ma_uint32 i = 0; i < frameCount * 2; i += 2) { 
        float rawSampleL = pOutF32[i];
        float rawSampleR = pOutF32[i+1];

        for(int v = 1; v < 12; ++v) {
            rawSampleL += engine->m_mixBuffers[v][i];
            rawSampleR += engine->m_mixBuffers[v][i+1];
        }

        // Dvojitá filtrácia odrezáva ostré hrany zvuku a necháva "analogové teplo"
        engine->m_lpf1_L += filterCutoff * (rawSampleL - engine->m_lpf1_L);
        engine->m_lpf2_L += filterCutoff * (engine->m_lpf1_L - engine->m_lpf2_L);

        engine->m_lpf1_R += filterCutoff * (rawSampleR - engine->m_lpf1_R);
        engine->m_lpf2_R += filterCutoff * (engine->m_lpf1_R - engine->m_lpf2_R);

        pOutF32[i] = engine->m_lpf2_L;
        pOutF32[i+1] = engine->m_lpf2_R;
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

    for(int i = 0; i < 12; ++i) {
        m_mixBuffers[i].resize(48000 * 2, 0.0f);
        
        // TAJOMSTVO SHOEGAZE ZVUKU: 
        // Basy sú jemné Triangle. Stredy sú ostré Sawtooth (keď sa zfiltrujú, znejú ako smyčce). Výšky sú Sine.
        ma_waveform_type type = ma_waveform_type_sawtooth;
        if (i == 0 || i == 1) type = ma_waveform_type_triangle;
        if (i >= 8) type = ma_waveform_type_sine;
        
        ma_waveform_config config = ma_waveform_config_init(
            m_device.playback.format, m_device.playback.channels, m_device.sampleRate,
            type, 0.0, 440.0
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

void AudioEngine::updateTheremin(float pitchRatio, float melodyVolume, float shimmerVolume, float distortVolume, float motionRatio)
{
    if (!m_isInitialized) return;

    int noteIndex = static_cast<int>(pitchRatio * (SCALE_SIZE - 1));
    noteIndex = std::clamp(noteIndex, 0, SCALE_SIZE - 1); 
    m_targetFreq = AMBIENT_SCALE[noteIndex];

    float maxMasterVolume = 0.08f; // Ešte viac znížené kvôli 12 hlasom
    m_targetVolume = melodyVolume * maxMasterVolume;
    m_targetShimmer = shimmerVolume;
    m_targetDistort = distortVolume; 
    
    // ZVUKOVÁ CLONA: Mapovaná na pohyb s jemným minimom, aby nikdy nebolo ticho.
    m_targetCutoff = motionRatio; 
}