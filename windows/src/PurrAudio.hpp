#pragma once

#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

#include "../../shared/PurrSynth.hpp"

class PurrAudio {
public:
    PurrAudio() = default;
    PurrAudio(const PurrAudio&) = delete;
    PurrAudio& operator=(const PurrAudio&) = delete;
    ~PurrAudio() { stop(); }

    void update(float requestedLevel, bool enabled, float dt, bool pauses) {
        if (pauses != pauses_) {
            stop();
            loop_.clear();
            pauses_ = pauses;
        }
        const float target = enabled ? std::clamp(requestedLevel, 0.0f, 1.0f) : 0.0f;
        targetLevel_.store(target, std::memory_order_relaxed);
        if (!device_ && target > 0.015f) start();
        if (!device_) return;

        if (target > 0.001f) {
            silentSeconds_ = 0.0f;
        } else {
            silentSeconds_ += std::clamp(dt, 0.0f, 0.25f);
            if (silentSeconds_ >= 3.0f) stop();
        }
    }

    bool isStreaming() const { return device_ != nullptr; }

private:
    static constexpr size_t BufferFrames = 2048;
    struct AudioBuffer {
        std::vector<int16_t> samples;
        WAVEHDR header{};
        bool prepared = false;
    };

    HWAVEOUT device_ = nullptr;
    HANDLE bufferEvent_ = nullptr;
    std::array<AudioBuffer, 4> buffers_;
    std::vector<float> loop_;
    bool pauses_ = false;
    size_t cursor_ = 0;
    float currentLevel_ = 0.0f;
    float silentSeconds_ = 0.0f;
    std::atomic<float> targetLevel_{0.0f};
    std::atomic<bool> stopping_{false};
    std::thread worker_;

    void start() {
        if (device_) return;
        if (loop_.empty()) loop_ = KuroCatPurr::makeLoop(pauses_);
        bufferEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!bufferEvent_) return;

        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = KuroCatPurr::SampleRate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = (format.nChannels * format.wBitsPerSample) / 8;
        format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
        if (waveOutOpen(&device_, WAVE_MAPPER, &format, (DWORD_PTR)bufferEvent_, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            device_ = nullptr;
            CloseHandle(bufferEvent_);
            bufferEvent_ = nullptr;
            return;
        }

        stopping_.store(false, std::memory_order_relaxed);
        currentLevel_ = 0.0f;
        cursor_ = 0;
        for (auto& buffer : buffers_) {
            buffer.samples.resize(BufferFrames);
            buffer.header = {};
            buffer.header.lpData = reinterpret_cast<LPSTR>(buffer.samples.data());
            buffer.header.dwBufferLength = (DWORD)(buffer.samples.size() * sizeof(int16_t));
            if (waveOutPrepareHeader(device_, &buffer.header, sizeof(buffer.header)) == MMSYSERR_NOERROR) {
                buffer.prepared = true;
                fill(buffer);
                waveOutWrite(device_, &buffer.header, sizeof(buffer.header));
            }
        }
        worker_ = std::thread([this]() { run(); });
    }

    void run() {
        while (!stopping_.load(std::memory_order_relaxed)) {
            WaitForSingleObject(bufferEvent_, 250);
            if (stopping_.load(std::memory_order_relaxed)) break;
            for (auto& buffer : buffers_) {
                if (buffer.prepared && (buffer.header.dwFlags & WHDR_DONE)) {
                    fill(buffer);
                    waveOutWrite(device_, &buffer.header, sizeof(buffer.header));
                }
            }
        }
    }

    void fill(AudioBuffer& buffer) {
        const float target = targetLevel_.load(std::memory_order_relaxed);
        for (size_t frame = 0; frame < buffer.samples.size(); ++frame) {
            const float response = target > currentLevel_ ? 8.0f : 3.6f;
            currentLevel_ += (target - currentLevel_) * (1.0f - std::exp(-response / KuroCatPurr::SampleRate));
            const float sample = std::clamp(loop_[cursor_] * currentLevel_ * 0.24f, -1.0f, 1.0f);
            buffer.samples[frame] = (int16_t)std::lround(sample * 32767.0f);
            cursor_ = (cursor_ + 1) % loop_.size();
        }
    }

public:
    void stop() {
        targetLevel_.store(0.0f, std::memory_order_relaxed);
        if (!device_) return;
        stopping_.store(true, std::memory_order_relaxed);
        waveOutReset(device_);
        if (bufferEvent_) SetEvent(bufferEvent_);
        if (worker_.joinable()) worker_.join();
        for (auto& buffer : buffers_) {
            if (buffer.prepared) waveOutUnprepareHeader(device_, &buffer.header, sizeof(buffer.header));
            buffer.prepared = false;
        }
        waveOutClose(device_);
        device_ = nullptr;
        if (bufferEvent_) CloseHandle(bufferEvent_);
        bufferEvent_ = nullptr;
        currentLevel_ = 0.0f;
        silentSeconds_ = 0.0f;
    }
};
