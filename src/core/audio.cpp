#include "audio.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "util.h"

#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include "miniaudio.h"

namespace vc {

void AudioEngine::Ring::push(const int16_t* src, size_t n) {
    if (n >= data.size()) {
        src += (n - data.size());
        n = data.size();
        std::memcpy(data.data(), src, n * sizeof(int16_t));
        head = 0;
        size = n;
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        if (size == data.size()) {
            data[head] = src[i];
            head = (head + 1) % data.size();
        } else {
            data[(head + size) % data.size()] = src[i];
            ++size;
        }
    }
}

size_t AudioEngine::Ring::pop(int16_t* dst, size_t n) {
    const size_t take = std::min(n, size);
    for (size_t i = 0; i < take; ++i) dst[i] = data[(head + i) % data.size()];
    head = (head + take) % data.size();
    size -= take;
    return take;
}

struct AudioEngine::Impl {
    ma_context context{};
    ma_device capture{};
    ma_device playback{};
    bool contextReady = false;
    bool captureReady = false;
    bool playbackReady = false;
    std::vector<ma_device_id> captureIds;
    std::vector<ma_device_id> playbackIds;
};

namespace {

void captureCallback(ma_device* device, void* output, const void* input, ma_uint32 frameCount) {
    (void)output;
    auto* self = static_cast<AudioEngine*>(device->pUserData);
    if (!self || !input) return;
    self->captureFromDevice(static_cast<const int16_t*>(input), frameCount);
}

void playbackCallback(ma_device* device, void* output, const void* input, ma_uint32 frameCount) {
    (void)input;
    auto* self = static_cast<AudioEngine*>(device->pUserData);
    auto* out = static_cast<int16_t*>(output);
    if (!self) {
        std::memset(output, 0, static_cast<size_t>(frameCount) * sizeof(int16_t));
        return;
    }
    const size_t produced = self->playbackFromDevice(out, frameCount);
    if (produced < frameCount) {
        std::memset(out + produced, 0, (frameCount - produced) * sizeof(int16_t));
    }
}

}  // namespace

AudioEngine::AudioEngine() : impl_(new Impl()) {
    impl_->contextReady = ma_context_init(nullptr, 0, nullptr, &impl_->context) == MA_SUCCESS;
    refreshDevices();
}

AudioEngine::~AudioEngine() {
    stop();
    if (impl_->contextReady) {
        ma_context_uninit(&impl_->context);
        impl_->contextReady = false;
    }
    delete impl_;
    impl_ = nullptr;
}

void AudioEngine::refreshDevices() {
    if (!impl_->contextReady) return;
    impl_->captureIds.clear();
    impl_->playbackIds.clear();
    ma_device_info* playback = nullptr;
    ma_device_info* capture = nullptr;
    ma_uint32 playbackCount = 0, captureCount = 0;
    if (ma_context_get_devices(&impl_->context, &playback, &playbackCount, &capture, &captureCount) != MA_SUCCESS) return;
    for (ma_uint32 i = 0; i < captureCount; ++i) impl_->captureIds.push_back(capture[i].id);
    for (ma_uint32 i = 0; i < playbackCount; ++i) impl_->playbackIds.push_back(playback[i].id);
}

std::vector<AudioDeviceInfo> AudioEngine::captureDevices() {
    std::vector<AudioDeviceInfo> out;
    if (!impl_->contextReady) return out;
    ma_device_info* playback = nullptr;
    ma_device_info* capture = nullptr;
    ma_uint32 playbackCount = 0, captureCount = 0;
    if (ma_context_get_devices(&impl_->context, &playback, &playbackCount, &capture, &captureCount) != MA_SUCCESS) return out;
    for (ma_uint32 i = 0; i < captureCount; ++i) {
        AudioDeviceInfo d;
        d.name = capture[i].name;
        d.index = static_cast<int>(i);
        out.push_back(d);
    }
    return out;
}

std::vector<AudioDeviceInfo> AudioEngine::playbackDevices() {
    std::vector<AudioDeviceInfo> out;
    if (!impl_->contextReady) return out;
    ma_device_info* playback = nullptr;
    ma_device_info* capture = nullptr;
    ma_uint32 playbackCount = 0, captureCount = 0;
    if (ma_context_get_devices(&impl_->context, &playback, &playbackCount, &capture, &captureCount) != MA_SUCCESS) return out;
    for (ma_uint32 i = 0; i < playbackCount; ++i) {
        AudioDeviceInfo d;
        d.name = playback[i].name;
        d.index = static_cast<int>(i);
        out.push_back(d);
    }
    return out;
}

bool AudioEngine::start(int captureIndex, int playbackIndex, std::string* error) {
    stop();
    refreshDevices();
    if (!impl_->contextReady) {
        if (error) *error = "audio context unavailable";
        return false;
    }

    ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
    cfg.capture.format = ma_format_s16;
    cfg.capture.channels = 1;
    cfg.sampleRate = 16000;
    cfg.periodSizeInMilliseconds = 20;
    cfg.dataCallback = captureCallback;
    cfg.pUserData = this;
    if (captureIndex >= 0 && static_cast<size_t>(captureIndex) < impl_->captureIds.size()) {
        cfg.capture.pDeviceID = &impl_->captureIds[static_cast<size_t>(captureIndex)];
    }
    if (ma_device_init(&impl_->context, &cfg, &impl_->capture) != MA_SUCCESS) {
        if (error) *error = "cannot open capture device";
        return false;
    }
    impl_->captureReady = true;
    captureName_ = impl_->capture.capture.name;

    ma_device_config pcfg = ma_device_config_init(ma_device_type_playback);
    pcfg.playback.format = ma_format_s16;
    pcfg.playback.channels = 1;
    pcfg.sampleRate = 16000;
    pcfg.periodSizeInMilliseconds = 20;
    pcfg.dataCallback = playbackCallback;
    pcfg.pUserData = this;
    if (playbackIndex >= 0 && static_cast<size_t>(playbackIndex) < impl_->playbackIds.size()) {
        pcfg.playback.pDeviceID = &impl_->playbackIds[static_cast<size_t>(playbackIndex)];
    }
    if (ma_device_init(&impl_->context, &pcfg, &impl_->playback) != MA_SUCCESS) {
        ma_device_uninit(&impl_->capture);
        impl_->captureReady = false;
        if (error) *error = "cannot open playback device";
        return false;
    }
    impl_->playbackReady = true;
    playbackName_ = impl_->playback.playback.name;

    if (ma_device_start(&impl_->playback) != MA_SUCCESS || ma_device_start(&impl_->capture) != MA_SUCCESS) {
        stop();
        if (error) *error = "cannot start audio devices";
        return false;
    }
    running_ = true;
    return true;
}

void AudioEngine::stop() {
    if (impl_->captureReady) {
        ma_device_stop(&impl_->capture);
        ma_device_uninit(&impl_->capture);
        impl_->captureReady = false;
    }
    if (impl_->playbackReady) {
        ma_device_stop(&impl_->playback);
        ma_device_uninit(&impl_->playback);
        impl_->playbackReady = false;
    }
    running_ = false;
    std::lock_guard<std::mutex> lock(capMutex_);
    capture_.clear();
}

void AudioEngine::captureFromDevice(const int16_t* frames, size_t count) {
    if (!frames || !count) return;
    if (muted_.load()) {
        std::lock_guard<std::mutex> lock(capMutex_);
        capture_.clear();
        mic_level_.store(0.0f);
        captured_.fetch_add(count);
        return;
    }
    int peak = 0;
    for (size_t i = 0; i < count; ++i) peak = std::max(peak, std::abs(static_cast<int>(frames[i])));
    const float level = std::min(1.0f, static_cast<float>(peak) / 32768.0f);
    float prev = mic_level_.load();
    mic_level_.store(prev * 0.7f + level * 0.3f);
    {
        std::lock_guard<std::mutex> lock(capMutex_);
        capture_.push(frames, count);
    }
    captured_.fetch_add(count);
}

size_t AudioEngine::readCapture(int16_t* out, size_t maxSamples) {
    std::lock_guard<std::mutex> lock(capMutex_);
    if (!out) return capture_.available();
    return capture_.pop(out, maxSamples);
}

size_t AudioEngine::playbackFromDevice(int16_t* out, size_t count) {
    std::memset(out, 0, count * sizeof(int16_t));
    int32_t peak = 0;
    {
        std::lock_guard<std::mutex> lock(peerMutex_);
        for (auto& kv : peers_) {
            auto& ring = kv.second.ring;
            // Re-buffer: wait for ~2 frames before playing to absorb jitter.
            if (ring.available() < 320) continue;
            int16_t scratch[4096];
            const size_t n = std::min<size_t>(count, sizeof(scratch) / sizeof(scratch[0]));
            const size_t got = ring.pop(scratch, n);
            for (size_t i = 0; i < got; ++i) {
                const int32_t v = out[i] + scratch[i];
                out[i] = static_cast<int16_t>(std::max(-32768, std::min(32767, v)));
                peak = std::max<int32_t>(peak, std::abs(static_cast<int32_t>(out[i])));
            }
        }
        // Drop very old buffered audio to bound latency.
        for (auto& kv : peers_) {
            while (kv.second.ring.available() > 16000) {
                int16_t discard[320];
                kv.second.ring.pop(discard, 320);
                dropped_.fetch_add(320);
            }
        }
    }
    const float gain = speaker_gain_.load();
    if (gain != 1.0f) {
        for (size_t i = 0; i < count; ++i) {
            const float v = static_cast<float>(out[i]) * gain;
            out[i] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, v)));
        }
    }
    const float level = std::min(1.0f, static_cast<float>(peak) / 32768.0f);
    remote_level_.store(remote_level_.load() * 0.7f + level * 0.3f);
    played_.fetch_add(count);
    return count;
}

void AudioEngine::pushRemote(const std::string& guid, const int16_t* samples, size_t count) {
    if (guid.empty() || !samples || !count) return;
    std::lock_guard<std::mutex> lock(peerMutex_);
    auto& peer = peers_[guid];
    peer.ring.push(samples, count);
    peer.last_push_ms = nowMs();
}

void AudioEngine::removeRemote(const std::string& guid) {
    std::lock_guard<std::mutex> lock(peerMutex_);
    peers_.erase(guid);
}

void AudioEngine::clearRemotes() {
    std::lock_guard<std::mutex> lock(peerMutex_);
    peers_.clear();
}

}  // namespace vc
