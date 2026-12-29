#include "audio.h"

#include <algorithm>
#include <cstring>

#include "fs_utils.h"

AudioOut::~AudioOut() { shutdown(); }

bool AudioOut::init() {
    if (dev_ != 0) return true;
    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = 48000;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = &AudioOut::sdlCallback;
    want.userdata = this;

    SDL_AudioSpec have;
    SDL_zero(have);
    dev_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (dev_ == 0) {
        fsx::log_msg("audio: SDL_OpenAudioDevice(0 changes) failed: %s", SDL_GetError());
        dev_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    }
    if (dev_ == 0) {
        fsx::log_msg("audio: OpenAudioDevice(freq change) failed: %s", SDL_GetError());
        dev_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have,
                                   SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE |
                                       SDL_AUDIO_ALLOW_CHANNELS_CHANGE);
    }
    if (dev_ == 0) {
        fsx::log_msg("audio: SDL_OpenAudioDevice failed: %s", SDL_GetError());
        return false;
    }
    if (have.format != AUDIO_S16SYS || have.channels != 2) {
        fsx::log_msg("audio: AVISO formato inesperado fmt=%d ch=%d (se esperaba S16 stereo)", (int)have.format,
                     (int)have.channels);
    }
    spec_ = have;
    outRate_ = have.freq > 0 ? have.freq : 48000;
    cap_ = 16384;
    ring_.assign(cap_ * 2, 0);
    read_ = 0;
    count_ = 0;
    frac_ = 0.0;
    step_ = 1.0;
    fsx::log_msg("audio: dispositivo abierto freq=%d fmt=%d ch=%d samples=%d driver=%s", (int)have.freq,
                 (int)have.format, (int)have.channels, (int)have.samples,
                 SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?");
    return true;
}

void AudioOut::shutdown() {
    if (dev_ != 0) {
        SDL_PauseAudioDevice(dev_, 1);
        SDL_CloseAudioDevice(dev_);
        dev_ = 0;
    }
    ring_.clear();
    read_ = count_ = 0;
}

void AudioOut::lock() {
    if (dev_ != 0) SDL_LockAudioDevice(dev_);
}
void AudioOut::unlock() {
    if (dev_ != 0) SDL_UnlockAudioDevice(dev_);
}

void AudioOut::begin(double inputRate) {
    // NOTE: SDL_PauseAudioDevice() takes the same device lock internally as
    // SDL_LockAudioDevice(). Calling it while holding the lock deadlocks on
    // real audio drivers, so pause first and only then lock to clear the ring.
    if (dev_ != 0) SDL_PauseAudioDevice(dev_, 1);
    lock();
    read_ = 0;
    count_ = 0;
    frac_ = 0.0;
    underruns_ = 0;
    if (inputRate <= 0.0) inputRate = 32768.0;
    step_ = inputRate / static_cast<double>(outRate_);
    std::fill(ring_.begin(), ring_.end(), 0);
    unlock();
    fsx::log_msg("audio: begin inRate=%.1f outRate=%d step=%.4f", inputRate, outRate_, step_);
}

void AudioOut::resume() {
    if (dev_ != 0) {
        fsx::log_msg("audio: resume");
        SDL_PauseAudioDevice(dev_, 0);
    }
}

void AudioOut::pause() {
    if (dev_ != 0) SDL_PauseAudioDevice(dev_, 1);
}

void AudioOut::setVolume(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    volume_.store(percent);
}

void AudioOut::push(const int16_t* interleaved, size_t frames) {
    if (dev_ == 0 || frames == 0) return;
    lock();
    if (count_ + frames > cap_) {
        // Drop incoming samples; the ring is already full.
        unlock();
        return;
    }
    size_t write = (read_ + count_) % cap_;
    size_t first = std::min(frames, cap_ - write);
    memcpy(&ring_[write * 2], interleaved, first * 2 * sizeof(int16_t));
    if (first < frames) {
        memcpy(&ring_[0], interleaved + first * 2, (frames - first) * 2 * sizeof(int16_t));
    }
    count_ += frames;
    unlock();
}

void AudioOut::sdlCallback(void* user, Uint8* stream, int len) {
    AudioOut* self = static_cast<AudioOut*>(user);
    memset(stream, 0, static_cast<size_t>(len));
    size_t frames = static_cast<size_t>(len) / (2 * sizeof(int16_t));
    self->render(reinterpret_cast<int16_t*>(stream), frames);
}

void AudioOut::render(int16_t* out, size_t outFrames) {
    const float vol = volume_.load() / 100.0f;
    if (count_ < 2 || step_ <= 0.0) {
        ++underruns_;
        return;
    }
    const size_t r0 = read_;
    for (size_t i = 0; i < outFrames; ++i) {
        if (count_ < 2) break;
        size_t i0 = read_;
        size_t i1 = (read_ + 1) % cap_;
        float f = static_cast<float>(frac_);
        float l = ring_[i0 * 2] * (1.0f - f) + ring_[i1 * 2] * f;
        float r = ring_[i0 * 2 + 1] * (1.0f - f) + ring_[i1 * 2 + 1] * f;
        out[i * 2] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, l * vol)));
        out[i * 2 + 1] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, r * vol)));

        frac_ += step_;
        while (frac_ >= 1.0 && count_ >= 1) {
            read_ = (read_ + 1) % cap_;
            --count_;
            frac_ -= 1.0;
        }
    }
    (void)r0;
}
