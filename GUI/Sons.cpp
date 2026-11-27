
#if !defined(_WIN32)

#include "Sons.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace
{
const int kSampleRate = 44100;
const unsigned int kChannelCount = 2;
Mix_Chunk* gEffectChunk = NULL;
Uint8* gEffectSamples = NULL;
bool gMixerOpen = false;

struct Tone
{
    unsigned int frequency;
    unsigned int duration;
    int volume;
};

void ReleaseEffect()
{
    if (gEffectChunk != NULL)
    {
        Mix_HaltChannel(0);
        Mix_FreeChunk(gEffectChunk);
        gEffectChunk = NULL;
    }
    if (gEffectSamples != NULL)
    {
        SDL_free(gEffectSamples);
        gEffectSamples = NULL;
    }
}

void PlayEffect(Mix_Chunk* chunk)
{
    ReleaseEffect();
    if (chunk == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                     "Nao foi possivel carregar o efeito sonoro: %s",
                     Mix_GetError());
        return;
    }
    gEffectChunk = chunk;
    if (Mix_PlayChannel(0, gEffectChunk, 0) < 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                     "Nao foi possivel reproduzir o efeito sonoro: %s",
                     Mix_GetError());
        ReleaseEffect();
    }
}

void PlayToneSequence(const Tone* tones, std::size_t toneCount)
{
    if (!gMixerOpen || tones == NULL || toneCount == 0)
    {
        return;
    }

    std::vector<Sint16> samples;
    try
    {
        for (std::size_t tone = 0; tone < toneCount; ++tone)
        {
            const unsigned int count =
                static_cast<unsigned int>(kSampleRate) *
                tones[tone].duration / 1000;
            const unsigned int fadeSamples =
                std::max(1, kSampleRate / 100);
            const double twoPi = 6.28318530717958647692;
            for (unsigned int i = 0; i < count; ++i)
            {
                const double phase =
                    twoPi * tones[tone].frequency * i / kSampleRate;
                const double waveform =
                    std::sin(phase) * 0.78 +
                    std::sin(phase * 2.0) * 0.16 +
                    std::sin(phase * 3.0) * 0.06;
                const unsigned int edge =
                    std::min(i + 1, count - i);
                const int envelope = std::min(edge, fadeSamples);
                const int amplitude =
                    tones[tone].volume * envelope /
                    static_cast<int>(fadeSamples);
                const Sint16 sample =
                    static_cast<Sint16>(waveform * amplitude);
                samples.push_back(sample);
                samples.push_back(sample);
            }
            samples.insert(samples.end(), kChannelCount * (kSampleRate / 100),
                           0);
        }
    }
    catch (const std::bad_alloc&)
    {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                     "Memoria insuficiente para sintetizar o audio.");
        return;
    }

    const std::size_t byteCount = samples.size() * sizeof(Sint16);
    if (byteCount > UINT_MAX)
    {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                     "Efeito sonoro excede o limite suportado.");
        return;
    }
    Uint8* pcm = static_cast<Uint8*>(SDL_malloc(byteCount));
    if (pcm == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                     "Memoria insuficiente para armazenar o audio.");
        return;
    }
    std::memcpy(pcm, samples.data(), byteCount);
    Mix_Chunk* chunk = Mix_QuickLoad_RAW(pcm, static_cast<Uint32>(byteCount));
    if (chunk == NULL)
    {
        SDL_free(pcm);
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                     "Nao foi possivel criar o efeito sonoro: %s",
                     Mix_GetError());
        return;
    }

    ReleaseEffect();
    gEffectChunk = chunk;
    gEffectSamples = pcm;
    if (Mix_PlayChannel(0, gEffectChunk, 0) < 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                     "Nao foi possivel reproduzir o efeito sonoro: %s",
                     Mix_GetError());
        ReleaseEffect();
    }
}

