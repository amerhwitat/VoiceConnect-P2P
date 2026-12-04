// VoiceConnect P2P - low-latency capture/playback with per-peer jitter buffers.
#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace vc {

struct AudioDeviceInfo {
    std::string name;
    int index = -1;
};

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    std::vector<AudioDeviceInfo> captureDevices();
    std::vector<AudioDeviceInfo> playbackDevices();
    void refreshDevices();

    bool start(int captureIndex, int playbackIndex, std::string* error = nullptr);
    void stop();
    bool running() const { return running_; }
    std::string activeCaptureName() const { return captureName_; }
    std::string activePlaybackName() const { return playbackName_; }

    // Pulls captured 16 kHz mono PCM. Returns number of samples copied.
    size_t readCapture(int16_t* out, size_t maxSamples);
    // Feeds a decoded voice frame from a peer into its jitter buffer.
    void pushRemote(const std::string& guid, const int16_t* samples, size_t count);
    void removeRemote(const std::string& guid);
    void clearRemotes();

    float micLevel() const { return mic_level_.load(); }
    float remoteLevel() const { return remote_level_.load(); }
    void setSpeakerGain(float gain) { speaker_gain_.store(gain); }
    void setMuted(bool m) { muted_.store(m); }
    bool muted() const { return muted_.load(); }

    uint64_t framesCaptured() const { return captured_.load(); }
    uint64_t framesPlayed() const { return played_.load(); }
    uint64_t framesDropped() const { return dropped_.load(); }

    // Internal: called from the miniaudio data callbacks.
    void captureFromDevice(const int16_t* frames, size_t count);
    size_t playbackFromDevice(int16_t* out, size_t count);

private:
    struct Ring {
        std::vector<int16_t> data;
        size_t head = 0;
        size_t size = 0;
        explicit Ring(size_t cap) : data(cap, 0) {}
        void push(const int16_t* src, size_t n);
        size_t pop(int16_t* dst, size_t n);
        size_t available() const { return size; }
        void clear() { head = size = 0; }
    };

    struct PeerRing {
        Ring ring{16000};
        uint64_t last_push_ms = 0;
    };

    bool running_ = false;
    std::string captureName_;
    std::string playbackName_;

    mutable std::mutex capMutex_;
    Ring capture_{16000 * 2};
    std::atomic<float> mic_level_{0.0f};
    std::atomic<float> remote_level_{0.0f};
    std::atomic<float> speaker_gain_{1.0f};
    std::atomic<bool> muted_{false};
    std::atomic<uint64_t> captured_{0};
    std::atomic<uint64_t> played_{0};
    std::atomic<uint64_t> dropped_{0};

    mutable std::mutex peerMutex_;
    std::map<std::string, PeerRing> peers_;

    struct Impl;
    Impl* impl_ = nullptr;
};

}  // namespace vc
