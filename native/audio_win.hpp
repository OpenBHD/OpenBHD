#pragma once
#include "audio_game.hpp"
#include <windows.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <atomic>
#include <thread>

namespace bhd::audio {
// One shared event-driven waveOut endpoint, including in builds without SDL.
class WinDevice {
    struct Buffer {
        WAVEHDR header{};
        Mixer::Block pcm{};
    };
    std::array<Buffer, 3> buffers{};
    HWAVEOUT output = nullptr;
    HANDLE signal = nullptr;
    std::thread worker;
    std::atomic<bool> closing{false};
    void run(Mixer &mixer) {
        while (WaitForSingleObject(signal, INFINITE) == WAIT_OBJECT_0 && !closing) {
            for (auto &b : buffers) {
                auto &h = b.header;
                if (h.dwFlags & WHDR_INQUEUE)
                    continue;
                if (!mixer.render(b.pcm))
                    break;
                if (waveOutWrite(output, &h, sizeof(h)) != MMSYSERR_NOERROR)
                    return;
            }
        }
    }

  public:
    ~WinDevice() { close(); }
    void close() {
        closing = true;
        if (worker.joinable()) {
            SetEvent(signal);
            worker.join();
        }
        if (output) {
            waveOutReset(output);
            for (auto &b : buffers) {
                if (b.header.dwFlags & WHDR_PREPARED)
                    waveOutUnprepareHeader(output, &b.header, sizeof(b.header));
                b.header = {};
            }
            waveOutClose(output);
            output = nullptr;
        }
        if (signal)
            CloseHandle(signal);
        signal = nullptr;
    }
    int open(Mixer &source, int channels) {
        closing = false;
        signal = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!signal)
            return 0;
        WAVEFORMATEXTENSIBLE format{};
        auto &pcm = format.Format;
        pcm.wFormatTag = channels > 2 ? WAVE_FORMAT_EXTENSIBLE : WAVE_FORMAT_PCM;
        pcm.nChannels = WORD(channels);
        pcm.nSamplesPerSec = Mixer::sampleRate;
        pcm.wBitsPerSample = 16;
        pcm.nBlockAlign = WORD(channels * 2);
        pcm.nAvgBytesPerSec = pcm.nBlockAlign * pcm.nSamplesPerSec;
        pcm.cbSize = channels > 2 ? 22 : 0;
        format.Samples.wValidBitsPerSample = 16;
        format.dwChannelMask = channels == 8 ? 0x63f : 0x3f;
        format.SubFormat = {1, 0, 16, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};
        if (waveOutOpen(&output, WAVE_MAPPER, &pcm, reinterpret_cast<DWORD_PTR>(signal), 0,
                        CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            output = nullptr;
            close();
            return 0;
        }
        for (auto &b : buffers) {
            auto &h = b.header;
            h.lpData = reinterpret_cast<LPSTR>(b.pcm.data());
            h.dwBufferLength = DWORD(Mixer::framesPerBlock * pcm.nBlockAlign);
            if (waveOutPrepareHeader(output, &h, sizeof(h)) != MMSYSERR_NOERROR) {
                close();
                return 0;
            }
        }
        ResetEvent(signal);
        try {
            worker = std::thread([this, &source] { run(source); });
        } catch (const std::system_error &) {
            close();
            return 0;
        }
        return channels;
    }
    void wake() { SetEvent(signal); }
};
} // namespace bhd::audio
