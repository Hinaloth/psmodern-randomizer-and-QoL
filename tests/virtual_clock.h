// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <SDL.h>
#include <cstdint>

namespace psmodern::test {
// Deterministic virtual SDL clock and audio queue drain for scripted UI-flow
// tests that exercise production main.cpp/start_loop.cpp/sdl_host.cpp without
// measuring real wall-clock frame pacing.
struct VirtualClock {
    static constexpr Uint64 frequency = 1'000'000;
    Uint64 ticks_us = 1'000'000;
    int audio_hz = 48000;
    bool audio_paused = true;
    Uint32 queued_bytes = 0;

    Uint64 counter() const { return ticks_us; }
    Uint64 ticks_ms() const { return ticks_us / 1000; }

    void delay(Uint32 ms) {
        const Uint64 step_us = ms == 1 ? 4200 : Uint64(ms) * 1000;
        ticks_us += step_us;
        if (!audio_paused && queued_bytes > 0) {
            const Uint64 drained = (step_us * Uint64(audio_hz) * 2) / frequency;
            queued_bytes = drained >= queued_bytes ? 0 : queued_bytes - static_cast<Uint32>(drained);
        }
    }

    SDL_AudioDeviceID open_audio(const char* name, int capture, const SDL_AudioSpec* wanted, SDL_AudioSpec* got, int flags) {
        const auto device = SDL_OpenAudioDevice(name, capture, wanted, got, flags);
        if (device) {
            audio_hz = got && got->freq > 0 ? got->freq : 48000;
            audio_paused = true;
            queued_bytes = 0;
        }
        return device;
    }

    void pause_audio(SDL_AudioDeviceID device, int pause_on) {
        audio_paused = pause_on != 0;
        SDL_PauseAudioDevice(device, pause_on);
    }

    void clear_audio(SDL_AudioDeviceID device) {
        queued_bytes = 0;
        SDL_ClearQueuedAudio(device);
    }

    Uint32 queued_audio(SDL_AudioDeviceID) const { return queued_bytes; }

    int queue_audio(SDL_AudioDeviceID device, const void* data, Uint32 size) {
        const int rc = SDL_QueueAudio(device, data, size);
        if (rc == 0) queued_bytes += size;
        return rc;
    }
};

inline VirtualClock virtual_clock;
}