bool ResolveWAVPath(const char* fileName, std::string& path)
{
    char* basePath = SDL_GetBasePath();
    if (basePath != NULL)
    {
        std::string directory(basePath);
        SDL_free(basePath);
        const std::string installedPath =
            directory + "../share/miniso/sons/" + fileName;
        SDL_RWops* installedFile =
            SDL_RWFromFile(installedPath.c_str(), "rb");
        if (installedFile != NULL)
        {
            SDL_RWclose(installedFile);
            path = installedPath;
            return true;
        }
        while (!directory.empty() &&
               (directory[directory.size() - 1] == '/' ||
                directory[directory.size() - 1] == '\\'))
        {
            directory.erase(directory.size() - 1);
        }
        for (int level = 0; level < 5 && !directory.empty(); ++level)
        {
            const std::string candidate =
                directory + "/sons/" + fileName;
            SDL_RWops* file = SDL_RWFromFile(candidate.c_str(), "rb");
            if (file != NULL)
            {
                SDL_RWclose(file);
                path = candidate;
                return true;
            }
            const std::string::size_type slash =
                directory.find_last_of("/\\");
            if (slash == std::string::npos)
            {
                break;
            }
            directory.erase(slash);
        }
    }

    const std::string candidates[] = {
        std::string("GUI/sons/") + fileName,
        std::string("sons/") + fileName
    };
    for (std::size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i)
    {
        SDL_RWops* file = SDL_RWFromFile(candidates[i].c_str(), "rb");
        if (file != NULL)
        {
            SDL_RWclose(file);
            path = candidates[i];
            return true;
        }
    }
    return false;
}
}

bool SonsInicializar()
{
    if (gMixerOpen)
    {
        return true;
    }
    Mix_Init(MIX_INIT_MP3);
    if (Mix_OpenAudio(kSampleRate, AUDIO_S16SYS, kChannelCount, 1024) != 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                     "Audio indisponivel: %s", Mix_GetError());
        Mix_Quit();
        return false;
    }
    gMixerOpen = true;
    return true;
}

void SonsTocarBeep(unsigned int frequenciaHz, unsigned int duracaoMs)
{
    if (frequenciaHz < 60 || frequenciaHz > 4000 || duracaoMs == 0 ||
        duracaoMs > 1500)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Beep fora dos limites.");
        return;
    }
    const Tone tone = { frequenciaHz, duracaoMs, 6800 };
    PlayToneSequence(&tone, 1);
}

void SonsTocarEfeito(SonsEfeito efeito)
{
    if (!gMixerOpen)
    {
        return;
    }
    if (efeito == SomSistemaIniciar)
    {
        std::string path;
        if (!ResolveWAVPath("windows95_startup.wav", path))
        {
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                         "Arquivo WAV de inicializacao nao encontrado.");
            return;
        }
        PlayEffect(Mix_LoadWAV(path.c_str()));
        return;
    }

    const Tone applicationOpen[] = { { 784, 45, 6000 }, { 1046, 65, 7000 } };
    const Tone applicationClose[] = { { 1046, 45, 6000 }, { 784, 65, 7000 } };
    const Tone dosStart[] = {
        { 523, 90, 6500 }, { 659, 90, 6800 }, { 784, 130, 7000 }
    };
    const Tone dosClose[] = {
        { 784, 90, 6500 }, { 659, 90, 6200 }, { 523, 130, 6000 }
    };
    const Tone warning[] = { { 330, 100, 7000 }, { 247, 140, 7000 } };
    switch (efeito)
    {
    case SomAplicativoAbrir:
        PlayToneSequence(applicationOpen, 2);
        break;
    case SomAplicativoFechar:
        PlayToneSequence(applicationClose, 2);
        break;
    case SomDosIniciar:
        PlayToneSequence(dosStart, 3);
        break;
    case SomDosEncerrar:
        PlayToneSequence(dosClose, 3);
        break;
    case SomAviso:
        PlayToneSequence(warning, 2);
        break;
    case SomSistemaIniciar:
        break;
    }
}

void SonsEncerrar()
{
    ReleaseEffect();
    if (gMixerOpen)
    {
        Mix_CloseAudio();
        gMixerOpen = false;
    }
    Mix_Quit();
}

#else

#include "Sons.h"

#include <SDL2/SDL.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <new>
#include <string>
#include <vector>

namespace
{
    const int kSampleRate = 44100;
    const unsigned int kChannelCount = 2;

    SDL_AudioDeviceID gAudioDevice = 0;
    bool gOwnsAudioSubsystem = false;
    bool gStartupAudioActive = false;

    // =====================================================
    // SINTETIZADOR DE SONS
    // =====================================================

    void QueueTone(unsigned int frequencyHz,
                   unsigned int durationMs,
                   int volume)
    {
        if (gAudioDevice == 0 || durationMs == 0)
            return;

        if (gStartupAudioActive)
        {
            if (SDL_GetQueuedAudioSize(gAudioDevice) > 0)
            {
                return;
            }
            gStartupAudioActive = false;
        }

        const unsigned int sampleCount =
            static_cast<unsigned int>(kSampleRate)
            * durationMs / 1000;

        const unsigned int fadeSamples =
            static_cast<unsigned int>(kSampleRate / 100);

        std::vector<Sint16> samples;

        try
        {
            samples.resize(sampleCount * kChannelCount);
        }
        catch (const std::bad_alloc&)
        {
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                         "Memoria insuficiente para sintetizar o audio.");

            return;
        }

