#pragma once
#include "audio_game.hpp"
#include <SDL3/SDL.h>

namespace bhd::audio {
class SDLDevice {
    SDL_AudioStream *stream = nullptr;
    Mixer *mixer = nullptr;
    int bytes = 0;
    bool ready = false;
    static void SDLCALL fill(void *data, SDL_AudioStream *stream, int wanted, int) {
        auto &self = *static_cast<SDLDevice *>(data);
        Mixer::Block block;
        while (wanted > 0 && self.mixer->render(block)) {
            if (!SDL_PutAudioStreamData(stream, block.data(), self.bytes))
                break;
            wanted -= self.bytes;
        }
    }

  public:
    ~SDLDevice() {
        close();
        if (ready)
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    void close() {
        if (stream)
            SDL_DestroyAudioStream(stream);
        stream = nullptr;
    }
    int open(Mixer &source, int channels) {
        if (!ready)
            ready = SDL_InitSubSystem(SDL_INIT_AUDIO);
        if (!ready)
            return 0;
        SDL_AudioSpec spec{SDL_AUDIO_S16, channels, Mixer::sampleRate};
        mixer = &source;
        bytes = int(Mixer::framesPerBlock * sizeof(int16_t)) * channels;
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, fill, this);
        if (!stream)
            return 0;
        SDL_AudioSpec output{};
        if (channels > 2 && SDL_GetAudioStreamFormat(stream, nullptr, &output) &&
            output.channels < channels) {
            close();
            return 0;
        }
        return channels;
    }
    void wake() { SDL_ResumeAudioStreamDevice(stream); }
};
} // namespace bhd::audio
