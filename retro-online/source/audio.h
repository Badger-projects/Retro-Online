// SDL audio output with a small ring buffer and linear resampler.
// The emulator core produces samples at its own rate (~32 kHz with the
// Blip resampler); the Switch audio device runs at 48 kHz.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <SDL.h>

class AudioOut {
public:
    ~AudioOut();

    bool init();
    void shutdown();

    // Starts a new stream: clears the ring buffer and keeps the device paused.
    void begin(double inputRate);
    // Unpauses the device once the ring buffer has some initial samples.
    void resume();
    void pause();

    void setVolume(int percent);
    void push(const int16_t* interleaved, size_t frames);

    bool opened() const { return dev_ != 0; }
    int outputRate() const { return outRate_; }

private:
    static void SDLCALL sdlCallback(void* user, Uint8* stream, int len);
    void render(int16_t* out, size_t outFrames);
    void lock();
    void unlock();

    SDL_AudioDeviceID dev_ = 0;
    int outRate_ = 48000;
    SDL_AudioSpec spec_{};

    std::vector<int16_t> ring_; // interleaved stereo frames
    size_t cap_ = 0;            // frames
    size_t read_ = 0;
    size_t count_ = 0;

    double step_ = 1.0; // input frames per output frame
    double frac_ = 0.0;
    std::atomic<int> volume_{80};
    uint64_t underruns_ = 0;
};