        const double twoPi = 6.28318530717958647692;

        for (unsigned int i = 0; i < sampleCount; ++i)
        {
            const double phase =
                twoPi * frequencyHz * i / kSampleRate;

            const double waveform =
                std::sin(phase) * 0.78 +
                std::sin(phase * 2.0) * 0.16 +
                std::sin(phase * 3.0) * 0.06;

            const unsigned int distanceToEdge =
                std::min(i + 1, sampleCount - i);

            const unsigned int envelope =
                std::min(distanceToEdge, fadeSamples);

            const int amplitude =
                volume * static_cast<int>(envelope) /
                static_cast<int>(fadeSamples);

            const Sint16 sample =
                static_cast<Sint16>(waveform * amplitude);

            samples[i * kChannelCount] = sample;
            samples[i * kChannelCount + 1] = sample;
        }

        const Uint32 maxQueuedBytes =
            static_cast<Uint32>(
                kSampleRate * kChannelCount *
                sizeof(Sint16) * 2
            );

        if (SDL_GetQueuedAudioSize(gAudioDevice) > maxQueuedBytes)
        {
            SDL_ClearQueuedAudio(gAudioDevice);
        }

        if (SDL_QueueAudio(
                gAudioDevice,
                samples.data(),
                static_cast<Uint32>(
                    samples.size() * sizeof(Sint16)
                )
            ) != 0)
        {
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                         "Falha ao enfileirar som: %s",
                         SDL_GetError());
        }
    }

    // =====================================================
    // REPRODUCAO DE ARQUIVOS WAV
    // =====================================================

    bool FileExists(const std::string& path)
    {
        SDL_RWops* file = SDL_RWFromFile(path.c_str(), "rb");
        if (file == nullptr)
        {
            return false;
        }
        SDL_RWclose(file);
        return true;
    }

    bool ResolveWAVPath(const char* fileName, std::string& resolvedPath)
    {
        char* basePath = SDL_GetBasePath();
        if (basePath != nullptr)
        {
            std::string directory(basePath);
            SDL_free(basePath);
            while (!directory.empty() &&
                   (directory[directory.size() - 1] == '\\' ||
                    directory[directory.size() - 1] == '/'))
            {
                directory.erase(directory.size() - 1);
            }

            for (int level = 0; level < 5 && !directory.empty(); ++level)
            {
                const std::string candidate =
                    directory + "/sons/" + fileName;
                if (FileExists(candidate))
                {
                    resolvedPath = candidate;
                    return true;
                }

                const std::string::size_type slash =
                    directory.find_last_of("/\\");
                if (slash == std::string::npos)
                {
                    break;
                }
                directory.erase(slash);
            }
        }

        const std::string relativeCandidates[] = {
            std::string("GUI/sons/") + fileName,
            std::string("sons/") + fileName
        };
        for (std::size_t i = 0; i < sizeof(relativeCandidates) /
                                      sizeof(relativeCandidates[0]); ++i)
        {
            if (FileExists(relativeCandidates[i]))
            {
                resolvedPath = relativeCandidates[i];
                return true;
            }
        }

        return false;
    }

    bool QueueWAV(const char* caminho, bool startupSound)
    {
        if (gAudioDevice == 0 || caminho == nullptr)
            return false;

        std::string resolvedPath;
        if (!ResolveWAVPath(caminho, resolvedPath))
        {
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                         "Arquivo WAV nao encontrado: %s", caminho);
            return false;
        }

        SDL_AudioSpec wavSpec = {};
        Uint32 wavLength = 0;
        Uint8* wavBuffer = nullptr;

        if (SDL_LoadWAV(
                resolvedPath.c_str(),
                &wavSpec,
                &wavBuffer,
                &wavLength
            ) == nullptr)
        {
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                         "Nao foi possivel carregar %s: %s",
                         resolvedPath.c_str(),
                         SDL_GetError());

            return false;
        }

        if (wavLength > static_cast<Uint32>(INT_MAX))
        {
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                         "Arquivo WAV grande demais: %s", resolvedPath.c_str());
            SDL_FreeWAV(wavBuffer);
            return false;
        }

        SDL_AudioStream* stream = SDL_NewAudioStream(
            wavSpec.format,
            wavSpec.channels,
            wavSpec.freq,

            AUDIO_S16SYS,
            static_cast<Uint8>(kChannelCount),
            kSampleRate
        );

        if (stream == nullptr)
        {
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                         "Erro ao criar conversor de audio: %s",
                         SDL_GetError());

            SDL_FreeWAV(wavBuffer);
            return false;
        }

        bool success = false;

        if (SDL_AudioStreamPut(
                stream,
                wavBuffer,
                static_cast<int>(wavLength)
            ) == 0 &&
            SDL_AudioStreamFlush(stream) == 0)
        {
            const int available =
                SDL_AudioStreamAvailable(stream);

            if (available > 0)
            {
                try
                {
                    std::vector<Uint8> converted(
                        static_cast<size_t>(available)
                    );

                    const int received = SDL_AudioStreamGet(
                        stream,
                        converted.data(),
                        available
                    );

                    if (received > 0)
                    {
                        success = SDL_QueueAudio(
                            gAudioDevice,
                            converted.data(),
                            static_cast<Uint32>(received)
                        ) == 0;
                        if (success && startupSound)
                        {
                            gStartupAudioActive = true;
                        }
                    }
                }
                catch (const std::bad_alloc&)
                {
                    SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                                 "Memoria insuficiente para converter WAV.");
                }
            }
        }

        if (!success)
        {
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                         "Erro ao reproduzir WAV %s: %s",
                         resolvedPath.c_str(),
                         SDL_GetError());
        }

        SDL_FreeAudioStream(stream);
        SDL_FreeWAV(wavBuffer);

        return success;
    }


}


// =========================================================
// INICIALIZACAO
// =========================================================

bool SonsInicializar()
{
    if (gAudioDevice != 0)
        return true;

    if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0)
    {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        {
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                         "Audio indisponivel: %s",
                         SDL_GetError());

            return false;
        }

        gOwnsAudioSubsystem = true;
    }

    SDL_AudioSpec desired = {};

    desired.freq = kSampleRate;
    desired.format = AUDIO_S16SYS;
    desired.channels = static_cast<Uint8>(kChannelCount);
    desired.samples = 1024;

    gAudioDevice = SDL_OpenAudioDevice(
        NULL,
        0,
        &desired,
        NULL,
        0
    );

    if (gAudioDevice == 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO,
                     "Nao foi possivel abrir audio: %s",
                     SDL_GetError());

        if (gOwnsAudioSubsystem)
        {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
            gOwnsAudioSubsystem = false;
        }

        return false;
    }

    SDL_PauseAudioDevice(gAudioDevice, 0);

    return true;
}


// =========================================================
// BEEP
// =========================================================

void SonsTocarBeep(
    unsigned int frequenciaHz,
    unsigned int duracaoMs
)
{
    if (gAudioDevice == 0 || duracaoMs == 0)
        return;

    if (frequenciaHz < 60 ||
        frequenciaHz > 4000 ||
        duracaoMs > 1500)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO,
                    "Beep fora dos limites.");

        return;
    }

    QueueTone(frequenciaHz, duracaoMs, 6800);
}


// =========================================================
// EFEITOS DO SISTEMA
// =========================================================

void SonsTocarEfeito(SonsEfeito efeito)
{
    if (gAudioDevice == 0)
        return;

    switch (efeito)
    {
        // Abrir aplicativo
        case SomAplicativoAbrir:

            QueueTone(784, 45, 6000);
            QueueTone(1046, 65, 7000);

            break;


        // Fechar aplicativo
        case SomAplicativoFechar:

            QueueTone(1046, 45, 6000);
            QueueTone(784, 65, 7000);

            break;

        case SomSistemaIniciar:

            QueueWAV("windows95_startup.wav", true);

            break;

        case SomDosIniciar:

            QueueTone(523, 90, 6500);
            QueueTone(659, 90, 6800);
            QueueTone(784, 130, 7000);

            break;


        case SomDosEncerrar:

            QueueTone(784, 90, 6500);
            QueueTone(659, 90, 6200);
            QueueTone(523, 130, 6000);

            break;


        // Avisos
        case SomAviso:

            QueueTone(330, 100, 7000);
            QueueTone(247, 140, 7000);

            break;
    }
}


// =========================================================
// ENCERRAMENTO DO SISTEMA
// =========================================================

void SonsEncerrar()
{
    if (gAudioDevice != 0)
    {
        SDL_ClearQueuedAudio(gAudioDevice);
        gStartupAudioActive = false;

        SDL_CloseAudioDevice(gAudioDevice);

        gAudioDevice = 0;
    }

    if (gOwnsAudioSubsystem)
    {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);

        gOwnsAudioSubsystem = false;
    }
}

#endif
